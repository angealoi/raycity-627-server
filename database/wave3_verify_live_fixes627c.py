"""Behavior checks of live-fixes627c.sql. The cursor of the last database (GameEvent) drives everything through three-part
names, because the checks need GlobalAccount, GameDB00 and GameEvent together; fixtures live inside the savepoint."""
import datetime

from wave3_common import call_named, need, rows, scalar

G = "GameDB00"


def racer(cursor, name, money, account, garage):
    cursor.execute(f"""SET NOCOUNT ON;
        INSERT {G}.dbo.RC_CharacterInfo(AccountID,PCBangID,CharacterName,ResidentialDistrict,SelfIntroduce,PersonalHomeURL,CharacterMoney,
            CharacterType,InventorySize,CharacterLevel,CharacterExp,CharacterMileage,MaxSP,MaxCombo,CurrentRP,AccumulatedRP,StartPos_TownCode,
            StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z,LastUseCarIDX,GarageIDX)
        OUTPUT INSERTED.CharacterID VALUES(?,N'',?,N'',N'',N'',?,0,64,7,0,0,0,0,0,0,0,0,0,0,0,0,?)""", account, name, money, garage)
    return int(cursor.fetchone()[0])


def verify_event(cursor):
    report = {}
    a1, a2 = 970001, 970002
    buyer = racer(cursor, "w3lfbuyer", 5000, a1, 777)
    friend = racer(cursor, "w3lffriend", 0, a2, 778)
    cursor.execute(f"INSERT {G}.dbo.RAY_CashBalance(AccountID,Balance,LastDailyKey) VALUES(?,1000,0)", a1)

    def balance():
        return scalar(cursor, f"SELECT Balance FROM {G}.dbo.RAY_CashBalance WHERE AccountID=?", a1)

    # 1) the lookup that failed in the live run
    code, out, _ = call_named(cursor, "NW_GetCharacterName2CharacterInfo", _database="GlobalAccount", CharacterName="w3lffriend")
    need(code == 0 and out == {"NWUserSerial": a2, "CharacterID": friend, "CharacterLevel": 7}, f"lookup {out}")
    code, out, _ = call_named(cursor, "NW_GetCharacterName2CharacterInfo", _database="GlobalAccount", CharacterName="nobody w3")
    need(out == {"NWUserSerial": 0, "CharacterID": 0, "CharacterLevel": 0}, f"unknown name {out}")
    report["NW_GetCharacterName2CharacterInfo"] = "known and unknown name"
    # misc
    need(call_named(cursor, "NW_AddCashItemErrorLog", _database="GlobalAccount", CharacterID=buyer, NWTID="t", Phase=3, ErrorCode=4)[0] == 0, "error log")
    need(scalar(cursor, "SELECT COUNT(*) FROM GlobalAccount.dbo.RC627_CashErrorLog WHERE CharacterID=?", buyer) == 1, "error log row")
    need(call_named(cursor, "NW_SetFriendCharacterName", _database="GlobalAccount", FriendCharacterID=friend, FriendCharacterName="x")[1]["Result"] == 0, "friend name")
    # 2) personal shop product, once
    r = call_named(cursor, "NW_BuyCashPersonalShop", _database=G, CharacterID=buyer, NWTID="RAY1", StockID=5, Price=300, ItemID=16001, Duration=30)
    need(r[0] == 0 and r[1]["Result"] == 0 and balance() == 700, f"shop product {r[:2]} {balance()}")
    r = call_named(cursor, "NW_BuyCashPersonalShop", _database=G, CharacterID=buyer, NWTID="RAY2", StockID=5, Price=300, ItemID=16001)
    need(r[0] == 0 and r[1]["Result"] == 1 and balance() == 700, f"second shop product {r[:2]} {balance()}")
    r = call_named(cursor, "NW_BuyCashPersonalShop", _database=G, CharacterID=buyer, NWTID="RAY3", StockID=6, Price=99999, ItemID=16002)
    need(r[1]["Result"] == 3 and balance() == 700, "not enough cash is 3")
    # 3) inventory expansion
    r = call_named(cursor, "NW_BuyCashInventory", _database=G, CharacterID=buyer, NWTID="RAY4", StockID=7, Price=200, ItemID=1, InventoryType=11)
    need(r[0] == 0 and r[1]["Result"] == 0 and balance() == 500, f"inventory {r[:2]} {balance()}")
    need(scalar(cursor, f"SELECT COUNT(*) FROM {G}.dbo.RC_CarInventoryList WHERE CharacterID=? AND InventoryType=11", buyer) == 1, "expansion row")
    r = call_named(cursor, "NW_BuyCashInventory", _database=G, CharacterID=buyer, NWTID="RAY5", StockID=7, Price=200, InventoryType=11)
    need(r[1]["Result"] == 1 and balance() == 500, "second expansion refused without charge")
    # 4) rename
    r = call_named(cursor, "NW_BuyCashCharacterName", _database="GlobalAccount", CharacterID=buyer, CharacterName="w3lfnew", NWTID="RAY6", StockID=8, Price=100)
    need(r[0] == 0 and r[1]["Result"] == 0 and balance() == 400, f"rename {r[:2]} {balance()}")
    need(scalar(cursor, f"SELECT CharacterName FROM {G}.dbo.RC_CharacterInfo WHERE CharacterID=?", buyer) == "w3lfnew", "name stored")
    r = call_named(cursor, "NW_BuyCashCharacterName", _database="GlobalAccount", CharacterID=buyer, CharacterName="w3lffriend", Price=1)
    need(r[1]["Result"] == 1 and balance() == 400, "taken name is 1")
    r = call_named(cursor, "NW_BuyCashCharacterName", _database="GlobalAccount", CharacterID=buyer, CharacterName="w3lfother", Price=99999)
    need(r[1]["Result"] == 2 and balance() == 400, "no cash is 2")
    # 5) gift
    stock = scalar(cursor, "SELECT TOP(1) StockID FROM GameDefinition.dbo.RC_GetStockList ORDER BY StockID")
    r = call_named(cursor, "NW_GiftCashItem", _database=G, CharacterID=friend, BuyCharacterID=buyer, GiftMessage="hi", GiftValue=1,
                   NWTID="RAY7", StockID=stock, Price=150, CreateDate=datetime.datetime.now().replace(microsecond=0, second=0))
    need(r[0] == 0 and r[1]["Result"] == 0 and balance() == 250, f"gift {r[:2]} {balance()}")
    need(scalar(cursor, f"SELECT COUNT(*) FROM {G}.dbo.RC627_StockGift WHERE CharacterID=? AND FromCharacterID=?", friend, buyer) == 1, "gift row")
    r = call_named(cursor, "NW_GiftCashItem", _database=G, CharacterID=friend, BuyCharacterID=buyer, GiftValue=1, StockID=stock, Price=99999,
                   CreateDate=datetime.datetime.now().replace(microsecond=0, second=0))
    need(r[1]["Result"] == 3 and balance() == 250, "gift without cash is 3")
    # 6) capsule
    r = call_named(cursor, "NW_BuyRandomCapsule", RCSIDX=1, SourceItemID=1, BuyAmount=2, CharacterID=buyer, NWTID="RAY8", StockID=9, Price=50, BuyType=1)
    need(r[0] == 0 and r[1]["Result"] == 0 and r[1]["LotteryState"] == 1 and balance() == 200, f"capsule {r[:2]} {balance()}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_CapsuleReward WHERE CharacterID=?", buyer) == 2, "two rewards")
    r = call_named(cursor, "NW_BuyRandomCapsule", RCSIDX=1, SourceItemID=1, BuyAmount=1, CharacterID=buyer, StockID=9, Price=99999, BuyType=1)
    need(r[1]["Result"] == 1 and balance() == 200, "capsule without cash is 1")
    report["cash_procs"] = "shop product, expansion, rename, gift, capsule: charge, refusal without charge, not-enough-cash codes"

    # 7) BuyPersonalShopItem with the inventory ids the server may send
    seller = racer(cursor, "w3lfseller", 0, 970003, 779)
    cursor.execute(f"INSERT {G}.dbo.RC627_PersonalShop(CharacterID,PersonalShopIDX,ShopTitle,PersonalShopState) VALUES(?,2041339,N'w3',1)", seller)
    cursor.execute(f"INSERT {G}.dbo.RC627_PersonalShopPrice(PersonalShopIDX,InventoryCellNo,SellPrice) VALUES(2041339,0,500)")
    cursor.execute(f"INSERT {G}.dbo.RC_CarInfo(CarID,NickName,CarType,CarLevel,CarExp,CarMileage,FuelQuantity,CarInventorySize,LastEquipInventoryIDX,"
                   f"CharacterID,PaintID_0,PaintID_1,PaintID_2,StockID) OUTPUT INSERTED.CarIDX VALUES(1001,N'c',0,1,0,0,1,16,0,?,0,0,0,0)", buyer)
    car = int(cursor.fetchone()[0])
    cursor.execute(f"INSERT {G}.dbo.RC_CarInventoryList(CharacterID,CarIDX,InventoryType) OUTPUT INSERTED.InventoryItemIDX VALUES(?,?,4)", buyer, car)
    car_inventory = int(cursor.fetchone()[0])

    def stock_item():
        cursor.execute(f"""INSERT {G}.dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding) VALUES(?,2041339,0,0,6724,10,10,'20790606',0,0,0,0)""", seller)

    def buy(inventory, cell):
        return call_named(cursor, "BuyPersonalShopItem", _database=G, SellCharacterID=seller, SellPersonalShopIDX=2041339, SellInventoryCellNo=0,
                          SellItemID=6724, SellItemName="item", SellItemCount=1, SellPrice=500, BuyCharacterID=buyer,
                          BuyCarInventoryIDX=inventory, BuyInventoryCellNo=cell)

    cursor.execute(f"UPDATE {G}.dbo.RC_CharacterInfo SET CharacterMoney=2000 WHERE CharacterID=?", buyer)
    for inventory, label in ((777, "garage"), (car_inventory, "car inventory")):
        stock_item()
        code, out, _ = buy(inventory, 3)
        need(code == 0 and out["Result"] == 0, f"purchase into the {label}: {out}")
        need(scalar(cursor, f"SELECT COUNT(*) FROM {G}.dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=3", buyer, inventory) == 1,
             f"item arrived in the {label}")
        cursor.execute(f"DELETE FROM {G}.dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", buyer, inventory)
        cursor.execute(f"INSERT {G}.dbo.RC627_PersonalShopPrice(PersonalShopIDX,InventoryCellNo,SellPrice) SELECT 2041339,0,500 "
                       f"WHERE NOT EXISTS(SELECT 1 FROM {G}.dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX=2041339 AND InventoryCellNo=0)")
    stock_item()
    code, out, _ = buy(123456789, 3)
    need(code == 0 and out["Result"] == 1, "an inventory that is not the buyer's is refused")
    need(scalar(cursor, f"SELECT Reason FROM {G}.dbo.RC627_PersonalShopRefusal WHERE BuyCharacterID=?", buyer) == "target inventory is not an inventory of the buyer",
         "refusal reason logged")
    code, out, _ = buy(car_inventory, 16)
    need(out["Result"] == 1, "a cell outside the car inventory is refused")
    report["BuyPersonalShopItem"] = "garage and car inventory accepted, foreign inventory and cell 16 refused with a logged reason"
    return report


VERIFIERS = {"GameEvent": verify_event}
