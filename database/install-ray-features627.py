"""Install ray-features627.sql: RAY_BonusCapsule / RAY_QuestAutoPoint / RAY_PlayEventLog (new tables, schema additions
S1..S3 approved 2026-11-25) and the six RAY_* procedures rc627gs.dll calls through its own ODBC connection.

Default is a dry run: the file is split into batches, every batch is PARSED by the server (SET PARSEONLY ON: nothing is
executed or created), the procedure headers are compared with the calls the DLL makes (CALLS below, the same list as
native627\\src\\gs\\wire_db.h) and the state of the objects in the database is reported. Nothing is written.

Installing needs --apply --servers-stopped (LocalDB is shared with the game servers). Per database, one transaction:
  1. the installed definition of every procedure that already exists is saved to
     verify-20261125/pre-install-defs-ray/<db>.<procedure>.sql (first install: there is none);
  2. tables are created when missing (an existing table must have exactly the expected columns, else the install stops);
  3. procedures are created (or ALTERed when they exist) and their parameters are compared with CALLS;
  4. the database's SQL login (center server config.xml) runs the fixture checks inside a savepoint that is rolled back:
     the fixtures use racer ids below zero that cannot exist, so no real racer row is read or written;
  5. commit. Any error rolls everything back, including the new tables.
Evidence: kr-db-recovery-batches/ray-features.json. Shared helpers: install-recovery-contract-fixes627b.py.
"""

import argparse
from importlib import import_module
import json
from pathlib import Path
import re
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "ray-features627.sql"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-ray"
EVIDENCE = "ray-features.json"

# name -> [(parameter, type, is_output)] in the order the DLL binds them (after the return value)
CALLS = {
    "RAY_GetBonusCapsule": [("@CharacterID", "int", False), ("@Points", "tinyint", True),
                            ("@EarnedToday", "tinyint", True), ("@DayKey", "int", True)],
    "RAY_SetBonusCapsule": [("@CharacterID", "int", False), ("@Points", "tinyint", False),
                            ("@EarnedToday", "tinyint", False), ("@DayKey", "int", False)],
    "RAY_GetQuestAutoPoint": [("@CharacterID", "int", False), ("@Point", "int", True)],
    "RAY_AddQuestAutoPoint": [("@CharacterID", "int", False), ("@Delta", "int", False), ("@Point", "int", True),
                              ("@Result", "tinyint", True)],
    "RAY_GetPlayEventLog": [("@CharacterID", "int", False)],
    "RAY_AddPlayEventLog": [("@CharacterID", "int", False), ("@EventID", "int", False), ("@Value", "int", True)],
}
TABLES = {
    "RAY_BonusCapsule": [("CharacterID", "int"), ("Points", "tinyint"), ("EarnedToday", "tinyint"), ("DayKey", "int"),
                         ("UpdatedAt", "smalldatetime")],
    "RAY_QuestAutoPoint": [("CharacterID", "int"), ("Point", "int")],
    "RAY_PlayEventLog": [("CharacterID", "int"), ("EventID", "int"), ("Value", "int")],
}
RESULT_COLUMNS = {"RAY_GetPlayEventLog": ["int", "int"]}
FIXTURE_RACER = -627004   # no racer has an id below zero; every fixture row is rolled back anyway


def table_name(batch):
    found = re.search(r"CREATE\s+TABLE\s+dbo\.(\w+)", batch, re.I)
    return found.group(1) if found else None


def header_problems(batch):
    name = base.procedure_name(batch)
    if name not in CALLS:
        return [f"{name}: the DLL does not call this procedure"]
    declared = [(p[0], p[1], p[3]) for p in base.declared_params(batch)]
    return [] if declared == CALLS[name] else [f"{name}: declared {declared} != called {CALLS[name]}"]


def table_columns(cursor, name):
    return [(r[0], r[1]) for r in cursor.execute(
        "SELECT c.name, TYPE_NAME(c.system_type_id) FROM sys.columns AS c WHERE c.object_id = OBJECT_ID(?, 'U') "
        "ORDER BY c.column_id", "dbo." + name).fetchall()]


def split(batches):
    tables = [(table_name(b), b) for b in batches if table_name(b)]
    procedures = [(base.procedure_name(b), b) for b in batches if not table_name(b)]
    if [n for n, _ in tables] != list(TABLES) or sorted(n for n, _ in procedures) != sorted(CALLS):
        raise RuntimeError("ray-features627.sql does not hold exactly the expected tables and procedures")
    return tables, procedures


