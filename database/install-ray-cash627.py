"""Install ray-cash627.sql: RAY_CashBalance / RAY_CashLog (new tables, schema additions S4 / S5 approved 2026-11-25),
the RAY_* procedures rc627gs.dll calls through its own ODBC connection (cash balance, PlayAlone item grant) and the two
procedures the 580 GameServer.exe itself calls for a KR cash purchase (NW_BuyCashItem, NW_BuyCashCar).

Default is a dry run: the file is split into batches, every batch is PARSED by the server (SET PARSEONLY ON: nothing is
executed or created), the procedure headers are compared with the calls (CALLS below: the DLL's calls as in
native627\\src\\gs\\h_cash.cpp / h_playalone.cpp, the server's two as in analysis-v2 contracts-part3.md 269 / 271) and
the state of the objects in the database is reported. Nothing is written.

Installing needs --apply --servers-stopped (LocalDB is shared with the game servers). One transaction:
  1. the installed definition of every procedure that already exists is saved to
     verify-20261125/pre-install-defs-cash/<db>.<procedure>.sql (first install: there is none);
  2. dbo.BuyItem and dbo.BuyCar must exist with the parameter counts the NW_ procedures pass (14 / 65);
  3. tables are created when missing (an existing table must have exactly the expected columns, else the install stops);
  4. procedures are created (or ALTERed when they exist) and their parameters are compared with CALLS;
  5. the database's SQL login (center server config.xml) runs the fixture checks inside a savepoint that is rolled back:
     the fixtures use an account id below zero that cannot exist; the purchase procedures are only run against a racer
     that does not exist (refusal paths). A real purchase is a live check;
  6. commit. Any error rolls everything back, including the new tables.
Evidence: kr-db-recovery-batches/ray-cash.json. Shared helpers: install-recovery-contract-fixes627b.py.
The --apply path was first run 2026-11-25 (see verify-20261125/sql-install.md).
"""

import argparse
from importlib import import_module
import json
from pathlib import Path
import re
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "ray-cash627.sql"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-cash"
EVIDENCE = "ray-cash.json"

ITEM_BUNDLE = [("CarInventoryIDX", "int"), ("InventoryCellNo", "tinyint"), ("MaxStackCnt", "tinyint"),
               ("Amount", "tinyint"), ("ItemID", "int"), ("Bonding", "tinyint"), ("Endurance", "smallint"),
               ("Duration", "smallint"), ("ItemOption1", "int"), ("ItemOption2", "int"), ("ItemOption3", "int")]
NW_HEAD = [("@CharacterID", "int", False), ("@CharacterLevel", "smallint", False), ("@NWTID", "nvarchar", False),
           ("@NWSaleID", "int", False), ("@NWCashBalance", "int", False), ("@StockID", "int", False),
           ("@Price", "int", False)]
CAR_PARTS = ["FrontBumper", "RearBumper", "MainSpoiler", "Lamp", "Skirt", "Roof", "HeadLight", "Grill", "RearLight",
             "Hood", "DoorOpen", "Engine", "Gear", "Booster", "Steer", "Tire", "Brake", "Plate", "Glass", "Wheel"]
CAR_EXTRA = ["Decal{}_0", "Decal{}_1", "Decal{}_2", "Decal{}_3", "Paint{}_0", "Paint{}_1", "Paint{}_2"]


def _car_columns(kind):
    return [(f"@{part}{kind}", "int", False) for part in CAR_PARTS] + \
           [("@" + extra.format(kind), "int", False) for extra in CAR_EXTRA]


