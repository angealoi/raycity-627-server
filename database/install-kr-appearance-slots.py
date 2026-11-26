"""Apply and check the two KR equipment cells in the copied game database."""

import argparse
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
PROCEDURES = {"GetCarInventoryList", "GetInventoryItem"}


def install(sql):
    applied = set()
    for body in re.split(r"(?m)^GO\s*$", (RUN / "character-selection.sql").read_text(encoding="utf-8")):
        name = re.match(r"\s*ALTER PROCEDURE dbo\.(\w+)", body, re.I)
        if name and name[1] in PROCEDURES:
            sql.execute(body)
            applied.add(name[1])
    if applied != PROCEDURES:
        raise RuntimeError("The equipment inventory procedures could not be found")


def verify(sql):
    character, car, equip, garage, garage_capacity = sql.execute("""
        SELECT C.CharacterID,V.CarIDX,L.InventoryItemIDX,C.GarageIDX,C.InventorySize
          FROM dbo.RC_CharacterInfo AS C
          JOIN dbo.RC_CarInfo AS V ON V.CarIDX=C.LastUseCarIDX AND V.CharacterID=C.CharacterID
          JOIN dbo.RC_CarInventoryList AS L ON L.CarIDX=V.CarIDX AND L.CharacterID=C.CharacterID
          JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID=C.AccountID
         WHERE A.EmailID=N'testuserkr' AND L.InventoryType=1;
    """).fetchone()
    result = sql.execute("""
        DECLARE @Result tinyint;
        EXEC dbo.GetCarInventoryList ?,?,@Result OUTPUT;
    """, character, car)
    equipment = [tuple(row) for row in result if row[0] == equip]
    if len(equipment) != 1 or equipment[0][1:3] != (1, 44):
        raise RuntimeError("The equipped inventory does not advertise slots 42 and 43")

    def inventory(index):
        result = sql.execute("""
            DECLARE @Type tinyint, @Capacity tinyint, @Count tinyint, @Result tinyint;
            EXEC dbo.GetInventoryItem ?,?,@Type OUTPUT,@Capacity OUTPUT,@Count OUTPUT,@Result OUTPUT;
            SELECT @Type,@Capacity,@Count,@Result;
        """, character, index)
        rows = {row[1]: row[3] for row in result}
        if not result.nextset():
            raise RuntimeError("Inventory metadata was not returned")
        return rows, tuple(result.fetchone())

    def move(source, source_cell, item, target, target_cell):
        result = sql.execute("""
            DECLARE @Result int;
            EXEC dbo.MoveCarInventoryItem ?,?,?,?,?,?,1,@Result OUTPUT;
            SELECT @Result;
        """, character, source, source_cell, item, target, target_cell)
        while not result.description and result.nextset():
            pass
        if result.fetchval() != 0:
            raise RuntimeError("The native inventory move procedure rejected the test")

    initial_equip, metadata = inventory(equip)
    initial_garage, garage_metadata = inventory(garage)
    if metadata[:2] != (1, 44) or garage_metadata[:2] != (2, garage_capacity):
        raise RuntimeError("Inventory detail capacities differ from their type contracts")
    if {42, 43}.intersection(initial_equip):
        raise RuntimeError("The test vehicle already has an extended part equipped")
    garage_cells = [i for i in range(garage_capacity) if i not in initial_garage][:2]
    if len(garage_cells) != 2:
        raise RuntimeError("The test garage lacks two vacant slots")
    sql.execute("SAVE TRANSACTION appearance_slot_test")
    try:
        for source_cell, target_cell, item in zip(garage_cells, (42, 43), (19957, 19798), strict=True):
            sql.execute("""
                INSERT dbo.RC_GetInventoryItem (
                    CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,CurEndurance,MaxEndurance,
                    ItemOption1,ItemOption2,ItemOption3,Bonding,ExpireDate,Duration
                ) VALUES (?,?,?,0,?,0,0,0,0,0,1,'20790606','0');
                UPDATE dbo.RC_GetInventoryItem SET ItemIDX=InventoryItemIDX WHERE InventoryItemIDX=SCOPE_IDENTITY();
            """, character, garage, source_cell, item)
            move(garage, source_cell, item, equip, target_cell)
        equipped, metadata = inventory(equip)
        expected = {42: 19957, 43: 19798}
        if any(equipped.get(cell) != item for cell, item in expected.items()) or metadata[2] != len(equipped):
            raise RuntimeError("The two extended parts were not read back from the vehicle")
        for garage_cell, (cell, item) in zip(garage_cells, expected.items(), strict=True):
            move(equip, cell, item, garage, garage_cell)
        if inventory(equip)[0] != initial_equip:
            raise RuntimeError("Removing the parts changed the original equipped inventory")
    finally:
        sql.execute("ROLLBACK TRANSACTION appearance_slot_test")
    if inventory(equip)[0] != initial_equip or inventory(garage)[0] != initial_garage:
        raise RuntimeError("The test inventory was not restored")
    return {"equipped_capacity": 44, "garage_capacity": garage_capacity, "verified_cells": expected,
            "trial_items_rolled_back": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        sql.execute("USE GameDB00")
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDB00", 1
        ):
            raise RuntimeError("Expected the restored local game database")
        try:
            install(sql)
            report = verify(sql)
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, **report}))


if __name__ == "__main__":
    main()
