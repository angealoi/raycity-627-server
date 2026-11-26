"""Install stock gift delivery and test the native eight-column recipient list."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify(cursor):
    if cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetGift").fetchval()!=0:
        raise RuntimeError("Legacy stock gifts require recipient mapping before switching the list")
    recipient,sender=12585,12579
    account=cursor.execute("SELECT AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID=?",recipient).fetchval()
    sender_name=cursor.execute("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?",sender).fetchval()
    stock,event=1404,-627014
    marker=1245791051
    title="로그인 이벤트 선물"
    cursor.execute("""
        INSERT GameEvent.dbo.RC627_LoginEvent(LoginEventIDX,EventType,EventMessage,StartsAt,EndsAt,AccountCutoff)
        VALUES(?,1,?,DATEADD(minute,-5,GETDATE()),DATEADD(minute,10,GETDATE()),'19000101')
    """,event,title)
    cursor.execute("INSERT GameEvent.dbo.RC627_LoginEventStock(LoginEventIDX,StockID) VALUES(?,?)",event,stock)
    for _ in range(2):
        cursor.execute("EXEC dbo.SetLoginEventGift ?,?,?,?",stock,account,recipient,title)
    sys_title="시스템 선물 시험"
    cursor.execute("EXEC dbo.SetSystemGiftItem ?,?,?,? ,4,'20370518 12:00'",recipient,sys_title,stock,marker)
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=100 WHERE CharacterID=?",sender)
    pay="""
        DECLARE @money int,@status tinyint;
        EXEC dbo.GiftItem ?,?,?,?, ?,?,'20370518 13:00',@money OUTPUT,@status OUTPUT;
        SELECT @money,@status;
    """
    paid="한글 레인 선물"
    attempts=[tuple(cursor.execute(pay,recipient,sender,paid,123,stock,price).fetchone()) for price in (110,20)]
    if attempts!=[(100,1),(80,0)]:
        raise RuntimeError("Rain gift did not validate funds or return the post-payment balance")
    rows=list(cursor.execute("EXEC dbo.GetGift ?",recipient))
    by_title={name:[tuple(r[1:7]) for r in rows if r[4]==name] for name in (title,sys_title,paid)}
    if by_title!={title:[(0,"",stock,title,marker,3)],sys_title:[(0,"",stock,sys_title,marker,3)],
                  paid:[(sender,sender_name,stock,paid,123,3)]}:
        raise RuntimeError("Gift sender, Korean message, stock or native signature did not read back")
    if any(r[4] in by_title for r in cursor.execute("EXEC dbo.GetGift ?",sender)):
        raise RuntimeError("A sender could read a gift delivered to another racer")
    exists="""
        DECLARE @status tinyint;
        EXEC dbo.ChkExistGiftStockID ?,?,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(exists,who,stock).fetchval() for who in (recipient,sender)]!=[1,0]:
        raise RuntimeError("Existing stock gift lookup did not scope the result to its recipient")
    cursor.execute("""
        EXEC dbo.GiftRewardMail ?,102,15,N'우편 갱신 시험',N'',0,0,0,0,0,0,0,0,0,0
    """,recipient)
    recent="""
        DECLARE @mail int,@gift int;
        EXEC dbo.GetRecentIDX ?,@mail OUTPUT,@gift OUTPUT;
        SELECT @mail,@gift;
    """
    latest_mail=cursor.execute("SELECT MAX(MailIDX) FROM dbo.RC627_Mail WHERE CharacterID=?",recipient).fetchval()
    if tuple(cursor.execute(recent,recipient).fetchone())!=(latest_mail,max(r[0] for r in rows)):
        raise RuntimeError("Native polling reader did not see the latest mail and gift")
    if tuple(cursor.execute(recent,-1).fetchone())!=(0,0):
        raise RuntimeError("Polling read leaked mail or gifts belonging to another racer")
    return {"one_login_gift_per_account_stock_and_event":True,"stock_reward_and_rain_purchase":True,
            "korean_native_gift_list":True,"recipient_visibility":True,
            "native_polling_indexes_for_both_lists":True,"client_stock_acceptance":"untested"}


if __name__=="__main__":
    installer.install("stock-gift627.sql","GameDB00",verify,"stock-gift.json")
