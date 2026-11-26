"""Installer for quest-mission-extra627.sql (written 2026-11-25; GENERATED data from tools-quest/gen_extra.py).

Mission destinations (DestList / DestShapeList / RC_GetDestAreaList / DestGroupList + MissionOJTList.param2/DestList), three kind 30
(EatItemPoint) missions and eight purchase-qualification quests. Default is --dry-run (hash check, SET PARSEONLY, SELECT-only
preconditions). --apply needs --servers-stopped on the shared instance and runs ONE transaction on GameDefinition:
  1. backup of every table the file writes (CSV) to verify-20261125/pre-install-quest-mission-extra/<timestamp>/;
  2. the batches of the file (MERGE / guarded UPDATE, no DELETE); --check-idempotent runs them a second time and needs 0 rows;
  3. checks: contract shape of the definition procedures, the GameServer loader rules for destinations (0x00471E40, 0x0068C430,
     0x00473530 re-implemented in Python: ids, shapes, groups, weights, the group drawn for every mission), the mission / quest rows;
  4. a savepoint round trip in GameDB00 (new racer; quest accept -> objectives -> complete -> rewards; mission log + reward) rolled back;
  5. the shared "no MAX/LOB result column" check, then commit (or --rollback-after).
Test accounts and their racers are never touched.
"""

import argparse
import csv
import datetime
from importlib import import_module
import json
from pathlib import Path
import sys

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
full = import_module("install-quest-mission-full627")
base = full.base
need = full.need
rows = full.rows

SQL_FILE = RUN / "quest-mission-extra627.sql"
MANIFEST = RUN / "tools-quest" / "out" / "extra-manifest.json"
BACKUP_ROOT = RUN / "verify-20261125" / "pre-install-quest-mission-extra"
EVIDENCE = RUN / "verify-20261125"
TABLES = ["DestList", "DestShapeList", "RC_GetDestAreaList", "DestGroupList", "MissionOJTList", "MissionList", "MissionItemReward",
          "MissionNpcSlotList", "RC_GetRegenPosList", "RC_GetQuestList", "QuestOJTList", "QuestRewardList"]
CONTRACT_PROCS = ["GetDestList", "GetDestShapeList", "GetDestGroupList", "GetDestAreaList", "GetMissionList", "GetMissionOJTList",
                  "GetMissionItemReward", "GetMissionNpcSlotList", "GetQuestList", "GetQuestOJTList", "GetQuestRewardList"]


def manifest_ok(manifest):
    import hashlib
    text = SQL_FILE.read_text(encoding="utf-8-sig").replace("\r\n", "\n")
    return hashlib.sha256(text.encode("utf-8")).hexdigest() == manifest["generated_sql_sha256"]


def preconditions(cursor, manifest):
    problems = []
    dest_base = manifest["dest_base"]
    missions = {r[0] for r in rows(cursor, "SELECT MissionID FROM dbo.MissionList")}
    for d in manifest["dests"]:
        if d["mission"] not in missions:
            problems.append(f"mission {d['mission']} missing in MissionList")
    foreign = rows(cursor, "SELECT DestID FROM dbo.DestList WHERE DestID > ? AND DestID NOT IN (%s)" % ",".join(str(d["id"]) for d in manifest["dests"]), dest_base)
    if foreign:
        problems.append(f"DestList has unexpected ids above {dest_base}: {foreign[:3]}")
    for mission_id in manifest["e19"]:
        if mission_id in missions and not rows(cursor, "SELECT 1 FROM dbo.MissionOJTList WHERE MissionID=? AND taskId=30", mission_id):
            problems.append(f"mission {mission_id} exists with another definition")
    for port in manifest["e19_ports"]:
        used = rows(cursor, "SELECT 1 FROM dbo.MissionNpcSlotList WHERE MissionRegenPort=? AND MissionID NOT IN (%s)" % ",".join(map(str, manifest["e19"])), port)
        if used:
            problems.append(f"regen position {port} is used by another mission")
    items = {r[0] for r in rows(cursor, "SELECT id FROM dbo.RC_GetItemList WHERE id IN (3490,3125)")}
    if items != {3490, 3125}:
        problems.append(f"reward items 3490/3125 missing: found {items}")
    for qid in manifest["legend_quests"]:
        if rows(cursor, "SELECT 1 FROM dbo.RC_GetQuestList WHERE Int1=? AND Nvarchar1 NOT LIKE N'[[]레전드]%%'", qid):
            problems.append(f"quest {qid} already exists with another definition")
    plan = {"destinations_now": rows(cursor, "SELECT COUNT(*) FROM dbo.DestList")[0][0], "destinations_planned": len(manifest["dests"]),
            "e19_now": len([m for m in manifest["e19"] if m in missions]), "legend_now": rows(
                cursor, "SELECT COUNT(*) FROM dbo.RC_GetQuestList WHERE Int1 IN (%s)" % ",".join(map(str, manifest["legend_quests"])))[0][0]}
    return problems, plan


