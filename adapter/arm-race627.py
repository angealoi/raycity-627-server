"""Load the RaceAgent 627 compatibility adapter (race627-agent.js) into the running RaceAgent.exe.

Usage: python arm-race627.py <test folder> [--watch-server] [--all-clients-627 | --no-all-clients-627]

The test folder is the one the servers were started from (it holds server-readiness.json). Events go to
<test folder>/compat-race.ndjson. Without --watch-server the run ends when client-evidence.json appears in the
test folder or after 470 seconds, like arm-login627.py. RaceAgent has no client version field, so every client
connection is treated as 627 by default; --no-all-clients-627 installs the hooks but converts nothing.
"""

import ctypes
from ctypes import wintypes
import hashlib
import json
from pathlib import Path
import sys
from threading import Event
import time

RUN = Path(__file__).resolve().parent
# server-binaries.csv hash of server/Agent/Race/RaceAgent.exe (the unmodified 580 build).
EXPECTED_AGENT_HASH = "80906b3b30b7c797feca8814faf8d312f94d4480c4d1a913c160924c47c1c410"
AGENT_PATH = (RUN / "server/Agent/Race/RaceAgent.exe").resolve()
AGENT_NAME = "RaceAgent.exe"
READY_TIMEOUT_SECONDS = 4
DISPOSE_SETTLE_SECONDS = 0.5

sys.path.insert(0, str(RUN.parent.parent / "TOOLS/frida-env/Lib/site-packages"))
import frida


def process_path(pid):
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


def is_agent(pid):
    try:
        return process_path(pid) == AGENT_PATH
    except OSError:
        return False


def find_agent_pid(directory):
    """The RaceAgent.exe the test folder's servers started, else the only running copy of that executable."""
    readiness = directory / "server-readiness.json"
    if readiness.is_file():
        pid = json.loads(readiness.read_text(encoding="utf-8")).get("pids", {}).get("RA")
        if pid is not None and is_agent(pid):
            return pid
    found = [p.pid for p in frida.get_local_device().enumerate_processes()
             if p.name.lower() == AGENT_NAME.lower() and is_agent(p.pid)]
    if len(found) != 1:
        raise RuntimeError(f"Expected exactly one running {AGENT_PATH}, found {found}")
    return found[0]


def release_script(script, session, record):
    """Remove every hook, let in-flight callbacks leave, then unload and detach."""
    if script is not None and not script.is_destroyed:
        try:
            script.exports_sync.dispose()
        except Exception as error:  # keep releasing; the failure is logged, not hidden
            record({"point": "adapter_dispose_error", "error": type(error).__name__, "message": str(error)})
        time.sleep(DISPOSE_SETTLE_SECONDS)
        try:
            if not script.is_destroyed:
                script.unload()
        except Exception as error:
            record({"point": "adapter_unload_error", "error": type(error).__name__, "message": str(error)})
    if session is not None and not session.is_detached:
        session.detach()


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("--"):
        raise ValueError("Usage: arm-race627.py <test folder> [--watch-server] [--all-clients-627|--no-all-clients-627]")
    directory = RUN / args[0]
    options = args[1:]
    if "--all-clients-627" in options and "--no-all-clients-627" in options:
        raise ValueError("Pass only one of --all-clients-627 and --no-all-clients-627")
    all_clients = "--no-all-clients-627" not in options
    pid = find_agent_pid(directory)
    path = process_path(pid)
    if path != AGENT_PATH:
        raise RuntimeError(f"Unexpected RaceAgent executable: {path}")
    if hashlib.sha256(path.read_bytes()).hexdigest() != EXPECTED_AGENT_HASH:
        raise RuntimeError("Unexpected RaceAgent build")
    source = "\n".join(['"use strict";', f"const allClients627 = {json.dumps(all_clients)};",
                        (RUN / "race627-agent.js").read_text(encoding="utf-8")])
    out = directory / "compat-race.ndjson"
    with out.open("w", encoding="utf-8", buffering=1) as log:
        start = time.monotonic()

        def record(payload):
            log.write(json.dumps({"seconds": round(time.monotonic() - start, 4), **payload}) + "\n")

        record({"point": "race627_arm_start", "pid": pid, "all_clients_627": all_clients})
        session = frida.attach(pid)
        session.on("detached", lambda reason, crash: record({"point": "race627_session_detached",
                                                              "reason": str(reason)}))
        script = None
        try:
            script = session.create_script(source)
            ready = Event()

            def handle_message(message, data):
                payload = message.get("payload", {"script_error": message})
                record(payload)
                if payload.get("state") == "race627_agent_ready":
                    ready.set()

            script.on("message", handle_message)
            script.load()
            if not ready.wait(READY_TIMEOUT_SECONDS):
                raise RuntimeError("RaceAgent adapter did not finish loading")
            if "--watch-server" in options:
                while not session.is_detached and not script.is_destroyed:
                    time.sleep(0.30)
            else:
                deadline = time.monotonic() + 470
                while time.monotonic() < deadline and not (directory / "client-evidence.json").exists():
                    time.sleep(0.30)
        finally:
            release_script(script, session, record)


if __name__ == "__main__":
    main()
