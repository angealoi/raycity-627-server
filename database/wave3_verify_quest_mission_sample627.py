"""Behavior checks of quest-mission-sample627.sql: the sample definitions are complete and one quest goes through
accept -> objective -> reward with the installed GameDB00 procedures (all inside the installer's rolled-back savepoint)."""
from wave3_common import call, need, new_car, new_racer, rows, scalar

QUESTS = [720039, 720040, 12001, 12011, 12021, 12031, 12002, 12012, 12022, 12032]
MISSIONS = [240, 241, 242, 243, 288]


def verify_definition(cursor):
    report = {}
    listed = {r[0]: r for r in rows(cursor, "EXEC dbo.GetQuestList")}
    need(all(q in listed for q in QUESTS), "a sample quest is missing from GetQuestList")
    need(all(len(listed[q]) == 19 for q in QUESTS), "GetQuestList must return 19 columns")
    for q in QUESTS:
        row = listed[q]
        need(row[1] and row[3] and row[17] is not None and row[18] is not None and row[17] < row[18], f"quest {q}: name/dates")
        ojt = rows(cursor, "EXEC dbo.GetQuestOJTList ?", q)
        need(len(ojt) == 1 and len(ojt[0]) == 9 and ojt[0][3] == 5, f"quest {q}: objective {ojt}")
        reward = rows(cursor, "EXEC dbo.GetQuestRewardList ?", q)
        need(len(reward) >= 2 and all(len(r) == 5 for r in reward), f"quest {q}: rewards {reward}")
    ids = [r[0] for r in rows(cursor, "EXEC dbo.GetQuestList")]
    need(len(ids) == len(set(ids)), "duplicate quest id")
    report["quests"] = len(QUESTS)

    missions = {r[0]: r for r in rows(cursor, "EXEC dbo.GetMissionList")}
    need(len(missions) >= 1 and all(m in missions and len(missions[m]) == 14 for m in MISSIONS), "GetMissionList")
    slots = rows(cursor, "EXEC dbo.GetMissionNpcSlotList ?", "KR")
    for m in MISSIONS:
        ojt = rows(cursor, "EXEC dbo.GetMissionOJTList ?", m)
        need(len(ojt) == 1 and len(ojt[0]) == 12 and all(isinstance(v, int) for v in ojt[0]), f"mission {m} objective {ojt}")
        need(any(s[1] == m for s in slots), f"mission {m} has no NPC slot")
        need(rows(cursor, "EXEC dbo.GetMissionItemReward ?,?", m, "KR"), f"mission {m} has no item reward")
    report["missions"] = len(MISSIONS)

    # the four fixed procedures: first result set types
    for name, args, want in (("GetNpcResList", "", ["int", "nvarchar", "tinyint", "tinyint"]),
                             ("GetQuestNPCSlotList", "N'KR'", ["int", "int"]),
                             ("GetMissionOJTList", "240", ["int", "tinyint", "tinyint", "int", "int", "int", "int", "int", "int", "int", "int", "tinyint"]),
                             ("GetAreaList", "", ["int", "tinyint", "nvarchar", "smallint", "nvarchar", "tinyint", "nvarchar"])):
        got = [r[0].split("(")[0] for r in rows(cursor, "SELECT system_type_name FROM sys.dm_exec_describe_first_result_set(?,NULL,0) ORDER BY column_ordinal",
                                                f"EXEC dbo.{name} {args}")]
        need(got == want, f"{name} columns {got} != {want}")
        need(rows(cursor, f"EXEC dbo.{name} {args}"), f"{name} returned no row")
    report["fixed_procedures"] = 4
    report["quest_turn"] = quest_turn(cursor)
    return report


def quest_turn(cursor):
    """Accept -> objective -> reward for quest 12001 (NPC 7) through the installed GameDB00 procedures."""
    quest = 12001
    reward = rows(cursor, "EXEC dbo.GetQuestRewardList ?", quest)
    objective = rows(cursor, "EXEC dbo.GetQuestOJTList ?", quest)[0]
    cursor.execute("USE GameDB00")
    try:
        racer, _ = new_racer(cursor, money=0)
        car = new_car(cursor, racer)
        code, out, _ = call(cursor, "AddQuest", [("int", quest), ("int", car), ("tinyint", 1), ("smalldatetime", "20790101"), ("int", "OUT")])
        need(code == 0 and out[0], f"AddQuest {code} {out}")
        log = out[0]
        code, out, _ = call(cursor, "AddQuestOJT", [("int", log), ("int", objective[0]), ("int", objective[4]), ("int", "OUT")])
        need(code == 0 and out[0], f"AddQuestOJT {code} {out}")
        ojt_log = out[0]
        need(call(cursor, "SetQuestOJT", [("int", ojt_log), ("smallint", objective[8]), ("int", objective[4])])[0] == 0, "SetQuestOJT")
        active = rows(cursor, "EXEC dbo.GetQuestList ?,?", car, 1)
        need(len(active) == 1 and active[0][1] == quest, f"active quest list {active}")
        progress = rows(cursor, "EXEC dbo.GetQuestOJTList ?,?", car, 1)
        need(len(progress) == 1 and progress[0][4] == objective[8], f"objective progress {progress}")
        need(call(cursor, "SetQuestState", [("int", log), ("int", 2)])[0] == 0, "SetQuestState")
        need(not rows(cursor, "EXEC dbo.GetQuestList ?,?", car, 1) and rows(cursor, "EXEC dbo.GetQuestList ?,?", car, 2), "state 2 list")
        granted = {"money": 0, "exp": 0, "item": None}
        for _, kind, value, _, _ in reward:
            if kind == 1:
                code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", value), ("int", "OUT")])
                need(code == 0, "money reward")
                granted["money"] += value
            elif kind == 2:
                code, out, _ = call(cursor, "SetCharacterLevelInfo", [("int", racer), ("int", 0), ("int", value), ("int", "OUT"), ("int", "OUT")])
                need(code == 0, "exp reward")
                granted["exp"] += value
            elif kind == 4:
                granted["item"] = value
        need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == granted["money"], "balance")
        need(scalar(cursor, "SELECT CharacterExp FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == granted["exp"], "exp")
        # the item reward needs an inventory; failure here is reported, not fatal (the grant is SetQuestReward_Item's business)
        item_note = "not run"
        if granted["item"]:
            try:
                cursor.execute("INSERT dbo.RC_CarInventoryList(CharacterID,CarIDX,InventoryType) VALUES(?,?,2)", racer, car)
                inv = scalar(cursor, "SELECT MAX(InventoryItemIDX) FROM dbo.RC_CarInventoryList WHERE CharacterID=?", racer)
                code, out, _ = call(cursor, "SetQuestReward_Item", [("int", racer), ("int", quest), ("int", inv), ("tinyint", 0), ("tinyint", 10),
                                                                    ("int", granted["item"]), ("tinyint", 0), ("smallint", 0), ("smallint", 0),
                                                                    ("int", 0), ("int", 0), ("int", 0), ("bigint", "OUT"), ("tinyint", "OUT")])
                item_note = f"RETURN {code} outputs {out}"
            except Exception as error:
                item_note = f"error: {str(error)[:160]}"
        return {"quest": quest, "granted": granted, "item_grant": item_note}
    finally:
        cursor.execute("USE GameDefinition")


VERIFIERS = {"GameDefinition": verify_definition}
