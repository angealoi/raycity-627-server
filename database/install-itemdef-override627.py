"""RC627_ItemDefOverride (specs-20261125/charm-use-failures.md section 4.2, 2026-11-26).  SQL: itemdef-override627.sql.

Creates GameDefinition.dbo.RC627_ItemDefOverride and its row for 19534 (SkillID 1001, CharmType 1).  kr-definition-sync627-items.sql (patched the
same day) applies this table to its staging rows, so re-running the KR sync no longer sets 19534 back to 0/0.  Run this BEFORE the next KR sync.
The item row itself is not changed here (RC_GetItemList 19534 is already 1001/1 from item-fix627.sql D6b); this installer only checks it.

    python install-itemdef-override627.py              # READ-ONLY (same as --dry-run)
    python install-itemdef-override627.py --apply      # refuses while server processes run; one transaction on GameDefinition

Backup before --apply: verify-20261125/pre-install-itemdef-override-<stamp>/  (RC_GetItemList row 19534 and, if the table exists, its rows; undo.sql).
"""
import argparse
import csv
import datetime
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "itemdef-override627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
DATABASE = "GameDefinition"
WANT = (19534, 1001, 1)


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
    conn.timeout = 120
    return conn


def batches():
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
    return out


def state(cur):
    exists = cur.execute("SELECT OBJECT_ID(N'dbo.RC627_ItemDefOverride', N'U')").fetchval() is not None
    row = cur.execute("SELECT id, SkillID, CharmType FROM dbo.RC627_ItemDefOverride WHERE id = 19534").fetchone() if exists else None
    item = cur.execute("SELECT id, SkillID, CharmType FROM dbo.RC_GetItemList WHERE id = 19534").fetchone()
    return {"table": exists, "override_row": tuple(row) if row else None, "item_row": tuple(item) if item else None}


def dump(cur, path, sql):
    cur.execute(sql)
    cols = [d[0] for d in cur.description]
    rows = cur.fetchall()
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows([tuple(r) for r in rows])
    return len(rows)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    parts = batches()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        st = state(cur)
        print("== state:", st)
        done = st["table"] and st["override_row"] == WANT
        print(f"== RC627_ItemDefOverride: {'already installed' if done else 'will be created / seeded'}; RC_GetItemList 19534 now {st['item_row']} (want {WANT})")
        cur.execute("SET PARSEONLY ON")
        try:
            for text, is_use in parts:
                if not is_use:
                    cur.execute(text)
        finally:
            cur.execute("SET PARSEONLY OFF")
        print("== syntax check (SET PARSEONLY ON) of every batch in itemdef-override627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-itemdef-override627.py --apply")
            return
        if done:
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-itemdef-override-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        dump(cur, target / "RC_GetItemList-19534.csv", "SELECT * FROM dbo.RC_GetItemList WHERE id = 19534")
        if st["table"]:
            dump(cur, target / "RC627_ItemDefOverride.csv", "SELECT * FROM dbo.RC627_ItemDefOverride")
        (target / "undo.sql").write_text("-- GameDefinition: " + ("DELETE dbo.RC627_ItemDefOverride WHERE id = 19534;" if st["table"] else "DROP TABLE dbo.RC627_ItemDefOverride;") + "\n", encoding="utf-8")
        print("backup:", target)
        for text, is_use in parts:
            cur.execute(text)
        cur.execute(f"USE {DATABASE}")
        after = state(cur)
        if after["override_row"] != WANT:
            raise RuntimeError(f"override row missing after install: {after}")
        if after["item_row"] is None or after["item_row"][1:] != WANT[1:]:
            print(f"WARNING: RC_GetItemList 19534 is {after['item_row']}, not {WANT}: run install-item-fix627.py (D6b) or the KR sync (which now applies the override)")
        print("== after:", after)
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
