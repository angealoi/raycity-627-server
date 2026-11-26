"""Install local quest persistence and an isolated 627 objective fixture."""

import argparse
from contextlib import closing
import datetime
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
QUEST = 627042
OBJECTIVE = 1
PAIR = (11804, 3125)
ALTERNATIVE_PAIR = (11804, 3126)
CAR = 34079
CHARACTER = 12579
TITLE = "검증용 퀘스트: 보석상자 조합"
DESCRIPTION = "일회용 보석상자와 진주 10개를 조합하는 작업을 두 번 하세요."
EPOCH = datetime.datetime(1900, 1, 1)
AVAILABLE = (datetime.datetime(2020, 1, 1), datetime.datetime(2079, 1, 1))


def install_definition(sql):
    sql.execute("USE GameDefinition;")
    rows = json.loads((RUN.parent / "627-original-analysis/static-audit/caches/data12.json").read_bytes())["rows"]
    ingredients = {tuple((item, quantity) for item, quantity in inputs) for _, inputs, _ in rows}
    comparison = {((box, 1), (gem, 10)) for box, gem in (PAIR, ALTERNATIVE_PAIR)}
    required = set(PAIR) | set(ALTERNATIVE_PAIR)
    found = {row[0] for row in sql.execute("SELECT id FROM dbo.RC_GetItemList WHERE id IN (11804,3125,3126)")}
    if not comparison <= ingredients or required != found:
        raise RuntimeError("The quest's two comparison recipes must be present in the input data")

    expected = (TITLE, DESCRIPTION)
    existing = [tuple(row) for row in sql.execute("SELECT Nvarchar1,Nvarchar2 FROM dbo.RC_GetQuestList WHERE Int1=?", QUEST)]
    objective = (OBJECTIVE, OBJECTIVE, 1, 42, *PAIR, 0, 0, 2)
    if not existing:
        if sql.execute("SELECT COUNT(*) FROM dbo.QuestOJTList WHERE QuestID=?", QUEST).fetchval():
            raise RuntimeError("The quest fixture ID is already used")
        sql.execute("""
            INSERT dbo.RC_GetQuestList (
                Int1,Nvarchar1,Tinyint1,Nvarchar2,Nvarchar3,Nvarchar4,Nvarchar5,Tinyint8,
                Smallint1,Smallint2,Smallint3,Tinyint2,Tinyint3,Tinyint4,Tinyint5,Tinyint6,Tinyint7,smallint4,smallint5
            ) VALUES (?,?,0,?,N'',N'',N'',0,1,1,0,0,0,0,0,0,0,0,0);
        """, QUEST, *expected)
        sql.execute("""
            INSERT dbo.QuestOJTList (QuestID,int1,int2,tinyint3,tinyint4,int5,int6,int7,int8,smallint9)
            VALUES (?,?,?,?,?,?,?,?,?,?);
        """, QUEST, *objective)
    elif existing != [expected]:
        raise RuntimeError("A different quest uses the fixture ID")

    # The legacy smallint day counters cannot represent this fixture's availability dates.
    sql.execute("""
        UPDATE dbo.RC_GetQuestList SET StartDate627=?,EndDate627=? WHERE Int1=?;
    """, *AVAILABLE, QUEST)
    result = [tuple(row) for row in sql.execute("EXEC dbo.GetQuestList") if row[0] == QUEST]
    goals = [tuple(row) for row in sql.execute("EXEC dbo.GetQuestOJTList ?", QUEST)]
    if len(result) != 1 or result[0][1:4] != (TITLE, 0, DESCRIPTION) or result[0][-2:] != AVAILABLE or goals != [objective]:
        raise RuntimeError("Unexpected fixture data from the native quest definition procedures")
    return {"quest_id": QUEST, "objective": list(objective), "title": TITLE, "description": DESCRIPTION,
            "available": [date.date().isoformat() for date in AVAILABLE]}


def add_attempt(sql):
    return sql.execute("""
        DECLARE @q int;
        EXEC dbo.AddQuest ?,?,1,'19000101',@q OUTPUT;
        SELECT @q;
    """, QUEST, CAR).fetchval()


def add_objective(sql, attempt):
    return sql.execute("""
        DECLARE @o int;
        EXEC dbo.AddQuestOJT ?,?,0,@o OUTPUT;
        SELECT @o;
    """, attempt, OBJECTIVE).fetchval()


