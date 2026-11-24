"""Run the copied game binaries hidden and record process, window, and TCP evidence."""

import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import time


RUN = Path(__file__).resolve().parent
FLAGS = subprocess.CREATE_NO_WINDOW
USER32 = ctypes.WinDLL("user32", use_last_error=True)
WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
USER32.EnumWindows.argtypes = [WNDENUMPROC, wintypes.LPARAM]
USER32.EnumChildWindows.argtypes = [wintypes.HWND, WNDENUMPROC, wintypes.LPARAM]
USER32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
USER32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
USER32.GetClassNameW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
USER32.SendMessageTimeoutW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
    wintypes.LPARAM, wintypes.UINT, wintypes.UINT, ctypes.POINTER(ctypes.c_size_t)]


def process_windows(pids):
    rows = []

    @WNDENUMPROC
    def top(hwnd, _):
        pid = wintypes.DWORD()
        USER32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if pid.value not in pids:
            return True
        buffer = ctypes.create_unicode_buffer(1024)
        USER32.GetWindowTextW(hwnd, buffer, len(buffer))
        title = buffer.value
        USER32.GetClassNameW(hwnd, buffer, len(buffer))
        kind = buffer.value
        texts = []

        @WNDENUMPROC
        def child(child_hwnd, _):
            ret = ctypes.c_size_t()
            USER32.GetClassNameW(child_hwnd, buffer, len(buffer))
            if buffer.value.lower() == "static":
                buffer.value = ""
                USER32.SendMessageTimeoutW(child_hwnd, 0xD, len(buffer), ctypes.addressof(buffer),
                                            2, 50, ctypes.byref(ret))
                if buffer.value:
                    texts.append(buffer.value)
            return True

        USER32.EnumChildWindows(hwnd, child, 0)
        if title or texts:
            rows.append({"pid": pid.value, "class": kind, "title": title, "texts": texts})
        return True

    USER32.EnumWindows(top, 0)
    return rows


def tcp_rows(pids):
    get_table = ctypes.WinDLL("iphlpapi").GetExtendedTcpTable
    get_table.argtypes = [ctypes.c_void_p, ctypes.POINTER(wintypes.DWORD), wintypes.BOOL,
                          wintypes.ULONG, ctypes.c_int, wintypes.ULONG]
    get_table.restype = wintypes.DWORD
    size = wintypes.DWORD()
    get_table(None, ctypes.byref(size), False, socket.AF_INET, 5, 0)
    for _ in range(3):
        buffer = ctypes.create_string_buffer(size.value)
        result = get_table(buffer, ctypes.byref(size), False, socket.AF_INET, 5, 0)
        if result == 0:
            break
    else:
        raise ctypes.WinError(result)
    states = ('', 'CLOSED', 'LISTENING', 'SYN_SENT', 'SYN_RECEIVED', 'ESTABLISHED', 'FIN_WAIT_1',
              'FIN_WAIT_2', 'CLOSE_WAIT', 'CLOSING', 'LAST_ACK', 'TIME_WAIT', 'DELETE_TCB')

    def endpoint(address, port):
        return f"{socket.inet_ntoa(struct.pack('<I', address))}:{socket.ntohs(port & 0xFFFF)}"

    count = struct.unpack_from("<I", buffer)[0]
    rows = []
    for state, local, lport, remote, rport, pid in struct.iter_unpack("<6I", buffer.raw[4:4 + 24 * count]):
        if pid in pids:
            label = "BOUND" if state == 0 and remote == 0 and rport == 0 else states[state]
            rows.append(["TCP", endpoint(local, lport), endpoint(remote, rport), label, str(pid)])
    return rows


def snapshot():
    result = {}
    for label, root in (("copy", RUN / "client/RayCity"), ("original", RUN.parent / "627 original clients/RayCity")):
        result[label] = {path.relative_to(root).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                         for path in sorted((root / "DataSub").glob("data*.0m"))}
    return result


def launch(path, logs, as_invoker=False):
    start = subprocess.STARTUPINFO()
    start.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    start.wShowWindow = 0
    env = dict(os.environ, __COMPAT_LAYER="RunAsInvoker") if as_invoker else None
    with (logs / (path.stem + ".stdout.log")).open("wb") as stdout, (logs / (path.stem + ".stderr.log")).open("wb") as stderr:
        return subprocess.Popen([str(path)], cwd=path.parent, startupinfo=start, creationflags=FLAGS,
                                stdout=stdout, stderr=stderr, env=env)


def main():
    as_invoker = "--as-invoker" in sys.argv[1:]
    logs = RUN / ("probe-as-invoker" if as_invoker else "probe")
    logs.mkdir(exist_ok=True)
    before = snapshot()
    processes = {}
    results = {"pids": {}, "observations": [], "before": before}

    def collect():
        pids = {p.pid for p in processes.values() if p.poll() is None}
        results["observations"].append({
            "seconds": round(time.monotonic() - started, 2),
            "states": {name: None if proc.poll() is None else f"0x{proc.returncode & 0xffffffff:08X}"
                       for name, proc in processes.items()},
            "tcp": tcp_rows(pids) if pids else [],
            "windows": process_windows(pids),
        })

    started = time.monotonic()
    try:
        import csv
        with (RUN / "server-binaries.csv").open(encoding="utf-8-sig", newline="") as file:
            servers = list(csv.DictReader(file))
        for row in servers:
            p = launch(Path(row["copy"]), logs)
            processes[row["module"]] = p
            results["pids"][row["module"]] = p.pid
            if row["module"] == "CS":
                time.sleep(2)
                collect()
        time.sleep(3)
        collect()
        try:
            p = launch(RUN / "client/RayCity/Raycity.exe", logs, as_invoker)
        except OSError as error:
            results["client_launch_error"] = {"winerror": error.winerror, "message": str(error)}
            return
        processes["KR627"] = p
        results["pids"]["KR627"] = p.pid
        for _ in range(35):
            collect()
            if p.poll() is not None:
                break
            time.sleep(0.4)
    finally:
        for process in reversed(list(processes.values())):
            if process.poll() is None:
                process.terminate()
        for process in processes.values():
            process.wait(timeout=8)
        results["after"] = snapshot()
        (logs / "evidence.json").write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