# name -> [(parameter, type, is_output)] in the order the caller binds them (after the return value)
CALLS = {
    "RAY_GetCashBalance": [("@AccountID", "int", False), ("@DayKey", "int", False), ("@Balance", "int", True),
                           ("@Granted", "int", True)],
    "RAY_AddCash": [("@AccountID", "int", False), ("@Amount", "int", False), ("@Reason", "tinyint", False),
                    ("@CharacterID", "int", False), ("@Balance", "int", True)],
    "RAY_SpendCash": [("@CharacterID", "int", False), ("@Amount", "int", False), ("@NWTID", "nvarchar", False),
                      ("@StockID", "int", False), ("@Balance", "int", True), ("@Result", "tinyint", True)],
    "RAY_GiveItem": [("@CharacterID", "int", False), ("@CarInventoryIDX", "int", False),
                     ("@InventoryCellNo", "int", False), ("@ItemID", "int", False), ("@Result", "int", True)],
    # contracts-part3.md 269: 63 parameters
    "NW_BuyCashItem": NW_HEAD + [(f"@_{n:02d}_{field}", kind, False) for n in range(1, 6) for field, kind in ITEM_BUNDLE]
                      + [("@Result", "tinyint", True)],
    # contracts-part3.md 271: 70 parameters
    "NW_BuyCashCar": NW_HEAD + [("@CarID", "smallint", False), ("@CarName", "nvarchar", False),
                                ("@CarLevel", "smallint", False), ("@CarExp", "int", False)]
                     + _car_columns("ID") + _car_columns("Endurance")
                     + [("@CarInventorySize", "tinyint", False), ("@CarFuelQuantity", "real", False),
                        ("@CharacterMoney", "int", True), ("@CarIDX", "int", True), ("@Result", "tinyint", True)],
}
assert len(CALLS["NW_BuyCashItem"]) == 63 and len(CALLS["NW_BuyCashCar"]) == 70
TABLES = {
    "RAY_CashBalance": [("AccountID", "int"), ("Balance", "int"), ("LastDailyKey", "int")],
    "RAY_CashLog": [("LogIDX", "bigint"), ("AccountID", "int"), ("CharacterID", "int"), ("Amount", "int"),
                    ("NWTID", "nvarchar"), ("StockID", "int"), ("LoggedAt", "smalldatetime")],
}
NEEDS = {"BuyItem": 14, "BuyCar": 65}   # procedures the new ones call, with their parameter counts
FIXTURE_ACCOUNT = -627026               # no account or racer has an id below zero; every fixture row is rolled back
FIXTURE_RACER = -627026


def table_name(batch):
    found = re.search(r"CREATE\s+TABLE\s+dbo\.(\w+)", batch, re.I)
    return found.group(1) if found else None


def header_problems(batch):
    name = base.procedure_name(batch)
    if name not in CALLS:
        return [f"{name}: nothing calls this procedure"]
    declared = [(p[0], p[1].lower(), p[3]) for p in base.declared_params(batch)]
    wanted = [(p[0].lower(), p[1], p[2]) for p in CALLS[name]]
    # the 580 server binds by position; names are compared without case (BuyCar spells @CarID, the contract @CarId)
    declared = [(p[0].lower(), p[1], p[2]) for p in declared]
    return [] if declared == wanted else [f"{name}: declared {declared} != called {wanted}"]


def table_columns(cursor, name):
    return [(r[0], r[1]) for r in cursor.execute(
        "SELECT c.name, TYPE_NAME(c.system_type_id) FROM sys.columns AS c WHERE c.object_id = OBJECT_ID(?, 'U') "
        "ORDER BY c.column_id", "dbo." + name).fetchall()]


def parameter_count(cursor, name):
    return cursor.execute("SELECT COUNT(*) FROM sys.parameters WHERE object_id = OBJECT_ID(?, 'P') AND parameter_id > 0",
                          "dbo." + name).fetchval()


def split(batches):
    tables = [(table_name(b), b) for b in batches if table_name(b)]
    procedures = [(base.procedure_name(b), b) for b in batches if not table_name(b)]
    if [n for n, _ in tables] != list(TABLES) or sorted(n for n, _ in procedures) != sorted(CALLS):
        raise RuntimeError("ray-cash627.sql does not hold exactly the expected tables and procedures")
    return tables, procedures


def dry_run():
    problems, report = [], {}
    batches = base.sections(SQL)
    for database, items in batches.items():
        tables, procedures = split(items)
        for name, batch in procedures:
            issues = header_problems(batch)
            report[f"{database}.{name}"] = {"header": issues or "matches the caller"}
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
            for name, count in NEEDS.items():
                have = parameter_count(cursor, name)
                report[f"{database}.{name} (needed)"] = f"{have} parameters"
                if have != count:
                    problems.append(f"{database}.dbo.{name}: {have} parameters, the new procedures pass {count}")
            has_account = cursor.execute("SELECT COL_LENGTH('dbo.RC_CharacterInfo', 'AccountID')").fetchval()
            report[f"{database}.RC_CharacterInfo.AccountID (needed)"] = "present" if has_account else "MISSING"
            if not has_account:
                problems.append(f"{database}.dbo.RC_CharacterInfo has no AccountID column")
            report[f"{database} login"] = base.sql_login(database)
            connection.close()
    except Exception as error:  # the instance may be off; the header checks above stand on their own
        report["server"] = f"parse and catalog checks skipped: {error}"
        problems.append(f"server checks skipped: {error}")
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return problems


