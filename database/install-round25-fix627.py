"""Round 25 defences (2026-11-26; specs-20261125/round25-defects.md sections 1, 2 and 4).  SQL: round25-fix627.sql.

  GameDB00       function   RC627_DefinedPaintID                                             (new)
  GameDB00       procedures GetInventoryItem, GetCarInventoryList, BuyCar, AcceptItemCar, AcceptGiftCashCar     (CREATE OR ALTER)
  GlobalAccount  procedure  AddCharacter                                                      (CREATE OR ALTER)
  GameDB00 data  D1 undefined item rows in equipped cells 24..26 deleted      D2 undefined PaintID_x -> 0      D3 trunk size / fuel 0 backfill
                 D4 LastEquipInventoryIDX = 0 backfill (type 1 inventory made when missing)
  GameDefinition D5 two VIP card products (27701, 27702; category 412)

    python install-round25-fix627.py              # READ-ONLY (same as --dry-run): defect counts, what would change, parse-only syntax check
    python install-round25-fix627.py --apply      # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-round25-<stamp>/  (old procedure definitions, deleted-item-rows.csv, car-rows-before.csv,
type1-rows-before.csv, undo.sql).  --apply then runs a self-test inside a SAVEPOINT that is rolled back (it builds a fake racer with AddCharacter and drives
every procedure, the data batches included, with defective fixtures), checks that no defect is left, runs the data batches a second time (must change
nothing) and commits only if everything passes.
The procedures are read per call, so no GameServer restart is needed for them; the two VIP products reach the client only after the GameServer is restarted
(it builds cache 08 at start).  Do not install while the servers run.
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
SQL = RUN / "round25-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = (("GameDB00", "GetInventoryItem"), ("GameDB00", "GetCarInventoryList"), ("GameDB00", "BuyCar"), ("GameDB00", "AcceptItemCar"),
         ("GameDB00", "AcceptGiftCashCar"), ("GlobalAccount", "AddCharacter"))
FUNCTION = "RC627_DefinedPaintID"
VIP = ((27701, 20071), (27702, 20072))
BAD_ITEM = 99999999


# ---- counters (valid before and after the install: no use of the new function) ------------------------------------------------------------------
def paint_bad(c):
    return f"({c} IS NOT NULL AND {c} <> 0 AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = {c} AND D.type = 101))"


D1_WHERE = ("G.InventoryCellNo BETWEEN 24 AND 26 AND EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 1) "
            "AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID)")
D2_WHERE = " OR ".join(paint_bad(f"C.PaintID_{i}") for i in range(3))
D3_WHERE = "C.CarInventorySize <= 0 OR (C.CarIDX = 36410 AND C.CarInventorySize = 7) OR C.FuelQuantity <= 0"
D4_WHERE = "C.LastEquipInventoryIDX = 0 AND C.CharacterID IS NOT NULL"
COUNTERS = {
    "D1 undefined item rows in equipped cells 24..26": f"SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS G WHERE {D1_WHERE}",
    "   (all undefined item rows, any cell)": "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS G WHERE NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID)",
    "D2 cars with an undefined PaintID_x": f"SELECT COUNT(*) FROM dbo.RC_CarInfo AS C WHERE {D2_WHERE}",
    "D3 cars with trunk size <= 0 (or the garbage 7 of 36410) or fuel <= 0": f"SELECT COUNT(*) FROM dbo.RC_CarInfo AS C WHERE {D3_WHERE}",
    "D4 cars with LastEquipInventoryIDX = 0": f"SELECT COUNT(*) FROM dbo.RC_CarInfo AS C WHERE {D4_WHERE}",
    "   (of them without any type 1 inventory row yet)": f"SELECT COUNT(*) FROM dbo.RC_CarInfo AS C WHERE {D4_WHERE} AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CarIDX = C.CarIDX AND L.InventoryType = 1)",
    "   (cars without a trunk row, made lazily by GetCarInventoryList)": "SELECT COUNT(*) FROM dbo.RC_CarInfo AS C WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CarIDX = C.CarIDX AND L.InventoryType = 2)",
    "D5 VIP products present (of 2)": "SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageProduct WHERE StockID IN (27701, 27702)",
}
CAR_COLS = "CarIDX, CharacterID, PaintID_0, PaintID_1, PaintID_2, CarInventorySize, FuelQuantity, LastEquipInventoryIDX"
SNAPSHOT = ("SELECT (SELECT COUNT(*) FROM dbo.RC_CarInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CarIDX, CarInventorySize, FuelQuantity, LastEquipInventoryIDX, PaintID_0, PaintID_1, PaintID_2)) FROM dbo.RC_CarInfo), "
            "(SELECT COUNT(*) FROM dbo.RC_CarInventoryList), (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem), "
            "(SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageProduct), (SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageItem)")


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
    """(code batches, data batches); a batch is (text, is_use)."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    cut = re.search(r"^-- @@DATA\b", text, flags=re.M)
    if cut is None:
        raise SystemExit("round25-fix627.sql has no '-- @@DATA' marker")
    out = []
    for chunk in (text[:cut.start()], text[cut.start():]):
        part = []
        for raw in re.split(r"^GO\s*$", chunk, flags=re.M):
            body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
            if body:
                part.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
        out.append(part)
    return out[0], out[1]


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


