"""Verify the inbox and gift-list state transitions using the isolated database."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify(cursor):
    character=12579
    cursor.execute("""
        EXEC dbo.GiftRewardMail ?,102,15,N'읽음 상태 확인',N'',1,7,0,0,0,0,0,0,0,0
    """,character)
    mail=cursor.execute("SELECT MAX(MailIDX) FROM dbo.RC627_Mail WHERE CharacterID=?",character).fetchval()
    state="""
        DECLARE @result tinyint;
        EXEC dbo.SetMailState ?,?,@result OUTPUT;
        SELECT @result;
    """
    def read(mail_id,mode):
        return cursor.execute(state,mail_id,mode).fetchval()
    if [read(mail,1),read(mail,0),read(0,1)]!=[0,1,1]:
        raise RuntimeError("Mail status did not preserve an unclaimed attachment")
    row=next(r for r in cursor.execute("EXEC dbo.GetMailList ?",character) if r[0]==mail)
    if (row[7],row[9])!=(1,7):
        raise RuntimeError("Read mail did not retain its attachment")
    cursor.execute("""
        DECLARE @balance int,@status tinyint;
        EXEC dbo.MoveAttachMoney2CharacterMoney ?,?,@balance OUTPUT,@status OUTPUT;
    """,character,mail)
    if read(mail,0)!=0 or any(r[0]==mail for r in cursor.execute("EXEC dbo.GetMailList ?",character)):
        raise RuntimeError("Claimed mail remained visible after deletion")
    cursor.execute("""
        DECLARE @now smalldatetime=GETDATE();
        EXEC dbo.SetSystemGiftItem ?,N'선물 상태 확인',1404,1245791051,4,@now;
    """,character)
    gift=cursor.execute("SELECT MAX(GiftIDX) FROM dbo.RC627_StockGift WHERE CharacterID=?",character).fetchval()
    cursor.execute("EXEC dbo.SetGiftState ?,1",gift)
    if next(r[6] for r in cursor.execute("EXEC dbo.GetGift ?",character) if r[0]==gift)!=1:
        raise RuntimeError("Gift read state did not persist")
    cursor.execute("EXEC dbo.SetGiftState ?,0",gift)
    if any(r[0]==gift for r in cursor.execute("EXEC dbo.GetGift ?",character)):
        raise RuntimeError("Hidden gift remained in the native list")
    return {"mail_read_and_hide":True,"unclaimed_attachment_is_kept":True,
            "gift_read_and_hide":True,"owner_guard":"native_mail_gift_list"}


if __name__=="__main__":
    installer.install("mail-gift-states627.sql","GameDB00",verify,"mail-gift-states.json")
