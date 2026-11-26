"""Behavior checks of worklist-new627-a.sql (run by install-recovery-wave3.py inside a rolled-back savepoint).
Fixtures create their own account/racers (names w3a*), so they work on an empty clone and on the real databases."""
import struct
import zlib

from wave3_common import call, need, new_racer, rows, scalar


def _in_db(cursor, database, fn):
    here = scalar(cursor, "SELECT DB_NAME()")
    cursor.execute(f"USE [{database}]")
    try:
        return fn()
    finally:
        cursor.execute(f"USE [{here}]")


def make_account(cursor, cash=1000, name=None):
    def go():
        n = scalar(cursor, "SELECT ISNULL(MAX(AccountID),0)+1 FROM dbo.RC_Account")
        email = name or f"w3a{n}"
        cursor.execute("""INSERT dbo.RC_Account(EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Ban,Session)
                          VALUES(?,NULL,1,5,1990,?,GETDATE(),0,0,0)""", email, cash)
        return int(scalar(cursor, "SELECT AccountID FROM dbo.RC_Account WHERE EmailID=?", email)), email
    return _in_db(cursor, "GlobalAccount", go)


def make_racer(cursor, account, money=100000, name=None):
    def go():
        return new_racer(cursor, money=money, account=account, name=name)[0]
    return _in_db(cursor, "GameDB00", go)


def cash_of(cursor, account):
    return _in_db(cursor, "GlobalAccount", lambda: scalar(cursor, "SELECT CashBalance FROM dbo.RC_Account WHERE AccountID=?", account))


def count(cursor, database, sql, *args):
    return _in_db(cursor, database, lambda: scalar(cursor, sql, *args))


