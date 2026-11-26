"""Restore the copied database's native 580 character-selection contracts."""

import importlib.util
import json
from pathlib import Path
import re
import sys

RUN = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("test_user", RUN / "provision-testuser.py")
local = importlib.util.module_from_spec(spec)
spec.loader.exec_module(local)

ROW_TYPES = {
    "GetCarList": "int smallint nvarchar(50) tinyint int tinyint int bigint int smalldatetime",
    "GetRentCarList": "int smallint nvarchar(50) tinyint int tinyint int smalldatetime bigint int int int int smalldatetime",
    "GetCarInventoryList": "int tinyint tinyint tinyint",
    "GetInventoryItem": "bigint tinyint bigint int smallint smallint smalldatetime int int int tinyint",
}

ENTER_ARGS = """
DECLARE @Name nvarchar(50), @Garage int, @Guild int, @Car int, @Relax int,
        @Tip tinyint, @Tutorial tinyint, @InventoryError tinyint, @Connection bigint;
EXEC dbo.EnterGame ?, ?, 1, N'127.0.0.1', N'127.0.0.1', @Name OUTPUT, @Garage OUTPUT, @Guild OUTPUT,
     @Car OUTPUT, @Relax OUTPUT, @Tip OUTPUT, @Tutorial OUTPUT, @InventoryError OUTPUT, @Connection OUTPUT;
"""


def verify(sql):
    shapes = {}
    for procedure, expected in ROW_TYPES.items():
        types = [row[0] for row in sql.execute("""
            SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID(?), 0)
             WHERE is_hidden=0 ORDER BY column_ordinal;
        """, f"dbo.{procedure}").fetchall()]
        if types != expected.split():
            raise RuntimeError(f"Unexpected {procedure} result metadata: {types}")
        shapes[procedure] = types

    identity = sql.execute("""
        SELECT C.CharacterID,C.AccountID,C.CharacterName,C.GarageIDX,V.CarIDX,V.LastEquipInventoryIDX
          FROM dbo.RC_CharacterInfo AS C
          JOIN dbo.RC_CarInfo AS V ON V.CarIDX=C.LastUseCarIDX AND V.CharacterID=C.CharacterID
          JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID=C.AccountID
         WHERE A.EmailID=N'testuser' AND C.CharacterName=N'Rc627Compat';
    """).fetchone()
    if identity is None:
        raise RuntimeError("Expected the local character created in the previous test")
    cid, aid, name, garage, car, equipment = identity
    actual = sql.execute(ENTER_ARGS + "SELECT @Name,@Garage,@Car;", aid, cid).fetchone()
    if tuple(actual) != (name, garage, car):
        raise RuntimeError("EnterGame does not return the selected owner's data")
    mismatch_result, = sql.execute("BEGIN TRY " + ENTER_ARGS + " SELECT 0; END TRY BEGIN CATCH SELECT ERROR_NUMBER(); END CATCH;",
                                   0, cid).fetchone()
    if mismatch_result != 50031:
        raise RuntimeError("EnterGame did not reject a mismatched account")

    cars = sql.execute("EXEC dbo.GetCarList ?;", cid).fetchall()
    rentals = sql.execute("EXEC dbo.GetRentCarList ?,0;", cid).fetchall()
    inv_query = "DECLARE @Result tinyint; EXEC dbo.GetCarInventoryList ?,?,@Result OUTPUT;"
    garage_inv = sql.execute(inv_query, cid, garage).fetchall()
    warehouse, = sql.execute("SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse WHERE CharacterID=?", cid).fetchone()
    car_inv = sql.execute(inv_query, cid, car).fetchall()
    item_query = """
        DECLARE @Type tinyint, @Capacity tinyint, @Count tinyint, @Result tinyint;
        EXEC dbo.GetInventoryItem ?,?,@Type OUTPUT,@Capacity OUTPUT,@Count OUTPUT,@Result OUTPUT;
    """
    equipped = sql.execute(item_query, cid, equipment).fetchall()
    if not (any(row[0] == car and row[4] == equipment for row in cars) and not rentals
            and [(row[0], row[1]) for row in garage_inv] == [(garage, 2), (warehouse, 3)]
            and not sql.execute(item_query, cid, warehouse).fetchall()
            and any(row[0] == equipment and row[1] == 1 for row in car_inv)
            and sum(row[1] == 2 for row in car_inv) == 1
            and sum(not 24 <= row[1] <= 26 for row in equipped) == 8):
        raise RuntimeError("Vehicle, garage, and inventory queries disagree with stored ownership")
    return {"character_id": cid, "car_idx": car, "garage_idx": garage, "warehouse_idx": warehouse,
            "equipment_items": len(equipped),
            "mismatched_owner_rejected": True, "result_columns": shapes}


