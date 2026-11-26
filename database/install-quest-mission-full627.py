"""Installer for quest-mission-full627.sql (written 2026-11-25; GENERATED data from tools-quest/gen_quests.py).

WRITTEN, NOT RUN AGAINST THE SHARED INSTANCE. Default is --dry-run: it checks that the SQL file is the one the generator
wrote (hash in tools-quest/out/manifest.json), checks every batch with SET PARSEONLY ON, reads the target instance (SELECT only)
to verify the preconditions (NPCs, dealers, items exist; ids do not collide) and reports how many rows would be inserted and
updated. Nothing is created or executed.

--apply needs --servers-stopped when the target is the shared instance RC627H231127 (the game servers read these tables when they
start). Everything runs in ONE transaction on GameDefinition:
  1. every table the file writes is saved as CSV (and the three procedures it re-creates as .sql) to
     verify-20261125/pre-install-quest-mission-full/<timestamp>/ ; existing files are never overwritten;
  2. the batches of the file run (MERGE = update changed rows / insert missing rows, no DELETE);
  3. definition checks: the definition procedures are called as the server calls them and compared with the contract and with the
     manifest (all 1,445 quests with objectives, rewards, chain, NPC slot pairs, all 55 missions with objective, item reward, slot,
     spawn point) plus the checks the 580 GS loader makes (NPC / dealer / item / mission references exist);
  4. a savepoint round trip in GameDB00 on a freshly created racer: --sample random generated quests (default 50) go through
     AddQuest -> AddQuestOJT/SetQuestOJT (target count) -> SetQuestState 2 -> the reward procedures; random missions through AddMission;
     then ROLLBACK TO the savepoint (nothing of the round trip stays);
  5. commit (or roll back everything with --rollback-after). --check-idempotent runs the file a second time inside the same
     transaction and requires 0 affected rows.

    python install-quest-mission-full627.py                                    # dry run on the shared instance (SELECT, PARSEONLY)
    python install-quest-mission-full627.py --instance RC627W3Fresh --apply --check-idempotent
    python install-quest-mission-full627.py --apply --servers-stopped          # the real installation (not done by the author)

Test accounts and their racers are never touched; the round trip creates its own racer inside the savepoint.
"""

import argparse
import csv
import datetime
from importlib import import_module
import json
from pathlib import Path
import random
import re
import subprocess
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
SQL_FILE = RUN / "quest-mission-full627.sql"
MANIFEST = RUN / "tools-quest" / "out" / "manifest.json"
BACKUP_ROOT = RUN / "verify-20261125" / "pre-install-quest-mission-full"
EVIDENCE = RUN / "verify-20261125"
SHARED = "RC627H231127"
TARGET_TABLES = ["RC_GetQuestList", "QuestOJTList", "QuestRewardList", "ChainQuestList", "RC_QuestNPCSlotList", "MissionList",
                 "MissionOJTList", "MissionItemReward", "MissionNpcSlotList", "RC_GetRegenPosList"]
PROCEDURES = ["GetQuestOJTList", "GetQuestRewardList", "GetChainQuestList"]
CONTRACT_PROCS = ["GetQuestList", "GetQuestOJTList", "GetQuestRewardList", "GetChainQuestList", "GetQuestNPCSlotList",
                  "GetMissionList", "GetMissionOJTList", "GetMissionItemReward", "GetMissionNpcSlotList"]
ALLOWED_OBJECTIVES = {2, 3, 5, 14, 18, 23, 24, 28, 29}
# GS reward type (0x00569B90): 1 racer exp, 2 car exp, 3 money (Rain), 4 item
SAMPLE_QUESTS = [720039, 720040, 12001, 12011, 12021, 12031, 12002, 12012, 12022, 12032]


