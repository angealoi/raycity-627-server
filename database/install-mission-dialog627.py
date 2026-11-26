"""Mission accept-dialog text, fixes A and C of specs-20261125/mission-dialog-text.md (2026-11-25, ALL TEXT ARBITRARY: no original wording exists).

A: GameDefinition.dbo.MissionList MissionID 2 MissionDialog is a copy of the NPC name (one line in the dialog); replaced by a three paragraph text,
   only while the value is still exactly that name.
C: MissionID 3..7 MissionDialog (590 original text, story does not match the destination objective): append SUFFIX, skipped when already present.
   Stops if a new value would exceed the column length.
'\\n' is stored as TWO characters (backslash + n); the client replaces only that literal (off_1087E18), never CHAR(10).
Not done here: fix B (MissionOJTList condition rows).

    python install-mission-dialog627.py --dry-run   # SELECT only: current value vs new value
    python install-mission-dialog627.py             # refuses while server processes run; one transaction on GameDefinition
Backup of the 6 rows before the UPDATE: verify-20261125/pre-install-mission-dialog-<stamp>.json
Re-runnable (second run changes 0 rows).  The GS reads MissionList at start-up: restart GameServer after the install.
"""
import argparse
import datetime
import json
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
DATABASE = "GameDefinition"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
BACKUP_DIR = RUN / "verify-20261125"

NL = "\\n"  # backslash + n, two characters
A_ID = 2
A_OLD = "지름길 아저씨"
A_NEW = f"이 동네 지름길은 내가 다 꿰고 있지!{NL}{NL}표시된 목적지까지 정해진 시간 안에 가 보라구.{NL}{NL}준비가 되면 출발!"
C_IDS = (3, 4, 5, 6, 7)
C_MARK = "목적지까지 정해진 시간 안에"
C_SUFFIX = f"{NL}{NL}목적지까지 정해진 시간 안에 도착하세요."


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=False, timeout=8)


def plan(cur):
    """[(mission, old, new or None, reason)] for MissionID 2..7; new None = nothing to do."""
    maxlen = cur.execute("SELECT CHARACTER_MAXIMUM_LENGTH FROM INFORMATION_SCHEMA.COLUMNS WHERE TABLE_NAME='MissionList' AND COLUMN_NAME='MissionDialog'").fetchval()
    if not maxlen or maxlen < 0:
        raise RuntimeError(f"MissionDialog length unexpected: {maxlen}")
    rows = {r[0]: r[1] for r in cur.execute("SELECT MissionID, MissionDialog FROM dbo.MissionList WHERE MissionID IN (2,3,4,5,6,7)").fetchall()}
    missing = [m for m in (A_ID, *C_IDS) if m not in rows]
    if missing:
        raise RuntimeError(f"MissionList rows missing: {missing}")
    out = []
    old = rows[A_ID]
    if old == A_OLD:
        out.append((A_ID, old, A_NEW, "A"))
    elif old == A_NEW:
        out.append((A_ID, old, None, "A already applied"))
    else:
        out.append((A_ID, old, None, "A skipped: value is neither the name copy nor the new text"))
    for m in C_IDS:
        old = rows[m]
        if C_MARK in old:
            out.append((m, old, None, "C already present"))
            continue
        new = old + C_SUFFIX
        if len(new) > maxlen:
            raise RuntimeError(f"MissionID {m}: new length {len(new)} exceeds column length {maxlen}")
        out.append((m, old, new, "C"))
    return maxlen, out


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser()
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if not args.dry_run and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (dry-run is SELECT only):", running)
    conn = connect(args.instance)
    cur = conn.cursor()
    try:
        print(f"{args.instance} / {cur.execute('SELECT DB_NAME()').fetchval()}")
        maxlen, items = plan(cur)
        print(f"MissionDialog nvarchar({maxlen}); to change: {sum(1 for i in items if i[2] is not None)} of {len(items)}")
        for m, old, new, why in items:
            print(f"--- MissionID {m}: {why}")
            print(f"  now ({len(old)}): {old}")
            if new is not None:
                print(f"  new ({len(new)}): {new}")
        if args.dry_run:
            print("dry-run: nothing written")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        BACKUP_DIR.mkdir(exist_ok=True)
        backup = BACKUP_DIR / f"pre-install-mission-dialog-{stamp}.json"
        backup.write_text(json.dumps({"instance": args.instance, "database": DATABASE, "table": "dbo.MissionList", "column": "MissionDialog",
                                      "rows": [{"MissionID": m, "MissionDialog": old} for m, old, _, _ in items]}, ensure_ascii=False, indent=2), encoding="utf-8")
        print("backup:", backup)
        changed = 0
        for m, old, new, why in items:
            if new is None:
                continue
            n = cur.execute("UPDATE dbo.MissionList SET MissionDialog=? WHERE MissionID=? AND MissionDialog=?", new, m, old).rowcount
            if n != 1:
                raise RuntimeError(f"MissionID {m}: {n} rows updated, expected 1")
            changed += 1
        for m, old, new, why in items:
            now = cur.execute("SELECT MissionDialog FROM dbo.MissionList WHERE MissionID=?", m).fetchval()
            if now != (new if new is not None else old):
                raise RuntimeError(f"MissionID {m}: verification SELECT differs")
            if CHR_LF_IN(now):
                raise RuntimeError(f"MissionID {m}: contains a real line break")
        conn.commit()
        print(f"committed: {changed} rows changed; restart GameServer")
    except BaseException:
        conn.rollback()
        raise


def CHR_LF_IN(text):
    return "\n" in text or "\r" in text


if __name__ == "__main__":
    main()