def main():
    folder = (RUN / sys.argv[1]).resolve()
    if folder.parent != RUN or not folder.is_dir():
        raise ValueError("Expected a test run directory")
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    db = local.pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=GameDB00;Trusted_Connection=Yes;",
                              autocommit=False, timeout=6)
    try:
        sql = db.cursor()
        if tuple(sql.execute("SELECT DB_NAME(),CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GameDB00", 1):
            raise RuntimeError("Expected the copied local GameDB00 database")
        backup = folder / "original-selection-procedures.json"
        if not backup.exists():
            previous = {name: sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?))", f"dbo.{name}").fetchone()[0]
                        for name in ("EnterGame", *ROW_TYPES)}
            if not all(previous.values()):
                raise RuntimeError("Missing selection procedure in the restored copy")
            backup.write_text(json.dumps(previous, ensure_ascii=False, indent=2), encoding="utf-8")
        sql.execute((RUN / "character-warehouse.sql").read_text(encoding="utf-8"))
        for batch in re.split(r"(?mi)^GO\s*$", (RUN / "character-selection.sql").read_text(encoding="utf-8")):
            sql.execute(batch)
        sql.execute("""
            INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType)
            SELECT C.CharacterID,V.CarIDX,2
              FROM dbo.RC_CharacterInfo AS C
              JOIN dbo.RC_CarInfo AS V ON V.CarIDX=C.LastUseCarIDX AND V.CharacterID=C.CharacterID
              JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID=C.AccountID
             WHERE A.EmailID=N'testuser' AND C.CharacterName=N'Rc627Compat'
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS I WITH (UPDLOCK,HOLDLOCK)
                                WHERE I.CharacterID=C.CharacterID AND I.CarIDX=V.CarIDX AND I.InventoryType=2);
        """)
        sql.execute("""
            DECLARE @CharacterID int, @InventoryIDX int;
            SELECT @CharacterID=C.CharacterID
              FROM dbo.RC_CharacterInfo AS C
              JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID=C.AccountID
             WHERE A.EmailID=N'testuser' AND C.CharacterName=N'Rc627Compat';
            IF @CharacterID IS NOT NULL AND NOT EXISTS (
                SELECT 1 FROM dbo.RC627_CharacterWarehouse WITH (UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID
            )
            BEGIN
                EXEC @InventoryIDX=GlobalAccount.dbo.SEQ_NEXTVAL @SEQ_NAME=N'SEQ_INVENTORY_ID';
                IF @InventoryIDX IS NULL OR @InventoryIDX <= 0
                    THROW 50034, 'The database did not allocate a warehouse inventory ID.', 1;
                INSERT dbo.RC627_CharacterWarehouse (CharacterID,InventoryIDX) VALUES (@CharacterID,@InventoryIDX);
            END;
        """)
        summary = verify(sql)
        db.commit()
        (folder / "selection-db-contract.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    except BaseException:
        db.rollback()
        raise
    finally:
        db.close()


if __name__ == "__main__":
    main()