def counters(cur):
    cur.execute("USE [GameDB00]")
    return {k: cur.execute(v).fetchval() for k, v in COUNTERS.items()}


def signatures(cur):
    out = {}
    for db, name in PROCS:
        out[name] = [tuple(r) for r in cur.execute(
            f"SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM {db}.sys.parameters AS p JOIN {db}.sys.types AS t ON t.user_type_id = p.user_type_id "
            f"WHERE p.object_id = OBJECT_ID('{db}.dbo.{name}') ORDER BY p.parameter_id").fetchall()]
    return out


def lit(v):
    if v is None:
        return "NULL"
    if isinstance(v, bool):
        return "1" if v else "0"
    if isinstance(v, (int, float, decimal.Decimal)):
        return str(v)
    if isinstance(v, datetime.datetime):
        return f"CONVERT(datetime, '{v.strftime('%Y-%m-%dT%H:%M:%S.%f')[:-3]}', 126)"
    if isinstance(v, (bytes, bytearray)):
        return "0x" + bytes(v).hex()
    return "N'" + str(v).replace("'", "''") + "'"


def write_csv(path, cols, rows):
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows(rows)


# ---- generic procedure call (parameters read from sys.parameters; unnamed ones get a neutral value) ----------------------------------------------------
INT_TYPES = ("int", "bigint", "smallint", "tinyint", "bit")


def call(cur, db, name, **over):
    """EXEC db.dbo.name with every parameter; returns (result sets, {output name: value})."""
    params = [tuple(r) for r in cur.execute(
        f"SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM {db}.sys.parameters AS p JOIN {db}.sys.types AS t ON t.user_type_id = p.user_type_id "
        f"WHERE p.object_id = OBJECT_ID('{db}.dbo.{name}') ORDER BY p.parameter_id").fetchall()]
    decl, args, values, outs = [], [], [], []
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
    stmt = "SET NOCOUNT ON; " + ("DECLARE " + ", ".join(decl) + "; " if decl else "") + f"EXEC {db}.dbo.{name} " + ", ".join(args) + "; " + \
           ("SELECT " + ", ".join(f"@o_{k}" for k in outs) if outs else "SELECT 0")
    sets = run(cur, stmt, *values)
    last = sets[-1][0] if sets else ()
    return sets[:-1], dict(zip(outs, last))


