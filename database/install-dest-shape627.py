"""Bigger destination shapes + ordered corner points (2026-11-25).

Why: the 627 client reports a kind 1 destination only while the car STANDS STILL inside the 4 point polygon
(specs-20261125/mission-dest-arrival.md, CL 0x00C7FEB3 / 0x006E3F58).  The 59 generated destinations (DestID 627200001..627200059) were
12 m across the road x 8 m along it; this installer rebuilds them as +-8 m across the road and +-10 m along it (16 x 20 m, ARBITRARY
sizes) around the same centre, with the same corner order and the same z (dest_shape_rule627.py).  The road direction is taken from the
corner order (P0->P3 = along the road, P0->P1 = across; the SHORT side of the old shape, not the long one).

Contract: GetDestShapeList keeps the 4 result columns of the 580 GS (Int1 int, Int2 int, Int3 int, Nvarchar4 nvarchar(100); GS reads the
columns by position).  The table has no order of its own (heap), so it gets a new column DestShapeList.Seq (int NULL, 1..4 per shape) and
the procedure names the 4 columns and orders by Int1, ISNULL(Seq, 0) (a `SELECT *` would send Seq as a 5th column and break the GS).
The placeholder shape 1 keeps Seq NULL.  No row is inserted or deleted; Int1/Int2/Int3 stay.

    python install-dest-shape627.py            # READ-ONLY: how many shapes / rows change (SELECT only, nothing written)
    python install-dest-shape627.py --apply    # refuses while server processes run
Backup: verify-20261125/pre-install-dest-shape/<stamp>/DestShapeList.csv and GetDestShapeList.sql
Re-runnable: a second run changes 0 rows (positions within 0.02 m count as equal).  The GS reads GetDestShapeList at start-up, so restart
GameServer after the install.  quest-mission-extra627.sql carries the same data (Seq column, ordered procedure, new corners).
"""
import argparse
import csv
import datetime
import math
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
import dest_shape_rule627 as rule  # noqa: E402

INSTANCE = "RC627H231127"
DATABASE = "GameDefinition"
FIRST, LAST = 627200001, 627200059
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
PROC = """CREATE OR ALTER PROCEDURE dbo.GetDestShapeList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Int1, Int2, Int3, Nvarchar4 FROM dbo.DestShapeList ORDER BY Int1, ISNULL(Seq, 0);
END"""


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


def read_shapes(cur, has_seq):
    """{shape id: [(old text, seq or None), ...] in ring order}.  Ring order = Seq when every row has one, else the heap order."""
    seq = "Seq" if has_seq else "CAST(NULL AS int)"
    rows = cur.execute(f"SELECT Int1, Nvarchar4, {seq} FROM dbo.DestShapeList WHERE Int1 BETWEEN ? AND ? ORDER BY Int1, %%physloc%%", FIRST, LAST).fetchall()
    shapes = {}
    for sid, text, s in rows:
        shapes.setdefault(sid, []).append((text, s))
    for sid, items in shapes.items():
        if all(s is not None for _, s in items):
            items.sort(key=lambda it: it[1])
    return shapes


