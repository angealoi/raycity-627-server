"""Mission reward table (2026-11-25): MissionRewardTable levels 1..50 and the reward columns of the placeholder missions.

Why: GameDefinition.dbo.MissionRewardTable held ONE row (1,1,1,1,1) and the generated missions carry MissionList.Int6 = 3, so the GS
(0x0067C540) computed int(2 km x 1) x 3 % = 0 money for every mission of about 2 km (specs-20261125/mission-dest-arrival.md section 7).

Contract read from the 580 GS (specs-20261125/sql-level-dest-reward.md has the evidence):
  GetMissionRewardTable (smallint x5) = (level, rain per km, car exp per km, exp per km, standard speed km/h); level must run 1,2,3,...
  without gaps (GS 0x0050F2xx loader), a lookup above the last row uses the last row; the key is MissionList.MissionLevel.
  money = int(int(km x rain_km) x Int6/100 x grade x bonus), exp = (int(km x exp_km) + Int4) x grade x bonus, car exp = (int(km x car_km) + Int5) x ...

Rules (ARBITRARY, mission_reward_rule627.py): one 2 km mission pays the money of the quest rule round10(300 + 70 x level) and exp = 3 % of
the exp the level asks for (GetUserLevelTable: level L -> row L+1 = (L+1) x 100); half of the exp comes from MissionList.Int4, half from the per-km
column; car exp = 0.6 x exp; Int6 = 20 (the value of the original 590 missions); the speed column: 1 here, replaced 2026-11-25 by install-mission-time627.py (60..120 km/h; it divides the time limit of
objective kind 1/3 missions; changing it would change time limits).
Which missions: the ones of quest-mission-full627.sql / quest-mission-extra627.sql / quest-mission-sample627.sql and every row still holding the
590 placeholder triple (Int4, Int5, Int6) = (3, 3, 3).  The 177 original 590 missions (real Int4/Int5, Int6 = 20) are not touched.

    python install-mission-reward627.py            # READ-ONLY: rows that would change (SELECT only, nothing written)
    python install-mission-reward627.py --apply    # refuses while server processes run
Backup: verify-20261125/pre-install-mission-reward/<stamp>/MissionRewardTable.csv and MissionList.csv (only the rows it changes)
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
SQL_FILES = ("quest-mission-full627.sql", "quest-mission-extra627.sql")
SAMPLE_IDS = (240, 241, 242, 243, 288)
EXAMPLES = (6000, 6200, 241)
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")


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


def file_mission_ids():
    ids = set(SAMPLE_IDS)
    for name in SQL_FILES:
        text = (RUN / name).read_text(encoding="utf-8")
        match = re.search(r"MERGE dbo\.MissionList AS t USING \(VALUES\r?\n(.*?)\r?\n\) AS s\(", text, re.S)
        if match is None:
            raise SystemExit(f"{name}: MissionList block not found")
        ids.update(int(m.group(1)) for m in re.finditer(r"^\s*\((\d+),N'", match.group(1), re.M))
    return ids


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
        # the exp table the rule is based on must be the one of the DB
        need = {r[0]: r[1] for r in cur.execute("EXEC dbo.GetUserLevelTable").fetchall()}
        for level in range(1, rule.MAX_LEVEL):
            if need.get(level + 1) != rule.level_exp_need(level):
                raise SystemExit(f"GetUserLevelTable level {level + 1} = {need.get(level + 1)}, the rule assumes {rule.level_exp_need(level)}")
        # ---- MissionRewardTable ------------------------------------------------------------------------
        table_now = [tuple(r) for r in cur.execute("SELECT smallint1,smallint2,smallint3,smallint4,smallint5 FROM dbo.MissionRewardTable ORDER BY smallint1").fetchall()]
        table_new = rule.table_rows()
        have = {r[0]: r for r in table_now}
        table_changes = [r for r in table_new if have.get(r[0]) != r]
        extra = [r for r in table_now if r[0] > rule.MAX_LEVEL or r[0] < 1]
        print(f"MissionRewardTable: {len(table_now)} rows now, {len(table_new)} after; rows to insert {sum(1 for r in table_changes if r[0] not in have)}, to update {sum(1 for r in table_changes if r[0] in have)}; rows outside 1..{rule.MAX_LEVEL}: {extra}")
        # ---- MissionList -------------------------------------------------------------------------------
        wanted = file_mission_ids()
        rows = cur.execute("SELECT MissionID,MissionLevel,Int4,Int5,Int6 FROM dbo.MissionList ORDER BY MissionID").fetchall()
        targets = [r for r in rows if r[0] in wanted or (r[2], r[3], r[4]) == (3, 3, 3)]
        list_changes = []
        for mid, level, a, b, c in targets:
            new = rule.mission_columns(level)
            if (a, b, c) != new:
                list_changes.append((mid, level, (a, b, c), new))
        print(f"MissionList: {len(rows)} rows, {len(targets)} placeholder/generated missions ({sum(1 for r in rows if (r[2], r[3], r[4]) == (3, 3, 3))} still hold 3,3,3); rows to update: {len(list_changes)}")
        levels = sorted({c[1] for c in list_changes})
        print(f"  mission levels to fill: {levels[0] if levels else '-'}..{levels[-1] if levels else '-'} ({len(levels)} distinct); outside 1..{rule.MAX_LEVEL}: {[l for l in levels if not 1 <= l <= rule.MAX_LEVEL]}")
        print("  level  rain/km carexp/km exp/km speed | Int4 Int5 Int6 | 2 km: money exp carexp")
        for mid in EXAMPLES:
            row = next((r for r in rows if r[0] == mid), None)
            if row is None:
                print(f"  mission {mid}: not in MissionList")
                continue
            level = row[1]
            money, exp, car = rule.expected(level)
            t = rule.table_row(level)
            cols = rule.mission_columns(level)
            print(f"  mission {mid:>5} level {level:>2}: {t[1]:>5} {t[2]:>5} {t[3]:>5} {t[4]:>3} | {cols[0]:>4} {cols[1]:>4} {cols[2]:>3} | {money:>5} {exp:>4} {car:>4}   (now Int4-6 = {row[2]},{row[3]},{row[4]})")
        if not args.apply:
            print("read-only comparison: nothing written")
            conn.rollback()
            return
        if not table_changes and not list_changes:
            print("nothing to change")
            conn.rollback()
            return
        backup = RUN / "verify-20261125" / "pre-install-mission-reward" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup.mkdir(parents=True, exist_ok=False)
        with open(backup / "MissionRewardTable.csv", "w", newline="", encoding="utf-8-sig") as f:
            w = csv.writer(f)
            w.writerow(["smallint1", "smallint2", "smallint3", "smallint4", "smallint5"])
            w.writerows([list(r) for r in table_now])
        with open(backup / "MissionList.csv", "w", newline="", encoding="utf-8-sig") as f:
            w = csv.writer(f)
            w.writerow(["MissionID", "MissionLevel", "Int4", "Int5", "Int6"])
            w.writerows([[m, l, o[0], o[1], o[2]] for m, l, o, _ in list_changes])
        print("backup:", backup)
        for r in table_changes:
            if r[0] in have:
                n = cur.execute("UPDATE dbo.MissionRewardTable SET smallint2=?,smallint3=?,smallint4=?,smallint5=? WHERE smallint1=?", r[1], r[2], r[3], r[4], r[0]).rowcount
            else:
                n = cur.execute("INSERT dbo.MissionRewardTable (smallint1,smallint2,smallint3,smallint4,smallint5) VALUES (?,?,?,?,?)", *r).rowcount
            if n != 1:
                raise RuntimeError(f"MissionRewardTable level {r[0]}: {n} rows written")
        for mid, level, old, new in list_changes:
            n = cur.execute("UPDATE dbo.MissionList SET Int4=?,Int5=?,Int6=? WHERE MissionID=? AND Int4=? AND Int5=? AND Int6=?", *new, mid, *old).rowcount
            if n != 1:
                raise RuntimeError(f"MissionList {mid}: {n} rows updated, expected 1")
        # ---- checks ------------------------------------------------------------------------------------
        cur.execute("EXEC dbo.GetMissionRewardTable")
        if [d[0] for d in cur.description] != ["smallint1", "smallint2", "smallint3", "smallint4", "smallint5"] or any(d[1] is not int for d in cur.description):
            raise RuntimeError(f"GetMissionRewardTable shape {[(d[0], d[1]) for d in cur.description]}")
        got = [tuple(r) for r in cur.fetchall()]
        if [r[0] for r in got] != list(range(1, len(got) + 1)):
            raise RuntimeError("MissionRewardTable levels are not 1..N without gaps (the GS start-up fails)")
        if any(min(r) < 1 for r in got):
            raise RuntimeError("MissionRewardTable holds a 0 or negative value")
        if cur.execute("SELECT COUNT(*) FROM dbo.MissionList").fetchval() != len(rows):
            raise RuntimeError("MissionList row count changed")
        again = [r for r in cur.execute("SELECT MissionID,MissionLevel,Int4,Int5,Int6 FROM dbo.MissionList").fetchall()
                 if r[0] in {m for m, _, _, _ in list_changes} and (r[2], r[3], r[4]) != rule.mission_columns(r[1])]
        if again:
            raise RuntimeError(f"missions not at the rule values: {again}")
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur, ["GetMissionRewardTable", "GetMissionList"])
        conn.commit()
        print(f"committed: {len(table_changes)} MissionRewardTable rows, {len(list_changes)} MissionList rows; restart GameServer")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
