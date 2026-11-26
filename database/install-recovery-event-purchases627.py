"""Verify that event claims, currency and awarded items commit together."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
player=import_module("install-recovery-player627")

CHECK="""
    DECLARE @result tinyint,@from smalldatetime=DATEADD(minute,?,GETDATE()),
            @to smalldatetime=DATEADD(minute,?,GETDATE());
    EXEC dbo.ChkApplyEvent ?,?,?,2,?,?,?,@from,@to,@result OUTPUT;
    SELECT @result;
"""
COUNTS="""
    DECLARE @total int,@own int;
    EXEC dbo.GetCharacterEventApplyCount ?,?,@total OUTPUT,@own OUTPUT;
    SELECT @total,@own;
"""


def verify_ledger(cursor):
    event=2147483626
    cursor.execute("""
        INSERT dbo.RC627_EventApplication(EventID,AccountID,CharacterID,EventApplyType,AppliedAt)
        VALUES(?,27,627001,2,GETDATE()),(?,28,627002,2,GETDATE()),(?,27,627003,1,GETDATE());
    """,event,event,event)
    if tuple(cursor.execute(COUNTS,event,627001).fetchone())!=(3,1):
        raise RuntimeError("Event totals and character counts did not come from the same ledger")
    if tuple(cursor.execute(COUNTS,event-1,627001).fetchone())!=(0,0):
        raise RuntimeError("An unknown event reported claims from another event")
    results=[cursor.execute(CHECK,start,end,account,character,event,a,c,t).fetchval()
             for start,end,account,character,a,c,t in [
                 (-5,5,27,627005,1,0,0),(-5,5,29,627001,0,1,0),
                 (-5,5,29,627001,0,0,1),(5,10,29,627005,0,0,1),
                 (-5,5,29,627003,0,0,1),
             ]]
    if results!=[2,3,4,6,0]:
        raise RuntimeError("The native account, character or window statuses did not match")
    return {"event_and_character_totals":True,"separate_application_types":True,
            "account_character_and_time_window":True}


def verify_purchases(cursor):
    racer=player.RACER
    inventory,capacity,slot=player.garage(cursor)
    unused={r[0] for r in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=? AND CarInventoryIDX=?
    """,racer,inventory)}
    second=next(index for index in range(capacity) if index not in unused|{slot})
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=100 WHERE CharacterID=?",racer)
    account,balance=cursor.execute("""
        SELECT AccountID,CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """,racer).fetchone()
    stock,event,item=2147483626,2147483626,15274
    buy_free="""
        DECLARE @result tinyint;
        EXEC dbo.BuyFreeItem ?,?,?,?,?,?, ?,0,30,0,11,22,33,@result OUTPUT;
        SELECT @result;
    """
    def free(max_count,amount):
        return cursor.execute(buy_free,racer,stock,inventory,slot,max_count,amount,item).fetchval()
    def items(cell):
        return list(map(tuple,cursor.execute("""
            SELECT ItemID,MaxEndurance,ItemOption1,ItemOption2,ItemOption3
            FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
        """,racer,inventory,cell)))
    if free(1,2)!=1 or items(slot):
        raise RuntimeError("Free stock partially awarded when the entire stack did not fit")
    if free(3,2)!=0 or free(3,2)!=2 or items(slot)!=[(item,30,11,22,33)]*2:
        raise RuntimeError("Free stock amount, attributes or daily duplicate status failed")
    buy_event="""
        DECLARE @result tinyint,@balance int,@from smalldatetime=DATEADD(minute,?,GETDATE()),
                @to smalldatetime=DATEADD(minute,?,GETDATE());
        EXEC dbo.BuyEventItem ?,?,?,@from,@to,?,?,1,?,15274,0,25,0,31,32,33,@balance OUTPUT,@result OUTPUT;
        SELECT @balance,@result;
    """
    def event_purchase(start,end,buyer,cell,price):
        return tuple(cursor.execute(buy_event,start,end,buyer,racer,event,inventory,cell,price).fetchone())
    group=[event_purchase(-5,5,account+1,second,15)[-1],event_purchase(5,10,account,second,15)[-1],
           event_purchase(-5,5,account,slot,15)[-1],event_purchase(-5,5,account,second,balance+1)[-1]]
    if group!=[5,6,1,1] or items(second):
        raise RuntimeError("Event purchase bypassed account, period, slot or funds validation")
    paid=event_purchase(-5,5,account,second,15)
    awarded=items(second)
    if paid!=(balance-15,0) or awarded!=[(item,25,31,32,33)]:
        raise RuntimeError(f"Paid event purchase expected balance {balance-15}: {paid}, {awarded}")
    if event_purchase(-5,5,account,second,15)[-1]!=4:
        raise RuntimeError("A paid event purchase succeeded twice during the same window")
    row=cursor.execute("""
        SELECT AccountID,CharacterID,ItemID,Price FROM GameEvent.dbo.RC627_EventApplication
        WHERE EventID=? AND EventApplyType=2
    """,event).fetchone()
    if tuple(row)!=(account,racer,item,15):
        raise RuntimeError("The event ledger did not commit with the inventory and money operation")
    return {"complete_free_stack_or_rollback":True,"free_stock_once_per_day":True,
            "event_item_currency_ledger_atomic":True,"same_window_replay_denied":True,
            "client_event_purchase":"untested"}


if __name__=="__main__":
    installer.install("event-purchase-ledger627.sql","GameEvent",verify_ledger,"event-purchase-ledger.json")
    installer.install("event-purchase627.sql","GameDB00",verify_purchases,"event-purchase.json")
