"""Make the tile columns of the RC_GetRegenPosList rows this project added match their coordinates (2026-11-25).

Why: the GS (0x00496A00 NpcResManager::initialize) files every regen row under the key (unknow3-872) | (unknow4-872)<<8 | RegionId<<16
and the tile objects it builds for the zone (0x00690A40) use the same key with their 8 neighbours, so a row only reaches the clients
standing in or next to the tile named by its tile columns.  The 47 mission NPC slots (PositionId 627100001..047) were written with
999/1000 for every position, so most of them were sent to nobody nearby (and some far ones to players at the origin).
Rule (checked against every 590 row: all of them match): unknow3 = floor(x / 512) + 1000, unknow4 = floor(y / 512) + 1000 of PositionStand;
same rule as LuckySpotList (gen-luckyspot627.py tile_of).
Scope: rows with PositionId >= 627000000 only.  Rows below that are 590 data and are never touched (one of them, 1019, is off by one
in the original and is only reported).  A row whose PositionMove and PositionStand are in different tiles is reported and not changed.
Other tables checked (read-only report): LuckySpotList (tile columns Int4/Int5 vs its position).  DestList / DestShapeList /
RC_GetDestAreaList / DestGroupList / RC_GetDealShopPolList / RC_QuestNpcList / the RC627_* tables have coordinates but no tile column.
Re-runnable: a second run changes 0 rows.

    python install-tile-fix627.py            # READ-ONLY report
    python install-tile-fix627.py --apply    # refuses while server processes run
Backup of the rows before the update: verify-20261125/pre-install-tile-fix/<stamp>/RC_GetRegenPosList.csv
"""
import argparse
import csv
import datetime
import math
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
FIRST_OWN = 627000000
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")


def tile_of(value):
    return int(math.floor(value / 512)) + 1000


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDefinition;Trusted_Connection=Yes;", autocommit=False, timeout=8)


def xy(text):
    v = text.split()
    return float(v[0]), float(v[1])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    conn = connect(args.instance)
    cur = conn.cursor()
    try:
        rows = [tuple(r) for r in cur.execute("SELECT PositionId,RegionId,unknow3,unknow4,PositionMove,PositionStand FROM dbo.RC_GetRegenPosList ORDER BY PositionId")]
        regions = {r[0]: r[1:] for r in cur.execute("SELECT RegionCode,minX,maxX,minY,maxY FROM dbo.RC_RegionTable")}
        plan, split, outside, foreign = [], [], [], []
        for pid, region, t3, t4, move, stand in rows:
            sx, sy = xy(stand)
            want = (tile_of(sx), tile_of(sy))
            if (t3, t4) == want:
                continue
            if pid < FIRST_OWN:
                foreign.append((pid, region, (t3, t4), want))
                continue
            if (tile_of(xy(move)[0]), tile_of(xy(move)[1])) != want:
                split.append((pid, move, stand))
                continue
            box = regions.get(region)
            if box and not (box[0] <= want[0] <= box[1] and box[2] <= want[1] <= box[3]):
                outside.append((pid, region, want, box))
            plan.append((pid, t3, t4, want[0], want[1]))
        print(f"RC_GetRegenPosList: {len(rows)} rows, {len(plan)} to fix, {len(foreign)} 590 rows differ (not touched): {foreign}")
        print("move/stand in different tiles (not changed):", split or "none")
        print("new tile outside the RegionId's min/max range (still written, listed):", outside or "none")
        for p in plan[:60]:
            print(f"  {p[0]}  {p[1]},{p[2]} -> {p[3]},{p[4]}")
        lucky = [tuple(r) for r in cur.execute("SELECT Int1,Smallint3,Int4,Int5,Nvarchar6 FROM dbo.LuckySpotList WHERE Int1 >= 6270101")]
        bad = [r for r in lucky if (tile_of(xy(r[4])[0]), tile_of(xy(r[4])[1])) != (r[2], r[3])]
        print(f"LuckySpotList: {len(lucky)} rows, {len(bad)} with tile columns that do not match the position {bad[:5]}")
        if not args.apply:
            print("read-only report: nothing written")
            conn.rollback()
            return
        if plan:
            backup = RUN / "verify-20261125" / "pre-install-tile-fix" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            backup.mkdir(parents=True, exist_ok=False)
            with open(backup / "RC_GetRegenPosList.csv", "w", newline="", encoding="utf-8-sig") as f:
                w = csv.writer(f)
                w.writerow(["PositionId", "RegionId", "unknow3", "unknow4", "PositionMove", "PositionStand"])
                w.writerows([list(r) for r in rows])
            print("backup:", backup)
            for pid, o3, o4, n3, n4 in plan:
                n = cur.execute("UPDATE dbo.RC_GetRegenPosList SET unknow3=?, unknow4=? WHERE PositionId=? AND unknow3=? AND unknow4=?", n3, n4, pid, o3, o4).rowcount
                if n != 1:
                    raise RuntimeError(f"PositionId {pid}: {n} rows updated, expected 1")
        after = [tuple(r) for r in cur.execute("SELECT PositionId,RegionId,unknow3,unknow4,PositionMove,PositionStand FROM dbo.RC_GetRegenPosList ORDER BY PositionId")]
        old = {r[0]: r for r in rows}
        planned = {p[0]: (p[3], p[4]) for p in plan}
        for r in after:
            o = old[r[0]]
            expect = (o[0], o[1], *planned.get(r[0], (o[2], o[3])), o[4], o[5])
            if r != expect:
                raise RuntimeError(f"row {r[0]} is not as planned: {r} vs {expect}")
        if len(after) != len(rows):
            raise RuntimeError("row count changed")
        conn.commit()
        print(f"committed {len(plan)} rows; restart GameServer (and RaceAgent, which reads the same table) to load them")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
