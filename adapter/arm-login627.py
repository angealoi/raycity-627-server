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


def main():
    directory = RUN / sys.argv[1]
    cycle_options = [arg.removeprefix("--time-cycle=") for arg in sys.argv[2:]
                     if arg.startswith("--time-cycle=")]
    if len(cycle_options) > 1:
        raise ValueError("Pass at most one --time-cycle=day,sunset,night,sunrise option")
    durations = list(map(int, cycle_options[0].split(","))) if cycle_options else [1500, 300, 1500, 300]
    if len(durations) != 4 or any(not 1 <= seconds <= 86400 for seconds in durations):
        raise ValueError("Game time requires four stage durations of 1 to 86400 seconds")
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
    scripts = ["login627-codec.js", "time-change627-clock.js", "login627-server.js", "quest627-bind.js",
               "cook627-lookup.js", "bingo627-ownership.js", "mail-gift627-ownership.js"]
    appearance_path = directory / "GameServer-appearance-loader.json"
    appearance_slots = False
    if appearance_path.is_file():
        appearance = json.loads(appearance_path.read_bytes())
        appearance_slots = (appearance["process"] == pid and
                            appearance.get("slot_types_41_to_44") == [125, 126, 127, 0])
        if appearance_slots:
            scripts.append("kr-appearance-options.js")
    if with_stock:
        scripts.append("cache627-server.js")
    with_npc = "--npc-compat" in sys.argv[2:]
    if with_npc:
        scripts.append("npc627-server.js")
    local_users = ["testuser"]
    if "--korean-test-account" in sys.argv[2:]:
        fixture = RUN / "auth-e2e-kr/account-verification.json"
        if json.loads(fixture.read_text(encoding="utf-8"))["user"] != "testuserkr":
            raise RuntimeError("Expected the verified Korean-name test account")
        local_users.append("testuserkr")
    stage_compat = "--stage-compat" in sys.argv[2:]
    clock_declaration = f"const timeChangeDurations = {json.dumps(durations)};"
    declarations = ['"use strict";', f"const localTestUsers = new Set({json.dumps(local_users)});",
                    f"const enableStage627 = {json.dumps(stage_compat)};",
                    clock_declaration]
    play_event = None
    if "--play-event-compat" in sys.argv[2:]:
        event_spec = importlib.util.spec_from_file_location("play_event", RUN / "play-event627-store.py")
        event_module = importlib.util.module_from_spec(event_spec)
        event_spec.loader.exec_module(event_module)
        play_event = event_module.PlayEventStore("testuserkr" in local_users)
        play_event.install()
        play_event.self_check()
        declarations.extend([f"const playEventAccounts = new Set({json.dumps(play_event.accounts)});",
                             f"const playEventVisitPrefix = {json.dumps(play_event.visit_prefix)};"])
        scripts.append("play-event627-server.js")
    source = "\n".join(declarations + [(RUN / name).read_text(encoding="utf-8") for name in scripts])
    if appearance_slots:
        source += "\ninstallKRAppearanceOptionHooks();\n"
    out = directory / "compat-login.ndjson"
    with out.open("w", encoding="utf-8", buffering=1) as log:
        session = frida.attach(pid)
        wire_session = None
        timer_session = None
        start = time.monotonic()
        try:
            script = session.create_script(source)
            event_handler_ready = Event()
            npc_handler_ready = Event()
            appearance_handler_ready = Event()
            def record(payload):
                log.write(json.dumps({"seconds": round(time.monotonic() - start, 4), **payload}) + "\n")

            def handle_message(message, data):
                payload = message.get("payload", {"script_error": message})
                if payload.get("state") == "play_event_compat_ready":
                    event_handler_ready.set()
                if payload.get("state") == "npc627_compat_ready":
                    npc_handler_ready.set()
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
            wire_script = start_wire(wire_session, durations, record)
            script.load()
            timer_session = frida.attach(pid)
            timer_names = ("time-change627-clock.js", "time-change627-server.js")
            timer_source = "\n".join([clock_declaration, *(
                (RUN / name).read_text(encoding="utf-8") for name in timer_names
            )])
            timer = timer_session.create_script(timer_source)
            timer_ready = Event()

            def handle_timer(message, data):
                payload = message.get("payload", {"script_error": message})
                record(payload)
                if payload.get("state") == "time_change_compat_ready":
                    timer_ready.set()

            timer.on("message", handle_timer)
            timer.load()
            if not timer_ready.wait(4):
                raise RuntimeError("Game-time timer did not become ready")
            if play_event and not event_handler_ready.wait(4):
                raise RuntimeError("Play-event adapter did not finish loading")
            if with_npc and not npc_handler_ready.wait(4):
                raise RuntimeError("NPC adapter did not finish loading")
            if appearance_slots and not appearance_handler_ready.wait(4):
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
            if timer_session is not None and not timer_session.is_detached:
                timer_session.detach()
            if not session.is_detached:
                session.detach()
            if wire_session is not None and not wire_session.is_detached:
                wire_session.detach()


if __name__ == "__main__":
    main()
