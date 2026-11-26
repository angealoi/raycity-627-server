"""Restore native transformation procedures in the copied local game database."""

import argparse
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
REWARD_FIELDS = ("RwdInventoryCellNo", "RewAmount", "RwdItemID", "RwdBonding", "RwdEndurance",
                 "RwdDuration", "RwdItemOption1", "RwdItemOption2", "RwdItemOption3")
INPUT_ROWS = tuple(f"_{index:02d}_SrcCarInventoryItemIDX" for index in range(20))


def install(sql, batches):
    for batch in batches:
        sql.execute(batch)


def verify(sql):
    fixture = import_module("install-kr-quest-progress")
    owner, car = fixture.CHARACTER, fixture.CAR
    inventory, capacity = sql.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?;
    """, owner).fetchone()
    occupied = {row[0] for row in sql.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?;
    """, owner, inventory)}
    free = [cell for cell in range(capacity) if cell not in occupied]
    if len(free) < 4:
        raise RuntimeError("The local test garage needs four empty cells")
    box_cell, pearl_cell, reward_cell, blocked_cell = free[:4]
    if sql.execute("SELECT @@TRANCOUNT").fetchval() == 0:
        sql.execute("BEGIN TRANSACTION;")
    sql.execute("SAVE TRANSACTION TransformTrial;")

    def buy(item, cell, max_stack, count=1):
        for _ in range(count):
            result = sql.execute("""
                DECLARE @money int,@status tinyint;
                EXEC dbo.BuyItem ?,?,?,?,0,?,0,0,0,0,0,0,@money OUTPUT,@status OUTPUT;
                SELECT @status;
            """, owner, inventory, cell, max_stack, item).fetchval()
            if result != 0:
                raise RuntimeError(f"Could not stage item {item} in the test garage")
        return [row[0] for row in sql.execute("""
            SELECT InventoryItemIDX FROM dbo.RC_GetInventoryItem
             WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? ORDER BY InventoryItemIDX;
        """, owner, inventory, cell)]

    def execute(name, parameters):
        tail = ",".join(f"@{key}=?" for key in parameters)
        command = f"""
            DECLARE @money int,@status tinyint;
            EXEC dbo.{name} @CharacterMoney=@money OUTPUT,@Result=@status OUTPUT,{tail};
            SELECT @money,@status;
        """
        return tuple(sql.execute(command, *parameters.values()).fetchone())

    def input_values(source, source_item, source_cell, source_row, outputs, cost=0):
        values = {
            "CharacterID": owner, "ReqMoney": cost, "SrcCarInventoryIDX": source,
            "RwdCarInventoryIDX": inventory, "_MA_SrcItemID": source_item,
            "_MA_SrcInventoryCellNo": source_cell, "_MA_SrcCarInventoryItemIDX": source_row,
        }
        for index in range(3):
            product = outputs[index] if index < len(outputs) else (0,) * len(REWARD_FIELDS)
            values.update((f"_{index:02d}_{field}", value) for field, value in zip(REWARD_FIELDS, product))
        return values

    def persist(cell):
        return [tuple(row) for row in sql.execute("""
            SELECT InventoryItemIDX,ItemIDX,ItemID,CurEndurance,MaxEndurance,ItemOption1,Bonding
              FROM dbo.RC_GetInventoryItem
             WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? ORDER BY InventoryItemIDX;
        """, owner, inventory, cell)]

    def balance():
        return sql.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", owner).fetchval()

    try:
        box, = buy(11804, box_cell, 10)
        pearls = buy(3125, pearl_cell, 10, 10)
        buy(3126, blocked_cell, 10)
        initial_balance = balance()
        reward = (reward_cell, 1, 11809, 0, 0, 0, 0, 0, 0)
        binding = input_values(inventory, 11804, box_cell, box, [reward])
        binding.update({"_0x_SrcItemID": 3125, "_0x_SrcInventoryCellNo": pearl_cell,
                        "_1x_SrcItemID": 0, "_1x_SrcInventoryCellNo": 0})
        binding.update(zip(INPUT_ROWS, pearls + [0] * 10))

        invalid = {
            "duplicate_material": {"_09_SrcCarInventoryItemIDX": pearls[0]},
            "wrong_material": {"_0x_SrcItemID": 3126},
            "wrong_source": {"SrcCarInventoryIDX": -1},
            "occupied_destination": {"_00_RwdInventoryCellNo": blocked_cell},
            "overfilled_destination": {"_00_RewAmount": 11},
        }
        for case, change in invalid.items():
            if execute("SetItemTransform", {**binding, **change})[1] == 0:
                raise RuntimeError(f"Rejected transformation unexpectedly succeeded: {case}")
        if len(persist(box_cell)) != 1 or len(persist(pearl_cell)) != 10 or persist(reward_cell) or balance() != initial_balance:
            raise RuntimeError("A rejected transformation changed the inventory or balance")

        if execute("SetItemTransform", binding) != (initial_balance, 0):
            raise RuntimeError("The pearl-box recipe did not succeed")
        [result] = persist(reward_cell)
        if persist(box_cell) or persist(pearl_cell) or result != (result[0], result[0], 11809, 0, 0, 0, 0):
            raise RuntimeError("The pearl-box recipe did not exchange all eleven material rows for its result")
        if execute("SetItemTransform", binding)[1] == 0 or persist(reward_cell) != [result]:
            raise RuntimeError("Retrying a committed transformation generated another result")

        wheel, = buy(11675, box_cell, 1)
        # Test 627's original wide-wheel recipe 101749 with its 100,000 Rain charge.
        sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=100000 WHERE CharacterID=?", owner)
        single = input_values(inventory, 11675, box_cell, wheel, [(box_cell, 1, 11676, 0, 0, 0, 0, 0, 0)],
                              cost=-100000)
        single["_MA_SrcItemIDX"] = wheel
        if execute("SetSingleItemTransform", {**single, "_MA_SrcItemIDX": wheel + 1})[1] == 0:
            raise RuntimeError("Conversion accepted the wrong item instance")
        if execute("SetSingleItemTransform", {**single, "ReqMoney": -100001})[1] == 0:
            raise RuntimeError("Conversion accepted insufficient Rain")
        if execute("SetSingleItemTransform", single) != (0, 0):
            raise RuntimeError("The wide-wheel conversion did not succeed")
        [converted] = persist(box_cell)
        if converted[0] == wheel or converted[0] != converted[1] or converted[2] != 11676 or balance() != 0:
            raise RuntimeError("Single-item conversion did not atomically replace the item and deduct Rain")
        return {"fixture_car": car, "source_rows_consumed": 11, "binding_result": 11809,
                "rejected_binding_cases": sorted(invalid) + ["retry"], "wide_wheel_result": 11676,
                "wide_wheel_rain_charged": 100000, "rejected_wheel_cases": ["wrong_instance", "insufficient_rain"],
                "fixture_rolled_back": True}
    finally:
        if sql.execute("SELECT XACT_STATE()").fetchval() == 1:
            sql.execute("ROLLBACK TRANSACTION TransformTrial;")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    source = (RUN / "item-transform627.sql").read_text(encoding="utf-8")
    batches = [part.strip() for part in re.split(r"(?im)^GO[ \t]*$", source) if part.strip()]
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if sql.execute("SELECT CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchval() != 1:
            raise RuntimeError("Expected the copied GameDB00 LocalDB")
        try:
            install(sql, batches[:1])
            types_installed = sql.execute("""
                SELECT CASE WHEN TYPE_ID(N'dbo.RC627_TransformMaterials') IS NOT NULL
                              AND TYPE_ID(N'dbo.RC627_TransformProducts') IS NOT NULL THEN 1 ELSE 0 END;
            """).fetchval() == 1
            install(sql, batches[1:2])
            if args.apply:
                # SQL Server must commit newly created TVP types before a procedure can use them.
                connection.commit()
            install(sql, batches[2:])
            result = verify(sql) if args.apply or types_installed else {"procedure_declarations_checked": True}
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, **result}))


if __name__ == "__main__":
    main()
