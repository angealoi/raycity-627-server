"""Round 28 (2026-11-26): content keys, car purchase date, cash-shop refusal code.  SQL: round28-fix627.sql.

  GameDefinition  GetContentRelease      the 20 keys + bundle A of specs-20261125/content-keys-full.md 4.4 (29 keys), in Ord order.
                                         Bundle B (Race.NoLobby, Race.NewLobby, Race.NewLobby.RejoinButton, Race.UI2, Race.Item, Race.ItemBeta) only with
                                         --with-race-keys; when the live procedure already returns Race.* keys they are KEPT (a reinstall never drops them).
  GameDB00        RC_CarInfo.PurchaseDate smalldatetime NOT NULL DEFAULT GETDATE()   (new column; existing rows filled ONCE, rule below)
  GameDB00        GetCarList             column 10 (LegacyDate, smalldatetime) = PurchaseDate instead of the constant 1900-01-01 (columns, order, types unchanged)
  GameDB00        NW_BuyCashItem         not enough cash -> @Result 1 (was 3 = "3레벨 이하는 구매하실 수 없습니다." in the 627 client)

    python install-round28-fix627.py                       # READ-ONLY (same as --dry-run): what changes, static checks, SET PARSEONLY syntax check
    python install-round28-fix627.py --with-race-keys      # dry run that also shows the Race.* keys
    python install-round28-fix627.py --apply [--with-race-keys]   # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-round28-<stamp>/  (old procedure definitions, the content rows of KR and ZZ, undo.sql).
--apply then verifies and self-tests inside the transaction (a SAVEPOINT that is rolled back for the tests that create rows) and commits only if
everything passes; any failure rolls everything back.

ARBITRARY RULE for the existing cars' PurchaseDate (no original record exists; the table had no date column):
  - a rental with RC627_CarExt.RentStartDate: that date;
  - otherwise: the creation date of the owner's account (GlobalAccount.RC_Account.CreateDate, the only creation date in the databases; RC_CharacterInfo has
    none) + 1 minute for every earlier car (lower CarIDX) of the same character, so the client's "most recent purchase first" order equals CarIDX order;
  - a car without a character, or a character without an account: 2010-01-01 00:00 (+ the same minutes);
  - never later than the install time.
The fill runs only when this installer creates the column; a rerun never touches dates again.
"""
import argparse
import csv
import datetime
import importlib.util
import re
import uuid
from pathlib import Path

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SQL = RUN / "round28-fix627.sql"
OLD_KEY_FILES = (RUN / "time-change627-content.sql", RUN / "skill-fix627.sql")
BACKUP_ROOT = RUN / "verify-20261125"
KEY = re.compile(r"\(N'([^']+)',\s*(\d+)\)")
RACE_MARK = re.compile(r"/\*RACEKEYS(.*?)RACEKEYS\*/", re.S)
OBJECTS = (("GameDefinition", "GetContentRelease"), ("GameDB00", "GetCarList"), ("GameDB00", "NW_BuyCashItem"))
DATABASES = ("GameDB00", "GlobalAccount", "GameDefinition", "GameEvent", "GameStat", "GameReport", "GameCoupon")

_spec = importlib.util.spec_from_file_location("round25", RUN / "install-round25-fix627.py")
r25 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(r25)

