"""Install the 627 test quest's start item, combination definitions, and reward."""

import argparse
from contextlib import closing
import datetime
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
START_ITEM = 627043
REWARD_ITEM = 3125
RECIPE_IDS = (75, 76)
TITLE = "검증용 보석상자 조합 의뢰서"
INSTRUCTIONS = "사용하면 보석상자 조합 퀘스트를 시작합니다."


def install_quest(sql, fixture):
    existing = sql.execute("SELECT Nvarchar1 FROM dbo.RC_GetQuestList WHERE Int1=?", fixture.QUEST).fetchval()
    if existing != fixture.TITLE:
        raise RuntimeError("Expected the previously installed test quest")
    # GetQuestList result columns 13–16 feed the native racer and vehicle ranges.
    sql.execute("""
        UPDATE dbo.RC_GetQuestList SET Tinyint3=1,Tinyint4=255,Tinyint5=1,Tinyint6=255 WHERE Int1=?;
    """, fixture.QUEST)
    expected_reward = (1, 4, REWARD_ITEM, 0, 0)
    rewards = [tuple(row) for row in sql.execute("EXEC dbo.GetQuestRewardList ?", fixture.QUEST)]
    if not rewards:
        sql.execute("""
            INSERT dbo.QuestRewardList (QuestID,int1,tinyint2,int3,int4,tinyint5) VALUES (?,?,?,?,?,?);
        """, fixture.QUEST, *expected_reward)
    elif rewards != [expected_reward]:
        raise RuntimeError("The test quest already has different rewards")

    items = import_module("install-kr-shop-items")
    source, cache = items.archived_definitions()
    template = source[8323]
    if template["item_class"] != "ItemDefQuestStart" or template["col03"] != "5":
        raise RuntimeError("Unexpected quest start item template")
    projected, options = items.project_items(source, cache, [8323])
    if options:
        raise RuntimeError("Quest start item should not have equipment options")
    values = list(projected[0])
    columns = [column.strip() for column in items.COLUMNS.split(",")]
    for name, value in {"id": START_ITEM, "name": TITLE, "Descc": INSTRUCTIONS,
                        "QuestID": fixture.QUEST, "MaxStackCnt": 1}.items():
        values[columns.index(name)] = value
    present = sql.execute(f"SELECT {items.COLUMNS} FROM dbo.RC_GetItemList WHERE id=?", START_ITEM).fetchone()
    if present is None:
        placeholders = ",".join("?" for _ in values)
        sql.execute(f"INSERT dbo.RC_GetItemList ({items.COLUMNS}) VALUES ({placeholders})", *values)
    elif tuple(present) != tuple(values):
        raise RuntimeError("A different item uses the test starter ID")
    native_rows = [tuple(row) for row in sql.execute("EXEC dbo.GetItemList") if row[0] == START_ITEM]
    if native_rows != [tuple(values)]:
        raise RuntimeError("The starter item did not match the 25-column native SQL contract")


def install_recipes(sql, rows=None):
    if rows is None:
        archive = RUN.parent / "627-original-analysis/static-audit/caches/data12.json"
        rows = [row for row in json.loads(archive.read_bytes())["rows"] if row[0][0] in RECIPE_IDS]
        if {header[0] for header, _, _ in rows} != set(RECIPE_IDS) or any(len(products) != 1
                                                                       for _, _, products in rows):
            raise ValueError("Unexpected archived gem combinations")
    recipes = {header[0]: (header, materials, result) for header, materials, result in rows}
    for header, materials, result in recipes.values():
        kind, price = header[1:]
        if kind not in (1, 2, 3) or price != 0 or len(result) > 3:
            raise ValueError("Unsupported archived recipe shape")
        if kind == 3 and (len(materials) != 1 or materials[0][1] != 1 or len(result) != 1):
            raise ValueError("A lottery requires one input unit and exactly one possible outcome")
    if len(recipes) != len(rows):
        raise ValueError("Duplicate recipe IDs")
    sql.execute("""
        IF OBJECT_ID('dbo.RC627_TransformSteps','U') IS NULL
        BEGIN
            IF EXISTS (SELECT 1 FROM dbo.RC_ItemTransform)
                THROW 50088, 'The restored combination catalog already has definitions.', 1;
            CREATE TABLE dbo.RC627_TransformSteps (
                RecipeID int NOT NULL, Ordinal int NOT NULL, ProcessKind tinyint NOT NULL,
                ItemID int NOT NULL, Quantity int NOT NULL, Weight smallint NOT NULL,
                PRIMARY KEY (RecipeID,Ordinal)
            );
        END;
    """)
    headers = {}
    for row in sql.execute("SELECT ItemId,Unknow1,Unknow2 FROM dbo.RC_ItemTransform WITH (UPDLOCK,HOLDLOCK)"):
        recipe_id = row[0]
        if recipe_id in headers:
            raise RuntimeError(f"Duplicate stored combination {recipe_id}")
        headers[recipe_id] = tuple(row)
    steps = {}
    for row in sql.execute("SELECT * FROM dbo.RC627_TransformSteps WITH (UPDLOCK,HOLDLOCK) ORDER BY RecipeID,Ordinal"):
        steps.setdefault(row[0], []).append(tuple(row))
    new_headers, new_steps = [], []
    for recipe_id, (header, materials, result) in recipes.items():
        weight = 1 if header[1] == 3 else 10000
        expected = [(recipe_id, ordinal, 1, item, quantity, 0)
                    for ordinal, (item, quantity) in enumerate(materials)]
        expected.extend((recipe_id, ordinal, 3, item, quantity, weight)
                        for ordinal, (item, quantity) in enumerate(result, len(materials)))
        found_header, found_steps = headers.get(recipe_id), steps.get(recipe_id, [])
        if found_header is None and not found_steps:
            new_headers.append(header)
            new_steps.extend(expected)
        elif found_header != tuple(header) or found_steps != expected:
            raise RuntimeError(f"Combination {recipe_id} has a conflicting definition")
    if new_headers:
        sql.executemany("INSERT dbo.RC_ItemTransform (ItemId,Unknow1,Unknow2) VALUES (?,?,?)", new_headers)
    if new_steps:
        sql.executemany("INSERT dbo.RC627_TransformSteps VALUES (?,?,?,?,?,?)", new_steps)

    sql.execute("""
        ALTER PROCEDURE dbo.GetTransformProcess @ItemTransformID int
        AS
        BEGIN
            SET NOCOUNT ON;
            SELECT RecipeID,Ordinal,ProcessKind,ItemID,Quantity,Weight FROM dbo.RC627_TransformSteps
             WHERE RecipeID=@ItemTransformID ORDER BY Ordinal;
        END;
    """)
    return recipes


