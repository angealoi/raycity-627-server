"""Lucky spot fix (2026-11-25): positions on the TRAFFIC LANES (x, y) and height above the ground (z).

2026-11-25 lane fix: the x y of the first version came from MRRoad.obj1 = the OUTLINE of the road area (kerb / pavement, 4.8..15.3 m
from the nearest lane); the rows of bonus-capsule-luckyspot627.sql now hold lane points (gen-luckyspot627.py, evidence in
specs-20261125/sql-luckyspot-lanes.md).  This installer moves every installed row to them, so the expected count of changed x/y
is 246 on the first run and 0 afterwards.

Original text of the height fix: the third number of GameDefinition.dbo.LuckySpotList.Nvarchar6 is the height ABOVE THE GROUND.

The 627 client (CL 0x00642BF1) ray-casts the ground at (x, y) and ADDS the packet z; the installed rows carried an absolute road
height + 1.3 m, so the spots hung 14..107 m in the air.  This installer re-aligns the 246 rows (ids 6270101..6270346) to the rows of
bonus-capsule-luckyspot627.sql (z = 1.00, overpass points replaced; evidence in specs-20261125/lucky-rain-position.md and
sql-luckyspot-height.md).  Only LuckySpotList rows of this file are touched; nothing is inserted or deleted.
Re-runnable (a second run changes 0 rows).  Default is a READ-ONLY dry run (SELECT and comparison only, no UPDATE, no
transaction work); --apply writes.  Refuses while a server process is running
(the GS reads GetLuckySpotList only at start-up, so restart GameServer after the install).
    python install-luckyspot-height627.py            # dry run
    python install-luckyspot-height627.py --apply
Backup of the whole LuckySpotList table: verify-20261125/pre-install-luckyspot-height/<stamp>/LuckySpotList.csv
"""
import argparse
import csv
import datetime
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
SQL = RUN / "bonus-capsule-luckyspot627.sql"
INSTANCE = "RC627H231127"
DATABASE = "GameDefinition"
FIRST, LAST, EXPECTED = 6270101, 6270346, 246
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
ROW = re.compile(r"\((\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*N'([^']*)'\)")


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect():
    subprocess.run(["sqllocaldb", "start", INSTANCE], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", INSTANCE], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {INSTANCE} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=False, timeout=8)


def file_rows():
    text = SQL.read_text(encoding="utf-8")
    batch = next(b for b in re.split(r"^\s*GO\s*$", text, flags=re.M) if "INSERT dbo.LuckySpotList" in b)
    rows = {}
    for m in ROW.finditer(batch):
        sid, tier, region, tx, ty, pos = m.groups()
        rows[int(sid)] = (int(tier), int(region), int(tx), int(ty), pos)
    if len(rows) != EXPECTED or min(rows) != FIRST or max(rows) != LAST:
        raise SystemExit(f"{SQL.name}: expected {EXPECTED} lucky spot rows {FIRST}..{LAST}, parsed {len(rows)}")
    bad = [i for i, r in rows.items() if not re.fullmatch(r"-?\d+\.\d\d -?\d+\.\d\d 1\.00", r[4])]
    if bad:
        raise SystemExit(f"rows whose z is not 1.00: {bad[:5]}")
    return rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (dry run is read-only):", running)
    wanted = file_rows()
    conn = connect()
    cur = conn.cursor()
    try:
        live = {r[0]: tuple(r[1:]) for r in cur.execute("SELECT Int1,Tinyint2,Smallint3,Int4,Int5,Nvarchar6 FROM dbo.LuckySpotList")}
        missing = [i for i in wanted if i not in live]
        if missing:
            raise SystemExit(f"rows missing in LuckySpotList (run install-bonus-capsule-luckyspot627.py first): {missing[:5]}")
        changes = [i for i in sorted(wanted) if tuple(live[i]) != wanted[i]]
        z_changes = [i for i in changes if live[i][4].split()[-1:] != ["1.00"]]
        xy_changes = [i for i in changes if live[i][4].split()[:2] != wanted[i][4].split()[:2]]
        other = [i for i in changes if live[i][:4] != wanted[i][:4]]
        print(f"{len(changes)} rows to change (x/y moved: {len(xy_changes)}, z not 1.00: {len(z_changes)}, tier/region/tile differ: {len(other)}), table rows {len(live)}")
        if not args.apply:
            print("dry run: nothing written (no UPDATE was executed)")
            conn.rollback()
            return
        if changes:
            backup = RUN / "verify-20261125" / "pre-install-luckyspot-height" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            backup.mkdir(parents=True, exist_ok=False)
            with open(backup / "LuckySpotList.csv", "w", newline="", encoding="utf-8-sig") as f:
                w = csv.writer(f)
                w.writerow(["Int1", "Tinyint2", "Smallint3", "Int4", "Int5", "Nvarchar6"])
                for i in sorted(live):
                    w.writerow([i, *live[i]])
            print("backup:", backup)
            cur.executemany("UPDATE dbo.LuckySpotList SET Tinyint2=?,Smallint3=?,Int4=?,Int5=?,Nvarchar6=? WHERE Int1=?",
                            [(*wanted[i], i) for i in changes])
        # checks inside the transaction; any failure rolls back
        rows = cur.execute("SELECT Int1,Nvarchar6 FROM dbo.LuckySpotList WHERE Int1 BETWEEN ? AND ?", FIRST, LAST).fetchall()
        if len(rows) != EXPECTED:
            raise RuntimeError(f"rows in {FIRST}..{LAST}: {len(rows)} != {EXPECTED}")
        not_one = [r[0] for r in rows if r[1].split()[-1] != "1.00"]
        if not_one:
            raise RuntimeError(f"rows whose z is not 1.00 after the update: {not_one[:5]}")
        moved = sum(1 for r in rows if r[1].split()[:2] == wanted[r[0]][4].split()[:2])
        if moved != EXPECTED:
            raise RuntimeError(f"rows whose x/y equal the lane position of the file: {moved} != {EXPECTED}")
        again = [i for i in wanted if tuple(cur.execute("SELECT Tinyint2,Smallint3,Int4,Int5,Nvarchar6 FROM dbo.LuckySpotList WHERE Int1=?", i).fetchone()) != wanted[i]]
        if again:
            raise RuntimeError(f"rows still differ: {again[:5]}")
        sys.path.insert(0, str(RUN))
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur)
        print(f"check ok: {len(rows)} rows, all z = 1.00, all x/y = lane positions, no LOB result columns")
        conn.commit()
        print("committed; restart GameServer (it reads GetLuckySpotList only at start-up)")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
