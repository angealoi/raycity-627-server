"""Install and verify the RaceAgent class-race result writer in the local shard."""

import csv
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import re
from xml.etree import ElementTree

RUN = Path(__file__).resolve().parent
PROCEDURE = "SetClassRaceResult"
TABLE = "RC_ClassRaceResult"


def native_params():
    catalog = RUN.parent / "580server2/catalogs/db-procedures.csv"
    with catalog.open(encoding="utf-8-sig", newline="") as source:
        wrapper, = [row for row in csv.reader(source) if row[:2] == ["RaceAgent", PROCEDURE]]
    types = {"IntIn": "int", "TinyintIn": "tinyint", "BigintIn": "bigint"}
    return [(name, types[bind], False) for name, bind in (
        field.split(":", 1) for field in wrapper[5].split(" | ")
    )]


def verify(cursor, login):
    expected = native_params()
    rows = cursor.execute("""
        SELECT p.name, TYPE_NAME(p.user_type_id), p.is_output
        FROM sys.parameters AS p
        WHERE p.object_id = OBJECT_ID(N'dbo.SetClassRaceResult', N'P')
        ORDER BY p.parameter_id
    """).fetchall()
    if list(map(tuple, rows)) != expected:
        raise RuntimeError("Installed input signature differs from the RaceAgent wrapper")
    character = cursor.execute("SELECT TOP (1) CharacterID FROM dbo.RC_CharacterInfo ORDER BY CharacterID").fetchval()
    if character is None:
        raise RuntimeError("Expected at least one local character")
    columns = ",".join("[" + name.removeprefix("@") + "]" for name, _, _ in expected)
    bindings = ", ".join(f"{name}=?" for name, _, _ in expected)
    fixtures = [
        (character, 45, 4294967313, 5, 11, 10, 21, 20, 31, 30, 41, 40, 101, 102, 103, 104, 105),
        (character, 1, 0, 5, 1, 0, 2, 0, 3, 0, 4, 0, 0, 0, 0, 0, 0),
    ]
    previous = cursor.execute(f"SELECT ISNULL(MAX(ResultIDX),0) FROM dbo.{TABLE}").fetchval()
    query = f"SELECT {columns} FROM dbo.{TABLE} WHERE ResultIDX > ? AND CharacterID = ? ORDER BY ResultIDX"
    cursor.execute("SAVE TRANSACTION verify_class_result")
    try:
        cursor.execute("EXECUTE AS LOGIN = '" + login.replace("'", "''") + "'")
        try:
            for values in fixtures:
                cursor.execute(f"EXEC dbo.{PROCEDURE} {bindings}", values)
                if cursor.description is not None or cursor.nextset():
                    raise RuntimeError("The write unexpectedly returned a result set")
        finally:
            cursor.execute("REVERT")
        if list(map(tuple, cursor.execute(query, previous, character).fetchall())) != fixtures:
            raise RuntimeError("A class-race result did not round-trip")
    finally:
        cursor.execute("ROLLBACK TRANSACTION verify_class_result")
    if cursor.execute(query, previous, character).fetchone() is not None:
        raise RuntimeError("The verification rows were not rolled back")
    return {
        "native_parameter_contract": True,
        "server_sql_login": login,
        "result_set_count": 0,
        "saved_and_read_back": len(fixtures),
        "large_and_zero_car_index": True,
        "repeated_round_preserved": True,
        "fixtures_rolled_back": True,
        "client_match_finished": False,
        "client_reward_verified": False,
    }


def main():
    config = ElementTree.parse(RUN / "server/CenterServer/config.xml").getroot()
    shard, = config.iter("gameDb")
    database, login = shard.attrib["dbName"], shard.attrib["account"]
    if database != "GameDB00":
        raise RuntimeError("Expected the single restored local game shard")
    table, procedure = re.split(r"^GO\s*$", (RUN / "class-race627.sql").read_text(encoding="utf-8-sig"), flags=re.M)
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        if cursor.execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
            raise RuntimeError("Expected isolated LocalDB")
        cursor.execute("USE GameDB00")
        try:
            prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.SetClassRaceResult', N'P'))").fetchval()
            if prior is not None and prior.strip() != procedure.strip():
                raise RuntimeError("An independent SetClassRaceResult implementation already exists")
            cursor.execute(table)
            if prior is None:
                cursor.execute(procedure)
            evidence = {"database": database, "procedure": PROCEDURE, "table": TABLE, **verify(cursor, login)}
            connection.commit()
        except Exception:
            connection.rollback()
            raise
    output = RUN / "kr-db-recovery-class-race"
    output.mkdir(exist_ok=True)
    (output / "class-race-writer-verification.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(evidence, indent=2))


if __name__ == "__main__":
    main()