# ---- the one-time data fill of PurchaseDate (ARBITRARY rule, see the docstring) -------------------------------------------------------------------
CALC = """
WITH Ranked AS (
    SELECT C.CarIDX,
           CONVERT(int, ROW_NUMBER() OVER (PARTITION BY C.CharacterID ORDER BY C.CarIDX) - 1) AS Rn,
           X.RentStartDate, A.CreateDate AS AccountDate
      FROM dbo.RC_CarInfo AS C
      LEFT JOIN dbo.RC627_CarExt AS X ON X.CarIDX = C.CarIDX
      LEFT JOIN dbo.RC_CharacterInfo AS H ON H.CharacterID = C.CharacterID
      LEFT JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID = H.AccountID
), Calc AS (
    SELECT CarIDX, RentStartDate, AccountDate,
           CASE WHEN RentStartDate IS NOT NULL THEN RentStartDate
                ELSE DATEADD(MINUTE, Rn, CONVERT(smalldatetime, COALESCE(AccountDate, CONVERT(datetime, '20100101', 112)))) END AS D
      FROM Ranked
)
"""
FILL = CALC + """
UPDATE C SET PurchaseDate = CASE WHEN K.D > GETDATE() THEN CONVERT(smalldatetime, GETDATE()) ELSE K.D END
  FROM dbo.RC_CarInfo AS C JOIN Calc AS K ON K.CarIDX = C.CarIDX
"""
PREVIEW = CALC + """
SELECT COUNT(*), SUM(CASE WHEN RentStartDate IS NOT NULL THEN 1 ELSE 0 END),
       SUM(CASE WHEN RentStartDate IS NULL AND AccountDate IS NOT NULL THEN 1 ELSE 0 END),
       SUM(CASE WHEN RentStartDate IS NULL AND AccountDate IS NULL THEN 1 ELSE 0 END),
       MIN(D), MAX(D), SUM(CASE WHEN D > GETDATE() THEN 1 ELSE 0 END)
  FROM Calc
"""
# independent formulation (correlated count instead of ROW_NUMBER) for the self-test sample
EXPECT_SAMPLE = """
SELECT TOP 300 C.CarIDX, C.PurchaseDate,
       CASE WHEN X.RentStartDate IS NOT NULL THEN X.RentStartDate
            ELSE DATEADD(MINUTE, (SELECT COUNT(*) FROM dbo.RC_CarInfo AS P WHERE P.CarIDX < C.CarIDX
                                     AND (P.CharacterID = C.CharacterID OR (P.CharacterID IS NULL AND C.CharacterID IS NULL))),
                         CONVERT(smalldatetime, COALESCE(A.CreateDate, CONVERT(datetime, '20100101', 112)))) END AS Expected,
       GETDATE()
  FROM dbo.RC_CarInfo AS C
  LEFT JOIN dbo.RC627_CarExt AS X ON X.CarIDX = C.CarIDX
  LEFT JOIN dbo.RC_CharacterInfo AS H ON H.CharacterID = C.CharacterID
  LEFT JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID = H.AccountID
 ORDER BY NEWID()
"""


