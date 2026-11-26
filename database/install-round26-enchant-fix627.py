"""Round 26 car enchant fix (2026-11-26; specs-20261125/round26-car-enchant.md).  SQL: round26-enchant-fix627.sql.

  GameDB00  table      RC_Enchant      BtOverRPM / BtPower int -> real (default 0 kept), unique index UX_RC_Enchant_CarIDX
  GameDB00  procedures SetCarEnchant (money untouched, upsert on CarIDX, no result set, RETURN 1 on error), GetCarEnchant (same condition, RETURN 0),
                       SetCharacterMoney (MoneyType 15: a spend the balance cannot cover is refused, RETURN 1)        (CREATE OR ALTER)

    python install-round26-enchant-fix627.py            # READ-ONLY (same as --dry-run): current state, duplicate check, parse-only syntax check
    python install-round26-enchant-fix627.py --apply    # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-round26-enchant-<stamp>/  (old procedure definitions, RC_Enchant definition and rows, undo.sql).
--apply then self-tests inside a SAVEPOINT that is rolled back (a fake racer made with AddCharacter) and commits only if everything passes.
The procedures are read per call; no GameServer restart is needed.  Do not install while the servers run.
"""
import argparse
import csv
import datetime
import decimal
import re
import subprocess
import uuid
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "round26-enchant-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = (("GameDB00", "SetCarEnchant"), ("GameDB00", "GetCarEnchant"), ("GameDB00", "SetCharacterMoney"))
REAL_COLS = ("BtOverRPM", "BtPower")
INDEX = "UX_RC_Enchant_CarIDX"
SNAPSHOT = ("SELECT (SELECT COUNT(*) FROM dbo.RC_Enchant), (SELECT CHECKSUM_AGG(CHECKSUM(CarIDX, EnchantLevel, RedRPM, MaxRPM, BtOverRPM, BtPower, TireMu, Special, StPower, Torque, CharacterID)) FROM dbo.RC_Enchant), "
            "(SELECT COUNT(*) FROM dbo.RC_CarInfo), (SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT SUM(CONVERT(bigint, CharacterMoney)) FROM dbo.RC_CharacterInfo)")


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDB00;Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
    conn.timeout = 300
    return conn


def split_file():
    """[(batch text, is_use)]"""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
    return out


def parse_check(cur, parts):
    cur.execute("SET PARSEONLY ON")
    try:
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def run(cur, sql, *args):
    cur.execute(sql, *args)
    sets = []
    while True:
        if cur.description is not None:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def old_definition(cur, db, name):
    return cur.execute(f"SELECT m.definition FROM {db}.sys.sql_modules AS m JOIN {db}.sys.objects AS o ON o.object_id = m.object_id "
                       "WHERE o.name = ? AND o.schema_id = SCHEMA_ID('dbo')", name).fetchval()


def signatures(cur):
    out = {}
    for db, name in PROCS:
        out[name] = [tuple(r) for r in cur.execute(
            f"SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM {db}.sys.parameters AS p JOIN {db}.sys.types AS t ON t.user_type_id = p.user_type_id "
            f"WHERE p.object_id = OBJECT_ID('{db}.dbo.{name}') ORDER BY p.parameter_id").fetchall()]
    return out