def dry_run():
    problems, report = [], {}
    batches = base.sections(SQL)
    for database, items in batches.items():
        tables, procedures = split(items)
        for name, batch in procedures:
            issues = header_problems(batch)
            report[f"{database}.{name}"] = {"header": issues or "matches the DLL's call"}
            problems += issues
        for name, _ in tables:
            report[f"{database}.{name}"] = {}
    try:
        for database, items in batches.items():
            connection = base.connect(database, autocommit=True)
            cursor = connection.cursor()
            try:
                cursor.execute("SET PARSEONLY ON")
                for batch in items:
                    key = f"{database}.{table_name(batch) or base.procedure_name(batch)}"
                    try:
                        cursor.execute(batch)
                        report[key]["parse"] = "ok"
                    except Exception as error:
                        report[key]["parse"] = str(error)[-300:]
                        problems.append(f"{key}: parse error {error}")
            finally:
                cursor.execute("SET PARSEONLY OFF")
            for name, expected in TABLES.items():
                have = table_columns(cursor, name)
                state = "missing (will be created)" if not have else "present" if have == expected else f"DIFFERENT {have}"
                report[f"{database}.{name}"]["installed"] = state
                if have and have != expected:
                    problems.append(f"{database}.{name}: an unexpected table of that name exists")
            for name in CALLS:
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                report[f"{database}.{name}"]["installed"] = "missing (will be created)" if prior is None else "present (will be altered)"
            report[f"{database} login"] = base.sql_login(database)
            connection.close()
    except Exception as error:  # the instance may be off; the header checks above stand on their own
        report["server"] = f"parse and catalog checks skipped: {error}"
        problems.append(f"server checks skipped: {error}")
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return problems


def verify(cursor):
    f = base.Fixture(cursor)
    who = FIXTURE_RACER
    for table in TABLES:
        f.need(f.one(f"SELECT COUNT(*) FROM dbo.{table} WHERE CharacterID = ?", who) == 0, f"{table} holds a fixture row")
    today = f.one("SELECT CONVERT(int, CONVERT(char(8), DATEADD(hour, -4, GETDATE()), 112))")

    # ---- bonus capsule ----
    code, out, _ = f.call("RAY_GetBonusCapsule", [who, None, None, None])
    f.need((code, out) == (0, [0, 0, today]), f"RAY_GetBonusCapsule without a row: {code} {out}")
    f.need(f.one("SELECT COUNT(*) FROM dbo.RAY_BonusCapsule WHERE CharacterID = ?", who) == 0, "A read created a row")
    f.need(f.call("RAY_SetBonusCapsule", [who, 7, 3, 20261124])[0] == 0, "RAY_SetBonusCapsule insert")
    f.need(f.call("RAY_GetBonusCapsule", [who, None, None, None])[:2] == (0, [7, 3, 20261124]), "bonus capsule round trip")
    f.call("RAY_SetBonusCapsule", [who, 50, 10, 20261125])
    f.need(f.call("RAY_GetBonusCapsule", [who, None, None, None])[1] == [50, 10, 20261125]
           and f.one("SELECT COUNT(*) FROM dbo.RAY_BonusCapsule WHERE CharacterID = ?", who) == 1, "bonus capsule update")

    # ---- quest auto-complete points ----
    f.need(f.call("RAY_GetQuestAutoPoint", [who, None])[:2] == (0, [0]), "RAY_GetQuestAutoPoint without a row")
    f.need(f.call("RAY_AddQuestAutoPoint", [who, -1, None, None])[:2] == (0, [0, 1]), "spending without a balance must refuse")
    f.need(f.one("SELECT COUNT(*) FROM dbo.RAY_QuestAutoPoint WHERE CharacterID = ?", who) == 0, "A refusal created a row")
    f.need(f.call("RAY_AddQuestAutoPoint", [who, 5, None, None])[:2] == (0, [5, 0]), "charge 5")
    f.need(f.call("RAY_AddQuestAutoPoint", [who, -1, None, None])[:2] == (0, [4, 0]), "spend 1")
    f.need(f.call("RAY_AddQuestAutoPoint", [who, -5, None, None])[:2] == (0, [4, 1]), "overspending must refuse and keep 4")
    f.need(f.call("RAY_AddQuestAutoPoint", [who, 20000, None, None])[:2] == (0, [9999, 0]), "the balance is cut at 9999")
    f.need(f.call("RAY_GetQuestAutoPoint", [who, None])[:2] == (0, [9999]), "balance read back")

    # ---- play event log ----
    code, out, sets = f.call("RAY_GetPlayEventLog", [who])
    f.need(code == 0 and sets == [[]], f"RAY_GetPlayEventLog without rows: {code} {sets}")
    f.need(f.call("RAY_AddPlayEventLog", [who, 1, None])[:2] == (0, [1]), "first play event")
    f.need(f.call("RAY_AddPlayEventLog", [who, 1, None])[:2] == (0, [2]), "second play event")
    f.need(f.call("RAY_AddPlayEventLog", [who, 9, None])[:2] == (0, [1]), "another event id")
    f.need(f.call("RAY_GetPlayEventLog", [who])[2] == [[(1, 2), (9, 1)]], "play event log rows")
    shape = [r[0] for r in f.rows(
        "SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID('dbo.RAY_GetPlayEventLog','P'),0) "
        "WHERE is_hidden = 0 ORDER BY column_ordinal")]
    f.need(shape == RESULT_COLUMNS["RAY_GetPlayEventLog"], f"RAY_GetPlayEventLog columns: {shape}")
    return {"bonus_capsule": "missing row reads 0/0/today, upsert round trip", "quest_auto_point": "refusal keeps balance, cut at 9999",
            "play_event_log": "value counts up per event, rows ordered by EventID", "run_as_sql_login": True,
            "fixture_racer": who}


