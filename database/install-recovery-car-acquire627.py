"""Install AcceptItemCar (ordinary cars) and the GetCarList / GetRentCarList fixes, and test them with the 580 argument order.

Run this only while the game servers are stopped. The installer opens one transaction, runs verify() as the
server's SQL login and rolls every fixture back. Rental cars are out of scope: they need a schema that is not approved.
"""

from contextlib import closing
from datetime import datetime
from importlib import import_module
import hashlib
import json

installer = import_module("install-recovered-procedures")

RECIPIENT, OTHER = 12585, 12579
TICKET_ITEM = 9990001            # an item id that only identifies the fixture ticket; the proc does not look it up
CAR_ID = 14
TABLES = ("RC_CarInfo", "RC_Enchant", "RC_CarInventoryList", "RC_GetInventoryItem")
OLD_LIST = """
    SELECT CONVERT(int, CarIDX), CONVERT(smallint, CarID), NickName, CONVERT(tinyint, CarType),
           CONVERT(int, LastEquipInventoryIDX), CONVERT(tinyint, CarLevel), CarExp, CarMileage,
           CONVERT(int, COALESCE(StockID, 0)), CONVERT(smalldatetime, '19000101', 112)
      FROM dbo.RC_CarInfo WHERE CharacterID = ? AND CarType = 1 ORDER BY CarIDX"""
PRE = {}


def counts(cursor):
    return tuple(cursor.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval() for t in TABLES)


