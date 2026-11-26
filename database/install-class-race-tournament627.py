"""Restore and check the tournament-point contract in the isolated game shard."""

from contextlib import closing
import hashlib
from importlib import import_module
import json
from pathlib import Path
import re
from xml.etree import ElementTree

RUN = Path(__file__).resolve().parent
OUTPUT = RUN / "kr-db-recovery-class-race"
NULL_DATE_READER = "8f98b4d0f6de369eeb26e1f9e2a3c13da893ad1f30c1126fba93907e5a7a3f77"


def procedure_body(definition):
    return re.sub(r"^(?:ALTER|CREATE) PROCEDURE\s+", "", definition.strip(), count=1, flags=re.I)


def verify(cursor, login, character):
    read = "EXEC dbo.GetClassRaceState @CharacterID=?"
    write = "EXEC dbo.SetClassRaceTournament @CharacterID=?, @TournamentJoin=?, @TournamentWin=?, @TournamentPoint=?"
    current = cursor.execute("""
        SELECT TournamentJoin, TournamentWin, TournamentPoint
        FROM dbo.RC_ClassRaceTournamentState WHERE CharacterID=?
    """, character).fetchone()
    joins, wins, points = tuple(current) if current is not None else (0, 0, 0)
    types = [row[0] for row in cursor.execute("""
        SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(
            OBJECT_ID(N'dbo.GetClassRaceState', N'P'),0)
        ORDER BY column_ordinal
    """)]
    if types != ["int"] * 14 + ["smalldatetime"] * 2:
        raise RuntimeError("The result shape does not match the native GameServer row")
    cursor.execute("SAVE TRANSACTION verify_class_points")
    try:
        cursor.execute("EXECUTE AS LOGIN = '" + login.replace("'", "''") + "'")
        try:
            before = tuple(cursor.execute(read, character).fetchone())
            cursor.execute(write, character, 0, 0, 30)
            increased = tuple(cursor.execute(read, character).fetchone())
            cursor.execute(write, character, 1, 0, -30)
            cursor.execute(write, character, 0, 1, 0)
            spent = tuple(cursor.execute(read, character).fetchone())
        finally:
            cursor.execute("REVERT")
        after = cursor.execute("""
            SELECT TournamentJoin, TournamentWin, TournamentPoint
            FROM dbo.RC_ClassRaceTournamentState WHERE CharacterID=?
        """, character).fetchone()
        if [before[13], increased[13], spent[13]] != [points, points + 30, points]:
            raise RuntimeError("The tournament-point ordinal did not reflect earning and spending")
        if not all(value and value.strftime("%Y%m%d") == "19000101" for value in before[14:]):
            raise RuntimeError("The two native date slots require a valid calendar date")
        if tuple(after) != (joins + 1, wins + 1, points):
            raise RuntimeError("The tournament counters did not round-trip")
    finally:
        cursor.execute("ROLLBACK TRANSACTION verify_class_points")
    return {"sql_login": login, "get_result_shape": types, "earned_points_delta": 30,
            "spent_points_delta": -30, "join_increment": 1, "win_increment": 1,
            "fixtures_rolled_back": True, "confirmed_result_ordinals": [14], "unmapped_date_sentinel": "1900-01-01"}


def main():
    shard, = ElementTree.parse(RUN / "server/CenterServer/config.xml").getroot().iter("gameDb")
    db, login = shard.attrib["dbName"], shard.attrib["account"]
    if db != "GameDB00":
        raise RuntimeError("Expected the single local game shard")
    table, writer, reader = re.split(
        r"^GO\s*$", (RUN / "class-race-tournament627.sql").read_text(encoding="utf-8-sig"), flags=re.M
    )
    baseline_report = RUN / "kr-db-recovery-after-class-writer/procedure-audit.json"
    prior_report = json.loads(baseline_report.read_bytes())
    prior_entry = next(row for row in prior_report["procedures"] if row["procedure"] == "GetClassRaceState")
    baseline, = [row["definition_sha256"] for row in prior_entry["590_backup"] if row["db"] == db]
    audit = import_module("audit-db-recovery")
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        if cursor.execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
            raise RuntimeError("Expected isolated LocalDB")
        cursor.execute("USE GameDB00")
        try:
            prior_writer = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.SetClassRaceTournament', N'P'))").fetchval()
            prior_reader = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetClassRaceState', N'P'))").fetchval()
            if prior_writer is not None and prior_writer.strip() != writer.strip():
                raise RuntimeError("An independent tournament writer already exists")
            if prior_reader is None:
                raise RuntimeError("The baseline GetClassRaceState is missing")
            if procedure_body(prior_reader) != procedure_body(reader):
                digest = hashlib.sha256(prior_reader.encode("utf-8")).hexdigest()
                body = procedure_body(prior_reader)
                body_digest = hashlib.sha256(body.encode("utf-8")).hexdigest()
                if digest != baseline and body_digest != NULL_DATE_READER:
                    raise RuntimeError("GetClassRaceState differs from the audited 590 definition")
                cursor.execute(reader)
            cursor.execute(table)
            if prior_writer is None:
                cursor.execute(writer)
            character = cursor.execute("SELECT TOP (1) CharacterID FROM dbo.RC_CharacterInfo ORDER BY CharacterID").fetchval()
            if character is None:
                raise RuntimeError("Expected a local character")
            evidence = {"database": db, **verify(cursor, login, character)}
            connection.commit()
        except Exception:
            connection.rollback()
            raise
    OUTPUT.mkdir(exist_ok=True)
    (OUTPUT / "class-race-state-sql-verification.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(evidence, indent=2))


if __name__ == "__main__":
    main()
