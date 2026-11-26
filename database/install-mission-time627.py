"""Mission time limit (2026-11-25, ALL VALUES ARBITRARY; evidence: specs-20261125/mission-time-limit.md, result: specs-20261125/sql-mission-time.md).

Why: every generated mission had MissionList.Tinyint4 (time mode) = 3 = "no time limit", so the GS sent MrAccept +32 = 3 / +36 = 0 and the 627 HUD showed no timer.
Rules:
  S1  MissionRewardTable.smallint5 (standard speed km/h) = 60 + round(60 x (L-1) / 49)   (mission_reward_rule627.speed_kmh)
  S2  missions whose MissionOJTList rows are ALL kind 1 (destination): Tinyint4 = 1  (limit = route / speed + 10 s, at least 60 s; Int3 unchanged)
  S3  those missions and the kind 30 missions: Smallint1 = 2 (gauge mission, not a party mission; was 3)
  S4  missions whose rows are ALL kind 30: Tinyint4 = 2 (limit = Int3 seconds, Int3 = 300 kept)
  Check: every mission with mode 2 or 4 must have Int3 > 0 (the GS stops with a debug break in the success path otherwise).
The 590 original missions (mission 1 and the ones without a kind 1 / kind 30 only objective list) are not touched.

    python install-mission-time627.py            # READ-ONLY: rows that would change
    python install-mission-time627.py --apply    # refuses while server processes run
Backup: verify-20261125/pre-install-mission-time/<stamp>/MissionRewardTable.csv and MissionList.csv (the table before, the rows it changes).
Re-runnable (a second run changes 0 rows).  The GS reads both tables at start-up: restart GameServer after the install.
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
sys.path.insert(0, str(RUN))
import mission_reward_rule627 as rule  # noqa: E402

INSTANCE = "RC627H231127"
DATABASE = "GameDefinition"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
EXAMPLES = (6000, 241, 6200)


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


def limit_seconds(mode, int3, speed_kmh, km):
    """GS 0x0066CA70: mode 1 = ceil(d / v x 1000) + 10000 ms (v = speed x 0.27779999 m/s), at least 60000; mode 2/4 = Int3 s; mode 3 = none."""
    if mode == 1:
        return max(60000, int(-(-(km * 1000.0 / (speed_kmh * 0.27779999) * 1000.0) // 1)) + 10000) / 1000.0
    if mode in (2, 4):
        return float(int3)
    return None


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
        # ---- S1 ----------------------------------------------------------------------------------------
        table_now = [tuple(r) for r in cur.execute("SELECT smallint1,smallint2,smallint3,smallint4,smallint5 FROM dbo.MissionRewardTable ORDER BY smallint1").fetchall()]
        if [r[0] for r in table_now] != list(range(1, rule.MAX_LEVEL + 1)):
            raise SystemExit("MissionRewardTable is not levels 1..50 (run install-mission-reward627.py first)")
        table_changes = [(r[0], rule.speed_kmh(r[0]), r[4]) for r in table_now if r[4] != rule.speed_kmh(r[0])]
        print(f"S1 MissionRewardTable: speed to change in {len(table_changes)} of {len(table_now)} rows")
        # ---- S2..S4 ------------------------------------------------------------------------------------
        kinds = {}
        for mid, task in cur.execute("SELECT MissionID,taskId FROM dbo.MissionOJTList").fetchall():
            kinds.setdefault(mid, set()).add(task)
        rows = [tuple(r) for r in cur.execute("SELECT MissionID,MissionType,Smallint1,Tinyint4,Int3,MissionLevel FROM dbo.MissionList ORDER BY MissionID").fetchall()]
        changes = []
        for mid, _mtype, flags, mode, _int3, level in rows:
            k = kinds.get(mid)
            if k == {1}:
                # 2026-11-25: superseded by install-mission-time2-627.py (mode 2 + Int3 per mission); never move a mode 2 mission back to mode 1
                want = (rule.FLAGS_GAUGE, mode if mode == rule.MODE_FIXED else rule.MODE_DEST)
            elif k == {30}:
                want = (rule.FLAGS_GAUGE, rule.MODE_FIXED)
            else:
                continue
            if (flags, mode) != want:
                changes.append((mid, level, (flags, mode), want))
        n1 = sum(1 for c in changes if c[3][1] == rule.MODE_DEST)
        n_dest = sum(1 for k in kinds.values() if k == {1})
        n_30 = sum(1 for k in kinds.values() if k == {30})
        print(f"S2/S3/S4 MissionList: {len(rows)} rows; {n_dest} destination + {n_30} kind 30 missions in scope; to change: destination {n1}, kind 30 {len(changes) - n1}")
        after = {r[0]: [r[2], r[3], r[4], r[5]] for r in rows}
        for mid, _, _, new in changes:
            after[mid][0], after[mid][1] = new
        bad = [(m, v) for m, v in after.items() if v[1] in (2, 4) and not v[2] > 0]
        if bad:
            raise SystemExit(f"mode 2/4 missions with Int3 <= 0 (the GS would stop in the success path): {bad[:10]}")
        print(f"check: {sum(1 for v in after.values() if v[1] in (2, 4))} missions with mode 2/4 after the change, all Int3 > 0")
        speeds = {r[0]: rule.speed_kmh(r[0]) for r in table_now}
        for mid in EXAMPLES:
            if mid in after:
                flags, mode, int3, level = after[mid]
                lim = limit_seconds(mode, int3, speeds[min(level, rule.MAX_LEVEL)], 2.0)
                print(f"  mission {mid}: level {level}, flags {flags}, mode {mode}, Int3 {int3}, speed {speeds[min(level, rule.MAX_LEVEL)]} km/h -> 2 km limit {'none' if lim is None else f'{lim:.1f} s'}")
        if not args.apply:
            print("read-only comparison: nothing written")
            conn.rollback()
            return
        if not table_changes and not changes:
            print("nothing to change")
            conn.rollback()
            return
        backup = RUN / "verify-20261125" / "pre-install-mission-time" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup.mkdir(parents=True, exist_ok=False)
        with open(backup / "MissionRewardTable.csv", "w", newline="", encoding="utf-8-sig") as f:
            w = csv.writer(f)
            w.writerow(["smallint1", "smallint2", "smallint3", "smallint4", "smallint5"])
            w.writerows([list(r) for r in table_now])
        old_rows = {r[0]: r for r in rows}
        with open(backup / "MissionList.csv", "w", newline="", encoding="utf-8-sig") as f:
            w = csv.writer(f)
            w.writerow(["MissionID", "MissionType", "Smallint1", "Tinyint4", "Int3", "MissionLevel"])
            w.writerows([list(old_rows[m]) for m, _, _, _ in changes])
        print("backup:", backup)
        for level, new, old in table_changes:
            n = cur.execute("UPDATE dbo.MissionRewardTable SET smallint5=? WHERE smallint1=? AND smallint5=?", new, level, old).rowcount
            if n != 1:
                raise RuntimeError(f"MissionRewardTable level {level}: {n} rows written")
        for mid, _, old, new in changes:
            n = cur.execute("UPDATE dbo.MissionList SET Smallint1=?,Tinyint4=? WHERE MissionID=? AND Smallint1=? AND Tinyint4=?", new[0], new[1], mid, old[0], old[1]).rowcount
            if n != 1:
                raise RuntimeError(f"MissionList {mid}: {n} rows updated, expected 1")
        # ---- checks ------------------------------------------------------------------------------------
        cur.execute("EXEC dbo.GetMissionRewardTable")
        got = [tuple(r) for r in cur.fetchall()]
        if [r[0] for r in got] != list(range(1, len(got) + 1)) or any(min(r) < 1 for r in got):
            raise RuntimeError("MissionRewardTable levels/values broken")
        if [r[4] for r in got] != [rule.speed_kmh(r[0]) for r in got]:
            raise RuntimeError("speed column not at the rule values")
        if cur.execute("SELECT COUNT(*) FROM dbo.MissionList").fetchval() != len(rows):
            raise RuntimeError("MissionList row count changed")
        if cur.execute("SELECT COUNT(*) FROM dbo.MissionList WHERE Tinyint4 IN (2,4) AND Int3 <= 0").fetchval():
            raise RuntimeError("a mode 2/4 mission has Int3 <= 0")
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur, ["GetMissionRewardTable", "GetMissionList"])
        conn.commit()
        print(f"committed: {len(table_changes)} MissionRewardTable rows, {len(changes)} MissionList rows; restart GameServer")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
