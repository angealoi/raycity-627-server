"""Install the four gift acceptance procedures and test them with the argument order the 580 server sends.

Run this only while the game servers are stopped. The installer opens one transaction, runs verify() as the
server's SQL login and rolls every fixture back.
"""

from contextlib import closing
from importlib import import_module
import hashlib
import json
from pathlib import Path
import tempfile

installer = import_module("install-recovered-procedures")

# AcceptGiftInventory was first installed from the A variant (expansion attached to the last driven car). The shared
# installer only replaces a procedure whose installed hash is in its audit baseline; that exact earlier text is added to
# a temporary copy of the baseline and nothing else. GetCarInventoryList and GetInventoryItem are already baselined.
PRIOR_ACCEPT_GIFT_INVENTORY = "38a9598a7ce5f54bd8a4b8c772af514009ef557c7a4f7c7e9ab6f74e57db8d45"

RECIPIENT, OTHER = 12585, 12579
ITEM_STOCK, ITEM_ID = 1404, 6799          # StockType 111, one permanent item
INVENTORY_STOCK, INVENTORY_ITEM = 2693, 10945   # StockType 301, seven days
SHOP_STOCK, SHOP_ITEM, SHOP_DAYS = 4579, 11565, 90   # StockType 302
CAR_STOCK, CAR_ID = 2924, 14              # StockType 100, required level 1