def read_objectives(sql, state=1, car=CAR):
    return [tuple(row)[:6] for row in sql.execute("EXEC dbo.GetQuestOJTList ?,?", car, state)]


def verify_storage(sql):
    sql.execute("USE GameDB00;")
    if tuple(sql.execute("SELECT CharacterID,CarID FROM dbo.RC_CarInfo WHERE CarIDX=?", CAR).fetchone()) != (CHARACTER, 803):
        raise RuntimeError("Expected the isolated test vehicle")
    before = sql.execute("SELECT COUNT(*) FROM dbo.RC627_QuestLog WHERE QuestID=?", QUEST).fetchval()
    if before:
        raise RuntimeError("The test quest already has attempts")

    sql.execute("SAVE TRANSACTION QuestFixture;")
    attempt = add_attempt(sql)
    task = add_objective(sql, attempt)
    if (attempt, task) != (add_attempt(sql), add_objective(sql, attempt)):
        raise RuntimeError("Repeating quest acceptance duplicated an active record")
    counts = []
    for count in (0, 1, 2):
        sql.execute("EXEC dbo.SetQuestOJT ?,?,0", task, count)
        snapshot = read_objectives(sql)
        if snapshot != [(attempt, task, OBJECTIVE, 0, count, 0)]:
            raise RuntimeError("Objective count differs on reload")
        counts.append(snapshot[0][4])
    if read_objectives(sql, car=CAR + 1):
        raise RuntimeError("Objectives leaked into another vehicle's quest list")

    sql.execute("EXEC dbo.SetQuestMarkState ?,1", attempt)
    sql.execute("EXEC dbo.SetQuestState ?,2", attempt)
    closed = [tuple(row) for row in sql.execute("EXEC dbo.GetQuestList ?,2", CAR)]
    if len(closed) != 1 or closed[0][:2] != (attempt, QUEST) or closed[0][-1] != 1 or closed[0][4] <= EPOCH:
        raise RuntimeError("Completed quest or its mark could not be reloaded")
    if read_objectives(sql) or read_objectives(sql, state=2)[0][4] != 2:
        raise RuntimeError("Completed objectives did not move to rewarded history")
    sql.execute("EXEC dbo.SetQuestState ?,0", attempt)
    if read_objectives(sql, state=2) or read_objectives(sql, state=0)[0][4] != 2:
        raise RuntimeError("Clearing rewarded history did not retain its prior objective counts")

    abandoned = add_attempt(sql)
    sql.execute("EXEC dbo.SetQuestState ?,0", abandoned)
    if add_attempt(sql) in (attempt, abandoned):
        raise RuntimeError("The abandoned quest could not be received again")
    history = sql.execute("""
        DECLARE @count int;
        EXEC dbo.GetQuestCount ?,?,'19000101',@count OUTPUT;
        SELECT @count;
    """, CAR, QUEST).fetchval()
    if history != 3:
        raise RuntimeError("Quest history incorrectly counts attempts")

    sql.execute("ROLLBACK TRANSACTION QuestFixture;")
    if sql.execute("SELECT COUNT(*) FROM dbo.RC627_QuestLog WHERE QuestID=?", QUEST).fetchval() != before:
        raise RuntimeError("Quest tests left persisted player state")
    return {"objective_counts": counts, "recorded_attempts": history, "completed_and_abandoned_reloaded": True,
            "duplicate_acceptance_reused": True, "trial_attempts_rolled_back": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as conn:
        sql = conn.cursor()
        if sql.execute("SELECT CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchval() != 1:
            raise RuntimeError("Expected LocalDB")
        if sql.execute("SELECT @@TRANCOUNT").fetchval() == 0:
            sql.execute("BEGIN TRANSACTION;")
        commands = re.split(r"(?im)^GO[ \t]*$", (RUN / "quest627-progress.sql").read_text(encoding="utf-8"))
        try:
            for command in commands:
                if command.strip():
                    sql.execute(command)
            definition = install_definition(sql)
            status = verify_storage(sql)
            if args.apply:
                conn.commit()
            else:
                conn.rollback()
        except BaseException:
            conn.rollback()
            raise
    report = {"applied": args.apply, "scope": "quest definition and SQL persistence", **definition, **status}
    print(json.dumps(report, ensure_ascii=True))


if __name__ == "__main__":
    main()