def table_state(cur):
    cols = [tuple(r) for r in cur.execute("SELECT k.name, t.name FROM sys.columns AS k JOIN sys.types AS t ON t.user_type_id = k.user_type_id "
                                          "WHERE k.object_id = OBJECT_ID('dbo.RC_Enchant') ORDER BY k.column_id").fetchall()]
    defaults = [tuple(r) for r in cur.execute("SELECT k.name, d.name, d.definition FROM sys.default_constraints AS d JOIN sys.columns AS k "
                                              "ON k.object_id = d.parent_object_id AND k.column_id = d.parent_column_id WHERE d.parent_object_id = OBJECT_ID('dbo.RC_Enchant') ORDER BY k.column_id").fetchall()]
    index = cur.execute("SELECT COUNT(*) FROM sys.indexes WHERE object_id = OBJECT_ID('dbo.RC_Enchant') AND name = ?", INDEX).fetchval()
    dup = cur.execute("SELECT COUNT(*) FROM (SELECT CarIDX FROM dbo.RC_Enchant GROUP BY CarIDX HAVING COUNT(*) > 1) AS x").fetchval()
    null_car = cur.execute("SELECT COUNT(*) FROM dbo.RC_Enchant WHERE CarIDX IS NULL").fetchval()
    rows = cur.execute("SELECT COUNT(*) FROM dbo.RC_Enchant").fetchval()
    return cols, defaults, index, dup, null_car, rows


def write_csv(path, cols, rows):
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows(rows)


INT_TYPES = ("int", "bigint", "smallint", "tinyint", "bit")


def call(cur, db, name, **over):
    """EXEC db.dbo.name with every parameter by name; returns (result sets, {output name: value}, return code)."""
    params = [tuple(r) for r in cur.execute(
        f"SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM {db}.sys.parameters AS p JOIN {db}.sys.types AS t ON t.user_type_id = p.user_type_id "
        f"WHERE p.object_id = OBJECT_ID('{db}.dbo.{name}') ORDER BY p.parameter_id").fetchall()]
    decl, args, values, outs = ["@rc int"], [], [], []
    for pname, tname, maxlen, prec, scale, is_out in params:
        key = pname[1:]
        if is_out:
            if tname in ("nvarchar", "varchar"):
                t = f"{tname}({'max' if maxlen == -1 else (maxlen // 2 if tname == 'nvarchar' else maxlen)})"
            elif tname in ("decimal", "numeric"):
                t = f"decimal({prec},{scale})"
            else:
                t = tname
            decl.append(f"@o_{key} {t}")
            args.append(f"{pname} = @o_{key} OUTPUT")
            outs.append(key)
            continue
        if key in over:
            v = over.pop(key)
        elif tname in INT_TYPES + ("real", "float", "decimal"):
            v = 0
        elif tname in ("nvarchar", "varchar"):
            v = ""
        elif tname in ("smalldatetime", "datetime"):
            v = datetime.datetime(2079, 6, 6)
        else:
            raise RuntimeError(f"call {name}: no neutral value for {pname} {tname}")
        args.append(f"{pname} = ?")
        values.append(v)
    if over:
        raise RuntimeError(f"call {name}: unknown parameters {sorted(over)}")
    stmt = "SET NOCOUNT ON; DECLARE " + ", ".join(decl) + f"; EXEC @rc = {db}.dbo.{name} " + ", ".join(args) + "; SELECT @rc" + "".join(f", @o_{k}" for k in outs)
    sets = run(cur, stmt, *values)
    last = sets[-1][0]
    return sets[:-1], dict(zip(outs, last[1:])), last[0]


