"""Install player trade, personal shop and the deal procedures and test them with the argument order the 580 server sends.

Run this only while the game servers are stopped. The installer opens one transaction, runs verify() as the
server's SQL login and rolls every fixture back. The four RC627_ tables are created in the same transaction.
"""

from contextlib import closing
from importlib import import_module

installer = import_module("install-recovered-procedures")

A, B = 12579, 12585                       # the two local test racers
EQUIP, EQUIP2 = 6724, 6799                # one-piece items
SHOP_STOCK, SHOP_ITEM, SHOP_DAYS = 4579, 11565, 90   # StockType 302, item type 310 = 5 shop cells
# These existing procedures are replaced; a database that never had one gets CREATE instead of ALTER.
REPLACED = ("TradeExchange", "GetPersonalShopInventory", "SetPersonalShop")


def verify(cursor):
    import pyodbc

    def need(condition, message):
        if not condition:
            raise RuntimeError(message)

    def exec_sets(sql, *args):
        """Every result set of a batch as (rows, column count) in order; statements without columns are skipped."""
        cursor.execute(sql, *args)
        found = []
        while True:
            if cursor.description is not None:
                found.append(([tuple(row) for row in cursor.fetchall()], len(cursor.description)))
            if not cursor.nextset():
                return found

    def call(name, args, outputs):
        marks = ",".join("?" * len(args))
        declare = "".join(f"DECLARE @o{i} {kind};" for i, kind in enumerate(outputs))
        bind = ",".join(f"@o{i} OUTPUT" for i in range(len(outputs)))
        select = ",".join(f"@o{i}" for i in range(len(outputs)))
        sets = exec_sets(f"SET NOCOUNT ON; {declare} EXEC {name} {marks}{',' if args and outputs else ''}{bind}; SELECT {select};",
                         *args)
        return tuple(sets[-1][0][0])

    def fails(label, thunk, number):
        try:
            thunk()
        except pyodbc.Error as error:
            need(str(number) in str(error), f"{label}: failed with the wrong error: {error}")
            return
        raise RuntimeError(f"{label}: the call did not fail")

    # ---- fixtures ----
    def char(who):
        return cursor.execute("SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?", who).fetchone()

    def money(who):
        return cursor.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", who).fetchval()

    def set_money(who, amount):
        cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=? WHERE CharacterID=?", amount, who)

    def free_cells(who, count):
        garage, size = char(who)
        used = {r[0] for r in cursor.execute(
            "SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", who, garage)}
        cells = [c for c in range(size) if c not in used][:count]
        need(len(cells) == count, f"Racer {who} has no {count} free cells")
        return cells

    def put(who, inventory, cell, item, count=1, bonding=0, expire="20790606"):
        rows = []
        for _ in range(count):
            row = cursor.execute("""
                SET NOCOUNT ON;
                INSERT dbo.RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,CurEndurance,
                    MaxEndurance,ItemOption1,ItemOption2,ItemOption3,Bonding,ExpireDate)
                OUTPUT INSERTED.InventoryItemIDX VALUES (?,?,?,0,?,10,10,7,8,9,?,?)""",
                                 who, inventory, cell, item, bonding, expire).fetchval()
            cursor.execute("UPDATE dbo.RC_GetInventoryItem SET ItemIDX=InventoryItemIDX WHERE InventoryItemIDX=?", row)
            rows.append(row)
        return rows

    def where(row):
        found = cursor.execute("SELECT CharacterID,CarInventoryIDX,InventoryCellNo FROM dbo.RC_GetInventoryItem "
                               "WHERE InventoryItemIDX=?", row).fetchone()
        return None if found is None else tuple(found)

    def cell_rows(who, inventory, cell):
        return cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? "
                              "AND InventoryCellNo=?", who, inventory, cell).fetchval()

    stack_item = cursor.execute("""SELECT TOP(1) id FROM GameDefinition.dbo.RC_GetItemList
                                   WHERE MaxStackCnt>=5 AND Bonding=0 ORDER BY id""").fetchval()
    need(stack_item is not None, "No stackable item definition for the fixtures")
    gA, sizeA = char(A)
    gB, sizeB = char(B)

    # ---- the server's call sequence for a trade (0x0070C220, 0x0070D100) ----
    def sessions():
        sa = call("dbo.AddTradeSession", [A, B], ["int"])[0]
        sb = call("dbo.AddTradeSession", [B, A], ["int"])[0]
        need(sa and sb and sa != sb, "AddTradeSession did not return two sessions")
        return sa, sb

    def wait(session, row, who_garage, cell, item, wait_cell):
        return call("dbo.MoveTradeWaitInventory", [session, row, who_garage, cell, item, wait_cell], ["tinyint"])[0]

    def target(session, wait_cell, garage, cell):
        cursor.execute("SET NOCOUNT ON; EXEC dbo.SetTradeTargetInventory ?,?,?,?", session, wait_cell, garage, cell)

    def exchange(sa, ma, sb, mb):
        return call("dbo.TradeExchange", [A, sa, ma, B, sb, mb], ["int", "int", "tinyint"])

    def cancel(sa, sb):
        return call("dbo.TradeCancel", [A, sa, B, sb], ["tinyint"])[0]

    def parked(sa, sb):
        return (cursor.execute("SELECT COUNT(*) FROM dbo.RC627_TradeWait WHERE TradeSessionIDX IN (?,?)", sa, sb).fetchval(),
                cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX IN (?,?)", -sa, -sb).fetchval())

    # 1. items only, a two-piece stack against a single item: the old TradeExchange answered 1 here
    a1, = free_cells(A, 1)
    b1, = free_cells(B, 1)
    set_money(A, 1000)
    set_money(B, 500)
    stack = put(A, gA, a1, stack_item, 2)
    single, = put(B, gB, b1, EQUIP)
    sa, sb = sessions()
    need(all(wait(sa, row, gA, a1, stack_item, 0) == 0 for row in stack), "MoveTradeWaitInventory refused a stack")
    need(wait(sa, stack[0], gA, a1, stack_item, 0) == 1, "A row was parked twice")
    need(wait(sb, single, gB, b1, EQUIP, 0) == 0, "MoveTradeWaitInventory refused a single item")
    need([where(row) for row in stack] == [(A, -sa, 0)] * 2 and where(single) == (B, -sb, 0),
         "Parked rows are not in container -TradeSessionIDX at the waiting cell")
    need(cell_rows(A, gA, a1) == 0 and cell_rows(B, gB, b1) == 0, "A parked row still shows in the inventory")
    need(parked(sa, sb) == (3, 3), "The waiting table does not match the parked rows")
    target(sa, 0, gB, b1)
    target(sb, 0, gA, a1)
    need(exchange(sa, 0, sb, 0) == (1000, 500, 0), "An items only TradeExchange did not answer 0 with unchanged money")
    need([where(row) for row in stack] == [(B, gB, b1)] * 2 and where(single) == (A, gA, a1),
         "The traded items did not change owner and cell")
    need(parked(sa, sb) == (0, 0), "The exchange left waiting rows")
    need(exchange(sa, 0, sb, 0)[2] == 1 and where(single) == (A, gA, a1), "A repeated TradeExchange was accepted")
    need(cancel(sa, sb) == 0 and where(single) == (A, gA, a1), "TradeCancel after a finished trade moved something")

    # 2. money only, below the old 100000 floor
    sa, sb = sessions()
    need(exchange(sa, 300, sb, 0) == (700, 800, 0) and (money(A), money(B)) == (700, 800),
         "A money only TradeExchange did not move 300")
    sa, sb = sessions()
    need(exchange(sa, 10000, sb, 0)[2] == 1 and exchange(sa, 0, sb, 900)[2] == 1 and (money(A), money(B)) == (700, 800),
         "An offer above the holdings was accepted")
    sa, sb = sessions()
    need(exchange(sa, 100, sb, 50) == (650, 850, 0), "Money in both directions was not netted")
    sa, sb = sessions()
    need(exchange(sa, -1, sb, 0)[2] == 1 and exchange(sa + 1000000, 0, sb, 0)[2] == 1, "A bad session or amount was accepted")

    # 3. both: an item and money each way
    sa, sb = sessions()
    set_money(A, 1000)
    set_money(B, 500)
    ea, eb = free_cells(A, 1)[0], free_cells(B, 1)[0]
    mine, = put(A, gA, ea, EQUIP2)
    need(wait(sa, mine, gA, ea, EQUIP2, 3) == 0, "MoveTradeWaitInventory refused waiting cell 3")
    target(sa, 3, gB, eb)
    need(exchange(sa, 200, sb, 50) == (850, 650, 0) and where(mine) == (B, gB, eb), "An item with money was not exchanged")

    # 4. a failure in the middle, then the server's TradeCancel
    sa, sb = sessions()
    ca, = free_cells(A, 1)
    held, = put(A, gA, ca, EQUIP2)
    need(wait(sa, held, gA, ca, EQUIP2, 0) == 0, "Cannot park the fixture")
    fails("target in the sender's own inventory", lambda: target(sa, 0, gA, ca), 50702)
    fails("target cell beyond the inventory", lambda: target(sa, 0, gB, sizeB), 50703)
    fails("target for an empty waiting cell", lambda: target(sa, 5, gB, 0), 50704)
    fails("target for an unknown session", lambda: target(sa + 1000000, 0, gB, 0), 50701)
    need(cancel(sa, sb) == 0 and where(held) == (A, gA, ca) and parked(sa, sb) == (0, 0),
         "TradeCancel did not put the item back")
    need(cancel(sa, sb) == 0 and cancel(0, 0) == 0 and where(held) == (A, gA, ca), "A repeated TradeCancel was not harmless")
    need(call("dbo.TradeCancel", [B, sa, A, sb], ["tinyint"])[0] == 0, "TradeCancel with swapped racers failed")

    # 4b. the origin cell was taken meanwhile: the item returns to the lowest free cell
    sa, sb = sessions()
    need(wait(sa, held, gA, ca, EQUIP2, 0) == 0, "Cannot park the fixture again")
    squatter, = put(A, gA, ca, EQUIP)
    need(cancel(sa, sb) == 0, "TradeCancel failed with a taken origin cell")
    home = where(held)
    need(home[:2] == (A, gA) and home[2] != ca and where(squatter) == (A, gA, ca), "The returned item did not move to a free cell")
    need(cell_rows(A, gA, home[2]) == 1, "The returned item shares a cell")

    # 5. TradeExchange refuses and restores by itself, because the server does not cancel after Result 1
    sa, sb = sessions()
    set_money(A, 1000)
    set_money(B, 500)
    cell_x, = free_cells(A, 1)
    item_x, = put(A, gA, cell_x, EQUIP2)
    need(wait(sa, item_x, gA, cell_x, EQUIP2, 0) == 0, "Cannot park the fixture")
    need(exchange(sa, 100, sb, 0) == (1000, 500, 1), "A wait without a target cell was exchanged")
    need(where(item_x) == (A, gA, cell_x) and parked(sa, sb) == (0, 0) and money(A) == 1000, "The refusal did not restore")
    sa, sb = sessions()
    occupied, = free_cells(B, 1)
    blocker, = put(B, gB, occupied, EQUIP)
    need(wait(sa, item_x, gA, cell_x, EQUIP2, 0) == 0, "Cannot park the fixture twice")
    target(sa, 0, gB, occupied)
    need(exchange(sa, 100, sb, 0)[2] == 1 and where(item_x) == (A, gA, cell_x) and where(blocker) == (B, gB, occupied)
         and (money(A), money(B)) == (1000, 500) and parked(sa, sb) == (0, 0),
         "A target cell holding another item was not refused with a restore")
    need(cancel(sa, sb) == 0, "TradeCancel after a refused exchange failed")

    # 6. MoveTradeWaitInventory refusals
    sa, sb = sessions()
    c1, c2, c3 = free_cells(A, 3)
    ok_row, = put(A, gA, c1, EQUIP2)
    bound, = put(A, gA, c2, EQUIP2, bonding=1)
    stale, = put(A, gA, c3, EQUIP2, expire="20200101")
    cases = [("waiting cell 9", wait(sa, ok_row, gA, c1, EQUIP2, 9)),
             ("wrong item id", wait(sa, ok_row, gA, c1, EQUIP2 + 1, 0)),
             ("wrong origin cell", wait(sa, ok_row, gA, c1 + 1, EQUIP2, 0)),
             ("another racer's row", wait(sb, ok_row, gA, c1, EQUIP2, 0)),
             ("bound item", wait(sa, bound, gA, c2, EQUIP2, 0)),
             ("expired item", wait(sa, stale, gA, c3, EQUIP2, 0)),
             ("unknown session", wait(sa + 1000000, ok_row, gA, c1, EQUIP2, 0)),
             ("origin that is not the garage", wait(sa, ok_row, gB, c1, EQUIP2, 0))]
    for label, result in cases:
        need(result == 1, f"MoveTradeWaitInventory accepted {label}")
    need(parked(sa, sb) == (0, 0) and where(ok_row) == (A, gA, c1), "A refused MoveTradeWaitInventory changed a row")
    need(wait(sa, ok_row, gA, c1, EQUIP2, 0) == 0, "The accepted item was refused after the refusals")
    other, = put(A, gA, [c for c in free_cells(A, 4) if c != c1][0], EQUIP)   # c1 is free again once ok_row is parked
    need(wait(sa, other, gA, where(other)[2], EQUIP, 0) == 1, "Two different cells shared one waiting cell")
    need(cancel(sa, sb) == 0 and where(ok_row) == (A, gA, c1), "Cleanup cancel failed")

    # ---- personal shop ----
    def shop_state(who):
        sets = exec_sets("""SET NOCOUNT ON; DECLARE @code int,@idx int,@title nvarchar(100),@state tinyint;
            EXEC @code=dbo.GetPersonalShopInventory ?,?,@idx OUTPUT,@title OUTPUT,@state OUTPUT;
            SELECT @code,@idx,@title,@state;""", who, char(who)[0])
        rows, columns = sets[0] if len(sets) > 1 else ([], None)
        code, idx, title, state = sets[-1][0][0]
        return rows, columns, code, idx, title, state

    rows, columns, code, shop, title, state = shop_state(A)
    need(code == 0 and shop > 0 and title == "" and state == 0 and rows == [], "A new shop did not load empty with RETURN 0")
    need(shop_state(A)[3] == shop, "The shop index changed between loads")
    need(cursor.execute("SELECT InventoryType,CharacterID FROM dbo.RC_CarInventoryList WHERE InventoryItemIDX=?",
                        shop).fetchone() is not None, "The shop container row is missing")
    need(shop_state(B)[3] not in (0, shop), "Another racer got the same shop")
    listing = exec_sets("SET NOCOUNT ON; DECLARE @r tinyint; EXEC dbo.GetCarInventoryList ?,?,@r OUTPUT", A, gA)[0][0]
    need(all(r[0] != shop and r[1] != 4 for r in listing), "The garage listing exposes the shop container")

    def to_shop(src, cell, shop_idx, shop_cell, price):
        return call("dbo.MoveCarInventoryToPersonalShopInventory", [src, cell, shop_idx, shop_cell, price], ["tinyint"])[0]

    def from_shop(shop_idx, cell, dest, dest_cell):
        return call("dbo.MovePersonalShopInventoryToCarInventory", [shop_idx, cell, dest, dest_cell], ["tinyint"])[0]

    def name_shop(who, title, state):
        cursor.execute("SET NOCOUNT ON; EXEC dbo.SetPersonalShop ?,?,?", who, title, state)

    s1, s2, s3 = free_cells(A, 3)
    pieces = put(A, gA, s1, stack_item, 2)
    need(to_shop(gA, s1, shop, 0, 500) == 1, "A racer without a personal shop service item put an item in the shop")
    gift = cursor.execute("""
        SET NOCOUNT ON;
        INSERT dbo.RC627_StockGift (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
        VALUES (?,0,N'',?,N'shop test',1245791051,4,GETDATE());
        SELECT CONVERT(int,SCOPE_IDENTITY());""", A, SHOP_STOCK).fetchval()
    need(call("dbo.AcceptGiftPersonalShop", [A, gift, SHOP_ITEM, SHOP_DAYS], ["tinyint"])[0] == 0,
         "Cannot grant the personal shop service item")
    refusals = [("price 0", to_shop(gA, s1, shop, 0, 0)), ("price over 200000000", to_shop(gA, s1, shop, 0, 200000001)),
                ("an unknown shop", to_shop(gA, s1, shop + 1000000, 0, 500)),
                ("a cell beyond the five the item gives", to_shop(gA, s1, shop, 5, 500)),
                ("an empty source cell", to_shop(gA, s3, shop, 0, 500)),
                ("another racer's inventory", to_shop(gB, s1, shop, 0, 500))]
    for label, result in refusals:
        need(result == 1, f"MoveCarInventoryToPersonalShopInventory accepted {label}")
    need([where(row) for row in pieces] == [(A, gA, s1)] * 2, "A refused move changed the stack")
    bound_piece, = put(A, gA, s3, EQUIP2, bonding=1)
    need(to_shop(gA, s3, shop, 1, 500) == 1, "A bound item went into the shop")
    need(to_shop(gA, s1, shop, 0, 500) == 0, "MoveCarInventoryToPersonalShopInventory refused a valid stack")
    need([where(row) for row in pieces] == [(A, shop, 0)] * 2, "The whole stack did not move into the shop")
    need(cursor.execute("SELECT SellPrice FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=? AND InventoryCellNo=0",
                        shop).fetchval() == 500, "The price was not stored")
    other_piece, = put(A, gA, s2, EQUIP)
    need(to_shop(gA, s2, shop, 0, 100) == 1, "An occupied shop cell accepted a second stack")
    name_shop(A, "가나다 상점", 1)
    rows, columns, code, idx, title, state = shop_state(A)
    need(columns == 11 and code == 0 and (idx, title, state) == (shop, "가나다 상점", 1), "Title or state did not round-trip")
    first = pieces[0]
    need(len(rows) == 2 and rows[0] == (first, 0, 500, first, stack_item, 10, 10, rows[0][7], 7, 8, 9) and rows[0][7] is not None,
         f"GetPersonalShopInventory rows are wrong: {rows}")
    need(rows[1][0] == pieces[1] and rows[1][2] == 500, "The second stack row is wrong")

    # take it back
    need(from_shop(shop, 3, gA, s1) == 1, "An empty shop cell was taken back")
    need(from_shop(shop, 0, gA, s2) == 1, "A shop cell was returned onto an occupied cell")
    need(from_shop(shop, 0, gA, sizeA) == 1, "A shop cell was returned beyond the inventory")
    need(from_shop(shop, 0, gB, s1) == 1, "A shop cell was returned into another racer's inventory")
    need(from_shop(shop, 0, gA, s1) == 0 and [where(row) for row in pieces] == [(A, gA, s1)] * 2,
         "MovePersonalShopInventoryToCarInventory failed")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=?", shop).fetchval() == 0,
         "The price survived the take back")
    need(shop_state(A)[0] == [], "The shop still lists a returned item")

    # purchase
    need(to_shop(gA, s1, shop, 1, 100) == 0, "Cannot list the stack for purchase")
    buyer_cell, buyer_other = free_cells(B, 2)
    set_money(B, 1000)
    set_money(A, 0)

    def buy(count=1, price=100, cell=1, item=stack_item, buyer=B, garage=None, at=None, name="시험 물품", seller=A, idx=None):
        return call("dbo.BuyPersonalShopItem",
                    [seller, shop if idx is None else idx, cell, item, name, count, price, buyer,
                     gB if garage is None else garage, buyer_cell if at is None else at],
                    ["int", "tinyint"])

    need(buy(price=99)[1] == 1 and buy(count=3)[1] == 1 and buy(item=EQUIP)[1] == 1 and buy(cell=2)[1] == 1,
         "A wrong price, count, item or cell was sold")
    need(buy(buyer=A, garage=gA, at=s3)[1] == 1, "A racer bought from their own shop")
    need(buy(garage=gA)[1] == 1 and buy(at=sizeB)[1] == 1, "A foreign garage or a cell beyond the inventory was accepted")
    blocker2, = put(B, gB, buyer_cell, EQUIP2)
    need(buy()[1] == 1, "A buyer cell holding another item was accepted")
    cursor.execute("DELETE FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", blocker2)
    set_money(B, 50)
    need(buy() == (50, 1), "A buyer without enough money bought")
    set_money(B, 1000)
    name_shop(A, "가나다 상점", 0)
    need(buy()[1] == 1, "A closed shop sold an item")
    name_shop(A, "가나다 상점", 1)
    need([where(row) for row in pieces] == [(A, shop, 1)] * 2 and money(B) == 1000, "Refusals changed the shop or the money")
    before_mail = cursor.execute("SELECT ISNULL(MAX(MailIDX),0) FROM dbo.RC627_Mail").fetchval()
    need(buy() == (900, 0) and money(B) == 900, "A partial purchase did not charge 100")
    need(sum(1 for row in pieces if where(row) == (B, gB, buyer_cell)) == 1
         and sum(1 for row in pieces if where(row) == (A, shop, 1)) == 1, "A partial purchase did not move exactly one piece")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=? AND InventoryCellNo=1",
                        shop).fetchval() == 1, "The price of a stack with items left was removed")
    need(buy(at=buyer_other) == (800, 0), "The second piece was not sold")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=?", shop).fetchval() == 0
         and buy(at=free_cells(B, 1)[0])[1] == 1, "A sold out cell kept its price or sold again")
    mails = cursor.execute("""SELECT MailIDX,CharacterID,FromCharacterID,AttachMoney,Content,ItemID,MailState FROM dbo.RC627_Mail
                              WHERE MailIDX>? ORDER BY MailIDX""", before_mail).fetchall()
    need([tuple(m[1:]) for m in mails] == [(A, B, 100, "시험 물품", 0, 2)] * 2, f"The sale proceeds mails are wrong: {mails}")
    claimed = call("dbo.MoveAttachMoney2CharacterMoney", [A, mails[0][0]], ["int", "tinyint"])
    need(claimed == (100, 0) and money(A) == 100, "The seller could not claim the proceeds")
    need(money(B) == 800, "The buyer was charged a wrong total")

    # a price entry without items is dropped by SetClearErrorInventory, a live one is not
    live, = put(A, gA, free_cells(A, 1)[0], EQUIP)
    need(to_shop(gA, where(live)[2], shop, 2, 700) == 0, "Cannot list a live entry")
    cursor.execute("INSERT dbo.RC627_PersonalShopPrice (PersonalShopIDX,InventoryCellNo,SellPrice) VALUES (?,4,1)", shop)
    cursor.execute("SET NOCOUNT ON; EXEC dbo.SetClearErrorInventory ?,?,?", A, 0, shop)
    cursor.execute("SET NOCOUNT ON; EXEC dbo.SetClearErrorInventory ?,?,?", A, gA, 0)
    cursor.execute("SET NOCOUNT ON; EXEC dbo.SetClearErrorInventory ?,?,?", B, 0, shop)
    left = [r[0] for r in cursor.execute("SELECT InventoryCellNo FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=? "
                                         "ORDER BY InventoryCellNo", shop)]
    need(left == [2], f"SetClearErrorInventory removed or kept the wrong price entries: {left}")

    # ---- deal procedures: the cheat-path four and the safe refusals ----
    need(call("dbo.AddDealItem", [A, 1], ["int"]) == (0,) and call("dbo.AddDealClient", [A, 1], ["int"]) == (0,)
         and call("dbo.SetQuestReward_DealItem", [A, 1], ["int"]) == (0,), "A deal index output is not 0")
    cursor.execute("SET NOCOUNT ON; EXEC dbo.DelDealItem ?,?; EXEC dbo.DelDealClient ?,?", A, 1, A, 1)
    need(call("dbo.BuyDealItem", [A, 1, gA, 0, 1, 100, EQUIP], ["int", "tinyint"]) == (money(A), 1), "BuyDealItem did not refuse")
    need(call("dbo.SellDealItem", [A, 1, 1, gA, 0, 100, EQUIP], ["int", "int", "int", "tinyint"]) == (0, 0, money(A), 1),
         "SellDealItem did not refuse")
    need(call("dbo.ReplaceDealInventoryItem", [gA, 0, EQUIP, gA, 1, 0, 0], ["tinyint"]) == (1,), "ReplaceDealInventoryItem did not refuse")
    need(call("dbo.SetDealReward_Item", [A, 1, gA, 0, 1, EQUIP, 0, 0, 0, 0, 0, 0], ["tinyint"]) == (1,),
         "SetDealReward_Item did not refuse")
    return {"trade_items_only": True, "trade_stack_and_single": True, "trade_money_only_below_100000": True,
            "trade_items_with_money": True, "trade_cancel_restores_and_repeats": True,
            "trade_refusal_restores_by_itself": True, "trade_repeat_refused": True,
            "personal_shop_list_take_back_buy": True, "personal_shop_proceeds_by_mail": True,
            "personal_shop_needs_service_item": True, "deal_cheat_four": "no-op shells",
            "deal_normal_five": "NOT recovered; refuse with Result 1",
            "client_trade_and_shop": "untested"}


def main():
    def script():
        text = (installer.RUN / "trade-personalshop627.sql").read_text(encoding="utf-8-sig")
        from importlib import import_module as load
        with closing(load("install-kr-region-catalog").local_connection()) as connection:
            cursor = connection.cursor()
            cursor.execute("USE [GameDB00]")
            for name in REPLACED:
                if cursor.execute("SELECT OBJECT_ID(?,'P')", "dbo." + name).fetchval() is None:
                    text = text.replace(f"ALTER PROCEDURE dbo.{name}", f"CREATE PROCEDURE dbo.{name}", 1)
        return text

    installer.install(script, "GameDB00", verify, "trade-personalshop.json")


if __name__ == "__main__":
    main()