def backup(cursor, stamp):
    folder = BACKUP_ROOT / stamp
    folder.mkdir(parents=True, exist_ok=False)
    counts = {}
    for table in TABLES:
        cursor.execute(f"SELECT * FROM dbo.{table}")
        names = [d[0] for d in cursor.description]
        data = cursor.fetchall()
        with open(folder / f"{table}.csv", "w", encoding="utf-8-sig", newline="") as handle:
            writer = csv.writer(handle)
            writer.writerow(names)
            for row in data:
                writer.writerow(["" if v is None else v for v in row])
        counts[table] = len(data)
    return str(folder), counts


def floats3(text):
    parts = text.split()
    need(len(parts) == 3, f"coordinate string {text!r} does not hold three numbers")
    return tuple(float(p) for p in parts)


def verify(cursor, manifest):
    """Contract shape + the rules the GameServer applies when it loads destinations and creates a destination objective."""
    report = {}
    for name in CONTRACT_PROCS:
        problems = base.live_shape(cursor, name)
        need(not problems, f"{name} does not match its contract: {problems}")
    report["contract_procedures"] = len(CONTRACT_PROCS)
    # GetDestList (@AdultLevel 0): GS 0x00471E40 rejects id 0 and duplicates, reads col 5 as the shape id, col 8/9 as 3 floats
    dests = rows(cursor, "EXEC dbo.GetDestList 0")
    need(dests and all(len(r) == 9 for r in dests), "GetDestList: no rows or not 9 columns")
    ids = [r[0] for r in dests]
    need(len(set(ids)) == len(ids) and 0 not in ids, "GetDestList: duplicate or zero destination id")
    by_id = {r[0]: r for r in dests}
    shapes = {}
    for sid, a, b, point in rows(cursor, "EXEC dbo.GetDestShapeList"):
        need(sid != 0, "GetDestShapeList: shape id 0")
        shapes.setdefault(sid, []).append(floats3(point))
    areas = {}
    for dest, area in rows(cursor, "EXEC dbo.GetDestAreaList"):
        areas.setdefault(dest, []).append(area)
    groups = {}
    for group, dest, flag in rows(cursor, "EXEC dbo.GetDestGroupList 0"):
        need(group != 0, "GetDestGroupList: group id 0")
        groups.setdefault(group, {"flag": flag != 0, "dests": []})["dests"].append(dest)
    total_weight = 0
    for dest in ids:
        row = by_id[dest]
        if dest > manifest["dest_base"]:  # the 590 placeholder destination 1 keeps its '0' strings
            floats3(row[7]), floats3(row[8])
        need(row[4] in shapes and len(shapes[row[4]]) <= 255, f"destination {dest}: shape {row[4]} missing (GS 0x006AE180/0x0068C430 stop with int 3)")
        total_weight += row[3]
    need(total_weight > 0, "total destination weight is 0 (GS 0x00473530 would divide by zero for a group-less objective)")
    for group, g in groups.items():
        for dest in g["dests"]:
            need(dest in by_id, f"group {group}: destination {dest} unknown")
    report["destinations"] = len(ids)
    report["shapes"] = len(shapes)
    report["groups"] = len(groups)
    report["weight_total"] = total_weight
    # every kind 1 objective of the missions this file touches: param2 = a group that holds the mission's destination
    drawn = {}
    for d in manifest["dests"]:
        obj = rows(cursor, "EXEC dbo.GetMissionOJTList ?", d["mission"])
        need(len(obj) == 1 and obj[0][1] == 1, f"mission {d['mission']}: unexpected objective rows {obj}")
        group = obj[0][3]  # col 4 = param2 (GS 0x0068C3A0: objective +96 = record dword 1)
        need(group == d["id"] and obj[0][10] == d["id"], f"mission {d['mission']}: group/destination not {d['id']}: {obj[0]}")
        g = groups[group]
        # GS 0x00473530, flag branch: weight sum of the group must be > 0 and the draw returns an entry of the group
        weight = by_id[g["dests"][0]][3]
        need(g["flag"] and weight > 0 and g["dests"] == [d["id"]], f"group {group}: cannot draw destination")
        need(by_id[d["id"]][2] <= d["level"], f"destination {d['id']}: level {by_id[d['id']][2]} above mission level")
        drawn[d["mission"]] = d["id"]
        x, y, z = floats3(by_id[d["id"]][7])
        need(abs(x - d["x"]) < 0.01 and abs(y - d["y"]) < 0.01, f"destination {d['id']}: center differs from the manifest")
        pts = shapes[d["id"]]
        need(len(pts) == 4, f"destination {d['id']}: {len(pts)} shape points")
    report["missions_with_group"] = len(drawn)
    # kind 30 missions
    for mission_id in manifest["e19"]:
        obj = rows(cursor, "EXEC dbo.GetMissionOJTList ?", mission_id)
        need(len(obj) == 1 and obj[0][1] == 30 and obj[0][11] == 1, f"mission {mission_id}: kind 30 row missing {obj}")
        need(rows(cursor, "SELECT COUNT(*) FROM dbo.MissionList WHERE MissionID=?", mission_id)[0][0] == 1, f"mission {mission_id} not in MissionList")
        slot = rows(cursor, "EXEC dbo.GetMissionNpcSlotList N'KR'")
        need(any(r[1] == mission_id for r in slot), f"mission {mission_id}: no NPC slot")
    pos = rows(cursor, "SELECT PositionId, PositionMove FROM dbo.RC_GetRegenPosList WHERE PositionId IN (%s)" % ",".join(map(str, manifest["e19_ports"])))
    need(len(pos) == 3, "kind 30 spawn positions missing")
    # quests
    for qid in manifest["legend_quests"]:
        ojt = rows(cursor, "EXEC dbo.GetQuestOJTList ?", qid)
        need([r[3] for r in ojt] == [23, 24], f"quest {qid}: objectives {[r[3] for r in ojt]}")
        rew = rows(cursor, "EXEC dbo.GetQuestRewardList ?", qid)
        need(sorted(r[1] for r in rew) == [1, 2, 3], f"quest {qid}: rewards {rew}")
    all_quests = rows(cursor, "SELECT Int1 FROM dbo.RC_GetQuestList")
    ids_q = [r[0] for r in all_quests]
    need(len(ids_q) == len(set(ids_q)) and 0 not in ids_q, "quest ids not unique")
    for qid in manifest["legend_quests"]:
        need(qid in ids_q, f"quest {qid} missing")
    report["legend_quests"] = len(manifest["legend_quests"])
    return report