def verify(cursor):
    f = base.Fixture(cursor)
    who = FIXTURE_ACCOUNT
    f.need(f.one("SELECT COUNT(*) FROM dbo.RAY_CashBalance WHERE AccountID = ?", who) == 0, "a fixture balance exists")
    f.need(f.call("RAY_GetCashBalance", [who, 0, None, None])[:2] == (0, [0, 0]), "first read without a day: 0, nothing granted")
    f.need(f.call("RAY_GetCashBalance", [who, 20261125, None, None])[:2] == (0, [500, 500]), "first read of a day grants 500")
    f.need(f.call("RAY_GetCashBalance", [who, 20261125, None, None])[:2] == (0, [500, 0]), "second read of the day grants nothing")
    f.need(f.call("RAY_GetCashBalance", [who, 20261124, None, None])[:2] == (0, [500, 0]), "an earlier day grants nothing")
    f.need(f.call("RAY_GetCashBalance", [who, 20261126, None, None])[:2] == (0, [1000, 500]), "next day grants again")
    f.need(f.call("RAY_AddCash", [who, 300, 2, FIXTURE_RACER, None])[:2] == (0, [1300]), "level-up cash")
    f.need(f.call("RAY_AddCash", [who, -5, 3, FIXTURE_RACER, None])[:2] == (0, [1300]), "a negative amount changes nothing")
    f.need(f.call("RAY_AddCash", [who, 2000000000, 3, FIXTURE_RACER, None])[:2] == (0, [2000000000]), "the balance stops at 2,000,000,000")
    f.need(f.one("SELECT COUNT(*) FROM dbo.RAY_CashLog WHERE AccountID = ?", who) == 4, "two daily grants and two additions are logged")
    # a racer that does not exist: nothing is spent, nothing is granted, RETURN 0
    f.need(f.call("RAY_SpendCash", [FIXTURE_RACER, 10, "RAY000000000001", 1, None, None])[:2] == (0, [0, 1]), "unknown racer cannot spend")
    item = [FIXTURE_RACER, 1, "RAY000000000002", 0, 0, 1, 10] + [0] * 55 + [None]
    f.need(f.call("NW_BuyCashItem", item)[:2] == (0, [1]), "NW_BuyCashItem without cash: result 1 (round 28; the client shows 3 as a level message)")
    car = [FIXTURE_RACER, 1, "RAY000000000003", 0, 0, 1, 10, 1, "fixture", 1, 0] + [0] * 54 + [3, 1.0, None, None, None]
    code, out, _ = f.call("NW_BuyCashCar", car)
    f.need(code == 0 and out[1:] == [0, 3], f"NW_BuyCashCar without cash: {code} {out}")
    f.need(f.call("RAY_GiveItem", [FIXTURE_RACER, 1, 0, 19985, None])[:2] == (0, [2]), "RAY_GiveItem for an unknown racer: 2")
    f.need(f.call("RAY_GiveItem", [FIXTURE_RACER, 1, 0, 0, None])[:2] == (0, [2]), "RAY_GiveItem without an item: 2")
    return {"cash_balance": "daily grant once per day, additions capped, all logged",
            "purchase_refusals": "unknown racer / no cash: NW_BuyCashItem result 1 (NW_BuyCashCar 3), nothing written", "run_as_sql_login": True,
            "fixture_account": who, "real_purchase": "not run here (needs a racer): live check"}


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
            for name, count in NEEDS.items():
                if parameter_count(cursor, name) != count:
                    raise RuntimeError(f"{database}.dbo.{name} is missing or does not take {count} parameters")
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
                live = [(r[0].lower(), r[1], bool(r[2])) for r in cursor.execute(
                    "SELECT p.name, TYPE_NAME(p.system_type_id), p.is_output FROM sys.parameters AS p "
                    "WHERE p.object_id = OBJECT_ID(?, 'P') AND p.parameter_id > 0 ORDER BY p.parameter_id", "dbo." + name).fetchall()]
                wanted = [(p[0].lower(), p[1], p[2]) for p in CALLS[name]]
                if live != wanted:
                    raise RuntimeError(f"{database}.dbo.{name}: installed parameters {live} != {wanted}")
                installed[name] = "created" if prior is None else "altered (prior definition saved)"
            cursor.execute("SAVE TRANSACTION VerifyRayCash")
            cursor.execute("EXECUTE AS LOGIN = '" + base.sql_login(database).replace("'", "''") + "'")
            try:
                verified = verify(cursor)
            finally:
                # a procedure that rolled back the whole transaction (bare ROLLBACK) removes the savepoint and the
                # install with it: report that instead of a misleading "no savepoint" error masking the real one
                try:
                    cursor.execute("REVERT")
                except Exception:
                    pass
                if cursor.execute("SELECT @@TRANCOUNT").fetchval() == 0:
                    raise RuntimeError("the verification ended the install transaction (a bare ROLLBACK inside a procedure?)")
                if cursor.execute("SELECT XACT_STATE()").fetchval() == 1:
                    cursor.execute("ROLLBACK TRANSACTION VerifyRayCash")
            leftovers = {t: cursor.execute(f"SELECT COUNT(*) FROM dbo.{t} WHERE AccountID = ?", FIXTURE_ACCOUNT).fetchval()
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