def all_list_hash(cursor):
    """Hash of GetCarList for every racer that owns a car, as the server would read it."""
    digest = hashlib.sha256()
    owners = [r[0] for r in cursor.execute("SELECT DISTINCT CharacterID FROM dbo.RC_CarInfo ORDER BY CharacterID")]
    for who in owners:
        digest.update(repr((who, [tuple(r) for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", who)])).encode())
    return len(owners), digest.hexdigest()


def verify(cursor):
    def need(condition, message):
        if not condition:
            raise RuntimeError(message)

    def call(sql, args, outputs):
        marks = ",".join("?" * len(args))
        declare = "".join(f"DECLARE @o{i} {kind};" for i, kind in enumerate(outputs))
        bind = ",".join(f"@o{i} OUTPUT" for i in range(len(outputs)))
        select = ",".join(f"@o{i}" for i in range(len(outputs)))
        return tuple(cursor.execute(f"SET NOCOUNT ON; {declare} EXEC {sql} {marks}{',' if args else ''}{bind}; SELECT {select};",
                                    *args).fetchone())

    # ---- GetCarList keeps every ordinary car exactly as before (same rows, same columns, same order) ----
    owners = [r[0] for r in cursor.execute("SELECT DISTINCT CharacterID FROM dbo.RC_CarInfo ORDER BY CharacterID")]
    digest = hashlib.sha256()
    for who in owners:
        new = [tuple(r) for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", who)]
        old = [tuple(r) for r in cursor.execute(OLD_LIST, who)]
        need(new == old, f"GetCarList differs from the CarType=1 list for racer {who}")
        digest.update(repr((who, new)).encode())
    list_hash = (len(owners), digest.hexdigest())
    if PRE.get("list_hash"):
        need(list_hash == PRE["list_hash"], "GetCarList output changed compared with the pre-install procedure")

    def garage(who):
        inventory, capacity = cursor.execute("SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?",
                                             who).fetchone()
        used = {r[0] for r in cursor.execute(
            "SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", who, inventory)}
        return inventory, [c for c in range(capacity) if c not in used]

    mine, free = garage(RECIPIENT)
    theirs, _ = garage(OTHER)
    need(len(free) >= 6, "The test racer's garage has fewer than six free cells")
    cells = iter(free)

    def ticket(who=RECIPIENT, inventory=mine, item=TICKET_ITEM):
        cell = next(cells)
        row = cursor.execute("""
            INSERT dbo.RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
            OUTPUT INSERTED.InventoryItemIDX VALUES (?,?,?,0,?,0,0,'20790606',0,0,0,0)""",
                             who, inventory, cell, item).fetchval()
        cursor.execute("UPDATE dbo.RC_GetInventoryItem SET ItemIDX=InventoryItemIDX WHERE InventoryItemIDX=?", row)
        return row

    ticket_rows = lambda row: cursor.execute(
        "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", row).fetchval()
    snapshot = lambda: (counts(cursor), tuple(cursor.execute("SELECT SUM(CONVERT(bigint,CarIDX)),COUNT(*) FROM dbo.RC_CarInfo "
                                                      "WHERE CharacterID IN (?,?)", RECIPIENT, OTHER).fetchone()))
    parts, endurance = [0] * 27, [0] * 27
    parts[0], endurance[0] = 7001, 5      # front bumper
    parts[11], endurance[11] = 7002, 7    # engine
    parts[24:27] = [7003] * 3             # the three paint ids are one id

    def accept(who, stock, item, item_idx, car_inventory, car_id, name, car_type=2, level=3, exp=250,
               expire=None, size=3, fuel=10.0):
        args = [who, stock, item, item_idx, car_inventory, car_id, name, car_type, level, exp, expire] \
            + parts + endurance + [size, fuel]
        need(len(args) == 67, "AcceptItemCar fixture does not have 67 inputs")
        return call("dbo.AcceptItemCar", args, ["int", "tinyint"])

    money = cursor.execute("SELECT ISNULL(CharacterMoney,0) FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RECIPIENT).fetchval()
    before = snapshot()
    good_ticket = ticket()
    name = "획득권 시험차"

    # ---- rejections write nothing and leave the ticket where it was ----
    def rejected(label, result, expect_ticket=good_ticket):
        need(result == (0, 1), f"AcceptItemCar did not reject: {label} -> {result}")
        need(ticket_rows(expect_ticket) == 1, f"A rejected acquisition ({label}) consumed the ticket")

    frozen = snapshot()
    rejected("ticket id that does not exist", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, -1, CAR_ID, name))
    rejected("another racer's ticket", accept(OTHER, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name))
    rejected("ItemID that is not the ticket's", accept(RECIPIENT, 2924, TICKET_ITEM + 1, good_ticket, good_ticket, CAR_ID, name))
    rejected("rental car type", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name, car_type=3,
                                       expire=datetime(2030, 1, 1)))
    rejected("car type 1", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name, car_type=1))
    rejected("car id 0", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, 0, name))
    rejected("level 256", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name, level=256))
    rejected("unknown racer", accept(-1, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name))
    need(snapshot() == frozen, "A rejected AcceptItemCar changed rows")

    # a name that the racer already uses: ChkExistCarName and AcceptItemCar agree
    used_name = cursor.execute("SELECT TOP(1) NickName FROM dbo.RC_CarInfo WHERE CharacterID=? AND LEN(NickName)>0",
                               RECIPIENT).fetchval()
    need(used_name is not None, "The test racer owns no named car for the duplicate-name check")
    need(call("dbo.ChkExistCarName", [RECIPIENT, used_name], ["tinyint"]) == (1,)
         and call("dbo.ChkExistCarName", [RECIPIENT, name], ["tinyint"]) == (0,), "ChkExistCarName does not report the names as expected")
    rejected("name the racer already uses", accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, used_name))
    need(snapshot() == frozen, "A name rejection changed rows")

    # ---- the accepted acquisition: ticket consumed, same rows as the gifted car, no payment ----
    # @ItemIDX is deliberately not the ticket's: the server does not require it to match.
    car, result = accept(RECIPIENT, 2924, TICKET_ITEM, 123456789, good_ticket, CAR_ID, name, expire=datetime(2030, 1, 1, 12, 0))
    need(result == 0 and car > 0, f"AcceptItemCar did not accept a valid ticket: {(car, result)}")
    need(ticket_rows(good_ticket) == 0, "The acquisition ticket was not consumed")
    row = cursor.execute("""SELECT CarID,NickName,CarType,CarLevel,CarExp,CarInventorySize,CarMileage,CharacterID,StockID,
                                   CONVERT(float,FuelQuantity),LastEquipInventoryIDX,PaintID_0,PaintID_1,PaintID_2,RentCarExpireDate
                              FROM dbo.RC_CarInfo WHERE CarIDX=?""", car).fetchone()
    need(row is not None and tuple(row[:10]) == (CAR_ID, name, 2, 3, 250, 3, 0, RECIPIENT, 2924, 10.0)
         and tuple(row[11:14]) == (7003, 7003, 7003) and row[14] is None, f"The new car row is wrong: {tuple(row) if row else None}")
    types = cursor.execute("SELECT InventoryType,InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE CarIDX=? ORDER BY InventoryType",
                           car).fetchall()
    need([t[0] for t in types] == [1, 2] and row[10] == types[0][1], "The new car's inventories or LastEquipInventoryIDX are wrong")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_Enchant WHERE CarIDX=? AND EnchantLevel=1", car).fetchval() == 1,
         "The new car has no enchant row")
    parts_rows = cursor.execute("""SELECT InventoryCellNo,ItemID,CurEndurance,MaxEndurance,ItemIDX-InventoryItemIDX,ExpireDate
                                     FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=? ORDER BY InventoryCellNo""",
                                row[10]).fetchall()
    need([tuple(p[:5]) for p in parts_rows] == [(0, 7001, 5, 5, 0), (11, 7002, 7, 7, 0), (24, 7003, 0, 0, 0),
                                                 (25, 7003, 0, 0, 0), (26, 7003, 0, 0, 0)]
         and all(p[5] == datetime(2079, 6, 6) for p in parts_rows), "The installed parts were not granted as BuyCar does")
    need(cursor.execute("SELECT ISNULL(CharacterMoney,0) FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RECIPIENT).fetchval() == money,
         "Acquiring a car changed the racer's money")
    after = counts(cursor)
    # car, enchant, two inventories, five parts (the ticket row was added and consumed)
    need(tuple(a - b for a, b in zip(after, before[0])) == (1, 1, 2, 5), f"Row deltas are wrong: {before[0]} -> {after}")

    # the server re-reads both lists after the acquisition
    listed = {r[0]: tuple(r) for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", RECIPIENT)}
    need(car in listed and listed[car][3] == 2 and listed[car][1] == CAR_ID and listed[car][2] == name and listed[car][4] == row[10]
         and listed[car][8] == 2924, "GetCarList does not show the new car with CarType 2")
    need([tuple(r) for r in cursor.execute(OLD_LIST, RECIPIENT)] == [v for k, v in listed.items() if v[3] == 1],
         "The CarType=1 cars changed after the acquisition")
    rent_columns = []
    for state in (1, 0):
        cursor.execute("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,?", RECIPIENT, state)
        need(cursor.description is not None and len(cursor.description) == 14, f"GetRentCarList({state}) does not return 14 columns")
        rent_columns = [c[0] for c in cursor.description]
        need(cursor.fetchall() == [], f"GetRentCarList({state}) returned a row")
    shape = [r[0] for r in cursor.execute("""
        SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID('dbo.GetRentCarList','P'),0)
        ORDER BY column_ordinal""")]
    expected = ["int", "smallint", "nvarchar(50)", "tinyint", "int", "tinyint", "int", "smalldatetime", "bigint",
                "int", "int", "int", "int", "smalldatetime"]
    need(shape == expected, f"GetRentCarList column types differ from the native row class: {shape}")

    # a second ticket, the same name now refused, a different name accepted (name scope matches ChkExistCarName)
    second_ticket = ticket()
    rejected("the name the first new car took", accept(RECIPIENT, 2924, TICKET_ITEM, 0, second_ticket, CAR_ID, name),
             expect_ticket=second_ticket)
    again, result = accept(RECIPIENT, 2924, TICKET_ITEM, 0, second_ticket, CAR_ID, name + " 2", size=0)
    need(result == 0 and again > car and ticket_rows(second_ticket) == 0, "A second ticket was not accepted")
    need(sorted(r[0] for r in cursor.execute("SELECT InventoryType FROM dbo.RC_CarInventoryList WHERE CarIDX=?", again)) == [1],
         "A car without a trunk got one")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_CarInfo WHERE CharacterID=? AND CarType=2", RECIPIENT).fetchval() == 2,
         "The racer does not own the two acquired cars")
    need(accept(RECIPIENT, 2924, TICKET_ITEM, good_ticket, good_ticket, CAR_ID, name + " 3") == (0, 1),
         "A consumed ticket was accepted again")
    return {"ticket_consumed_once": True, "car_rows_like_buycar_and_gift": True, "no_payment": True,
            "rejected_without_change": ["no ticket", "other racer's ticket", "item id mismatch", "duplicate name",
                                        "rental car type 3", "car type 1", "car id 0", "level 256", "unknown racer"],
            "item_idx_not_compared": True, "rent_list_columns": len(rent_columns), "rent_list_rows_with_type2_car": 0,
            "get_car_list_identical_for_type1_racers": list_hash[0], "get_car_list_sha256_new": list_hash[1],
            "get_car_list_identical_to_pre_install": bool(PRE.get("list_hash")),
            "rental_car_type_3": "refused with Result 1 (no schema for expiry date)", "client_acceptance": "untested"}


if __name__ == "__main__":
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        probe = connection.cursor()
        probe.execute("USE [GameDB00]")
        prior = probe.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.GetCarList','P'))").fetchval()
        PRE["counts"] = counts(probe)
        if "CarType = 1" in prior:
            PRE["list_owners"], digest = all_list_hash(probe)
            PRE["list_hash"] = (PRE["list_owners"], digest)
        connection.rollback()
    installer.install("car-acquire627.sql", "GameDB00", verify, "car-acquire.json")
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        probe = connection.cursor()
        probe.execute("USE [GameDB00]")
        post = counts(probe)
        connection.rollback()
    path = installer.RUN / "kr-db-recovery-batches" / "car-acquire.json"
    report = json.loads(path.read_text(encoding="utf-8"))
    report["row_counts_before"] = dict(zip(TABLES, PRE["counts"]))
    report["row_counts_after"] = dict(zip(TABLES, post))
    report["no_fixture_rows_left"] = post == PRE["counts"]
    path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if post != PRE["counts"]:
        raise RuntimeError(f"Fixture rows remain: {PRE['counts']} -> {post}")
    print("row counts unchanged:", post)