def verify_reward(sql, fixture):
    now = datetime.date.today()
    sql.execute("USE GameDB00;")
    trunk = sql.execute("""
        SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE CarIDX=? AND CharacterID=? AND InventoryType=2;
    """, fixture.CAR, fixture.CHARACTER).fetchval()
    if trunk is None:
        raise RuntimeError("Expected the isolated test trunk")
    sql.execute("SAVE TRANSACTION QuestRewardFixture;")
    def award(inventory, item):
        return tuple(sql.execute("""
            DECLARE @id bigint,@result tinyint;
            EXEC dbo.SetQuestReward_Item ?,?,?,0,1,?,0,0,0,0,0,0,@id OUTPUT,@result OUTPUT;
            SELECT @id,@result;
        """, fixture.CHARACTER, fixture.QUEST, inventory, item).fetchone())
    before_money = sql.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", fixture.CHARACTER).fetchval()
    index, result = award(trunk, REWARD_ITEM)
    if result != 0 or index <= 0:
        raise RuntimeError("The single-item quest reward was not saved")
    result_row = tuple(sql.execute("""
        SELECT ItemIDX,ItemID,InventoryCellNo,Bonding,CurEndurance,MaxEndurance,ExpireDate
          FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=? AND CharacterID=? AND CarInventoryIDX=?;
    """, index, fixture.CHARACTER, trunk).fetchone())
    if result_row[:6] != (index, REWARD_ITEM, 0, 0, 0, 0) or result_row[-1].date() <= now:
        raise RuntimeError("Quest reward row or returned identity differs")
    if award(trunk, REWARD_ITEM) != (0, 1) or award(-1, REWARD_ITEM) != (0, 1) or award(trunk, -1) != (0, 1):
        raise RuntimeError("The reward accepted a filled slot, unowned inventory or unknown item")
    after_money = sql.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", fixture.CHARACTER).fetchval()
    if before_money != after_money:
        raise RuntimeError("Claiming a quest reward changed the balance")
    sql.execute("ROLLBACK TRANSACTION QuestRewardFixture;")
    return {"item_id": REWARD_ITEM, "returned_inventory_row": index, "uncharged": True,
            "rejected_filled_and_unowned_cells": True, "test_rows_rolled_back": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    fixture = import_module("install-kr-quest-progress")
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(),CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GameDefinition", 1):
            raise RuntimeError("Expected the copied GameDefinition LocalDB")
        if sql.execute("SELECT @@TRANCOUNT").fetchval() == 0:
            sql.execute("BEGIN TRANSACTION;")
        try:
            install_quest(sql, fixture)
            recipes = install_recipes(sql)
            commands = re.split(r"(?im)^GO[ \t]*$", (RUN / "quest627-item-reward.sql").read_text(encoding="utf-8"))
            for command in commands:
                if command.strip():
                    sql.execute(command)
            test = verify_reward(sql, fixture)
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, "start_item_id": START_ITEM, "quest_id": fixture.QUEST,
                      "recipes": recipes, "reward_test": test}))


if __name__ == "__main__":
    main()