def apply(only=None):
    base.OUTPUT.mkdir(exist_ok=True)
    BACKUP.mkdir(parents=True, exist_ok=True)
    results = {}
    for database, items in base.sections(SQL).items():
        if only and database != only:
            continue
        tables, procedures = split(items)
        for _, batch in procedures:
            problems = header_problems(batch)
            if problems:
                raise RuntimeError(str(problems))
        connection = base.connect(database)
        cursor = connection.cursor()
        try:
            created, installed = [], {}
            for name, batch in tables:
                have = table_columns(cursor, name)
                if have and have != TABLES[name]:
                    raise RuntimeError(f"{database}.dbo.{name} exists with other columns: {have}")
                if not have:
                    cursor.execute(batch)
                    created.append(name)
                if table_columns(cursor, name) != TABLES[name]:
                    raise RuntimeError(f"{database}.dbo.{name} was not created as expected")
            for name, batch in procedures:
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                if prior is not None:
                    (BACKUP / f"{database}.{name}.sql").write_bytes(prior.encode("utf-8"))
                    batch = re.sub(r"^(\s*)CREATE(\s+PROCEDURE)", r"\1ALTER\2", batch, count=1, flags=re.I | re.M)
                cursor.execute(batch)
                live = [(r[0], r[1], bool(r[2])) for r in cursor.execute(
                    "SELECT p.name, TYPE_NAME(p.system_type_id), p.is_output FROM sys.parameters AS p "
                    "WHERE p.object_id = OBJECT_ID(?, 'P') AND p.parameter_id > 0 ORDER BY p.parameter_id", "dbo." + name).fetchall()]
                if live != CALLS[name]:
                    raise RuntimeError(f"{database}.dbo.{name}: installed parameters {live} != {CALLS[name]}")
                installed[name] = "created" if prior is None else "altered (prior definition saved)"
            cursor.execute("SAVE TRANSACTION VerifyRay")
            cursor.execute("EXECUTE AS LOGIN = '" + base.sql_login(database).replace("'", "''") + "'")
            try:
                verified = verify(cursor)
            finally:
                cursor.execute("REVERT")
                cursor.execute("ROLLBACK TRANSACTION VerifyRay")
            leftovers = {t: cursor.execute(f"SELECT COUNT(*) FROM dbo.{t} WHERE CharacterID = ?", FIXTURE_RACER).fetchval()
                         for t in TABLES}
            if any(leftovers.values()):
                raise RuntimeError(f"Fixture rows remain: {leftovers}")
            sys.path.insert(0, str(RUN))
            from wave3_common import assert_no_lob_result_columns
            assert_no_lob_result_columns(cursor)  # post-install: no MAX/LOB result column (server row buffer)
            connection.commit()
        except Exception:
            connection.rollback()
            raise
        finally:
            connection.close()
        results[database] = {"tables_created": created, "procedures": installed, "sql_behavior": verified,
                             "fixtures_rolled_back": True, "client_checks": "untested"}
        print(f"{database}: {len(created)} tables created, {len(installed)} procedures installed and verified")
    (base.OUTPUT / EVIDENCE).write_text(json.dumps(results, indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    return results


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true", help="install (default: dry run)")
    parser.add_argument("--servers-stopped", action="store_true", help="confirm that the game servers are down")
    parser.add_argument("--database")
    args = parser.parse_args(argv)
    if not args.apply:
        problems = dry_run()
        for problem in problems:
            print("PROBLEM", problem, file=sys.stderr)
        return 1 if problems else 0
    if not args.servers_stopped:
        parser.error("--apply needs --servers-stopped: the LocalDB instance is shared with the running game servers")
    apply(args.database)
    return 0


if __name__ == "__main__":
    sys.exit(main())