def verify(cursor):
    def need(condition, message):
        if not condition:
            raise RuntimeError(message)

    def gift(who, stock):
        return cursor.execute("""
            SET NOCOUNT ON;
            INSERT dbo.RC627_StockGift
                (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
            VALUES(?,0,N'',?,N'gift accept test',1245791051,4,GETDATE());
            SELECT CONVERT(int,SCOPE_IDENTITY());
        """, who, stock).fetchval()

    def state(idx):
        return cursor.execute("SELECT GiftState FROM dbo.RC627_StockGift WHERE GiftIDX=?", idx).fetchval()

    def call(sql, args, outputs):
        marks = ",".join("?" * len(args))
        declare = "".join(f"DECLARE @o{i} {kind};" for i, kind in enumerate(outputs))
        bind = ",".join(f"@o{i} OUTPUT" for i in range(len(outputs)))
        select = ",".join(f"@o{i}" for i in range(len(outputs)))
        row = cursor.execute(f"SET NOCOUNT ON; {declare} EXEC {sql} {marks}{',' if args else ''}{bind}; SELECT {select};",
                             *args).fetchone()
        return tuple(row)

    garage = lambda who: cursor.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", who).fetchval()

    def free_cells(who, inventory, count):
        capacity = cursor.execute("SELECT InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?", who).fetchval()
        used = {r[0] for r in cursor.execute(
            "SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?",
            who, inventory)}
        cells = [c for c in range(capacity) if c not in used][:count]
        need(len(cells) == count, "The test racer's garage has no free cells")
        return cells, capacity

    def item_count(who, inventory, cell, item):
        return cursor.execute("""SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
            WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=?""",
                              who, inventory, cell, item).fetchval()

    # ---- AcceptGiftItem: 58 parameters in the 580 order; slots 02..05 carry only Amount=0 ----
    def accept_item(who, idx, inventory, cell, item, amount=1, max_stack=1, duration=0):
        args = [who, idx, inventory, cell, max_stack, amount, item, 1, 0, duration, 0, 0, 0]
        args += ([None, None, None, 0] + [None] * 7) * 4
        need(len(args) == 57, "AcceptGiftItem fixture does not have 57 inputs")
        return call("dbo.AcceptGiftItem", args, ["tinyint"])[0]

    mine, theirs = garage(RECIPIENT), garage(OTHER)
    (cell_a, cell_b), capacity = free_cells(RECIPIENT, mine, 2)
    (other_cell,), _ = free_cells(OTHER, theirs, 1)
    first = gift(RECIPIENT, ITEM_STOCK)
    before = item_count(RECIPIENT, mine, cell_a, ITEM_ID)
    need(accept_item(RECIPIENT, first, mine, cell_a, ITEM_ID) == 0, "AcceptGiftItem did not accept a pending gift")
    need(item_count(RECIPIENT, mine, cell_a, ITEM_ID) == before + 1, "AcceptGiftItem did not grant exactly one item")
    need(state(first) == 1, "AcceptGiftItem did not move the gift from state 3 to 1")
    need(cursor.execute("""SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
            WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=? AND ItemIDX=InventoryItemIDX
              AND ExpireDate='20790606'""", RECIPIENT, mine, cell_a, ITEM_ID).fetchval() == before + 1,
         "The granted item row does not follow the BuyItem row rules")
    need(accept_item(RECIPIENT, first, mine, cell_b, ITEM_ID) == 1, "A second acceptance of the same gift succeeded")
    need(item_count(RECIPIENT, mine, cell_b, ITEM_ID) == 0, "A rejected acceptance still granted an item")
    second = gift(RECIPIENT, ITEM_STOCK)
    need(accept_item(OTHER, second, theirs, other_cell, ITEM_ID) == 1, "Another racer accepted a gift that is not theirs")
    for label, result in (
        ("wrong item", accept_item(RECIPIENT, second, mine, cell_b, ITEM_ID + 1)),
        ("wrong quantity", accept_item(RECIPIENT, second, mine, cell_b, ITEM_ID, amount=2, max_stack=5)),
        ("occupied full cell", accept_item(RECIPIENT, second, mine, cell_a, ITEM_ID)),
        ("cell outside the inventory", accept_item(RECIPIENT, second, mine, min(capacity, 255), ITEM_ID)),
        ("inventory of another racer", accept_item(RECIPIENT, second, theirs, other_cell, ITEM_ID)),
    ):
        need(result == 1, f"AcceptGiftItem accepted a {label}")
    need(state(second) == 3 and item_count(RECIPIENT, mine, cell_b, ITEM_ID) == 0
         and item_count(OTHER, theirs, other_cell, ITEM_ID) == 0, "A rejected AcceptGiftItem changed the gift or inventory")
    need(accept_item(RECIPIENT, second, mine, cell_b, ITEM_ID) == 0 and state(second) == 1,
         "The gift was not acceptable after the rejected attempts")

    # ---- AcceptGiftInventory: types 11..14, found through the garage the way the server reloads them ----
    def accept_inventory(who, idx, item, types):
        types = list(types) + [None] * (4 - len(types))
        return call("dbo.AcceptGiftInventory", [who, idx, item, 7] + types, ["tinyint"])[0]

    def expansion_rows(who):
        return cursor.execute("""SELECT InventoryType,CarIDX,InventoryItemIDX FROM dbo.RC_CarInventoryList
            WHERE CharacterID=? AND InventoryType BETWEEN 10 AND 15 ORDER BY InventoryType""", who).fetchall()

    def exec_sets(sql, *args):
        """Every result set of a batch in order (statements without columns are skipped)."""
        cursor.execute(sql, *args)
        found = []
        while True:
            if cursor.description is not None:
                found.append([tuple(row) for row in cursor.fetchall()])
            if not cursor.nextset():
                return found

    def server_reload(who):
        """GetCarInventoryList(CharacterID, GarageIDX) exactly as 0x00532240 calls it, then the this[] slots it fills."""
        garage_idx = garage(who)
        listing = exec_sets("SET NOCOUNT ON; DECLARE @r tinyint; EXEC dbo.GetCarInventoryList ?,?,@r OUTPUT", who, garage_idx)[0]
        slots = {}
        for inventory, kind, capacity, used in listing:
            slots.setdefault(kind, inventory)
        return listing, [slots.get(kind, 0) for kind in (11, 12, 13, 14)]

    def read_inventory(who, inventory):
        """GetInventoryItem as 0x00530F80 calls it; returns the outputs (InventoryType, Max, Current, Result)."""
        sets = exec_sets("""SET NOCOUNT ON; DECLARE @t tinyint,@m tinyint,@c tinyint,@r tinyint;
            EXEC dbo.GetInventoryItem ?,?,@t OUTPUT,@m OUTPUT,@c OUTPUT,@r OUTPUT; SELECT @t,@m,@c,@r;""", who, inventory)
        return sets[-1][0], (sets[0] if len(sets) > 1 else [])

    owner = next((who for who in (RECIPIENT, OTHER) if not expansion_rows(who) and garage(who) is not None), None)
    need(owner is not None, "No test racer has a garage and free expansion inventories")
    stranger = OTHER if owner == RECIPIENT else RECIPIENT
    owner_garage = garage(owner)
    car = cursor.execute("SELECT LastUseCarIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", owner).fetchval()
    wrong_stock, wrong_item, pending = gift(owner, ITEM_STOCK), gift(owner, INVENTORY_STOCK), gift(owner, INVENTORY_STOCK)
    need(accept_inventory(owner, wrong_stock, ITEM_ID, [11]) == 1, "An item gift was accepted as an inventory expansion")
    need(accept_inventory(owner, wrong_item, INVENTORY_ITEM + 1, [11]) == 1, "An unrelated item id was accepted")
    need(accept_inventory(stranger, pending, INVENTORY_ITEM, [11]) == 1, "Another racer accepted an expansion gift")
    need(accept_inventory(owner, pending, INVENTORY_ITEM, [99, 10, 15]) == 1, "Types outside 11..14 were accepted")
    need(not expansion_rows(owner), "A rejected inventory acceptance created an inventory")
    need(server_reload(owner)[1] == [0, 0, 0, 0], "A rejected acceptance left an expansion inventory listed")
    need(accept_inventory(owner, pending, INVENTORY_ITEM, [12]) == 0 and state(pending) == 1,
         "AcceptGiftInventory did not accept a single type")
    rows = expansion_rows(owner)
    need([(r[0], r[1]) for r in rows] == [(12, owner_garage)], "The expansion inventory was not stored with CarIDX = GarageIDX")
    # The order the 580 server follows after PrAcceptGift: reload with the garage, take the new index, GetInventoryItem.
    listing, indexes = server_reload(owner)
    need(indexes == [0, rows[0][2], 0, 0] and rows[0][2] != 0,
         f"The server's GetCarInventoryList(garage) reload did not return the new type 12 index: {indexes}")
    need({r[1] for r in listing} >= {2}, "The garage listing lost the garage inventory")
    outputs, inventory_rows = read_inventory(owner, indexes[1])
    need(tuple(outputs) == (12, 30, 0, 0) and inventory_rows == [],
         f"GetInventoryItem on the new expansion did not succeed: {outputs}")
    try:
        read_inventory(stranger, indexes[1])
    except Exception as error:
        need("50033" in str(error), f"Another racer's read failed with the wrong error: {error}")
    else:
        raise RuntimeError("Another racer could read the expansion inventory")
    car_listing = exec_sets("SET NOCOUNT ON; DECLARE @r tinyint; EXEC dbo.GetCarInventoryList ?,?,@r OUTPUT", owner, car)[0]
    need(all(r[1] not in range(10, 16) for r in car_listing), "A car listing returned an expansion inventory")
    duplicate, subtype = gift(owner, INVENTORY_STOCK), gift(owner, INVENTORY_STOCK)
    need(accept_inventory(owner, duplicate, INVENTORY_ITEM, [11, 12, 13, 14]) == 1 and state(duplicate) == 3
         and len(expansion_rows(owner)) == 1, "A partly duplicate expansion was not rejected as a whole")
    need(accept_inventory(owner, subtype, INVENTORY_ITEM, [11, 13, 14, 99]) == 0
         and [r[0] for r in expansion_rows(owner)] == [11, 12, 13, 14], "A multi-type expansion was not granted")
    listing, indexes = server_reload(owner)
    by_type = {r[0]: r[2] for r in expansion_rows(owner)}
    need(indexes == [by_type[11], by_type[12], by_type[13], by_type[14]] and 0 not in indexes,
         "The server reload did not find all four expansion inventories")
    for index in indexes:
        need(read_inventory(owner, index)[0][3] == 0, "GetInventoryItem failed for an expansion inventory")

    # ---- AcceptGiftPersonalShop: the server deletes the previous service items afterwards ----
    def accept_shop(who, idx, item, days=SHOP_DAYS):
        return call("dbo.AcceptGiftPersonalShop", [who, idx, item, days], ["tinyint"])[0]

    service = lambda who: cursor.execute(
        "SELECT test1,ItemID,duration,createDate FROM GlobalAccount.dbo.RC_GetServiceItem WHERE CharacterID=? ORDER BY test1",
        who).fetchall()
    shop_before = service(RECIPIENT)
    shop_gift, shop_other = gift(RECIPIENT, SHOP_STOCK), gift(RECIPIENT, SHOP_STOCK)
    need(accept_shop(OTHER, shop_gift, SHOP_ITEM) == 1, "Another racer accepted a personal shop gift")
    need(accept_shop(RECIPIENT, shop_gift, SHOP_ITEM + 1) == 1, "An unrelated personal shop item was accepted")
    need(accept_shop(RECIPIENT, gift(RECIPIENT, ITEM_STOCK), ITEM_ID) == 1, "An item gift was accepted as a personal shop")
    need(service(RECIPIENT) == shop_before, "A rejected personal shop acceptance wrote a service item")
    need(accept_shop(RECIPIENT, shop_gift, SHOP_ITEM) == 0 and state(shop_gift) == 1,
         "AcceptGiftPersonalShop did not accept a pending gift")
    shop_after = service(RECIPIENT)
    need(shop_after[:len(shop_before)] == shop_before and len(shop_after) == len(shop_before) + 1,
         "The previous service items were removed or no new one was added")
    need(tuple(shop_after[-1][1:3]) == (SHOP_ITEM, SHOP_DAYS) and shop_after[-1][3] is not None,
         "The new service item does not carry the gift item, duration and creation time")
    need(accept_shop(RECIPIENT, shop_gift, SHOP_ITEM) == 1 and len(service(RECIPIENT)) == len(shop_after),
         "A second personal shop acceptance succeeded")
    need(accept_shop(RECIPIENT, shop_other, SHOP_ITEM) == 0, "A second personal shop gift was not accepted")

    # ---- AcceptGiftCashCar: BuyCar rows without payment; 65 parameters, three outputs ----
    parts, endurance = [0] * 27, [0] * 27
    parts[0], endurance[0] = 7001, 5      # front bumper
    parts[11], endurance[11] = 7002, 7    # engine
    parts[24:27] = [7003] * 3             # paint is sent three times with the same id

    def accept_car(who, idx, car_id, name="선물 시험차"):
        args = [who, idx, car_id, name, 1, 100] + parts + endurance + [3, 10.0]
        need(len(args) == 62, "AcceptGiftCashCar fixture does not have 62 inputs")
        return call("dbo.AcceptGiftCashCar", args, ["int", "int", "tinyint"])

    owned = lambda who: cursor.execute("SELECT COUNT(*) FROM dbo.RC_CarInfo WHERE CharacterID=?", who).fetchval()
    money = cursor.execute("SELECT ISNULL(CharacterMoney,0) FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RECIPIENT).fetchval()
    cars_before = owned(RECIPIENT)
    car_gift, mismatch = gift(RECIPIENT, CAR_STOCK), gift(RECIPIENT, CAR_STOCK)
    need(accept_car(OTHER, car_gift, CAR_ID)[2] == 1, "Another racer accepted a car gift")
    need(accept_car(RECIPIENT, mismatch, CAR_ID + 1)[2] == 1, "A car id that is not in the gift product was accepted")
    need(owned(RECIPIENT) == cars_before and state(car_gift) == 3, "A rejected car gift created a car")
    granted_money, new_car, result = accept_car(RECIPIENT, car_gift, CAR_ID)
    need(result == 0 and new_car > 0 and state(car_gift) == 1, "AcceptGiftCashCar did not accept a pending car gift")
    need(granted_money == money and cursor.execute(
        "SELECT ISNULL(CharacterMoney,0) FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RECIPIENT).fetchval() == money,
         "A gifted car changed the recipient's money")
    row = cursor.execute("SELECT CarID,NickName,CarType,CarLevel,CarExp,CarInventorySize,LastEquipInventoryIDX "
                         "FROM dbo.RC_CarInfo WHERE CarIDX=?", new_car).fetchone()
    need(row is not None and tuple(row[:6]) == (CAR_ID, "선물 시험차", 1, 1, 100, 3), "The new car row is wrong")
    types = sorted(r[0] for r in cursor.execute(
        "SELECT InventoryType FROM dbo.RC_CarInventoryList WHERE CarIDX=?", new_car))
    need(types == [1, 2], "The new car did not get an equipment and a trunk inventory")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_Enchant WHERE CarIDX=?", new_car).fetchval() == 1,
         "The new car has no enchant row")
    need(cursor.execute("""SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
            WHERE CarInventoryIDX=? AND ItemIDX=InventoryItemIDX""", row[6]).fetchval() == 5,
         "The new car's installed parts were not granted")
    need(new_car in [r[0] for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", RECIPIENT)],
         "GetCarList does not show the gifted car")
    need(accept_car(RECIPIENT, car_gift, CAR_ID)[2] == 1 and owned(RECIPIENT) == cars_before + 1,
         "A second car acceptance succeeded")
    return {"gift_item_accept_reject_rules": True, "gift_inventory_found_through_garage_reload": True,
            "gift_personal_shop_keeps_old_rows": True, "gift_cash_car_no_payment": True,
            "gift_state_3_to_1_and_single_use": True, "other_racer_and_product_mismatch_rejected": True,
            "inventory_duration_stored": "permanent (no expiry column)", "client_acceptance": "untested"}


def installed_hash(name):
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        cursor.execute("USE [GameDB00]")
        definition = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
    return None if definition is None else hashlib.sha256(definition.encode("utf8")).hexdigest()


def main():
    current = installed_hash("AcceptGiftInventory")
    upgrade = current == PRIOR_ACCEPT_GIFT_INVENTORY
    original = installer.BASELINE

    def script():
        text = (installer.RUN / "gift-accept627.sql").read_text(encoding="utf-8-sig")
        # On a database that never had the procedure, ALTER has nothing to alter.
        return text if current is not None else text.replace(
            "ALTER PROCEDURE dbo.AcceptGiftInventory", "CREATE PROCEDURE dbo.AcceptGiftInventory", 1)

    with tempfile.TemporaryDirectory() as folder:
        if upgrade:
            audit = json.loads(original.read_bytes())
            entry = next(row for row in audit["procedures"] if row["procedure"] == "AcceptGiftInventory")
            entry["installed"].append({"db": "GameDB00", "definition_sha256": PRIOR_ACCEPT_GIFT_INVENTORY})
            patched = Path(folder) / "procedure-audit.json"
            patched.write_text(json.dumps(audit), encoding="utf-8")
            installer.BASELINE = patched
        try:
            installer.install(script, "GameDB00", verify, "gift-accept.json")
        finally:
            installer.BASELINE = original


if __name__ == "__main__":
    main()
