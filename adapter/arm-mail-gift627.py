"""Attach the mailbox ownership check to an already running copied server."""

import argparse
import hashlib
from importlib import import_module
import json
import threading

arm=import_module("arm-login627")
RUN=arm.RUN


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("attempt")
    args=parser.parse_args()
    attempt=(RUN/args.attempt).resolve()
    if attempt.parent!=RUN:
        raise ValueError("Expected a copied runtime directory")
    pid=json.loads((attempt/"server-readiness.json").read_bytes())["pids"]["GS"]
    path=arm.server_process_path(pid)
    if path!=(RUN/"server/GameServer/GameServer.exe").resolve() or (
        hashlib.sha256(path.read_bytes()).hexdigest()!=arm.EXPECTED_SERVER_HASH
    ):
        raise RuntimeError("Expected the known local GameServer copy")
    session=arm.frida.attach(pid)
    stopped=threading.Event()
    session.on("detached",lambda *_:stopped.set())
    script=session.create_script((RUN/"mail-gift627-ownership.js").read_text(encoding="utf-8"))
    script.on("message",lambda message,_:print(json.dumps(message,ensure_ascii=False),flush=True))
    script.load()
    try:
        while not stopped.wait(1):
            pass
    finally:
        if not session.is_detached:
            session.detach()


if __name__=="__main__":
    main()