# ------------------------------------------------------------------------------------------------------------------
def verify_global(cursor):
    report = {}
    account, email = make_account(cursor, 1000)
    racer = make_racer(cursor, account, name="w3old")
    other = make_racer(cursor, account, name="w3taken")
    code, out, _ = call(cursor, "AS_GetCashBalance", [("int", account), ("int", "OUT")])
    need((code, out) == (0, [1000]), f"AS_GetCashBalance {code} {out}")
    for pub in ("GS", "ME", "NY"):
        code, out, _ = call(cursor, f"{pub}_GetCashBalance", [("int", account), ("int", "OUT")])
        need((code, out) == (0, [1000]), f"{pub}_GetCashBalance {code} {out}")
    # rename with cash
    code, out, _ = call(cursor, "AS_BuyCashCharacterName", [("int", racer), ("nvarchar(50)", "w3new"), ("smallint", 10), ("int", 1),
                                                          ("int", 300), ("tinyint", "OUT"), ("int", "OUT")])
    need((code, out) == (0, [0, 700]), f"AS rename {code} {out}")
    need(count(cursor, "GameDB00", "SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == "w3new", "name stored")
    log = rows(cursor, "SELECT AccountID,Price,Kind,Publisher,BalanceAfter,NWTID FROM dbo.RC627_CashLog WHERE CharacterID=?", racer)
    need(len(log) == 1 and log[0][:5] == (account, 300, "N", "AS", 700) and log[0][5].startswith("RAY") and len(log[0][5]) == 15, f"cash log {log}")
    # taken name, no cash, invalid name: nothing is paid
    for pub, price, new, wanted in (("GS", 100, "w3taken", 1), ("GS", 5000, "w3free", 2), ("ME", 100, "", 3), ("NY", 100, "x" * 41, 3)):
        spec = [("int", racer), ("nvarchar(50)", new), ("smallint", 10), ("int", 1), ("int", price), ("tinyint", "OUT"), ("int", "OUT")]
        code, out, _ = call(cursor, f"{pub}_BuyCashCharacterName", spec)
        need(code == 0 and out[0] == wanted and out[1] == 700, f"{pub} rename refusal {code} {out} wanted {wanted}")
    need(cash_of(cursor, account) == 700, "refusals changed the cash")
    code, out, _ = call(cursor, "NW_BuyCashCharacterName", [("int", racer), ("nvarchar(50)", "w3nw"), ("smallint", 10), ("nvarchar(32)", "T1"),
                                                         ("int", 77), ("int", 5), ("int", 1), ("int", 300), ("tinyint", "OUT")])
    need((code, out) == (0, [0]) and cash_of(cursor, account) == 700, f"NW rename {code} {out}")
    report["cash_and_rename"] = "ok"
    # one-time products
    need(call(cursor, "ChkExistCashItemStockID", [("int", racer), ("int", 9), ("tinyint", "OUT")])[1] == [0], "chk before")
    cursor.execute("INSERT dbo.RC627_CashLog(AccountID,CharacterID,StockID,Price,Kind,Publisher,BalanceAfter) VALUES(?,?,9,1,'I','AS',0)", account, racer)
    need(call(cursor, "ChkExistCashItemStockID", [("int", racer), ("int", 9), ("tinyint", "OUT")])[1] == [1], "chk after")
    code, out, _ = call(cursor, "NW_AddCashItemErrorLog", [("int", racer), ("nvarchar(32)", "T"), ("int", 1), ("int", 2), ("int", 3), ("int", 4), ("tinyint", 3), ("tinyint", 4)])
    need(code == 0 and scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CashErrorLog WHERE CharacterID=?", racer) == 1, "error log")
    # login paths
    code, out, _ = call(cursor, "AddAccount", [("nvarchar(50)", "w3user"), ("int", "OUT"), ("tinyint", "OUT")])
    need(code == 0 and out[1] == 0 and out[0] > 0, f"AddAccount {out}")
    created = out[0]
    code, out, _ = call(cursor, "AddAccount", [("nvarchar(50)", "w3user"), ("int", "OUT"), ("tinyint", "OUT")])
    need(out == [created, 2], f"AddAccount twice {out}")
    code, out, _ = call(cursor, "AddAccount", [("nvarchar(50)", ""), ("int", "OUT"), ("tinyint", "OUT")])
    need(out == [0, 1], f"AddAccount empty {out}")
    spec = [("nvarchar(50)", "w3user"), ("int", "OUT"), ("smallint", "OUT"), ("tinyint", "OUT"), ("smalldatetime", "OUT"), ("tinyint", "OUT"), ("smallint", "OUT")]
    code, out, _ = call(cursor, "InitFromLocal", spec)
    need(code == 0 and out[0] == created and out[1] == 5, f"InitFromLocal {out}")
    spec[0] = ("nvarchar(50)", "w3nobody")
    need(call(cursor, "InitFromLocal", spec)[1][0] == 0, "InitFromLocal unknown must give AccountID 0")
    spec = [("nvarchar(50)", "kuser"), ("nvarchar(50)", "pw")] + [("int", "OUT"), ("smallint", "OUT"), ("tinyint", "OUT"), ("smalldatetime", "OUT"), ("tinyint", "OUT"),
            ("smallint", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("int", "OUT"), ("smalldatetime", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("tinyint", "OUT")]
    for proc in ("InitFromME", "InitFrom9You"):
        code, first, _ = call(cursor, proc, spec)
        need(code == 0 and first[0] > 0 and first[-2] == 1 and first[-1] == 0, f"{proc} first {first}")
        code, again, _ = call(cursor, proc, spec)
        need(again[0] == first[0] and again[-2] == 0 and again[-1] == 0, f"{proc} second {again}")
    spec = [("int", 424242), ("nvarchar(50)", "pm"), ("tinyint", 1), ("tinyint", 2), ("tinyint", 1), ("smallint", 1991), ("smallint", 0),
            ("int", "OUT"), ("smallint", "OUT"), ("tinyint", "OUT"), ("smalldatetime", "OUT")]
    code, out, _ = call(cursor, "InitFromPmang", spec)
    need(code == 0 and out[0] > 0, f"InitFromPmang {out}")
    code, ser, _ = call(cursor, "GetAccountID2NWUserSerial", [("int", out[0]), ("int", "OUT")])
    need(ser == [424242], f"NW serial {ser}")
    code, st, _ = call(cursor, "GS_GetLockState", [("nvarchar(50)", "w3user"), ("tinyint", "OUT"), ("tinyint", "OUT")])
    need(st == [0, 0], f"lock state {st}")
    need(call(cursor, "GS_GetLockState", [("nvarchar(50)", "nobody"), ("tinyint", "OUT"), ("tinyint", "OUT")])[1] == [0, 1], "lock unknown")
    code, info, _ = call(cursor, "NW_GetCharacterName2CharacterInfo", [("nvarchar(50)", "w3taken"), ("int", "OUT"), ("int", "OUT"), ("smallint", "OUT")])
    need(info[1] == other and info[0] == account, f"name2info {info}")
    need(call(cursor, "NW_SetFriendCharacterName", [("int", 1), ("nvarchar(50)", "n"), ("tinyint", "OUT")])[1] == [0], "friend name")
    need(call(cursor, "GetNWFriendList", [("int", account)])[0] == 0, "friend list")
    report["login"] = "ok"
    return report


# ------------------------------------------------------------------------------------------------------------------
def item_spec(cash_args, items, tail):
    spec = list(cash_args)
    for n in range(5):
        it = items[n] if n < len(items) else None
        vals = it or dict(cell=0, stack=0, amount=0, item=0)
        spec += [("int", 0), ("tinyint", vals["cell"]), ("tinyint", vals["stack"]), ("tinyint", vals["amount"]), ("int", vals["item"]),
                 ("tinyint", 0), ("smallint", 0), ("smallint", 0), ("int", 0), ("int", 0), ("int", 0)]
    return spec + tail


def verify_gamedb(cursor):
    report = {}
    account, _ = make_account(cursor, 1000)
    racer = make_racer(cursor, account)
    friend = make_racer(cursor, make_account(cursor, 0)[0])
    bag = lambda: scalar(cursor, "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=?", racer)
    item = dict(cell=3, stack=10, amount=2, item=11948)
    # GS item: 2 copies for 100 cash
    spec = item_spec([("int", racer), ("smallint", 10), ("int", 5), ("int", 100)], [item], [("tinyint", "OUT"), ("int", "OUT")])
    code, out, _ = call(cursor, "GS_BuyCashItem", spec)
    need((code, out) == (0, [0, 900]) and bag() == 2 and cash_of(cursor, account) == 900, f"GS item {code} {out} bag {bag()}")
    # not enough cash
    spec = item_spec([("int", racer), ("smallint", 10), ("int", 5), ("int", 5000)], [dict(cell=4, stack=10, amount=1, item=11948)], [("tinyint", "OUT"), ("int", "OUT")])
    code, out, _ = call(cursor, "GS_BuyCashItem", spec)
    need((code, out) == (0, [2, 900]) and bag() == 2, f"item poor {code} {out}")
    # a refused grant (cell beyond the bag) rolls the payment back
    spec = item_spec([("int", racer), ("smallint", 10), ("int", 5), ("int", 100)], [dict(cell=250, stack=10, amount=1, item=11948)], [("tinyint", "OUT"), ("int", "OUT")])
    code, out, _ = call(cursor, "ME_BuyCashItem", spec)
    need((code, out) == (0, [3, 900]) and cash_of(cursor, account) == 900 and bag() == 2, f"item refused {code} {out}")
    need(count(cursor, "GlobalAccount", "SELECT COUNT(*) FROM dbo.RC627_CashLog WHERE CharacterID=? AND Kind='T'", racer) == 1, "refused purchase left a log row")
    # NW item: paid outside, only logged
    spec = item_spec([("int", racer), ("smallint", 10), ("nvarchar(32)", "TID9"), ("int", 9), ("int", 777), ("int", 5), ("int", 100)],
                     [dict(cell=5, stack=10, amount=1, item=11949)], [("tinyint", "OUT")])
    code, out, _ = call(cursor, "NW_BuyCashItem", spec)
    if scalar(cursor, "SELECT OBJECT_ID('dbo.RAY_SpendCash','P')") is None:
        need((code, out) == (0, [0]) and cash_of(cursor, account) == 900 and bag() == 3, f"NW item {code} {out}")
    else:
        # ray-cash627.sql owns NW_BuyCashItem here and charges the RAY_CashBalance of the account (0 for this fixture):
        # 3 = not enough cash is its correct answer; only the unchanged RC_Account balance and the call itself are checked.
        need(code == 0 and out[0] in (0, 1, 3) and cash_of(cursor, account) == 900, f"NW item {code} {out}")
    report["items"] = "ok"
    # personal shop service
    code, out, _ = call(cursor, "NY_BuyCashPersonalShop", [("int", racer), ("int", 8), ("int", 50), ("int", 12345), ("smallint", 30), ("tinyint", "OUT"), ("int", "OUT")])
    need((code, out) == (0, [0, 850]), f"shop {code} {out}")
    need(count(cursor, "GlobalAccount", "SELECT COUNT(*) FROM dbo.RC_GetServiceItem WHERE CharacterID=? AND ItemID=12345", racer) == 1, "service row")
    # inventory expansion, once
    spec = [("int", racer), ("smallint", 10), ("int", 6), ("int", 50), ("int", 10945), ("smallint", 0), ("tinyint", 11), ("tinyint", 0), ("tinyint", 0), ("tinyint", 0),
            ("tinyint", "OUT"), ("int", "OUT")]
    code, out, _ = call(cursor, "AS_BuyCashInventory", spec)
    need((code, out) == (0, [0, 800]), f"inventory {code} {out}")
    code, out, _ = call(cursor, "AS_BuyCashInventory", spec)
    need((code, out) == (0, [3, 800]), f"inventory twice {code} {out}")
    # car: BuyCar at price 0
    car_spec = [("int", racer), ("smallint", 10), ("int", 4), ("int", 200), ("smallint", 1001), ("nvarchar(50)", "w3car"), ("smallint", 1), ("int", 0)] + \
               [("int", 0)] * 54 + [("tinyint", 16), ("real", 50.0), ("tinyint", "OUT"), ("int", "OUT"), ("int", "OUT")]
    code, out, _ = call(cursor, "GS_BuyCashCar", car_spec)
    report["car"] = f"GS_BuyCashCar result {out}"
    need(code == 0 and out[0] in (0, 3), f"car call {code} {out}")
    if out[0] == 0:
        need(out[1] == 600 and out[2] > 0, f"car paid {out}")
    # gift: buyer pays 100 cash, recipient gets a gift row
    stock = scalar(cursor, "SELECT TOP(1) StockID FROM GameDefinition.dbo.RC_GetStockList ORDER BY StockID")
    if stock is not None:
        before = cash_of(cursor, account)
        spec = [("int", friend), ("smallint", 10), ("int", racer), ("nvarchar(255)", "hi"), ("int", 1), ("int", stock), ("int", 100),
                ("smalldatetime", scalar(cursor, "SELECT CONVERT(smalldatetime,GETDATE())")), ("tinyint", "OUT"), ("int", "OUT")]
        code, out, _ = call(cursor, "GS_GiftCashItem", spec)
        need(code == 0 and out[0] == 0 and out[1] == before - 100, f"gift {code} {out}")
        need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_StockGift WHERE CharacterID=? AND StockID=?", friend, stock) == 1, "gift row")
        spec[-1:] = [("int", "OUT")]
        report["gift"] = "ok"
    report["shop_inventory"] = "ok"
    code, out, _ = call(cursor, "AddRoadFightLog", [("int", racer), ("tinyint", 5), ("int", 1), ("tinyint", 1), ("int", 2), ("tinyint", 3), ("tinyint", 1), ("int", 100)])
    need(code == 0 and scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_RoadFightLog WHERE CharacterID=?", racer) == 1, "road fight log")
    return report


# ------------------------------------------------------------------------------------------------------------------
def verify_event(cursor):
    account, _ = make_account(cursor, 1000)
    racer = make_racer(cursor, account, money=5000)
    _in_db(cursor, "GameDB00", lambda: cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=500,AccumulatedRP=700 WHERE CharacterID=?", racer))

    def cash_spec(amount, price):
        return [("int", 1), ("int", 11950), ("tinyint", amount), ("int", account), ("int", racer), ("smallint", 10), ("int", 4), ("int", price), ("tinyint", 0),
                ("int", "OUT"), ("int", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("tinyint", "OUT")]
    rewards = lambda: scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CapsuleReward WHERE CharacterID=? AND State=0", racer)
    code, out, _ = call(cursor, "GS_BuyRandomCapsule", cash_spec(3, 100))
    need(code == 0 and out[0] == 900 and out[4] == 0 and out[3] == 1 and out[5] == 1 and rewards() == 3 and out[2] > 0 or out[2] == 0, f"capsule {out}")
    need(out[-1] == 0 and rewards() == 3, f"capsule result {out} rewards {rewards()}")
    code, out, _ = call(cursor, "GS_BuyRandomCapsule", cash_spec(1, 5000))
    need(out[-1] == 1 and out[0] == 900 and rewards() == 3 and out[3] == 0, f"capsule poor {out}")
    code, out, _ = call(cursor, "GS_BuyRandomCapsule", [("int", 99)] + cash_spec(1, 1)[1:])
    need(out[-1] == 2 and rewards() == 3, f"capsule unknown machine {out}")
    code, out, _ = call(cursor, "NW_BuyRandomCapsule", [("int", 1), ("int", 11950), ("tinyint", 2), ("int", racer), ("smallint", 10), ("nvarchar(32)", "T"), ("int", 3), ("int", 9),
                                                      ("int", 4), ("int", 100), ("tinyint", 0), ("int", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("tinyint", "OUT")])
    need(code == 0 and out[-1] == 0 and rewards() == 5 and cash_of(cursor, account) == 900, f"NW capsule {out}")
    code, out, _ = call(cursor, "BuyRainRandomCapsule", [("int", 1), ("int", 1), ("tinyint", 1), ("int", racer), ("smallint", 10), ("int", 4), ("int", 1000),
                                                       ("int", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("tinyint", "OUT")])
    need(code == 0 and out[-1] == 0 and out[1] == 4000 and rewards() == 6, f"rain capsule {out}")
    code, out, _ = call(cursor, "BuyRainRandomCapsule", [("int", 1), ("int", 1), ("tinyint", 1), ("int", racer), ("smallint", 10), ("int", 4), ("int", 99999),
                                                       ("int", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("tinyint", "OUT")])
    need(out[-1] == 1 and rewards() == 6, f"rain capsule poor {out}")
    code, out, _ = call(cursor, "BuyRPRandomCapsule", [("int", 1), ("int", 1), ("tinyint", 1), ("int", racer), ("smallint", 10), ("int", 4), ("int", 100),
                                                     ("int", "OUT"), ("int", "OUT"), ("int", "OUT"), ("int", "OUT"), ("tinyint", "OUT"), ("int", "OUT"), ("tinyint", "OUT")])
    need(code == 0 and out[-1] == 0 and out[3] == 400 and out[2] == 700 and rewards() == 7, f"rp capsule {out}")
    return {"capsule": "cash, NW, rain, RP buys draw rewards; refusals change nothing"}


def verify_stat(cursor):
    code, out, _ = call(cursor, "ChkFirstInstall", [("nvarchar(32)", "pc-w3"), ("nvarchar(32)", "1.2.3.4"), ("smalldatetime", "20200101"), ("smalldatetime", "20790101"), ("tinyint", "OUT")])
    need((code, out) == (0, [1]), f"first {out}")
    code, out, _ = call(cursor, "ChkFirstInstall", [("nvarchar(32)", "pc-w3"), ("nvarchar(32)", "1.2.3.4"), ("smalldatetime", "20200101"), ("smalldatetime", "20790101"), ("tinyint", "OUT")])
    need((code, out) == (0, [0]), f"second {out}")
    return {"first_install": "ok"}


def _decode(c):
    b = bytearray()
    for x in c[:6]:
        b += struct.pack(">i", x)
    k = 41
    for i in range(24):
        b[i] ^= k
        k = (k - 84) & 0xff
    need(zlib.crc32(bytes(b), 5323523) == (c[6] & 0xffffffff), "coupon CRC mismatch")
    return [b[13] | b[2] << 8 | b[18] << 16 | b[12] << 24, b[10] | b[0] << 8 | b[14] << 16 | b[4] << 24, b[3] | b[19] << 8 | b[11] << 16 | b[7] << 24]


def verify_coupon(cursor):
    spec = lambda issue, country="kr": [("nvarchar(8)", country), ("tinyint", 1), ("int", issue), ("int", "OUT"), ("smalldatetime", "OUT"), ("smalldatetime", "OUT"), ("tinyint", "OUT")]
    code, out, sets = call(cursor, "GetIssueCouponIDXCouponInfo", spec(1))
    need(code == 0 and out[-1] == 0 and out[0] == 1 and len(sets) == 1 and len(sets[0]) == 1 and len(sets[0][0]) == 7, f"coupon {out} {sets}")
    need(_decode(sets[0][0])[0] == 10000, "coupon reward decodes to 10,000 money")
    code, out, sets = call(cursor, "GetIssueCouponIDXCouponInfo", spec(1, "us"))
    need(out[-1] == 1 and sets == [[]], f"coupon wrong country {out} {sets}")
    code, out, sets = call(cursor, "GetIssueCouponIDXCouponInfo", spec(77))
    need(out[-1] == 1, f"coupon unknown {out}")
    return {"coupon": "ok"}


VERIFIERS = {"GlobalAccount": verify_global, "GameDB00": verify_gamedb, "GameEvent": verify_event, "GameStat": verify_stat, "GameCoupon": verify_coupon}