def select_instance(name):
    base.INSTANCE = name
    if name == SHARED:
        return
    info = subprocess.run(["sqllocaldb", "info", name], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        subprocess.run(["sqllocaldb", "start", name], capture_output=True)
        info = subprocess.run(["sqllocaldb", "info", name], capture_output=True, text=True, errors="replace").stdout
        found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        raise RuntimeError(f"LocalDB instance {name} is not running")
    pipe = found.group(0)
    base.pipe_name = lambda: pipe


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def rows(cursor, sql, *args):
    cursor.execute(sql, *args)
    out = []
    while True:
        if cursor.description is not None:
            out = [tuple(r) for r in cursor.fetchall()]
        if not cursor.nextset():
            break
    return out


def load_manifest():
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    for key in ("quest_owner", "quest_levels", "quest_objectives", "quest_rewards", "quest_prerequisite", "mission_ports"):
        manifest[key] = {int(k): v for k, v in manifest[key].items()}
    return manifest


def sql_hash_ok(manifest):
    import hashlib
    text = SQL_FILE.read_text(encoding="utf-8-sig").replace("\r\n", "\n")
    return hashlib.sha256(text.encode("utf-8")).hexdigest() == manifest["generated_sql_sha256"]


def parse_only(batches):
    connection = base.connect("GameDefinition", autocommit=True)
    cursor = connection.cursor()
    problems = []
    try:
        cursor.execute("SET PARSEONLY ON")
        for number, batch in enumerate(batches, 1):
            try:
                cursor.execute(batch)
            except Exception as error:
                problems.append(f"batch {number}: {str(error)[-200:]}")
    finally:
        cursor.execute("SET PARSEONLY OFF")
        connection.close()
    return problems


# ---------------------------------------------------------------------------------------------------------------
# preconditions (SELECT only)
# ---------------------------------------------------------------------------------------------------------------
def preconditions(cursor, manifest):
    problems, info = [], {}
    npcs = {r[0] for r in rows(cursor, "SELECT QuestNpcId FROM dbo.RC_QuestNpcList")}
    shops = {r[0] for r in rows(cursor, "SELECT DealShopID FROM dbo.RC_GetDealShopList")}
    items = {r[0] for r in rows(cursor, "SELECT id FROM dbo.RC_GetItemList")}
    missions = set(manifest["mission_ids"])
    mission_now = {r[0] for r in rows(cursor, "SELECT MissionID FROM dbo.MissionList")}
    quest_now = {r[0] for r in rows(cursor, "SELECT Int1 FROM dbo.RC_GetQuestList")}
    for qid in manifest["quest_ids"]:
        for seq, kind, a, b, c, d, count in manifest["quest_objectives"][qid]:
            if kind not in ALLOWED_OBJECTIVES:
                problems.append(f"quest {qid}: objective type {kind} not in the judged set")
            if kind == 5 and a not in npcs:
                problems.append(f"quest {qid}: NPC {a} missing in RC_QuestNpcList (GS 0x0069D320 kQo_Npc slot not found)")
            if kind == 14 and a not in shops:
                problems.append(f"quest {qid}: dealer {a} missing")
            if kind in (3, 18) and a not in missions:
                problems.append(f"quest {qid}: mission {a} not generated")
        for _, kind, value in manifest["quest_rewards"][qid]:
            if kind == 4 and value not in items:
                problems.append(f"quest {qid}: reward item {value} missing")
    for mission in manifest["missions"]:
        if mission["item"] not in items:
            problems.append(f"mission {mission['id']}: item {mission['item']} missing")
    foreign = [m for m in mission_now & missions if m not in (1217, 1220, 1221, 1222, 1352, 1353, 1354)]
    if foreign:
        # these exist already: allowed only when they were written by this same file earlier (names match)
        names = {r[0]: r[1] for r in rows(cursor, f"SELECT MissionID,MissionName FROM dbo.MissionList WHERE MissionID IN ({','.join(map(str, foreign))})")}
        wanted = {m["id"]: m["name"] for m in manifest["missions"]}
        for mid in foreign:
            if names.get(mid) != wanted[mid]:
                problems.append(f"mission id {mid} is used by '{names.get(mid)}'")
    ports = {r[0]: r[1] for r in rows(cursor, "SELECT PositionId,PositionMove FROM dbo.RC_GetRegenPosList")}
    for port, pos in manifest["mission_ports"].items():
        if port in ports and ports[port] != pos:
            problems.append(f"regen position {port} exists with other coordinates")
    info["quests_before"] = len(quest_now)
    info["quests_new"] = len(set(manifest["quest_ids"]) - quest_now)
    info["quests_updated"] = len(set(manifest["quest_ids"]) & quest_now)
    info["missions_new"] = len(missions - mission_now)
    info["missions_existing"] = len(missions & mission_now)
    info["foreign_quests_kept"] = sorted(quest_now - set(manifest["quest_ids"]))
    return problems, info


# ---------------------------------------------------------------------------------------------------------------
# backup
# ---------------------------------------------------------------------------------------------------------------
def backup(cursor, stamp):
    folder = BACKUP_ROOT / stamp
    folder.mkdir(parents=True, exist_ok=False)
    counts = {}
    for table in TARGET_TABLES:
        cursor.execute(f"SELECT * FROM dbo.{table}")
        names = [d[0] for d in cursor.description]
        data = cursor.fetchall()
        with open(folder / f"{table}.csv", "w", encoding="utf-8-sig", newline="") as handle:
            writer = csv.writer(handle)
            writer.writerow(names)
            for row in data:
                writer.writerow(["" if v is None else v for v in row])
        counts[table] = len(data)
    for name in PROCEDURES:
        text = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
        if text:
            (folder / f"{name}.sql").write_text(text, encoding="utf-8")
    return str(folder), counts


# ---------------------------------------------------------------------------------------------------------------
# definition checks
# ---------------------------------------------------------------------------------------------------------------
def verify_definitions(cursor, manifest):
    report = {}
    for name in CONTRACT_PROCS:
        problems = base.live_shape(cursor, name)
        need(not problems, f"{name} does not match its contract: {problems}")
    report["contract_procedures"] = len(CONTRACT_PROCS)

    listed = rows(cursor, "EXEC dbo.GetQuestList")
    need(all(len(r) == 19 for r in listed), "GetQuestList must return 19 columns")
    ids = [r[0] for r in listed]
    need(len(ids) == len(set(ids)), "duplicate quest id in GetQuestList (the GS hits __debugbreak)")
    by_id = {r[0]: r for r in listed}
    wanted = manifest["quest_ids"]
    need(all(q in by_id for q in wanted), "a generated quest is missing from GetQuestList")
    report["quests_total_listed"] = len(listed)
    npcs = {r[0] for r in rows(cursor, "SELECT QuestNpcId FROM dbo.RC_QuestNpcList")}
    shops = {r[0] for r in rows(cursor, "SELECT DealShopID FROM dbo.RC_GetDealShopList")}
    items = {r[0] for r in rows(cursor, "SELECT id FROM dbo.RC_GetItemList")}
    mission_ids = {r[0] for r in rows(cursor, "EXEC dbo.GetMissionList")}
    chain_total = 0
    for qid in wanted:
        row = by_id[qid]
        need(row[1] and 0 < len(row[1]) <= 50, f"quest {qid}: name")
        need((row[2] & 3) == 1 and (row[2] >> 2) == 0, f"quest {qid}: prefix type")
        need(all(row[i] for i in (3, 4, 5)), f"quest {qid}: dialog texts c4-c6 empty")
        need(row[7] == 0 and row[8:11] == (1, 1, 0), f"quest {qid}: repeat flag / c9-c11 {row[7:11]}")
        need(row[12] == manifest["quest_levels"][qid] and row[13] == 255 and row[14] == 1 and row[15] == 255,
             f"quest {qid}: level range {row[12:16]}")
        need(row[17] < row[18], f"quest {qid}: validity dates")
        ojt = rows(cursor, "EXEC dbo.GetQuestOJTList ?", qid)
        expected = manifest["quest_objectives"][qid]
        need(len(ojt) == len(expected), f"quest {qid}: {len(ojt)} objectives, expected {len(expected)}")
        for got, (seq, kind, a, b, c, d, count) in zip(ojt, expected):
            need(len(got) == 9 and got[0] == seq and got[3] == kind and got[2] == 1 and got[4:9] == (a, b, c, d, count),
                 f"quest {qid}: objective {got} != {(seq, kind, a, b, c, d, count)}")
            need(kind in ALLOWED_OBJECTIVES, f"quest {qid}: objective type {kind}")
            if kind == 5:
                need(a in npcs, f"quest {qid}: NPC {a}")
            if kind == 14:
                need(a in shops, f"quest {qid}: dealer {a}")
            if kind in (3, 18):
                need(a in mission_ids, f"quest {qid}: mission {a}")
        rew = rows(cursor, "EXEC dbo.GetQuestRewardList ?", qid)
        need([(r[1], r[2]) for r in rew] == [(k, v) for _, k, v in manifest["quest_rewards"][qid]],
             f"quest {qid}: rewards {rew}")
        need(all(len(r) == 5 for r in rew), f"quest {qid}: reward columns")
        for r in rew:
            if r[1] == 4:
                need(r[2] in items, f"quest {qid}: reward item {r[2]}")
        chain = rows(cursor, "EXEC dbo.GetChainQuestList ?", qid)
        pre = manifest["quest_prerequisite"].get(qid)
        need([r[1] for r in chain] == ([pre] if pre else []), f"quest {qid}: chain {chain}")
        if pre:
            need(pre in by_id and pre < qid, f"quest {qid}: prerequisite {pre}")
            chain_total += 1
    report["quest_rows_checked"] = len(wanted)
    report["chain_links"] = chain_total
    slots = rows(cursor, "EXEC dbo.GetQuestNPCSlotList N'KR'")
    need(all(len(r) == 2 for r in slots), "GetQuestNPCSlotList columns")
    have = {(r[0], r[1]) for r in slots}
    missing = [p for p in map(tuple, manifest["slot_pairs"]) if p not in have]
    need(not missing, f"NPC slot pairs missing: {missing[:5]}")
    report["slot_pairs"] = len(manifest["slot_pairs"])

    missions = {r[0]: r for r in rows(cursor, "EXEC dbo.GetMissionList")}
    need(all(len(r) == 14 for r in missions.values()), "GetMissionList must return 14 columns")
    spawn = {r[1]: r for r in rows(cursor, "EXEC dbo.GetMissionNpcSlotList N'KR'")}
    regen = {r[0] for r in rows(cursor, "SELECT PositionId FROM dbo.RC_GetRegenPosList")}
    for mission in manifest["missions"]:
        mid = mission["id"]
        need(mid in missions, f"mission {mid} missing")
        row = missions[mid]
        need(row[1] == mission["name"] and row[7] == mission["level"] and row[10] >= 120, f"mission {mid}: {row}")
        ojt = rows(cursor, "EXEC dbo.GetMissionOJTList ?", mid)
        need(len(ojt) == 1 and len(ojt[0]) == 12 and ojt[0][7] == mission["money"] and ojt[0][2] == 1 and ojt[0][10] == 1,
             f"mission {mid}: objective {ojt}")
        item = rows(cursor, "EXEC dbo.GetMissionItemReward ?, N'kr'", mid)
        need(any(r[1] == mission["item"] and r[2] == mission["rate"] for r in item) and mission["item"] in items,
             f"mission {mid}: item reward {item}")
        need(mid in spawn and spawn[mid][0] == mission["port"] and spawn[mid][0] in regen, f"mission {mid}: spawn {spawn.get(mid)}")
    need(len(missions) == len(set(missions)), "duplicate mission id")
    report["missions_checked"] = len(manifest["missions"])
    report["missions_total_listed"] = len(missions)
    sample_fix = rows(cursor, "SELECT MissionID,int1,int2,int3 FROM dbo.MissionItemReward WHERE MissionID IN (240,241,242,243,288)")
    need(all(r[2] > 1000 for r in sample_fix), f"sample mission item rows not corrected: {sample_fix}")
    report["sample_mission_item_rows"] = [list(r) for r in sample_fix]
    return report


# ---------------------------------------------------------------------------------------------------------------
# round trip through the GameDB00 procedures the server calls (inside a savepoint)
# ---------------------------------------------------------------------------------------------------------------
def round_trip(cursor, manifest, sample, seed):
    from wave3_common import call, new_car, new_racer, scalar
    rng = random.Random(seed)
    quests = rng.sample(manifest["quest_ids"], sample)
    # make sure the interesting kinds are present in the sample
    by_kind = {}
    for qid in manifest["quest_ids"]:
        for o in manifest["quest_objectives"][qid]:
            by_kind.setdefault(o[1], []).append(qid)
    for kind, pool in by_kind.items():
        if not any(kind in [o[1] for o in manifest["quest_objectives"][q]] for q in quests):
            quests[rng.randrange(len(quests))] = rng.choice(pool)
    quests = list(dict.fromkeys(quests))
    result = {"quests": [], "items": {"ok": 0, "failed": 0, "notes": []}}
    cursor.execute("USE GameDB00")
    try:
        for qid in quests:
            level = manifest["quest_levels"][qid]
            racer, _ = new_racer(cursor, money=0, level=level)
            car = new_car(cursor, racer)
            objectives = manifest["quest_objectives"][qid]
            code, out, _ = call(cursor, "AddQuest", [("int", qid), ("int", car), ("tinyint", 1), ("smalldatetime", "20790101"), ("int", "OUT")])
            need(code == 0 and out[0], f"AddQuest {qid}: {code} {out}")
            log = out[0]
            for seq, kind, a, b, c, d, count in objectives:
                code, out, _ = call(cursor, "AddQuestOJT", [("int", log), ("int", seq), ("int", a), ("int", "OUT")])
                need(code == 0 and out[0], f"AddQuestOJT {qid}/{seq}: {code} {out}")
                code, _, _ = call(cursor, "SetQuestOJT", [("int", out[0]), ("smallint", count), ("int", a)])
                need(code == 0, f"SetQuestOJT {qid}/{seq}")
            active = cursor.execute("EXEC dbo.GetQuestList ?,?", car, 1).fetchall()
            need(len(active) == 1 and active[0][1] == qid, f"quest {qid} not in the active list {active}")
            progress = cursor.execute("EXEC dbo.GetQuestOJTList ?,?", car, 1).fetchall()
            need(len(progress) == len(objectives), f"quest {qid}: {len(progress)} progress rows")
            for row, (seq, kind, a, b, c, d, count) in zip(progress, objectives):
                need(row[2] == seq and row[4] == count, f"quest {qid}: progress {tuple(row)} for objective {seq} count {count}")
            need(call(cursor, "SetQuestState", [("int", log), ("int", 2)])[0] == 0, f"SetQuestState {qid}")
            need(not cursor.execute("EXEC dbo.GetQuestList ?,?", car, 1).fetchall()
                 and cursor.execute("EXEC dbo.GetQuestList ?,?", car, 2).fetchall(), f"quest {qid}: state 2 list")
            granted = {"exp": 0, "car_exp": 0, "money": 0, "item": None}
            for _, kind, value in manifest["quest_rewards"][qid]:
                if kind == 1:
                    code, out, _ = call(cursor, "SetCharacterLevelInfo", [("int", racer), ("int", 0), ("int", value), ("int", "OUT"), ("int", "OUT")])
                    need(code == 0, f"exp reward {qid}")
                    granted["exp"] += value
                elif kind == 2:
                    code, out, _ = call(cursor, "SetCarLevelInfo", [("int", car), ("int", racer), ("int", 0), ("int", value), ("int", "OUT"), ("int", "OUT")])
                    need(code == 0, f"car exp reward {qid}")
                    granted["car_exp"] += value
                elif kind == 3:
                    code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", value), ("int", "OUT")])
                    need(code == 0, f"money reward {qid}")
                    granted["money"] += value
                elif kind == 4:
                    granted["item"] = value
            need(scalar(cursor, "SELECT CharacterExp FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == granted["exp"], f"quest {qid}: exp")
            need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == granted["money"], f"quest {qid}: money")
            need(scalar(cursor, "SELECT CarExp FROM dbo.RC_CarInfo WHERE CarIDX=?", car) == granted["car_exp"], f"quest {qid}: car exp")
            if granted["item"]:
                try:
                    cursor.execute("INSERT dbo.RC_CarInventoryList(CharacterID,CarIDX,InventoryType) VALUES(?,?,2)", racer, car)
                    inv = scalar(cursor, "SELECT MAX(InventoryItemIDX) FROM dbo.RC_CarInventoryList WHERE CharacterID=?", racer)
                    code, out, _ = call(cursor, "SetQuestReward_Item", [("int", racer), ("int", qid), ("int", inv), ("tinyint", 0), ("tinyint", 10),
                                                                        ("int", granted["item"]), ("tinyint", 0), ("smallint", 0), ("smallint", 0),
                                                                        ("int", 0), ("int", 0), ("int", 0), ("bigint", "OUT"), ("tinyint", "OUT")])
                    if code == 0:
                        result["items"]["ok"] += 1
                    else:
                        result["items"]["failed"] += 1
                        result["items"]["notes"].append(f"{qid}: RETURN {code} {out}")
                except Exception as error:
                    result["items"]["failed"] += 1
                    result["items"]["notes"].append(f"{qid}: {str(error)[:120]}")
            result["quests"].append({"id": qid, "level": level, "objective_types": [o[1] for o in objectives], "granted": granted})
        # missions
        missions = rng.sample(manifest["missions"], 8)
        result["missions"] = []
        for mission in missions:
            racer, _ = new_racer(cursor, money=0, level=mission["level"])
            car = new_car(cursor, racer)
            code, _, _ = call(cursor, "AddMission", [("int", racer), ("smallint", mission["level"]), ("int", mission["id"]), ("int", car), ("smallint", 1001),
                                                    ("tinyint", 1), ("tinyint", 1), ("int", 120), ("int", 0), ("int", 0), ("int", mission["money"]), ("int", 0)])
            need(code == 0, f"AddMission {mission['id']}")
            need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_MissionLog WHERE CharacterID=? AND MissionID=?", racer, mission["id"]) == 1, f"mission log {mission['id']}")
            code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", mission["money"]), ("int", "OUT")])
            need(code == 0 and out[0] == mission["money"], f"mission money {mission['id']}")
            result["missions"].append(mission["id"])
    finally:
        cursor.execute("USE GameDefinition")
    return result


# ---------------------------------------------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------------------------------------------
def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--instance", default=SHARED)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    parser.add_argument("--sample", type=int, default=50)
    parser.add_argument("--seed", type=int, default=627)
    parser.add_argument("--check-idempotent", action="store_true")
    parser.add_argument("--rollback-after", action="store_true", help="run everything, then roll the whole transaction back")
    args = parser.parse_args(argv)
    select_instance(args.instance)
    manifest = load_manifest()
    need(sql_hash_ok(manifest), "quest-mission-full627.sql is not the file the generator wrote (run tools-quest/gen_quests.py again)")
    sections = base.sections(SQL_FILE)
    need(list(sections) == ["GameDefinition"], f"unexpected database sections {list(sections)}")
    batches = sections["GameDefinition"]
    report = {"instance": args.instance, "batches": len(batches), "mode": "apply" if args.apply else "dry-run"}

    problems = parse_only(batches)
    report["parse"] = problems or "ok"
    connection = base.connect("GameDefinition", autocommit=True)
    cursor = connection.cursor()
    pre_problems, info = preconditions(cursor, manifest)
    report["preconditions"] = pre_problems or "ok"
    report["plan"] = info
    connection.close()
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")

    if not args.apply:
        print(json.dumps(report, indent=1, ensure_ascii=False))
        return 1 if (problems or pre_problems) else 0
    need(not problems and not pre_problems, f"dry run found problems: {problems[:3]} {pre_problems[:3]}")
    if args.instance == SHARED and not args.servers_stopped:
        raise SystemExit("--apply on the shared instance needs --servers-stopped (the game servers read these tables at start)")

    connection = base.connect("GameDefinition", autocommit=False)
    cursor = connection.cursor()
    try:
        report["backup"] = dict(zip(("folder", "rows"), backup(cursor, stamp)))
        affected = []
        for batch in batches:
            cursor.execute(batch)
            affected.append(max(cursor.rowcount, 0))
            while cursor.nextset():
                pass
        report["affected_rows_first_run"] = sum(affected)
        report["definitions"] = verify_definitions(cursor, manifest)
        if args.check_idempotent:
            second = 0
            for batch in batches:
                cursor.execute(batch)
                second += max(cursor.rowcount, 0)
                while cursor.nextset():
                    pass
            report["affected_rows_second_run"] = second
            need(second == 0, f"the second run changed {second} rows (not idempotent)")
        cursor.execute("SAVE TRANSACTION qm_round_trip")
        report["round_trip"] = round_trip(cursor, manifest, args.sample, args.seed)
        cursor.execute("ROLLBACK TRANSACTION qm_round_trip")
        after = verify_definitions(cursor, manifest)
        need(after["quest_rows_checked"] == report["definitions"]["quest_rows_checked"], "definitions changed by the round trip")
        from wave3_common import assert_no_lob_result_columns
        report["no_lob_result_columns"] = assert_no_lob_result_columns(cursor)  # raises (and rolls back) on MAX/LOB columns
        if args.rollback_after:
            connection.rollback()
            report["result"] = "everything rolled back (--rollback-after)"
        else:
            connection.commit()
            report["result"] = "committed"
    except Exception as error:
        connection.rollback()
        report["result"] = f"ROLLED BACK: {error}"
        print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
        EVIDENCE.mkdir(exist_ok=True)
        (EVIDENCE / f"quest-mission-full-{args.instance}-failed.json").write_text(json.dumps(report, indent=1, ensure_ascii=False, default=str), encoding="utf-8")
        return 1
    finally:
        connection.close()
    EVIDENCE.mkdir(exist_ok=True)
    out = EVIDENCE / f"quest-mission-full-{args.instance}-{stamp}.json"
    out.write_text(json.dumps(report, indent=1, ensure_ascii=False, default=str), encoding="utf-8")
    print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
    return 0


if __name__ == "__main__":
    sys.exit(main())
