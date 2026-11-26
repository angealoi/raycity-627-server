"""Prepare the local KR password route and load the compatibility adapter."""

import ctypes
from ctypes import wintypes
import hashlib
import importlib.util
import json
from pathlib import Path
import secrets
import sys
from threading import Event
import time

from time_change627_wire import start_wire

RUN = Path(__file__).resolve().parent
EXPECTED_SERVER_HASH = "b92aadda01e59039ea66f0120c71350c9e916ad988883cfb02be40b7de3431ce"

sys.path.insert(0, str(RUN.parent.parent / "TOOLS/frida-env/Lib/site-packages"))
import frida

spec = importlib.util.spec_from_file_location("test_user", RUN / "provision-testuser.py")
account = importlib.util.module_from_spec(spec)
spec.loader.exec_module(account)

stock_spec = importlib.util.spec_from_file_location("stock_cache", RUN / "cache627-stock.py")
stock_cache = importlib.util.module_from_spec(stock_spec)
stock_spec.loader.exec_module(stock_cache)


def server_process_path(pid):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes = [
        wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)
    ]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = kernel.OpenProcess(0x1000, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        path = ctypes.create_unicode_buffer(32768)
        length = wintypes.DWORD(len(path))
        if not kernel.QueryFullProcessImageNameW(handle, 0, path, ctypes.byref(length)):
            raise ctypes.WinError(ctypes.get_last_error())
        return Path(path.value).resolve()
    finally:
        kernel.CloseHandle(handle)


def prepare_credentials():
    folder = RUN / "auth-e2e-primary"
    password = (folder / "local-login-password.txt").read_text(encoding="ascii").strip()
    account_id = json.loads((folder / "account-verification.json").read_text(encoding="utf-8"))["account_id"]
    kr_string = hashlib.md5(password.encode("ascii"), usedforsecurity=False).hexdigest()
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    connection = account.pyodbc.connect(
        f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=GlobalAccount;Trusted_Connection=Yes;",
        timeout=6, autocommit=False,
    )
    try:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GlobalAccount", 1):
            raise RuntimeError("Expected isolated GlobalAccount")
        found = sql.execute("SELECT AccountID FROM dbo.RC_Account WHERE EmailID=N'testuser'").fetchall()
        if len(found) != 1 or found[0][0] != account_id:
            raise RuntimeError("Expected the previously verified local account")
        present = sql.execute("SELECT COL_LENGTH('dbo.RC627_TestCredential','KrSalt')").fetchone()[0]
        if present is None:
            sql.execute("ALTER TABLE dbo.RC627_TestCredential ADD KrSalt binary(16), KrVerifier binary(32)")
        salt = secrets.token_bytes(16)
        sql.execute("UPDATE dbo.RC627_TestCredential SET KrSalt=?,KrVerifier=? WHERE AccountID=?",
                    salt, account.verifier(salt, kr_string), account_id)
        definition = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.InitFromAS'))").fetchone()[0]
        original_guard = "c.AsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.AsSalt)+CONVERT(varbinary(max),@AsPassword))"
        added_guard = "c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword))"
        if added_guard not in definition:
            if definition.count(original_guard) != 1:
                raise RuntimeError("Unexpected tested password predicate")
            sql.execute(account.alter_header(definition).replace(
                original_guard, f"({original_guard} OR {added_guard})", 1))
        valid = account.check(sql, True, "testuser", kr_string)
        invalid = account.check(sql, True, "testuser", "invalid-for-627")
        if valid != (0, account_id, 5) or invalid[0] == 0 or invalid[1] is not None:
            raise RuntimeError("Password adapter check failed")
        connection.commit()
        return {"correct": "accepted", "incorrect": "rejected"}
    except BaseException:
        connection.rollback()
        raise
    finally:
        connection.close()


# Conversions a 627 client needs to work at all. All are on by default; `--no-<name>-compat` turns one
# off, and the original `--<name>-compat` spelling is still accepted (it is then a no-op).
DEFAULT_COMPAT = ("npc", "play-event", "stage", "auction", "trade", "packets")
# Modules added to the main script for a compat switch (the stage switch is a flag inside
# login627-server.js and the play-event module needs its database store, so they are handled apart).
# packets627-wire.js reads login627-server.js globals, so it must stay behind that file.
COMPAT_SCRIPTS = {"npc": "npc627-server.js", "auction": "auction627-server.js",
                  "trade": "trade627-server.js", "packets": "packets627-wire.js"}
# Each of these modules sends {state: <value>} when its hooks are installed.
READY_STATES = {"play-event": "play_event_compat_ready", "npc": "npc627_compat_ready",
                "auction": "auction627_ready", "trade": "trade627_ready", "packets": "packets627_ready"}
READY_LABELS = {"play-event": "Play-event", "npc": "NPC", "auction": "Auction", "trade": "Trade",
                "packets": "Packet-conversion"}
READY_TIMEOUT_SECONDS = 4
DISPOSE_SETTLE_SECONDS = 0.5

# Prepended to the main and the timer script. release_scripts() calls dispose() before the script is
# unloaded: it removes every listener, reverts every Interceptor.replace (modules push their target to
# adapterReplaced627) and commits the change, so that no server thread is inside one of the script's
# callbacks when the script is freed.
DISPOSE_PRELUDE = """const adapterReplaced627 = [];
rpc.exports.dispose = function () {
    Interceptor.detachAll();
    for (const target of adapterReplaced627.splice(0))
        Interceptor.revert(target);
    Interceptor.flush();
    return true;
};"""


def compat_selection(args):
    """Return {name: enabled} for DEFAULT_COMPAT from the command line."""
    selection = {}
    for name in DEFAULT_COMPAT:
        on, off = f"--{name}-compat" in args, f"--no-{name}-compat" in args
        if on and off:
            raise ValueError(f"Pass only one of --{name}-compat and --no-{name}-compat")
        selection[name] = not off
    return selection


def compose_sources(durations, local_users, selection, with_stock, appearance_slots, visit_prefix):
    """Build the main and the timer script exactly as main() attaches them (no side effects)."""
    scripts = ["login627-codec.js", "time-change627-clock.js", "login627-server.js", "quest627-bind.js",
               "cook627-lookup.js", "bingo627-ownership.js", "mail-gift627-ownership.js"]
    if appearance_slots:
        scripts.append("kr-appearance-options.js")
    if with_stock:
        scripts.append("cache627-server.js")
    scripts.extend(COMPAT_SCRIPTS[name] for name in ("npc", "auction", "trade", "packets") if selection[name])
    clock_declaration = f"const timeChangeDurations = {json.dumps(durations)};"
    declarations = ['"use strict";', DISPOSE_PRELUDE,
                    f"const localTestUsers = new Set({json.dumps(local_users)});",
                    f"const enableStage627 = {json.dumps(selection['stage'])};",
                    clock_declaration]
    if selection["play-event"]:
        declarations.append(f"const playEventVisitPrefix = {json.dumps(visit_prefix)};")
        scripts.append("play-event627-server.js")
    source = "\n".join(declarations + [(RUN / name).read_text(encoding="utf-8") for name in scripts])
    if appearance_slots:
        source += "\ninstallKRAppearanceOptionHooks();\n"
    timer_names = ("time-change627-clock.js", "time-change627-server.js")
    timer_source = "\n".join([DISPOSE_PRELUDE, clock_declaration, *(
        (RUN / name).read_text(encoding="utf-8") for name in timer_names
    )])
    return source, timer_source


def release_scripts(scripts, sessions, record):
    """Stop all hooks first, let in-flight callbacks leave, then unload the scripts and detach.

    Unloading a script while a server thread is still inside one of its Interceptor.replace callbacks is the
    suspected cause of the GameServer 0xC0000409 exits seen when an adapter session ended (unconfirmed).
    """
    live = [(name, script) for name, script in scripts if script is not None and not script.is_destroyed]
    for name, script in live:
        try:
            script.exports_sync.dispose()
        except Exception as error:  # keep releasing the other scripts; the failure is logged, not hidden
            record({"point": "adapter_dispose_error", "script": name, "error": type(error).__name__,
                    "message": str(error)})
    if live:
        time.sleep(DISPOSE_SETTLE_SECONDS)
    for name, script in live:
        try:
            if not script.is_destroyed:
                script.unload()
        except Exception as error:
            record({"point": "adapter_unload_error", "script": name, "error": type(error).__name__,
                    "message": str(error)})
    for item in sessions:
        if item is not None and not item.is_detached:
            item.detach()


def main():
    directory = RUN / sys.argv[1]
    cycle_options = [arg.removeprefix("--time-cycle=") for arg in sys.argv[2:]
                     if arg.startswith("--time-cycle=")]
    if len(cycle_options) > 1:
        raise ValueError("Pass at most one --time-cycle=day,sunset,night,sunrise option")
    durations = list(map(int, cycle_options[0].split(","))) if cycle_options else [1500, 300, 1500, 300]
    if len(durations) != 4 or any(not 1 <= seconds <= 86400 for seconds in durations):
        raise ValueError("Game time requires four stage durations of 1 to 86400 seconds")
    selection = compat_selection(sys.argv[2:])
    with_stock = "--stock-cache" in sys.argv[2:]
    with_stock_reference = "--reference-stock-preview" in sys.argv[2:]
    if with_stock_reference and not with_stock:
        raise ValueError("The reference preview requires --stock-cache")
    readiness = json.loads((directory / "server-readiness.json").read_text(encoding="utf-8"))
    pid = readiness["pids"]["GS"]
    path = server_process_path(pid)
    if path != (RUN / "server/GameServer/GameServer.exe").resolve():
        raise RuntimeError(f"Unexpected server executable: {path}")
    if hashlib.sha256(path.read_bytes()).hexdigest() != EXPECTED_SERVER_HASH:
        raise RuntimeError("Unexpected server build")
    tests = prepare_credentials()
    (directory / "credential-contract.json").write_text(json.dumps(tests, indent=2), encoding="utf-8")
    appearance_path = directory / "GameServer-appearance-loader.json"
    appearance_slots = False
    if appearance_path.is_file():
        appearance = json.loads(appearance_path.read_bytes())
        appearance_slots = (appearance["process"] == pid and
                            appearance.get("slot_types_41_to_44") == [125, 126, 127, 0])
    local_users = ["testuser"]
    if "--korean-test-account" in sys.argv[2:]:
        fixture = RUN / "auth-e2e-kr/account-verification.json"
        if json.loads(fixture.read_text(encoding="utf-8"))["user"] != "testuserkr":
            raise RuntimeError("Expected the verified Korean-name test account")
        local_users.append("testuserkr")
    play_event = None
    visit_prefix = None
    if selection["play-event"]:
        event_spec = importlib.util.spec_from_file_location("play_event", RUN / "play-event627-store.py")
        event_module = importlib.util.module_from_spec(event_spec)
        event_spec.loader.exec_module(event_module)
        play_event = event_module.PlayEventStore("testuserkr" in local_users)
        play_event.install()
        play_event.self_check()
        visit_prefix = play_event.visit_prefix
    source, timer_source = compose_sources(durations, local_users, selection, with_stock,
                                           appearance_slots, visit_prefix)
    out = directory / "compat-login.ndjson"
    with out.open("w", encoding="utf-8", buffering=1) as log:
        start = time.monotonic()

        def record(payload):
            log.write(json.dumps({"seconds": round(time.monotonic() - start, 4), **payload}) + "\n")

        session = frida.attach(pid)
        wire_session = None
        timer_session = None
        script = None
        wire_script = None
        timer = None
        try:
            script = session.create_script(source)
            ready = {name: Event() for name in READY_STATES}
            appearance_handler_ready = Event()

            def handle_message(message, data):
                payload = message.get("payload", {"script_error": message})
                for name, state in READY_STATES.items():
                    if payload.get("state") == state:
                        ready[name].set()
                if payload.get("state") == "appearance_slot_options_ready":
                    appearance_handler_ready.set()
                point = payload.get("point")
                if not play_event or point not in ("record_play_event", "load_play_event_history"):
                    record(payload)
                    return

                result = None
                try:
                    if point == "record_play_event":
                        accepted, inserted = play_event.record(payload)
                        result = bool(accepted)
                        record({**payload, "accepted": result, "inserted": bool(inserted),
                                "point": "play_event_db_result"})
                    else:
                        result = play_event.history(payload)
                        record({**payload, "count": result, "point": "play_event_history_db_result"})
                except Exception as error:
                    record({"point": "play_event_db_error", "error": type(error).__name__})
                finally:
                    script.post({"type": f"play-event-db-{payload['request']}", "payload": result})

            script.on("message", handle_message)
            wire_session = frida.attach(pid)
            try:
                wire_script = start_wire(wire_session, durations, record)
            except Exception as error:
                raise RuntimeError(
                    "The game-time channel wire did not install. If this GameServer process was already "
                    "armed by an earlier run and the failure names the native opcode lookup call, stop the "
                    "server processes and start them again before arming: "
                    f"{type(error).__name__}: {error}") from error
            script.load()
            timer_session = frida.attach(pid)
            timer = timer_session.create_script(timer_source)
            timer_ready = Event()

            def handle_timer(message, data):
                payload = message.get("payload", {"script_error": message})
                record(payload)
                if payload.get("state") == "time_change_compat_ready":
                    timer_ready.set()

            timer.on("message", handle_timer)
            timer.load()
            if not timer_ready.wait(READY_TIMEOUT_SECONDS):
                raise RuntimeError("Game-time timer did not become ready")
            for name in READY_STATES:
                if selection[name] and not ready[name].wait(READY_TIMEOUT_SECONDS):
                    raise RuntimeError(f"{READY_LABELS[name]} adapter did not finish loading")
            if appearance_slots and not appearance_handler_ready.wait(READY_TIMEOUT_SECONDS):
                raise RuntimeError("Appearance option hooks did not finish loading")
            if with_stock:
                source_cache = script.exports_sync.readstock()
                if with_stock_reference:
                    converted, metrics = stock_cache.reference_stock_preview()
                    native = stock_cache.decode_stock(
                        stock_cache.decode_wrapper(source_cache, 0)[0], stock_cache.LEGACY_SLOTS
                    )
                    metrics["native_purchase_catalog_products"] = len(native["stock_index"])
                else:
                    converted, metrics = stock_cache.convert_stock(source_cache)
                script.exports_sync.installstock(converted)
                (directory / "stock-cache-contract.json").write_text(json.dumps({
                    **metrics, "source_sha256": hashlib.sha256(source_cache).hexdigest(),
                    "converted_sha256": hashlib.sha256(converted).hexdigest(),
                }, indent=2) + "\n", encoding="utf-8")
            if "--watch-server" in sys.argv[2:]:
                while not session.is_detached and not wire_script.is_destroyed and not timer.is_destroyed:
                    time.sleep(0.30)
            else:
                deadline = time.monotonic() + 470
                while time.monotonic() < deadline and not (directory / "client-evidence.json").exists():
                    time.sleep(0.30)
        finally:
            release_scripts((("timer", timer), ("main", script), ("wire", wire_script)),
                            (timer_session, session, wire_session), record)


if __name__ == "__main__":
    main()
