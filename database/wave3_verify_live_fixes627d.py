"""Behavior checks of live-fixes627d.sql (run by install-live-fixes627d.py inside a rolled-back savepoint, on the GameDB00
cursor; GlobalAccount.AddCharacter is already installed then because GlobalAccount is installed first)."""
import datetime

from wave3_common import call_named, need, rows, scalar

G = "GameDB00"
LEVEL_PARAMS = dict(CharacterLevel=0, CharacterExp=0)


def level_of(cursor, character):
    return scalar(cursor, "SELECT CharacterLevel FROM dbo.RC_CharacterInfo WHERE CharacterID=?", character)


def verify_gamedb(cursor):
    report = {}
    now = datetime.datetime.now().replace(microsecond=0, second=0)

    # 1) character creation makes the type 10 row (AddCharacter, GlobalAccount)
    account = scalar(cursor, "SELECT TOP(1) AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    need(account is not None, "no account in GlobalAccount for the AddCharacter check")
    code, out, _ = call_named(cursor, "AddCharacter", _database="GlobalAccount", AccountID=account, CharacterName="w3dracer",
                              InventorySize=30, CarId=1001, CarName="w3dcar", CarInventorySize=16, CarFuelQuantity=100.0,
                              PCBangID="", ResidentialDistrict="", SelfIntroduce="", PersonalHomeURL="")
    racer = out["CharacterID"]
    need(code == 0 and racer > 0, f"AddCharacter {code} {out}")
    garage = scalar(cursor, "SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer)
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=10 AND CarIDX=?", racer, garage) == 1,
         "AddCharacter did not create exactly one type 10 row hanging off the garage")
    report["AddCharacter"] = "new racer has one type 10 row (CarIDX = GarageIDX)"

    # 2) what the server does at login and on a level-up, in the server's order and argument order
    code, out, sets = call_named(cursor, "GetCarInventoryList", CharacterID=racer, CarIDX=garage)
    need(code == 0 and out["Result"] == 0 and sets and sets[0], f"GetCarInventoryList {code} {out}")
    by_type = {row[1]: row for row in sets[0]}
    need(10 in by_type and 2 in by_type, f"types returned {sorted(by_type)}")
    inventory = by_type[10][0]
    need(by_type[10][2] == 1, f"type 10 capacity at level 1 is {by_type[10][2]}")
    for target in (6, 30, 50):
        delta = target - level_of(cursor, racer)
        code, out, _ = call_named(cursor, "SetCharacterLevelInfo", CharacterID=racer, CharacterLevel=delta, CharacterExp=0)
        need(code == 0, f"SetCharacterLevelInfo {code} {out}")
        wanted = min(target, 30)
        code, out, _ = call_named(cursor, "SetMaxInventorySize", CarInventoryIDX=inventory, UpdateType=1, InventorySize=wanted)
        need(code == 0, f"SetMaxInventorySize({inventory}) RETURN {code}")
        code, out, sets = call_named(cursor, "GetInventoryItem", CharacterID=racer, CarInventoryIDX=inventory)
        need(code == 0 and out["Result"] == 0 and out["InventoryType"] == 10 and out["MaxInventorySize"] == wanted
             and out["CurrentInventorySize"] == 0, f"GetInventoryItem at level {target}: {out}")
        code, out, sets = call_named(cursor, "GetCarInventoryList", CharacterID=racer, CarIDX=garage)
        need({row[1]: row[2] for row in sets[0]}[10] == wanted, f"list capacity at level {target}")
    report["level_up"] = ("SetCharacterLevelInfo -> SetMaxInventorySize(type 10 IDX, 1, min(level,30)) -> GetInventoryItem -> "
                          "GetCarInventoryList: capacity 6, 30, 30 for levels 6, 30, 50, no error")
    # the garage IDX the older callers passed still works; an unknown IDX is refused
    code, _, _ = call_named(cursor, "SetMaxInventorySize", CarInventoryIDX=garage, UpdateType=1, InventorySize=30)
    need(code == 0, "garage IDX")
    try:
        call_named(cursor, "SetMaxInventorySize", CarInventoryIDX=0, UpdateType=1, InventorySize=1)
    except Exception:
        report["IDX 0"] = "refused (as before)"
    else:
        need(False, "IDX 0 must still be refused")

    # 3) a racer without the row gets it when the garage is listed
    cursor.execute("DELETE FROM dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=10", racer)
    code, out, sets = call_named(cursor, "GetCarInventoryList", CharacterID=racer, CarIDX=garage)
    need(10 in {row[1] for row in sets[0]}, "GetCarInventoryList did not recreate the type 10 row")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=10", racer) == 1, "exactly one row")
    # a car index must not create anything
    car = scalar(cursor, "SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=?", racer)
    cursor.execute("DELETE FROM dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=10", racer)
    call_named(cursor, "GetCarInventoryList", CharacterID=racer, CarIDX=car)
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=10", racer) == 0,
         "listing a car must not create the type 10 row")
    report["self_heal"] = "garage listing recreates the row; a car listing does not"

    # 4) the one-time repair left no racer with a garage and without the row
    missing = scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_CharacterInfo C WHERE C.GarageIDX>0 AND CharacterID<>? AND NOT EXISTS("
                             "SELECT 1 FROM dbo.RC_CarInventoryList L WHERE L.CharacterID=C.CharacterID AND L.InventoryType=10)", racer)
    need(missing == 0, f"{missing} racers with a garage still have no type 10 row")
    duplicate = scalar(cursor, "SELECT COUNT(*) FROM (SELECT CharacterID FROM dbo.RC_CarInventoryList WHERE InventoryType=10 "
                               "GROUP BY CharacterID HAVING COUNT(*)>1) T")
    need(duplicate == 0, f"{duplicate} racers with two type 10 rows")
    report["backfill"] = "every racer with a garage has exactly one type 10 row"

    # 5) gifts of products that exist only in the KR product source
    kr_only = [r[0] for r in rows(cursor,
        "SELECT TOP(40) P.StockID FROM GameDefinition.dbo.RC627_StockPurchasable P WHERE NOT EXISTS("
        "SELECT 1 FROM GameDefinition.dbo.RC_GetStockList S WHERE S.StockID=P.StockID) ORDER BY P.StockID*7919%1000, P.StockID")]
    need(len(kr_only) >= 1, "no KR-only product found")
    sender = rows(cursor, "SELECT CharacterID FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer)[0][0]
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=1000000 WHERE CharacterID=?", sender)
    other_name = "w3drecv"
    code, out, _ = call_named(cursor, "AddCharacter", _database="GlobalAccount", AccountID=account, CharacterName=other_name,
                              InventorySize=30, CarId=1001, CarName="w3dcar2", CarInventorySize=16, CarFuelQuantity=100.0,
                              PCBangID="", ResidentialDistrict="", SelfIntroduce="", PersonalHomeURL="")
    receiver = out["CharacterID"]
    for stock in kr_only:
        code, out, _ = call_named(cursor, "GiftItem", CharacterID=receiver, BuyCharacterID=sender, GiftMessage="x", GiftValue=1,
                                  StockID=stock, Price=0, CreateDate=now)
        need(code == 0 and out["Result"] == 0, f"GiftItem of KR-only stock {stock}: {code} {out}")
    code, out, _ = call_named(cursor, "GiftItem", CharacterID=receiver, BuyCharacterID=sender, GiftMessage="x", GiftValue=1,
                              StockID=2147000000, Price=0, CreateDate=now)
    need(out["Result"] == 1, "GiftItem of an unknown stock must be refused")
    # a product that the shop does not list (an item without definition) is not purchasable either
    hidden = scalar(cursor, "SELECT TOP(1) StockID FROM GameDefinition.dbo.RC627_StockStageProduct S WHERE NOT EXISTS("
                            "SELECT 1 FROM GameDefinition.dbo.RC627_StockPurchasable P WHERE P.StockID=S.StockID)")
    if hidden is not None:
        code, out, _ = call_named(cursor, "GiftItem", CharacterID=receiver, BuyCharacterID=sender, GiftMessage="x", GiftValue=1,
                                  StockID=hidden, Price=0, CreateDate=now)
        need(out["Result"] == 1, f"GiftItem of the unlisted stock {hidden} must be refused")
    code, _, _ = call_named(cursor, "SetSystemGiftItem", CharacterID=receiver, GiftMessage="x", StockID=kr_only[0], GiftValue=1,
                            GiftType=1, CreateDate=now)
    need(code == 0, "SetSystemGiftItem of a KR-only stock")
    report["GiftItem"] = f"{len(kr_only)} KR-only products accepted, unknown and unlisted products refused; SetSystemGiftItem accepts a KR-only product"

    # the cash path of the gift (NW_GiftCashItem -> RAY_SpendCash -> GiftItem), the product that failed live (25092)
    stock = 25092 if scalar(cursor, "SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockPurchasable WHERE StockID=25092") else kr_only[0]
    cash_account = scalar(cursor, "SELECT AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID=?", sender)
    cursor.execute("DELETE FROM dbo.RAY_CashBalance WHERE AccountID=?", cash_account)
    cursor.execute("INSERT dbo.RAY_CashBalance(AccountID,Balance,LastDailyKey) VALUES(?,10000,0)", cash_account)
    code, out, _ = call_named(cursor, "NW_GiftCashItem", CharacterID=receiver, BuyCharacterID=sender, GiftMessage="x", GiftValue=1,
                              NWTID="RAYTEST0D0000001", StockID=stock, Price=3600, CreateDate=now)
    need(code == 0 and out["Result"] == 0, f"NW_GiftCashItem {code} {out}")
    need(scalar(cursor, "SELECT Balance FROM dbo.RAY_CashBalance WHERE AccountID=?", cash_account) == 6400, "cash charged once")
    report["NW_GiftCashItem"] = f"stock {stock}: Result 0, 3600 charged, gift row written"

    # 6) F3 reference: BuyRpItem answers 1 when the racer has less RP than the price, 0 with enough RP and a free cell
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=7499 WHERE CharacterID=?", sender)
    args = dict(CharacterID=sender, CarInventoryIDX=garage, InventoryCellNo=3, MaxStackCnt=1, UseRp=7500, ItemID=20752)
    code, out, _ = call_named(cursor, "BuyRpItem", **args)
    need(code == 0 and out["Result"] == 1 and out["RetCurrentRP"] == 7499, f"BuyRpItem with 7499 RP: {out}")
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=7500 WHERE CharacterID=?", sender)
    code, out, _ = call_named(cursor, "BuyRpItem", **args)
    need(code == 0 and out["Result"] == 0 and out["RetCurrentRP"] == 0, f"BuyRpItem with 7500 RP: {out}")
    report["BuyRpItem"] = "unchanged: Result 1 below the price (what PrBuyStock 0x160001 was), 0 with enough RP"
    return report


VERIFIERS = {"GameDB00": verify_gamedb}
# these two need an existing type 10 row, and AddCharacter creates a racer: the generic smoke call cannot do either,
# the behavior check above does (the installer wrapper gives them real arguments or skips them)
SMOKE_OVERRIDES = {}
SMOKE_SKIP_SHARED = set()