def self_test(cur):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *args):
        return cur.execute(sql, *args).fetchval()

    def row(sql, *args):
        r = cur.execute(sql, *args).fetchone()
        return tuple(r) if r is not None else None

    cur.execute("USE [GameDB00]")
    acct = val("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    if acct is None:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racer on")
    tag = uuid.uuid4().hex[:8]
    _, o, rc = call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName="R26" + tag, CarName="R26c" + tag, CarId=803, InventorySize=30,
                    CarInventorySize=3, CarFuelQuantity=100.0)
    char = o["CharacterID"]
    need("AddCharacter: a racer", char > 0, True)
    car = val("SELECT CarIDX FROM dbo.RC_CarInfo WHERE CharacterID = ?", char)
    need("the fake racer has a car", car is not None, True)
    cur.execute("DELETE FROM dbo.RC_Enchant WHERE CarIDX = ?", car)      # the interesting case: a car without an RC_Enchant row
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 1000000 WHERE CharacterID = ?", char)
    money = lambda: val("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", char)

    # 0  the table
    need("RC_Enchant: BtOverRPM and BtPower are real, unique index on CarIDX there",
         (sorted(r[0] for r in cur.execute("SELECT k.name FROM sys.columns AS k JOIN sys.types AS t ON t.user_type_id = k.user_type_id WHERE k.object_id = OBJECT_ID('dbo.RC_Enchant') AND t.name = 'real'").fetchall()),
          val("SELECT COUNT(*) FROM sys.indexes WHERE object_id = OBJECT_ID('dbo.RC_Enchant') AND name = ? AND is_unique = 1", INDEX)), (["BtOverRPM", "BtPower"], 1))

    def enchant(cidx, level, over=0.7, power=1.85, cost=64000):
        return call(cur, "GameDB00", "SetCarEnchant", CharacterID=char, CharacterLevel=50, CarID=803, CarIDX=cidx, EnchantCharacterMoney=cost,
                    CarEnchantLevel=level, CarRedRPM=9, CarMaxRPM=8, CarBtOverRPM=over, CarBtPower=power, CarTireMu=0.0065, CarSpecial=0.0, CarStPower=0.0066, CarTorque=6,
                    OldCarEnchantLevel=1)

    # 1  a car without a row: the first enchant makes it, the money is untouched, there is no result set, fractions survive
    sets, o, rc = enchant(car, 2)
    need("SetCarEnchant on a car without a row: no result set, RETURN 0, @Result 0", (len(sets), rc, o["Result"]), (0, 0, 0))
    need("  one row now, level 2, RedRPM 9, MaxRPM 8, Torque 6, CharacterID of the racer",
         row("SELECT COUNT(*), MAX(EnchantLevel), MAX(RedRPM), MAX(MaxRPM), MAX(Torque), MAX(CharacterID) FROM dbo.RC_Enchant WHERE CarIDX = ?", car), (1, 2, 9, 8, 6, char))
    need("  BtOverRPM 0.7 and BtPower 1.85 kept as real fractions (not truncated)",
         row("SELECT CASE WHEN BtOverRPM = CONVERT(real, 0.7) AND BtOverRPM <> FLOOR(BtOverRPM) THEN 1 ELSE 0 END, CASE WHEN BtPower = CONVERT(real, 1.85) AND BtPower <> FLOOR(BtPower) THEN 1 ELSE 0 END FROM dbo.RC_Enchant WHERE CarIDX = ?", car), (1, 1))
    need("  the racer's money is not changed by the procedure (EnchantCharacterMoney 64000 is only a log value)", money(), 1000000)

    # 2  second call: UPDATE, still one row
    sets, o, rc = enchant(car, 3, over=0.9, power=2.2, cost=128000)
    need("second SetCarEnchant: RETURN 0, one row at level 3 with BtOverRPM 0.9 and BtPower 2.2 as real, money still untouched",
         (rc, o["Result"], row("SELECT COUNT(*), MAX(EnchantLevel), MAX(CASE WHEN BtPower = CONVERT(real, 2.2) AND BtOverRPM = CONVERT(real, 0.9) THEN 1 ELSE 0 END) FROM dbo.RC_Enchant WHERE CarIDX = ?", car), money()),
         (0, 0, (1, 3, 1), 1000000))

    # 3  GetCarEnchant reads it back, the default when there is no row
    sets, o, rc = call(cur, "GameDB00", "GetCarEnchant", CharacterID=char, CarIDX=car)
    need("GetCarEnchant: no result set, RETURN 0, level 3, RedRPM 9, MaxRPM 8, Torque 6, BtOverRPM 0.9, BtPower 2.2",
         (len(sets), rc, o["CarEnchantLevel"], o["CarRedRPM"], o["CarMaxRPM"], o["CarTorque"], round(o["CarBtOverRPM"], 4), round(o["CarBtPower"], 4)), (0, 0, 3, 9, 8, 6, 0.9, 2.2))
    cur.execute("DELETE FROM dbo.RC_Enchant WHERE CarIDX = ?", car)
    sets, o, rc = call(cur, "GameDB00", "GetCarEnchant", CharacterID=char, CarIDX=car)
    need("GetCarEnchant without a row: RETURN 0, level 1, all zeros", (len(sets), rc, o["CarEnchantLevel"], sum(v for k, v in o.items() if k != "CarEnchantLevel")), (0, 0, 1, 0))

    # 4  a car that is not the racer's / does not exist: RETURN 1, @Result 1, nothing written
    before = val("SELECT COUNT(*) FROM dbo.RC_Enchant")
    sets, o, rc = enchant(-123456, 2)
    need("SetCarEnchant on a car the racer does not have: RETURN 1, @Result 1, no row", (len(sets), rc, o["Result"], val("SELECT COUNT(*) FROM dbo.RC_Enchant") - before), (0, 1, 1, 0))
    other = val("SELECT TOP 1 CarIDX FROM dbo.RC_CarInfo WHERE CharacterID <> ? AND CharacterID IS NOT NULL", char)
    sets, o, rc = enchant(other, 2)
    need("SetCarEnchant on the car of another racer: RETURN 1 and the table is unchanged", (rc, o["Result"], val("SELECT COUNT(*) FROM dbo.RC_Enchant") - before), (1, 1, 0))
    sets, o, rc = enchant(car, 2)
    need("SetCarEnchant works again afterwards (a failed call left nothing open or aborted)", (rc, val("SELECT COUNT(*) FROM dbo.RC_Enchant WHERE CarIDX = ?", car)), (0, 1))

    # 5  the unique index
    try:
        cur.execute("INSERT dbo.RC_Enchant (CarIDX, CharacterID) VALUES (?, ?)", car, char)
        need("the unique index refuses a second row for the same CarIDX", "inserted", "refused")
    except pyodbc.Error:
        result["the unique index refuses a second row for the same CarIDX"] = "refused"

    # 6  SetCharacterMoney
    def pay(kind, amount, cid=None):
        _, o, rc = call(cur, "GameDB00", "SetCharacterMoney", CharacterID=char if cid is None else cid, MoneyType=kind, MoneyAmount=amount)
        return rc, o["RetCharacterMoney"]

    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 50000 WHERE CharacterID = ?", char)
    need("kind 15, -64000 with 50000: refused (RETURN 1), balance returned and unchanged", (pay(15, -64000), money()), ((1, 50000), 50000))
    need("kind 15, -50000 with 50000: allowed down to exactly 0", (pay(15, -50000), money()), ((0, 0), 0))
    need("kind 15, +64000 refund: applied", (pay(15, 64000), money()), ((0, 64000), 64000))
    need("kind 15, -1000: applied (RETURN 0, balance 63000)", (pay(15, -1000), money()), ((0, 63000), 63000))
    need("kind 5, -200000 with 63000: the old 0 clamp, RETURN 0", (pay(5, -200000), money()), ((0, 0), 0))
    need("kind 142, +300: applied", (pay(142, 300), money()), ((0, 300), 300))
    need("kind 15 for a racer that does not exist: RETURN 0 and balance 0 (as before)", pay(15, -5, cid=-987654), (0, 0))
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 2147483000 WHERE CharacterID = ?", char)
    need("kind 3, +1000 near the int limit: capped at 2147483647", (pay(3, 1000), money()), ((0, 2147483647), 2147483647))
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    parts = split_file()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        cur.execute("USE [GameDB00]")
        print("== procedures now:", ", ".join(f"{n}={'yes' if old_definition(cur, db, n) else 'MISSING'}" for db, n in PROCS))
        if not all(old_definition(cur, db, n) for db, n in PROCS):
            raise SystemExit("a procedure to replace is missing")
        cols, defaults, index, dup, null_car, rows = table_state(cur)
        print("== RC_Enchant now: columns", ", ".join(f"{n}:{t}" for n, t in cols))
        print("   defaults:", ", ".join(f"{c}={d}" for c, _, d in defaults))
        print(f"   rows {rows}, rows with CarIDX NULL {null_car}, CarIDX with more than one row {dup}, unique index {INDEX}: {'present' if index else 'not yet'}")
        todo = [n for n, t in cols if n in REAL_COLS and t != "real"]
        print("   columns that will be changed to real:", todo or "none (already real)")
        if (null_car or dup) and not index:
            raise SystemExit("RC_Enchant has NULL or duplicate CarIDX rows: clean them (the unique index cannot be made)")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in round26-enchant-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round26-enchant-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round26-enchant-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        sig_before = signatures(cur)
        old = {}
        for db, n in PROCS:
            old[(db, n)] = old_definition(cur, db, n)
            (target / f"{db}.{n}.sql").write_text(old[(db, n)], encoding="utf-8")
        enchant_cols = [r[0] for r in cur.execute("SELECT name FROM sys.columns WHERE object_id = OBJECT_ID('dbo.RC_Enchant') ORDER BY column_id").fetchall()]
        enchant_rows = [tuple(r) for r in cur.execute("SELECT * FROM dbo.RC_Enchant ORDER BY CarIDX").fetchall()]
        write_csv(target / "RC_Enchant-rows-before.csv", enchant_cols, enchant_rows)
        (target / "RC_Enchant-definition-before.txt").write_text(
            "columns: " + repr(cols) + "\ndefaults: " + repr(defaults) + f"\nunique index {INDEX} present: {index}\nrows: {rows}\n", encoding="utf-8")
        print("backup:", target)
        undo = ["-- Undo of install-round26-enchant-fix627.py --apply (servers stopped).  Every batch is separated by GO.",
                "-- Fractions written after the install are rounded when the columns become int again.", "USE [GameDB00]", "GO"]
        for db, n in PROCS:
            undo += [re.sub(r"^\s*CREATE\s+PROCEDURE", "ALTER PROCEDURE", old[(db, n)].replace("\r\n", "\n"), count=1), "GO"]
        undo += [f"IF EXISTS (SELECT 1 FROM sys.indexes WHERE object_id = OBJECT_ID(N'dbo.RC_Enchant') AND name = N'{INDEX}') DROP INDEX {INDEX} ON dbo.RC_Enchant;", "GO"]
        for col in todo:
            old_df = next((d for c, d, _ in defaults if c == col), None)
            undo += [f"ALTER TABLE dbo.RC_Enchant DROP CONSTRAINT DF_RC_Enchant_{col};", f"ALTER TABLE dbo.RC_Enchant ALTER COLUMN {col} int NULL;"]
            if old_df:
                undo.append(f"ALTER TABLE dbo.RC_Enchant ADD CONSTRAINT {old_df} DEFAULT ((0)) FOR {col};")
            undo.append("GO")
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        for text, _ in parts:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        sig_after = signatures(cur)
        changed = {n for n in sig_before if sig_before[n] != sig_after[n]}
        if changed != {"SetCarEnchant"}:
            raise RuntimeError(f"expected only the SetCarEnchant signature to change, got {sorted(changed)}")
        snap1 = tuple(cur.execute(SNAPSHOT).fetchone())
        cur.execute("SAVE TRANSACTION round26_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION round26_selftest")
        cur.execute("USE [GameDB00]")
        snap2 = tuple(cur.execute(SNAPSHOT).fetchone())
        if snap2 != snap1:
            raise RuntimeError(f"self-test left rows behind: {snap2} != {snap1}")
        for text, _ in parts:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        if tuple(cur.execute(SNAPSHOT).fetchone()) != snap1 or table_state(cur)[2] != 1:
            raise RuntimeError("the second run of the file changed something")
        print("second run of the file: nothing changed")
        conn.commit()
        print("committed.  Undo:", target / "undo.sql")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