# ---- file handling ---------------------------------------------------------------------------------------------------------------------------
def batches():
    """[(raw text, database or None)]; a batch with a database is a USE batch."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(line for line in raw.strip().split("\n") if not line.startswith("--")).strip()
        if body:
            use = re.fullmatch(r"USE \[(\w+)\]", body)
            out.append((raw.strip(), use.group(1) if use else None))
    return out


def is_content(raw):
    return "CREATE OR ALTER PROCEDURE dbo.GetContentRelease" in raw


def race_variant(raw, on):
    """The GetContentRelease batch with the Race.* block active (on) or still a comment."""
    return raw.replace("/*RACEKEYS", "").replace("RACEKEYS*/", "") if on else raw


def ordered(pairs):
    return [name for name, _ in sorted(pairs, key=lambda p: int(p[1]))]


def sql_keys(raw):
    """(base keys, race keys) of a GetContentRelease text; comments are not read."""
    race = RACE_MARK.search(raw)
    race_keys = ordered(KEY.findall(race.group(1))) if race else []
    base = RACE_MARK.sub("", raw)
    base = "\n".join(line for line in base.split("\n") if not line.lstrip().startswith("--"))
    return ordered(KEY.findall(base)), race_keys


def content_batch():
    found = [raw for raw, db in batches() if db is None and is_content(raw)]
    if len(found) != 1:
        raise SystemExit("round28-fix627.sql: expected exactly one GetContentRelease batch")
    return found[0]


def old_file_keys(path):
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    match = re.search(r"CREATE OR ALTER PROCEDURE dbo\.GetContentRelease.*?\nEND;", text, re.S)
    if match is None:
        raise SystemExit(f"{path.name}: no GetContentRelease")
    return sql_keys(match.group(0))


def norm(text):
    return re.sub(r"\s+", " ", "\n".join(l for l in text.replace("\r\n", "\n").split("\n") if not l.lstrip().startswith("--"))).strip()


def create_or_alter(text):
    return re.sub(r"\bCREATE\s+PROCEDURE\b", "CREATE OR ALTER PROCEDURE", text.replace("\r\n", "\n"), count=1, flags=re.I)


# ---- database reads --------------------------------------------------------------------------------------------------------------------------
def content_rows(cur, country):
    return [tuple(r) for r in cur.execute("EXEC GameDefinition.dbo.GetContentRelease ?", country).fetchall()]


def result_shape(cur, call):
    return [tuple(r) for r in cur.execute("SELECT column_ordinal, name, system_type_name FROM sys.dm_exec_describe_first_result_set(?, NULL, 0) ORDER BY column_ordinal", call).fetchall()]


def insert_scan(cur):
    """Every module of every database that INSERTs into RC_CarInfo: (db, name, has a column list); and the modules that SELECT * from it."""
    inserts, stars = [], []
    for db in DATABASES:
        for name, text in cur.execute(f"SELECT o.name, m.definition FROM {db}.sys.sql_modules AS m JOIN {db}.sys.objects AS o ON o.object_id = m.object_id "
                                      "WHERE m.definition LIKE '%RC_CarInfo%'").fetchall():
            for m in re.finditer(r"INSERT\s+(?:INTO\s+)?(?:\[?\w+\]?\.){0,2}\[?RC_CarInfo\]?\s*(\()?", text, re.I):
                inserts.append((db, name, m.group(1) is not None))
            if re.search(r"SELECT\s+(?:TOP\s*\(?\d+\)?\s+)?(?:\w+\.)?\*[^;]{0,80}?\bRC_CarInfo\b", text, re.I | re.S):
                stars.append((db, name))
    return inserts, stars


def parse_check(cur, race_on_and_off):
    cur.execute("SET PARSEONLY ON")
    try:
        for raw, db in batches():
            if db is not None:
                continue
            if is_content(raw):
                for on in race_on_and_off:
                    cur.execute(race_variant(raw, on))
            else:
                cur.execute(raw)
    finally:
        cur.execute("SET PARSEONLY OFF")


def car_sample(cur):
    ids = {r[0] for r in cur.execute("SELECT TOP 25 CharacterID FROM dbo.RC_CarInfo WHERE CharacterID IS NOT NULL GROUP BY CharacterID ORDER BY COUNT(*) DESC, CharacterID").fetchall()}
    ids |= {r[0] for r in cur.execute("SELECT TOP 25 CharacterID FROM dbo.RC_CarInfo WHERE CharacterID IS NOT NULL GROUP BY CharacterID ORDER BY NEWID()").fetchall()}
    return sorted(ids)


def car_lists(cur, ids):
    return {i: [tuple(r) for r in cur.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", i).fetchall()] for i in ids}


# ---- plan ------------------------------------------------------------------------------------------------------------------------------------
def plan_content(cur, with_race):
    """(base keys, race keys, wanted rows, live rows KR/ZZ, problems)."""
    raw = content_batch()
    base, race = sql_keys(raw)
    problems = []
    if len(base) != 49 or len(race) != 6:
        problems.append(f"round28-fix627.sql lists {len(base)} base keys and {len(race)} race keys (expected 49 and 6)")
    for path in OLD_KEY_FILES:
        old_base, old_race = old_file_keys(path)
        if old_base != base or old_race:
            problems.append(f"{path.name} has a different key list than round28-fix627.sql ({len(old_base)} keys, race {old_race})")
    live = {c: content_rows(cur, c) for c in ("KR", "ZZ")}
    live_keys = [r[0] for r in live["KR"]]
    live_race = [k for k in live_keys if k.startswith("Race.")]
    live_base = [k for k in live_keys if not k.startswith("Race.")]
    if live_base != base[:len(live_base)]:
        problems.append(f"live GetContentRelease keys {live_base} are not a prefix of the file's list: the procedure has its own settings")
    if live_race and live_race != race and not with_race:
        problems.append(f"live Race.* keys {live_race} are only part of the six: pass --with-race-keys")
    want_race = bool(with_race or live_race)
    wanted = [(k, "true", "") for k in base + (race if want_race else [])]
    return base, race, want_race, wanted, live, problems


def servers():
    return r25.servers_running()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--with-race-keys", action="store_true", help="also return the six Race.* keys (bundle B)")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    running = servers()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = r25.connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT / PARSEONLY only'}")
    try:
        cur.execute("USE [GameDB00]")
        problems = []

        # 1  content keys
        base, race, want_race, wanted, live, p = plan_content(cur, args.with_race_keys)
        problems += p
        print("== 1 GetContentRelease")
        for country, rows in live.items():
            print(f"   now {country}: {len(rows)} keys, last: {[r[0] for r in rows[-3:]]}")
        live_kr = [r[0] for r in live["KR"]]
        print(f"   then: {len(wanted)} keys = {len(base)} base + {len(race) if want_race else 0} race;  to add: {[r[0] for r in wanted if r[0] not in live_kr]}")
        print(f"   Race.* keys: {'WILL BE RETURNED' if want_race else 'not returned'} ({'--with-race-keys' if args.with_race_keys else ('kept: the live procedure has them' if want_race else 'default')})")
        print("   old key files (time-change627-content.sql, skill-fix627.sql) carry the same", len(base), "keys:", "yes" if not any("different key list" in x for x in problems) else "NO")
        print("   result shape now:", result_shape(cur, "EXEC GameDefinition.dbo.GetContentRelease N'KR'"))

        # 2  purchase date
        has_col = cur.execute("SELECT COL_LENGTH(N'GameDB00.dbo.RC_CarInfo', N'PurchaseDate')").fetchval() is not None
        cars = cur.execute("SELECT COUNT(*) FROM dbo.RC_CarInfo").fetchval()
        print(f"== 2 RC_CarInfo.PurchaseDate: column {'exists' if has_col else 'will be added'}; {cars} cars")
        inserts, stars = insert_scan(cur)
        print("   INSERT INTO RC_CarInfo in modules:", ", ".join(f"{d}.{n}({'column list' if lst else 'NO COLUMN LIST'})" for d, n, lst in inserts))
        for d, n, lst in inserts:
            if not lst:
                problems.append(f"{d}.{n} INSERTs into RC_CarInfo without a column list: the new column would break it")
        print("   SELECT * from RC_CarInfo in modules (harmless, nothing positional):", stars or "none")
        if not has_col:
            total, rent, acct, fall, lo, hi, future = cur.execute(PREVIEW).fetchone()
            print(f"   fill preview: {total} cars; {rent} rental start dates, {acct} by account creation date + minutes, {fall} fallback 2010-01-01; "
                  f"min {lo}, max {hi}; {future} would be capped at the install time")
        print("   GetCarList shape now:", result_shape(cur, "EXEC GameDB00.dbo.GetCarList 1"))

        # 3  NW_BuyCashItem
        live_nw = r25.old_definition(cur, "GameDB00", "NW_BuyCashItem") or ""
        new_nw = next(raw for raw, db in batches() if db is None and "CREATE OR ALTER PROCEDURE dbo.NW_BuyCashItem" in raw)
        same = norm(live_nw.replace("SET @Result = 3;", "SET @Result = 1;")) == norm(new_nw.replace("CREATE OR ALTER PROCEDURE", "CREATE PROCEDURE"))
        print(f"== 3 NW_BuyCashItem: live 'SET @Result = 3;' x{live_nw.count('SET @Result = 3;')}; the file differs from the live text only in that line (comments aside): {'yes' if same else 'NO'}")
        if not same and "SET @Result = 3;" in live_nw:
            problems.append("NW_BuyCashItem in the file differs from the live definition by more than the refusal code: re-derive it from the live text")
        print("   (NW_BuyCashCar / NW_BuyCashInventory / NW_BuyCashPersonalShop: the GS maps every non-zero @Result to one code, left alone; NW_GiftCashItem has a real 3 branch, left alone)")

        parse_check(cur, (False, True))
        print("== syntax check (SET PARSEONLY ON) of every batch of round28-fix627.sql, Race block off and on: passed")
        if problems:
            print("PROBLEMS:")
            for x in problems:
                print("  -", x)
            raise SystemExit(1)
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round28-fix627.py --apply [--with-race-keys]")
            return

        # ---- apply -----------------------------------------------------------------------------------------------------------------------------
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round28-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        old = {}
        for db, name in OBJECTS:
            text = r25.old_definition(cur, db, name)
            old[(db, name)] = text
            if text:
                (target / f"{db}.{name}.sql").write_text(text, encoding="utf-8")
        for country, rows in live.items():
            r25.write_csv(target / f"GetContentRelease-{country}-before.csv", ["ContentName", "ContentValue", "Description"], rows)
        shape_content = result_shape(cur, "EXEC GameDefinition.dbo.GetContentRelease N'KR'")
        shape_cars = result_shape(cur, "EXEC GameDB00.dbo.GetCarList 1")
        sample = car_sample(cur)
        lists_before = car_lists(cur, sample)
        cars_before = tuple(cur.execute("SELECT COUNT(*), CHECKSUM_AGG(CHECKSUM(CarIDX, CharacterID, CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize, LastEquipInventoryIDX)) FROM dbo.RC_CarInfo").fetchone())
        had_col = has_col
        undo = ["-- Undo of install-round28-fix627.py --apply (servers stopped).  Run in this order; batches are separated by GO.", "USE [GameDefinition]", "GO"]
        text = old[("GameDefinition", "GetContentRelease")]
        undo += [create_or_alter(text), "GO"]
        undo += ["USE [GameDB00]", "GO"]
        for name in ("GetCarList", "NW_BuyCashItem"):
            undo += [create_or_alter(old[("GameDB00", name)]), "GO"]
        if not had_col:
            undo += ["-- the old GetCarList above no longer reads the column; now it can go (the dates of the existing cars are lost with it)",
                     "ALTER TABLE dbo.RC_CarInfo DROP CONSTRAINT DF_RC_CarInfo_PurchaseDate;", "ALTER TABLE dbo.RC_CarInfo DROP COLUMN PurchaseDate;", "GO"]
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target)

        def install_batches():
            for raw, db in batches():
                if db is not None:
                    cur.execute(raw)
                elif is_content(raw):
                    cur.execute(race_variant(raw, want_race))
                else:
                    cur.execute(raw)

        install_batches()
        cur.execute("USE [GameDB00]")
        if not had_col:
            cur.execute(FILL)
            print("PurchaseDate of", cars, "existing cars filled")
        verify(cur, wanted, shape_content, shape_cars, lists_before, cars_before, had_col)
        snap1 = tuple(cur.execute("SELECT (SELECT COUNT(*) FROM dbo.RC_CarInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CarIDX, PurchaseDate)) FROM dbo.RC_CarInfo), "
                                  "(SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT COUNT(*) FROM dbo.RC_CarInventoryList), (SELECT COUNT(*) FROM dbo.RAY_CashLog), "
                                  "(SELECT CHECKSUM_AGG(CHECKSUM(AccountID, Balance)) FROM dbo.RAY_CashBalance)").fetchone())
        cur.execute("SAVE TRANSACTION round28_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION round28_selftest")
        cur.execute("USE [GameDB00]")
        snap2 = tuple(cur.execute("SELECT (SELECT COUNT(*) FROM dbo.RC_CarInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CarIDX, PurchaseDate)) FROM dbo.RC_CarInfo), "
                                  "(SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT COUNT(*) FROM dbo.RC_CarInventoryList), (SELECT COUNT(*) FROM dbo.RAY_CashLog), "
                                  "(SELECT CHECKSUM_AGG(CHECKSUM(AccountID, Balance)) FROM dbo.RAY_CashBalance)").fetchone())
        if snap2 != snap1:
            raise RuntimeError(f"self-test left rows behind: {snap2} != {snap1}")
        # second pass: nothing may change
        defs1 = {k: r25.old_definition(cur, *k) for k in OBJECTS}
        install_batches()
        cur.execute("USE [GameDB00]")
        defs2 = {k: r25.old_definition(cur, *k) for k in OBJECTS}
        if defs1 != defs2:
            raise RuntimeError(f"a second pass of the batches changed a definition: {[k for k in defs1 if defs1[k] != defs2[k]]}")
        if tuple(cur.execute("SELECT COUNT(*), CHECKSUM_AGG(CHECKSUM(CarIDX, PurchaseDate)) FROM dbo.RC_CarInfo").fetchone()) != snap1[:2]:
            raise RuntimeError("a second pass changed PurchaseDate")
        for c in ("KR", "ZZ"):
            if content_rows(cur, c) != wanted:
                raise RuntimeError(f"second pass: GetContentRelease {c} changed")
        print("second pass of the batches: nothing changed")
        conn.commit()
        print(f"committed.  GetContentRelease: {len(wanted)} keys (race keys {'on' if want_race else 'off'}); PurchaseDate {'added and filled' if not had_col else 'already existed'}.")
        print("Restart CenterServer for the content keys (it reads GetContentRelease at start-up) and log the client in again; the procedures are read per call by the GS.  Undo:", target / "undo.sql")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


def verify(cur, wanted, shape_content, shape_cars, lists_before, cars_before, had_col):
    """Read-only checks of the installed state (inside the install transaction)."""
    def need(label, got, want):
        if got != want:
            raise RuntimeError(f"verify {label}: {got!r} != {want!r}")

    cur.execute("USE [GameDB00]")
    old20 = [k for k, *_ in wanted[:20]]
    for country in ("KR", "ZZ"):
        rows = content_rows(cur, country)
        need(f"GetContentRelease {country} rows", rows, wanted)
        need(f"GetContentRelease {country}: the first 20 keys keep their order", [r[0] for r in rows[:20]], old20)
        need(f"GetContentRelease {country}: all values true, no description", {(r[1], r[2]) for r in rows}, {("true", "")})
    need("GetContentRelease: result shape", result_shape(cur, "EXEC GameDefinition.dbo.GetContentRelease N'KR'"), shape_content)
    col = cur.execute("SELECT t.name, c.is_nullable FROM sys.columns AS c JOIN sys.types AS t ON t.user_type_id = c.user_type_id "
                      "WHERE c.object_id = OBJECT_ID('dbo.RC_CarInfo') AND c.name = 'PurchaseDate'").fetchone()
    need("PurchaseDate column", tuple(col) if col else None, ("smalldatetime", False))
    need("PurchaseDate default", cur.execute("SELECT d.definition FROM sys.default_constraints AS d WHERE d.parent_object_id = OBJECT_ID('dbo.RC_CarInfo') "
                                             "AND d.name = 'DF_RC_CarInfo_PurchaseDate'").fetchval(), "(getdate())")
    cars_after = tuple(cur.execute("SELECT COUNT(*), CHECKSUM_AGG(CHECKSUM(CarIDX, CharacterID, CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize, LastEquipInventoryIDX)) FROM dbo.RC_CarInfo").fetchone())
    need("RC_CarInfo old columns untouched", cars_after, cars_before)
    need("GetCarList: result shape (10 columns, names and types)", result_shape(cur, "EXEC GameDB00.dbo.GetCarList 1"), shape_cars)
    if not had_col:
        need("no car left at 1900-01-01 or above the install time", tuple(cur.execute("SELECT SUM(CASE WHEN PurchaseDate < '20000101' THEN 1 ELSE 0 END), SUM(CASE WHEN PurchaseDate > DATEADD(MINUTE, 2, GETDATE()) THEN 1 ELSE 0 END) FROM dbo.RC_CarInfo").fetchone()), (0, 0))
        now = None
        bad = 0
        for car, got, expected, now in [tuple(r) for r in cur.execute(EXPECT_SAMPLE).fetchall()]:
            if expected > now:
                bad += 0 if abs((got - now).total_seconds()) <= 180 else 1
            else:
                bad += 0 if got == expected else 1
        need("fill rule on a random sample of 300 cars (independent formula)", bad, 0)
    after = car_lists(cur, list(lists_before))
    for char, before_rows in lists_before.items():
        got = after[char]
        need(f"GetCarList({char}): same cars, same columns 1..9", [r[:9] for r in got], [r[:9] for r in before_rows])
        stored = [tuple(r) for r in cur.execute("SELECT CONVERT(int, CarIDX), PurchaseDate FROM dbo.RC_CarInfo WHERE CharacterID = ? AND CarType <> 3 ORDER BY CarIDX", char).fetchall()]
        need(f"GetCarList({char}): column 10 = PurchaseDate", [(r[0], r[9]) for r in got], stored)
        dates = [r[9] for r in got]
        if not had_col:
            need(f"GetCarList({char}): dates not decreasing in CarIDX order", dates, sorted(dates))


def self_test(cur):
    """Runs inside a SAVEPOINT that the caller rolls back.  A fake racer is made with AddCharacter on the first account."""
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *a):
        return cur.execute(sql, *a).fetchval()

    def rows(sql, *a):
        return [tuple(r) for r in cur.execute(sql, *a).fetchall()]

    cur.execute("USE [GameDB00]")
    acct = val("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    if acct is None:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racer on")
    tag = uuid.uuid4().hex[:8]
    near_now = lambda d: abs((d - val("SELECT GETDATE()")).total_seconds()) <= 180
    bal_before = rows("SELECT AccountID, Balance FROM dbo.RAY_CashBalance WHERE AccountID = ?", acct)
    log_before = val("SELECT COUNT(*) FROM dbo.RAY_CashLog WHERE AccountID = ?", acct)

    # 1  a new car made by AddCharacter and one by BuyCar get today's date from the column default
    _, o = r25.call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName="R28" + tag, CarName="R28a" + tag, CarId=803, InventorySize=30,
                    CarInventorySize=3, CarFuelQuantity=100.0)
    char = o["CharacterID"]
    need("AddCharacter made a racer", char > 0, True)
    first = val("SELECT CarIDX FROM dbo.RC_CarInfo WHERE CharacterID = ?", char)
    need("AddCharacter: the new car's PurchaseDate is now", near_now(val("SELECT PurchaseDate FROM dbo.RC_CarInfo WHERE CarIDX = ?", first)), True)
    _, o = r25.call(cur, "GameDB00", "BuyCar", CharacterID=char, Price=0, CarID=803, CarName="R28b" + tag, CarLevel=1, CarInventorySize=3, CarFuelQuantity=100.0)
    need("BuyCar: Result 0 and a car", (o["Result"], o["CarIDX"] > 0), (0, True))
    second = o["CarIDX"]
    need("BuyCar: the new car's PurchaseDate is now", near_now(val("SELECT PurchaseDate FROM dbo.RC_CarInfo WHERE CarIDX = ?", second)), True)
    raw = int(r25.run(cur, "SET NOCOUNT ON; INSERT dbo.RC_CarInfo (CharacterID, CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize, LastEquipInventoryIDX) "
                           "VALUES (?, 803, ?, 1, 1, 0, 0, 100, 3, 0); SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, "R28c" + tag)[0][0][0])
    need("an INSERT with a column list and no PurchaseDate: default now", near_now(val("SELECT PurchaseDate FROM dbo.RC_CarInfo WHERE CarIDX = ?", raw)), True)

    # 2  GetCarList of the fake racer: 3 cars, column 10 = the stored date (today), 10 columns
    sets, _ = r25.call(cur, "GameDB00", "GetCarList", CharacterID=char)
    shown = sets[0]
    need("GetCarList of the new racer: 3 cars, 10 columns", (len(shown), len(shown[0])), (3, 10))
    need("GetCarList column 10 = PurchaseDate = today", [(r[0], r[9] == val("SELECT PurchaseDate FROM dbo.RC_CarInfo WHERE CarIDX = ?", r[0]), r[9].date() == datetime.date.today()) for r in shown],
         [(r[0], True, True) for r in shown])

    # 3  NW_BuyCashItem refusals: not enough cash and unknown racer -> Result 1, cash and log untouched
    _, o = r25.call(cur, "GameDB00", "NW_BuyCashItem", CharacterID=char, CharacterLevel=1, NWTID="R28" + tag, StockID=1, Price=2000000001)
    need("NW_BuyCashItem without cash: Result 1", o["Result"], 1)
    _, o = r25.call(cur, "GameDB00", "NW_BuyCashItem", CharacterID=-5, CharacterLevel=1, NWTID="R28u" + tag, StockID=1, Price=10)
    need("NW_BuyCashItem for an unknown racer: Result 1", o["Result"], 1)
    need("NW_BuyCashItem refusals: balance and log unchanged",
         (rows("SELECT AccountID, Balance FROM dbo.RAY_CashBalance WHERE AccountID = ?", acct), val("SELECT COUNT(*) FROM dbo.RAY_CashLog WHERE AccountID = ?", acct)), (bal_before, log_before))
    return result


if __name__ == "__main__":
    main()
