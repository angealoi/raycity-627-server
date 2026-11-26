"""Verify item repair and equipped decal updates without retaining test fixtures."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
player=import_module("install-recovery-player627")


def inventory_item(cursor,character,inventory,slot,item,endurance=0):
    command="""
        DECLARE @balance int,@result tinyint;
        EXEC dbo.BuyItem ?,?,?,1,0,?,0,?,0,0,0,0,@balance OUTPUT,@result OUTPUT;
        SELECT @result;
    """
    if cursor.execute(command,character,inventory,slot,item,endurance).fetchval()!=0:
        raise RuntimeError("Cannot stage an item in the local test inventory")
    return tuple(cursor.execute("""
        SELECT InventoryItemIDX,ItemIDX FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=?
    """,character,inventory,slot,item).fetchone())


def verify_repair(cursor):
    racer=player.RACER
    inventory,_,slot=player.garage(cursor)
    item,maximum=cursor.execute("""
        SELECT TOP(1) id,EnduranceMax FROM GameDefinition.dbo.RC_GetItemList
        WHERE Type=117 AND IsRepairable=1 AND EnduranceMax BETWEEN 21 AND 2000 ORDER BY id
    """).fetchone()
    row,instance=inventory_item(cursor,racer,inventory,slot,item,maximum)
    cursor.execute("UPDATE dbo.RC_GetInventoryItem SET CurEndurance=20 WHERE InventoryItemIDX=?",row)
    cursor.execute("""
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney=150,CurrentRP=120,AccumulatedRP=360 WHERE CharacterID=?
    """,racer)
    def read():
        return tuple(cursor.execute("""
            SELECT CurEndurance,MaxEndurance FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?
        """,row).fetchone())
    rp="""
        DECLARE @money int,@spent int,@points int;
        EXEC dbo.RepairItemRP ?,?,?,?,0,0,100,?,@money OUTPUT,@spent OUTPUT,@points OUTPUT;
        SELECT @money,@spent,@points;
    """
    def repair(who,price):
        return tuple(cursor.execute(rp,who,instance,item,price,maximum).fetchone())
    if repair(racer,121)!=(-1,-1,-1) or repair(12585,1)!=(-1,-1,-1) or read()!=(20,maximum):
        raise RuntimeError("Repair ignored insufficient RP or item ownership")
    if repair(racer,13)!=(150,360,107) or read()!=(maximum,maximum) or repair(racer,13)!=(-1,-1,-1):
        raise RuntimeError("Repeat repair debited RP or changed lifetime RP")
    cursor.execute("UPDATE dbo.RC_GetInventoryItem SET CurEndurance=23 WHERE InventoryItemIDX=?",row)
    money=cursor.execute("""
        DECLARE @money int;
        EXEC dbo.RepairItem ?,?,?,10,0,0,100,?,@money OUTPUT;
        SELECT @money;
    """,racer,instance,item,maximum).fetchval()
    if money!=140 or read()!=(maximum,maximum):
        raise RuntimeError("Rain repair did not consume the quoted price and restore endurance")
    return {"rain_and_rp_pricing":True,"current_and_lifetime_rp_distinct":True,
            "same_item_ownership_and_full_endurance":True,"client_item_repair":"untested"}


def verify_decal(cursor):
    racer=player.RACER
    garage,capacity,slot=player.garage(cursor)
    equipped,target_slot=cursor.execute("""
        SELECT TOP(1) L.InventoryItemIDX,S.Slot
        FROM dbo.RC_CarInventoryList AS L CROSS JOIN (VALUES(18),(20),(21),(22),(23)) AS S(Slot)
        WHERE L.CharacterID=? AND L.InventoryType=1 AND NOT EXISTS (
            SELECT 1 FROM dbo.RC_GetInventoryItem AS E
            WHERE E.CharacterID=L.CharacterID AND E.CarInventoryIDX=L.InventoryItemIDX AND E.InventoryCellNo=S.Slot
        )
        ORDER BY L.InventoryItemIDX,S.Slot
    """,racer).fetchone()
    taken={r[0] for r in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=? AND CharacterID=?
    """,garage,racer)}
    second=next(i for i in range(capacity) if i not in taken|{slot})
    colors=[int(row[0]) for row in cursor.execute("""
        SELECT TOP(2) id FROM GameDefinition.dbo.RC_GetItemList WHERE Type=101 ORDER BY id
    """)]
    target=cursor.execute("""
        SELECT TOP(1) id FROM GameDefinition.dbo.RC_GetItemList WHERE Type IN(120,121,122) ORDER BY id
    """).fetchval()
    equipment,instance=inventory_item(cursor,racer,equipped,target_slot,target)
    first,_=inventory_item(cursor,racer,garage,slot,colors[0])
    last,_=inventory_item(cursor,racer,garage,second,colors[1])
    def count():
        return cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX IN(?,?)",
                              first,last).fetchval()
    def read():
        return tuple(cursor.execute("""
            SELECT ItemOption1,ItemOption2,ItemOption3 FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?
        """,equipment).fetchone())
    result=cursor.execute("""
        BEGIN TRY
            EXEC dbo.SetDecalColor ?,?,?,0,?,-1,0;
            SELECT 0;
        END TRY
        BEGIN CATCH
            SELECT ERROR_NUMBER();
        END CATCH;
    """,instance,*colors,first).fetchval()
    if result!=50666 or count()!=2 or read()!=(0,0,0):
        raise RuntimeError("An invalid material removed the other dye or changed the decal")
    cursor.execute("EXEC dbo.SetDecalColor ?,?,?,0,?,?,0",instance,*colors,first,last)
    if count()!=0 or read()!=(*colors,0):
        raise RuntimeError("Decal colors and matching dye consumption did not commit together")
    cursor.execute("EXEC dbo.SetDecalColor ?,0,0,0,0,0,0",instance)
    if read()!=(0,0,0):
        raise RuntimeError("Clearing the decal did not restore zero/default options")
    return {"equipped_options_and_owned_dye_consumption":True,"atomic_invalid_dye_attempt":True,
            "reset_to_default":True,"client_decal_rendering":"untested"}


if __name__=="__main__":
    installer.install("item-repair627.sql","GameDB00",verify_repair,"item-repair.json")
    installer.install("decal-colors627.sql","GameDB00",verify_decal,"decal-colors.json")
