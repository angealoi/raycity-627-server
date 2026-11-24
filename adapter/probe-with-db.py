"""Start isolated game services and measure readiness before launching the client."""

from pathlib import Path
import csv
from importlib import import_module
import importlib.util
import json
import socket
import subprocess
import sys
import time


RUN = Path(__file__).resolve().parent
PROBE = importlib.util.spec_from_file_location("previous_probe", RUN / "probe-headless.py")
probe = importlib.util.module_from_spec(PROBE)
PROBE.loader.exec_module(probe)


def main():
    logs = RUN / sys.argv[1]
    if logs.parent != RUN:
        raise ValueError("Expected a test log folder")
    logs.mkdir()
    with (RUN / "server-binaries.csv").open(encoding="utf-8-sig", newline="") as file:
        servers = {row["module"]: Path(row["copy"]) for row in csv.DictReader(file)}
    server_processes = {}
    before = probe.snapshot()
    evidence = {"pids": {}, "steps": [], "before": before}
    start = time.monotonic()
    relay = None
    exits = {}
    field_probe = "--field-only" in sys.argv[2:]
    race_loader_probe = "--race-loader-only" in sys.argv[2:]
    appearance_slots = "--kr-appearance-slots" in sys.argv[2:]
    if "--with-sql-relay" in sys.argv[2:] and not race_loader_probe and not appearance_slots:
        appearance_slots = import_module("kr-appearance-loader").catalog_needs_appearance_slots()
    evidence["unexpected_exits"] = exits
    evidence["scope"] = "race-loader-only" if race_loader_probe else "field-only" if field_probe else "all-services"

    def sample():
        pids = {p.pid for p in server_processes.values() if p.poll() is None}
        rows = probe.tcp_rows(pids) if pids else []
        evidence["steps"].append({
            "seconds": round(time.monotonic() - start, 2),
            "states": {n: None if p.poll() is None else f"0x{p.returncode & 0xffffffff:08X}"
                       for n, p in server_processes.items()},
            "tcp": rows,
            "windows": probe.process_windows(pids),
        })
        return rows

    def listen_ports(rows, module):
        pid = str(server_processes[module].pid)
        return {int(row[1].rsplit(":", 1)[-1]) for row in rows
                if row[-1] == pid and row[3] in {"LISTENING", "BOUND"}}

    def launch(module):
        path = servers[module]
        if (appearance_slots or "--kr-appearance-definitions" in sys.argv[2:]) and module in {"GS", "AA"}:
            process = import_module("kr-appearance-loader").launch(path, logs, appearance_slots=appearance_slots)
        else:
            process = probe.launch(path, logs)
        server_processes[module] = process
        evidence["pids"][module] = process.pid

    def mark_readiness():
        (logs / "server-readiness.json").write_text(
            json.dumps(evidence, ensure_ascii=False, indent=2), encoding="utf-8"
        )

    def wait_for_stop():
        while not (logs / "stop").exists():
            for module, process in server_processes.items():
                if process.poll() is not None and module not in exits:
                    exits[module] = f"0x{process.returncode & 0xffffffff:08X}"
                    print(f"{module} exited with code {exits[module]}", flush=True)
            fatal = set(exits).difference({"RA"} if field_probe else set())
            if fatal:
                raise RuntimeError(f"Required server processes exited: {sorted(fatal)}")
            if relay is not None and relay.poll() is not None:
                raise RuntimeError(f"SQL relay exited with code {relay.returncode}")
            time.sleep(1)

    try:
        if "--with-sql-relay" in sys.argv[2:]:
            with (logs / "sql-relay.log").open("wb") as output:
                relay = subprocess.Popen([sys.executable, str(RUN / "local-sql-relay.py")],
                    cwd=RUN, stdout=output, stderr=subprocess.STDOUT, creationflags=probe.FLAGS)
            evidence["sql_relay_pid"] = relay.pid
            for _ in range(40):
                if relay.poll() is not None:
                    raise RuntimeError("SQL relay exited during startup")
                if any(row[1] == "127.0.0.1:14330" and row[3] in {"BOUND", "LISTENING"}
                       for row in probe.tcp_rows({relay.pid})):
                    break
                time.sleep(0.15)
            else:
                raise RuntimeError("SQL relay did not bind port 14330")
        launch("CS")
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            ports = listen_ports(sample(), "CS")
            if {2080, 2081} <= ports or server_processes["CS"].poll() is not None:
                break
            time.sleep(0.4)
        evidence["center_ports"] = sorted(ports)
        if race_loader_probe:
            if server_processes["CS"].poll() is not None or 2081 not in ports:
                raise RuntimeError("CenterServer is unavailable for the isolated RaceAgent")
            mark_readiness()
            wait_for_stop()
            return
        for module in ("GS", "AA", "CA", "MA", "RA", "TA"):
            launch(module)
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            ports = listen_ports(sample(), "GS")
            if 2180 in ports or server_processes["GS"].poll() is not None:
                break
            time.sleep(0.4)
        evidence["game_ports"] = sorted(ports)
        if 2180 in ports:
            pid = str(server_processes["GS"].pid)
            endpoints = {row[1] for row in evidence["steps"][-1]["tcp"]
                         if row[-1] == pid and row[3] in {"LISTENING", "BOUND"} and row[1].endswith(":2180")}
            endpoints = sorted(endpoints)
            evidence["game_tcp_control"] = []
            for endpoint in endpoints:
                ip = endpoint.rsplit(":", 1)[0]
                check = {"owned_listener": endpoint, "connect_ok": False}
                evidence["game_tcp_control"].append(check)
                try:
                    with socket.create_connection((ip if ip != "0.0.0.0" else "127.0.0.1", 2180), timeout=3) as sock:
                        check["connect_ok"] = True
                        packet = sock.recv(256)
                        check["received_bytes"] = len(packet)
                        check["first_bytes_hex"] = packet.hex()
                except OSError as error:
                    check["error"] = str(error)
        if "--keep-server" in sys.argv[2:]:
            try:
                with socket.create_connection(("127.0.0.1", 2180), timeout=2) as sock:
                    data = sock.recv(256)
                    evidence["loopback_tcp_control"] = {"connect_ok": True, "received_bytes": len(data),
                                                        "first_bytes_hex": data.hex()}
            except OSError as error:
                evidence["loopback_tcp_control"] = {"connect_ok": False, "error": str(error)}
        mark_readiness()
        if "--keep-server" in sys.argv[2:]:
            controls = evidence.get("game_tcp_control", [])
            if not any(c.get("first_bytes_hex", "")[8:16] == "0b051a22" for c in controls):
                raise RuntimeError("GameServer did not emit its first packet")
            print("GameServer first packet verified. Server continues running.", flush=True)
            wait_for_stop()
            return
        if "--server-only" in sys.argv[2:]:
            return
        client_record = logs / "client-evidence.json"
        observation_seconds = 480 if "--interactive" in sys.argv[2:] else 60
        deadline = time.monotonic() + observation_seconds
        while not client_record.exists() and time.monotonic() < deadline:
            sample()
            time.sleep(1 if observation_seconds > 60 else 0.35)
        sample()
    finally:
        for process in reversed(list(server_processes.values())):
            if process.poll() is None:
                process.terminate()
        for process in server_processes.values():
            process.wait(timeout=8)
        if relay is not None and relay.poll() is None:
            relay.terminate()
            relay.wait(timeout=8)
        evidence["after"] = probe.snapshot()
        (logs / "server-evidence.json").write_text(json.dumps(evidence, ensure_ascii=False, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