def plan(shapes):
    changes, problems = [], []
    for sid in range(FIRST, LAST + 1):
        items = shapes.get(sid)
        if items is None:
            problems.append((sid, "no shape rows"))
            continue
        pts = [rule.parse(t) for t, _ in items]
        new, problem = rule.new_corners(pts)
        if problem:
            problems.append((sid, problem))
            continue
        same_pos = rule.same(pts, new)
        for n, ((old_text, old_seq), p) in enumerate(zip(items, new), 1):
            if not same_pos or old_seq != n:
                changes.append((sid, old_text, rule.fmt(*p) if not same_pos else old_text, n, old_seq))
    return changes, problems


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (the comparison is read-only):", running)
    conn = connect(args.instance)
    cur = conn.cursor()
    try:
        print(f"{args.instance} / {cur.execute('SELECT DB_NAME()').fetchval()}")
        has_seq = cur.execute("SELECT COL_LENGTH('dbo.DestShapeList','Seq')").fetchval() is not None
        total = cur.execute("SELECT COUNT(*) FROM dbo.DestShapeList").fetchval()
        shapes = read_shapes(cur, has_seq)
        changes, problems = plan(shapes)
        moved = {c[0] for c in changes if c[1] != c[2]}
        print(f"DestShapeList: {total} rows, Seq column {'present' if has_seq else 'missing (will be added)'}; shapes {FIRST}..{LAST}: {len(shapes)} found")
        print(f"shapes to enlarge: {len(moved)}, rows to update: {len(changes)} (positions {sum(1 for c in changes if c[1] != c[2])}, Seq only {sum(1 for c in changes if c[1] == c[2])})")
        proc_now = cur.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetDestShapeList'))").fetchval() or ""
        print(f"GetDestShapeList text to replace: {'no' if 'ORDER BY Int1' in proc_now and 'SELECT *' not in proc_now else 'yes'}")
        if problems:
            for sid, why in problems:
                print(f"  PROBLEM shape {sid}: {why}")
            raise SystemExit(f"{len(problems)} shapes cannot be rebuilt (not the generated rectangle); nothing written")
        for sid, old, new, n, old_seq in changes[:8]:
            print(f"  e.g. {sid} #{n}: {old} -> {new}")
        if not args.apply:
            print("read-only comparison: nothing written")
            conn.rollback()
            return
        if not changes and has_seq:
            print("nothing to change")
            conn.rollback()
            return
        backup = RUN / "verify-20261125" / "pre-install-dest-shape" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup.mkdir(parents=True, exist_ok=False)
        cols = ["Int1", "Int2", "Int3", "Nvarchar4"] + (["Seq"] if has_seq else [])
        all_rows = cur.execute(f"SELECT {','.join(cols)} FROM dbo.DestShapeList ORDER BY %%physloc%%").fetchall()
        with open(backup / "DestShapeList.csv", "w", newline="", encoding="utf-8-sig") as f:
            w = csv.writer(f)
            w.writerow(cols)
            w.writerows([list(r) for r in all_rows])
        (backup / "GetDestShapeList.sql").write_text(cur.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetDestShapeList'))").fetchval() or "", encoding="utf-8")
        print("backup:", backup)
        if not has_seq:
            cur.execute("ALTER TABLE dbo.DestShapeList ADD Seq int NULL")
        for sid, old, new, n, old_seq in changes:
            got = cur.execute("UPDATE dbo.DestShapeList SET Nvarchar4=?, Seq=? WHERE Int1=? AND Nvarchar4=?", new, n, sid, old).rowcount
            if got != 1:
                raise RuntimeError(f"shape {sid} point '{old}': {got} rows updated, expected 1")
        cur.execute(PROC)
        # ---- checks ------------------------------------------------------------------------------------
        cur.execute("EXEC dbo.GetDestShapeList")
        desc = [(d[0], d[1].__name__) for d in cur.description]
        if [d[0] for d in desc] != ["Int1", "Int2", "Int3", "Nvarchar4"]:
            raise RuntimeError(f"GetDestShapeList columns {desc}")
        out = [tuple(r) for r in cur.fetchall()]
        if len(out) != total:
            raise RuntimeError(f"GetDestShapeList returned {len(out)} rows, table has {total}")
        by = {}
        for sid, a, b, text in out:
            by.setdefault(sid, []).append(rule.parse(text))
        for sid in range(FIRST, LAST + 1):
            pts = by[sid]
            if len(pts) != 4:
                raise RuntimeError(f"shape {sid}: {len(pts)} points")
            across, along = math.dist(pts[0][:2], pts[1][:2]), math.dist(pts[0][:2], pts[3][:2])
            if abs(across - rule.NEW_SIZE[0]) > 0.1 or abs(along - rule.NEW_SIZE[1]) > 0.1:
                raise RuntimeError(f"shape {sid}: {across:.2f} x {along:.2f} m")
            if abs(math.dist(pts[0][:2], pts[2][:2]) - math.hypot(*rule.NEW_SIZE)) > 0.1:
                raise RuntimeError(f"shape {sid}: ring order broken (diagonal)")
        again, bad = plan(read_shapes(cur, True))
        if again or bad:
            raise RuntimeError(f"a second run would still change {len(again)} rows / {bad}")
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur, ["GetDestShapeList"])
        conn.commit()
        print(f"committed {len(changes)} rows; restart GameServer (it reads GetDestShapeList at start-up)")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