# ---- self test ------------------------------------------------------------------------------------------------------------------------------------
def self_test(cur, data_part):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *args):
        return cur.execute(sql, *args).fetchval()

    def rows(sql, *args):
        return [tuple(r) for r in cur.execute(sql, *args).fetchall()]

    cur.execute("USE [GameDB00]")
    acct = val("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    if acct is None:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racer on")
    paint_ok = 3610 if val("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetItemList WHERE id = 3610 AND type = 101") else val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type = 101 ORDER BY id")
    part_ok = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type NOT IN (3, 101) AND MaxStackCnt <= 1 ORDER BY id")
    weird = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type = 3 ORDER BY id")     # defined, but not a paint
    deal_item = weird
    need("fixture ids are what the test assumes", (val("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetItemList WHERE id = ?", BAD_ITEM), val("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetItemList WHERE id = ?", BAD_ITEM + 1)), (0, 0))
    tag = uuid.uuid4().hex[:8]

    # 0  the helper
    dp = lambda i: val("SELECT GameDB00.dbo.RC627_DefinedPaintID(?)", i)
    need("RC627_DefinedPaintID: defined paint, undefined, defined non-paint, 0, NULL", (dp(paint_ok), dp(BAD_ITEM), dp(weird), dp(0), val("SELECT GameDB00.dbo.RC627_DefinedPaintID(NULL)")), (paint_ok, 0, 0, 0, 0))

    # 1  AddCharacter with the defects of the test harness: trunk 0, fuel 0, undefined paint, a defined non-paint in the third paint cell
    _, o = call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName="R25" + tag, CarName="R25c" + tag, CarId=803, InventorySize=30,
                CarInventorySize=0, CarFuelQuantity=0.0, PaintID_0=BAD_ITEM, PaintID_1=paint_ok, PaintID_2=weird)
    char, equip = o["CharacterID"], o["EquipInventoryIDX"]
    need("AddCharacter: a racer and an equipped inventory", (char > 0, equip > 0), (True, True))
    car = val("SELECT CarIDX FROM dbo.RC_CarInfo WHERE CharacterID = ?", char)
    need("AddCharacter: trunk 3, fuel 100, paint (0, defined, 0), equipped inventory entered",
         tuple(rows("SELECT CarInventorySize, CONVERT(float, FuelQuantity), PaintID_0, PaintID_1, PaintID_2, LastEquipInventoryIDX FROM dbo.RC_CarInfo WHERE CarIDX = ?", car)[0]),
         (3, 100.0, 0, paint_ok, 0, equip))
    need("AddCharacter: a trunk (type 2) row, paint row only in cell 25",
         (val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", car),
          [r[0] for r in rows("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? ORDER BY InventoryCellNo", equip)]), (1, [25]))
    garage = val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", char)

    # 2  BuyCar (price 0): defined part in cell 0, undefined part in cell 1, paints (defined, undefined, defined); trunk 7, fuel -1
    sets, o = call(cur, "GameDB00", "BuyCar", CharacterID=char, Price=0, CarID=803, CarName="R25b" + tag, CarLevel=1, FrontBumperID=part_ok, RearBumperID=BAD_ITEM,
                   PaintID_0=paint_ok, PaintID_1=BAD_ITEM, PaintID_2=paint_ok, CarInventorySize=7, CarFuelQuantity=-1.0)
    bcar = o["CarIDX"]
    need("BuyCar: Result 0 and a car", (o["Result"], bcar > 0), (0, True))
    b_equip = val("SELECT LastEquipInventoryIDX FROM dbo.RC_CarInfo WHERE CarIDX = ?", bcar)
    need("BuyCar: trunk 3, fuel 100, paint (defined, 0, defined)", tuple(rows("SELECT CarInventorySize, CONVERT(float, FuelQuantity), PaintID_0, PaintID_1, PaintID_2 FROM dbo.RC_CarInfo WHERE CarIDX = ?", bcar)[0]), (3, 100.0, paint_ok, 0, paint_ok))
    need("BuyCar: equipped rows in cells 0, 24, 26 only; trunk row", ([r[0] for r in rows("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? ORDER BY InventoryCellNo", b_equip)],
         val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", bcar)), ([0, 24, 26], 1))

    # 3  AcceptItemCar: the ticket is an item row of the racer
    ticket_item = part_ok
    ticket = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) "
                         "VALUES (?, ?, 0, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, garage, ticket_item)[0][0][0])
    _, o = call(cur, "GameDB00", "AcceptItemCar", CharacterID=char, StockID=0, ItemID=ticket_item, ItemIDX=ticket, CarInventoryItemIDX=ticket, CarID=803, CarName="R25i" + tag,
                CarType=2, CarLevel=1, CarExpireDate=None, PaintID_0=BAD_ITEM, PaintID_1=paint_ok, PaintID_2=weird, CarInventorySize=0, CarFuelQuantity=0.0, FrontBumperID=BAD_ITEM)
    icar = o["CarIDX"]
    need("AcceptItemCar: Result 0, ticket removed", (o["Result"], icar > 0, val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", ticket)), (0, True, 0))
    need("AcceptItemCar: trunk 3, fuel 100, paint (0, defined, 0), no row for the undefined part, trunk row",
         (tuple(rows("SELECT CarInventorySize, CONVERT(float, FuelQuantity), PaintID_0, PaintID_1, PaintID_2 FROM dbo.RC_CarInfo WHERE CarIDX = ?", icar)[0]),
          [r[0] for r in rows("SELECT G.InventoryCellNo FROM dbo.RC_GetInventoryItem AS G JOIN dbo.RC_CarInfo AS C ON C.LastEquipInventoryIDX = G.CarInventoryIDX WHERE C.CarIDX = ? ORDER BY 1", icar)],
          val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", icar)), ((3, 100.0, 0, paint_ok, 0), [25], 1))

    # 4  AcceptGiftCashCar: a gift of the stage car product
    stock, stock_car = rows("SELECT TOP 1 StockID, CarID FROM GameDefinition.dbo.RC627_StockStageCar ORDER BY StockID")[0]
    gift = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC627_StockGift (CharacterID, FromCharacterID, SenderName, StockID, GiftMessage, GiftValue, GiftType, GiftState, CreateDate, LoginEventIDX, AccountID) "
                        "VALUES (?, ?, N'r25', ?, N'', 0, 0, 2, GETDATE(), NULL, ?); SELECT CONVERT(int, SCOPE_IDENTITY())", char, char, stock, acct)[0][0][0])
    _, o = call(cur, "GameDB00", "AcceptGiftCashCar", CharacterID=char, GiftIDX=gift, CarId=stock_car, CarName="R25g" + tag, CarLevel=1, PaintID_0=paint_ok, PaintID_1=BAD_ITEM,
                PaintID_2=BAD_ITEM, CarInventorySize=0, CarFuelQuantity=0.0)
    gcar = o["CarIDX"]
    need("AcceptGiftCashCar: Result 0, trunk 3, fuel 100, paint (defined, 0, 0), trunk row",
         (o["Result"], tuple(rows("SELECT CarInventorySize, CONVERT(float, FuelQuantity), PaintID_0, PaintID_1, PaintID_2 FROM dbo.RC_CarInfo WHERE CarIDX = ?", gcar)[0]),
          val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", gcar)), (0, (3, 100.0, paint_ok, 0, 0), 1))

    # 5  GetInventoryItem hides undefined rows (garage and equipped), counts only the shown ones, keeps the 11-column contract
    def add_row(inv, cell, item):
        return int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                            "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                            "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, inv, cell, item)[0][0][0])

    g_ok, g_bad = add_row(garage, 5, part_ok), add_row(garage, 6, BAD_ITEM)
    e_bad = add_row(b_equip, 40, BAD_ITEM)
    for inv, bad, ok, label in ((garage, g_bad, g_ok, "garage"), (b_equip, e_bad, None, "equipped")):
        sets, o = call(cur, "GameDB00", "GetInventoryItem", CharacterID=char, CarInventoryIDX=inv)
        listed = sets[0]
        need(f"GetInventoryItem {label}: 11 columns, the undefined row is neither listed nor counted, the defined ones are, OUT count = listed rows, Result 0",
             (len(listed[0]) if listed else 11, bad in {r[0] for r in listed}, ok is None or ok in {r[0] for r in listed}, o["CurrentInventorySize"] == len(listed), o["Result"]),
             (11, False, True, True, 0))

    # 6  GetCarInventoryList makes the trunk of a car that has none (and only for a car of the racer, never for the garage number)
    cur.execute("DELETE FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", icar)
    cur.execute("UPDATE dbo.RC_CarInfo SET CarInventorySize = 0 WHERE CarIDX = ?", icar)
    n_type2 = val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CharacterID = ? AND InventoryType = 2", char)
    sets, o = call(cur, "GameDB00", "GetCarInventoryList", CharacterID=char, CarIDX=icar)
    shown = sets[0]
    need("GetCarInventoryList car: 4 columns, an equipped and a trunk row (capacity 3), Result 0, the row exists, trunk size 3",
         (len(shown[0]), sorted((r[1], r[2]) for r in shown), o["Result"], val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", icar), val("SELECT CarInventorySize FROM dbo.RC_CarInfo WHERE CarIDX = ?", icar)),
         (4, [(1, 48), (2, 3)], 0, 1, 3))
    call(cur, "GameDB00", "GetCarInventoryList", CharacterID=char, CarIDX=icar)
    call(cur, "GameDB00", "GetCarInventoryList", CharacterID=char, CarIDX=garage)
    need("GetCarInventoryList: listed again and for the garage it makes nothing more", val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CharacterID = ? AND InventoryType = 2", char), n_type2 + 1)
    other = val("SELECT TOP 1 CarIDX FROM dbo.RC_CarInfo WHERE CharacterID <> ? AND CharacterID IS NOT NULL AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList L WHERE L.CarIDX = RC_CarInfo.CarIDX AND L.InventoryType = 2)", char)
    if other is not None:
        call(cur, "GameDB00", "GetCarInventoryList", CharacterID=char, CarIDX=other)
        need("GetCarInventoryList: a car of another racer gets no trunk row", val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", other), 0)

    # 7  BuyDealItem into the trunk that was made lazily (the reason for 6)
    trunk = val("SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 2", icar)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 1000000 WHERE CharacterID = ?", char)
    _, o = call(cur, "GameDB00", "BuyDealItem", CharacterID=char, BuyDealClientID=0, CarInventoryIDX=trunk, InventoryCellNo=0, Stacking=1, Price=100, ItemID=deal_item)
    need("BuyDealItem into the lazily made trunk: Result 0, the row is there", (o["Result"], val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND ItemID = ?", trunk, deal_item)), (0, 1))

    # 8  the data batches on defective fixtures (the real rows were fixed before, so only the fixtures change)
    def new_car(size, fuel, equip, p0, p1, p2):
        return int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_CarInfo (CharacterID, CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize, LastEquipInventoryIDX, PaintID_0, PaintID_1, PaintID_2) "
                            "VALUES (?, 803, ?, 1, 1, 0, 0, ?, ?, ?, ?, ?, ?); SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, "R25x" + uuid.uuid4().hex[:6], fuel, size, equip, p0, p1, p2)[0][0][0])

    ca = new_car(0, 0, 0, BAD_ITEM, None, None)                    # no inventory rows at all
    cb = new_car(3, 50, 0, paint_ok, weird, 0)                     # an equipped inventory exists
    cc = new_car(3, 50, b_equip, paint_ok, paint_ok, paint_ok)     # in order
    eb = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType) VALUES (?, ?, 1); SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, cb)[0][0][0])
    d_bad24, d_ok25, d_bad5 = add_row(eb, 24, BAD_ITEM), add_row(eb, 25, part_ok), add_row(eb, 5, BAD_ITEM)
    for text, is_use in data_part:
        cur.execute(text)
    cur.execute("USE [GameDB00]")
    state = lambda c: tuple(rows("SELECT CarInventorySize, CONVERT(float, FuelQuantity), PaintID_0, PaintID_1, PaintID_2, CASE WHEN LastEquipInventoryIDX = 0 THEN 0 ELSE 1 END FROM dbo.RC_CarInfo WHERE CarIDX = ?", c)[0])
    need("data D2/D3/D4: car A (trunk 0, fuel 0, paint undefined, no inventory) fixed", state(ca), (3, 100.0, 0, None, None, 1))
    need("data D2/D4: car B (paint 2 defined non-paint) fixed, its own equipped row entered", (state(cb), val("SELECT LastEquipInventoryIDX FROM dbo.RC_CarInfo WHERE CarIDX = ?", cb)), ((3, 50.0, paint_ok, 0, 0, 1), eb))
    need("data D4: car A got one equipped inventory row, car B no second one", (val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 1", ca), val("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX = ? AND InventoryType = 1", cb)), (1, 1))
    need("data: car C (in order) untouched", state(cc), (3, 50.0, paint_ok, paint_ok, paint_ok, 1))
    need("data D1: undefined row in cell 24 deleted, defined cell 25 and the undefined row in cell 5 (outside 24..26) kept",
         (val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", d_bad24), val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", d_ok25),
          val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", d_bad5)), (0, 1, 1))

    # 9  the VIP products
    need("D5: the two VIP products are in category 412 and are purchasable (the view GetStockList reads)",
         (val("SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockPurchasable WHERE StockType = 412 AND StockID IN (27701, 27702)"),
          val("SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageItem WHERE (StockID = 27701 AND ItemID = 20071) OR (StockID = 27702 AND ItemID = 20072)")), (2, 2))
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
    code, data = split_file()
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
        prereq = old_definition(cur, "GameDB00", "RC627_InventoryCapacity")
        print("== prerequisite RC627_InventoryCapacity (inventory-range-fix627.sql):", "yes" if prereq else "MISSING")
        if not prereq:
            raise SystemExit("install inventory-range-fix627.py first")
        print("== GameDB00 / GlobalAccount procedures:", ", ".join(f"{n}={'yes' if old_definition(cur, db, n) else 'MISSING'}" for db, n in PROCS),
              f"| function {FUNCTION}={'yes' if old_definition(cur, 'GameDB00', FUNCTION) else 'not yet'}")
        before = counters(cur)
        print("== rows that the data batches change (counts now):")
        for k, v in before.items():
            print(f"   {k:70} {v}")
        cars = [tuple(r) for r in cur.execute(f"SELECT {CAR_COLS} FROM dbo.RC_CarInfo AS C WHERE ({D2_WHERE}) OR ({D3_WHERE}) OR ({D4_WHERE}) ORDER BY C.CarIDX").fetchall()]
        print("   cars touched by D2/D3/D4:", len(cars), [c[0] for c in cars])
        parse_check(cur, code + data)
        print("== syntax check (SET PARSEONLY ON) of every batch in round25-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round25-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round25-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        cur.execute("USE [GameDB00]")
        sig_before = signatures(cur)
        old = {}
        for db, n in PROCS:
            text = old_definition(cur, db, n)
            old[(db, n)] = text
            if text:
                (target / f"{db}.{n}.sql").write_text(text, encoding="utf-8")
        item_cols = [r[0] for r in cur.execute("SELECT name FROM sys.columns WHERE object_id = OBJECT_ID('dbo.RC_GetInventoryItem') ORDER BY column_id").fetchall()]
        d1_rows = [tuple(r) for r in cur.execute(f"SELECT G.* FROM dbo.RC_GetInventoryItem AS G WHERE {D1_WHERE} ORDER BY G.InventoryItemIDX").fetchall()]
        write_csv(target / "deleted-item-rows.csv", item_cols, d1_rows)
        write_csv(target / "car-rows-before.csv", [c.strip() for c in CAR_COLS.split(",")], cars)
        d4_cars = [c[0] for c in cars if c[7] == 0 and c[1] is not None]
        type1_before = [tuple(r) for r in cur.execute("SELECT InventoryItemIDX, CharacterID, CarIDX, InventoryType FROM dbo.RC_CarInventoryList WHERE InventoryType = 1 AND CarIDX IN (%s)" % (",".join(map(str, d4_cars)) or "NULL")).fetchall()]
        write_csv(target / "type1-rows-before.csv", ["InventoryItemIDX", "CharacterID", "CarIDX", "InventoryType"], type1_before)
        vip_before = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageProduct WHERE StockID IN (27701, 27702)").fetchval()
        print("backup:", target)
        # first pass
        for text, _ in code + data:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        after = counters(cur)
        left = {k: v for k, v in after.items() if not k.startswith(" ") and not k.startswith("D5") and v}
        if left:
            raise RuntimeError(f"defects left after the data batches: {left}")
        if after["D5 VIP products present (of 2)"] != 2:
            raise RuntimeError("VIP products missing after the data batches")
        sig_after = signatures(cur)
        if sig_after != sig_before:
            raise RuntimeError(f"a procedure signature changed: {[n for n in sig_before if sig_before[n] != sig_after[n]]}")
        snap1 = tuple(cur.execute(SNAPSHOT).fetchone())
        # undo.sql (written before the commit; the data below is what changed)
        created = [tuple(r) for r in cur.execute("SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE InventoryType = 1 AND CarIDX IN (%s)" % (",".join(map(str, d4_cars)) or "NULL")).fetchall()]
        known = {r[0] for r in type1_before}
        new_ids = sorted(r[0] for r in created if r[0] not in known)
        undo = ["-- Undo of install-round25-fix627.py --apply (servers stopped).  Run in this order; every batch is separated by GO.", "USE [GameDB00]", "GO"]
        for c in cars:
            undo.append(f"UPDATE dbo.RC_CarInfo SET PaintID_0 = {lit(c[2])}, PaintID_1 = {lit(c[3])}, PaintID_2 = {lit(c[4])}, CarInventorySize = {lit(c[5])}, FuelQuantity = {lit(c[6])}, "
                        f"LastEquipInventoryIDX = {lit(c[7])} WHERE CarIDX = {lit(c[0])};")
        if new_ids:
            undo.append("DELETE FROM dbo.RC_CarInventoryList WHERE InventoryType = 1 AND InventoryItemIDX IN (%s);" % ", ".join(map(str, new_ids)))
        undo += ["GO"]
        if d1_rows:
            undo.append("SET IDENTITY_INSERT dbo.RC_GetInventoryItem ON;")
            for r in d1_rows:
                undo.append(f"INSERT dbo.RC_GetInventoryItem ({', '.join(item_cols)}) VALUES ({', '.join(lit(v) for v in r)});")
            undo.append("SET IDENTITY_INSERT dbo.RC_GetInventoryItem OFF;")
            undo.append("GO")
        if vip_before == 0:
            undo += ["USE [GameDefinition]", "GO", "DELETE FROM dbo.RC627_StockStageItem WHERE StockID IN (27701, 27702);", "DELETE FROM dbo.RC627_StockStageProduct WHERE StockID IN (27701, 27702);", "GO"]
        for (db, n), text in old.items():
            if text:
                undo += [f"USE [{db}]", "GO", re.sub(r"^\s*CREATE\s+PROCEDURE", "ALTER PROCEDURE", text.replace("\r\n", "\n"), count=1), "GO"]
        undo += ["USE [GameDB00]", "GO", f"DROP FUNCTION dbo.{FUNCTION};   -- only after every procedure above has its old text again", "GO",
                 "-- Not undone: trunk (type 2) rows that GetCarInventoryList made later, and cars bought later with the normalised values."]
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        # self test in a savepoint
        cur.execute("SAVE TRANSACTION round25_selftest")
        print("self-test:", self_test(cur, data))
        cur.execute("ROLLBACK TRANSACTION round25_selftest")
        cur.execute("USE [GameDB00]")
        snap2 = tuple(cur.execute(SNAPSHOT).fetchone())
        if snap2 != snap1:
            raise RuntimeError(f"self-test left rows behind: {snap2} != {snap1}")
        # second pass of the data batches: nothing may change
        for text, _ in data:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        snap3 = tuple(cur.execute(SNAPSHOT).fetchone())
        if snap3 != snap1:
            raise RuntimeError(f"the second pass of the data batches changed something: {snap3} != {snap1}")
        print("second pass of the data batches: nothing changed")
        conn.commit()
        print("committed.  Counters now:", counters(cur))
        print("The procedures are read per call; restart the GameServer to publish the VIP products (cache 08).  Undo:", target / "undo.sql")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