def round_trip(cursor, manifest):
    from wave3_common import call, new_car, new_racer, scalar
    result = {}
    cursor.execute("USE GameDB00")
    # one destination mission, one kind 30 mission: the DB side of start -> goal -> success is AddMission + the reward procedures
    for label, mission_id, level, money in (("destination", manifest["dests"][0]["mission"], manifest["dests"][0]["level"], 1310),
                                            ("eat-item", manifest["e19"][0], 3, 1530)):
        racer, _ = new_racer(cursor, money=0, level=max(level, 1))
        car = new_car(cursor, racer)
        code, _, _ = call(cursor, "AddMission", [("int", racer), ("smallint", level), ("int", mission_id), ("int", car), ("smallint", 1001),
                                                ("tinyint", 1), ("tinyint", 1), ("int", 120), ("int", 0), ("int", 0), ("int", money), ("int", 0)])
        need(code == 0, f"AddMission {mission_id}: {code}")
        need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_MissionLog WHERE CharacterID=? AND MissionID=?", racer, mission_id) == 1, f"mission log {mission_id}")
        code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", money), ("int", "OUT")])
        need(code == 0 and out[0] == money, f"mission money {mission_id}")
        result[label] = {"mission": mission_id, "money": money}
    # one legend quest: accept -> two objectives -> state 2 -> rewards
    qid = manifest["legend_quests"][0]
    level = 40
    racer, _ = new_racer(cursor, money=0, level=level)
    car = new_car(cursor, racer)
    code, out, _ = call(cursor, "AddQuest", [("int", qid), ("int", car), ("tinyint", 1), ("smalldatetime", "20790101"), ("int", "OUT")])
    need(code == 0 and out[0], f"AddQuest {qid}: {code} {out}")
    log = out[0]
    for seq, count in ((1, 5), (2, 10)):
        code, out, _ = call(cursor, "AddQuestOJT", [("int", log), ("int", seq), ("int", 0), ("int", "OUT")])
        need(code == 0 and out[0], f"AddQuestOJT {qid}/{seq}")
        code, _, _ = call(cursor, "SetQuestOJT", [("int", out[0]), ("smallint", count), ("int", 0)])
        need(code == 0, f"SetQuestOJT {qid}/{seq}")
    need(len(cursor.execute("EXEC dbo.GetQuestOJTList ?,?", car, 1).fetchall()) == 2, "quest progress rows")
    need(call(cursor, "SetQuestState", [("int", log), ("int", 2)])[0] == 0, "SetQuestState")
    granted = 0
    cursor.execute("USE GameDefinition")
    reward_rows = rows(cursor, "EXEC dbo.GetQuestRewardList ?", qid)
    cursor.execute("USE GameDB00")
    for reward in reward_rows:
        kind, value = reward[1], reward[2]
        if kind == 1:
            need(call(cursor, "SetCharacterLevelInfo", [("int", racer), ("int", 0), ("int", value), ("int", "OUT"), ("int", "OUT")])[0] == 0, "exp reward")
        elif kind == 2:
            need(call(cursor, "SetCarLevelInfo", [("int", car), ("int", racer), ("int", 0), ("int", value), ("int", "OUT"), ("int", "OUT")])[0] == 0, "car exp reward")
        elif kind == 3:
            need(call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", value), ("int", "OUT")])[0] == 0, "money reward")
            granted = value
    need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == granted, "quest money")
    result["legend_quest"] = {"id": qid, "money": granted}
    return result


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--instance", default=full.SHARED)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    parser.add_argument("--check-idempotent", action="store_true")
    parser.add_argument("--rollback-after", action="store_true")
    args = parser.parse_args(argv)
    full.select_instance(args.instance)
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    need(manifest_ok(manifest), "quest-mission-extra627.sql is not the file the generator wrote (run tools-quest/gen_extra.py again)")
    sections = base.sections(SQL_FILE)
    need(list(sections) == ["GameDefinition"], f"unexpected database sections {list(sections)}")
    batches = sections["GameDefinition"]
    report = {"instance": args.instance, "batches": len(batches), "mode": "apply" if args.apply else "dry-run"}
    problems = full.parse_only(batches)
    report["parse"] = problems or "ok"
    connection = base.connect("GameDefinition", autocommit=True)
    pre_problems, plan = preconditions(connection.cursor(), manifest)
    connection.close()
    report["preconditions"] = pre_problems or "ok"
    report["plan"] = plan
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    if not args.apply:
        print(json.dumps(report, indent=1, ensure_ascii=False))
        return 1 if (problems or pre_problems) else 0
    need(not problems and not pre_problems, f"dry run found problems: {problems[:3]} {pre_problems[:3]}")
    if args.instance == full.SHARED and not args.servers_stopped:
        raise SystemExit("--apply on the shared instance needs --servers-stopped")
    connection = base.connect("GameDefinition", autocommit=False)
    cursor = connection.cursor()
    try:
        report["backup"] = dict(zip(("folder", "rows"), backup(cursor, stamp)))
        first = 0
        for batch in batches:
            cursor.execute(batch)
            first += max(cursor.rowcount, 0)
            while cursor.nextset():
                pass
        report["affected_rows_first_run"] = first
        report["definitions"] = verify(cursor, manifest)
        if args.check_idempotent:
            second = 0
            for batch in batches:
                cursor.execute(batch)
                second += max(cursor.rowcount, 0)
                while cursor.nextset():
                    pass
            report["affected_rows_second_run"] = second
            need(second == 0, f"the second run changed {second} rows (not idempotent)")
        cursor.execute("SAVE TRANSACTION qm_extra_round_trip")
        report["round_trip"] = round_trip(cursor, manifest)
        cursor.execute("ROLLBACK TRANSACTION qm_extra_round_trip")
        cursor.execute("USE GameDefinition")
        report["definitions_after_round_trip"] = verify(cursor, manifest)
        from wave3_common import assert_no_lob_result_columns
        report["no_lob_result_columns"] = assert_no_lob_result_columns(cursor)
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
        (EVIDENCE / f"quest-mission-extra-{args.instance}-failed.json").write_text(json.dumps(report, indent=1, ensure_ascii=False, default=str), encoding="utf-8")
        return 1
    finally:
        connection.close()
    out = EVIDENCE / f"quest-mission-extra-{args.instance}-{stamp}.json"
    out.write_text(json.dumps(report, indent=1, ensure_ascii=False, default=str), encoding="utf-8")
    print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
    return 0


if __name__ == "__main__":
    sys.exit(main())
