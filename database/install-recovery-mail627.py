"""Install and exercise queued reward mail and both attachment claims."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
player=import_module("install-recovery-player627")
RACER=player.RACER


def verify(cursor):
    storage, size, slot=player.garage(cursor)
    other_storage=cursor.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=12585").fetchval()
    prior_money=cursor.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?",RACER).fetchval()
    title,content="개인 우편 보상 검증","아이템과 레인을 한 번씩 수령합니다."
    previous=cursor.execute("SELECT ISNULL(MAX(MailIDX),0) FROM dbo.RC627_Mail").fetchval()
    cursor.execute("""
        EXEC dbo.GiftRewardMail ?,102,15,?,?,3,140,15274,0,50,40,0,21,22,23
    """,RACER,title,content)
    entry=next(row for row in cursor.execute("EXEC dbo.GetMailList ?",RACER) if row[0]>previous)
    mail=entry[0]
    if (entry[3],entry[4],tuple(entry[6:]))!=(title,content,(15,2,3,140,0)):
        raise RuntimeError("Native reward mail list positions or Korean text were not preserved")
    if any(row[0]==mail for row in cursor.execute("EXEC dbo.GetMailList 12585")):
        raise RuntimeError("Reward mail was listed for the wrong racer")
    if cursor.execute("EXEC dbo.GetAttachmentItem ?,?",mail,other_storage).fetchone() is not None:
        raise RuntimeError("Attachment lookup accepted the wrong owner's inventory")
    item=cursor.execute("EXEC dbo.GetAttachmentItem ?,?",mail,storage).fetchone()
    if tuple(item[:4])!=(mail,15274,50,40) or tuple(item[5:])!=(21,22,23) or item[4].year!=2079:
        raise RuntimeError("Attachment fields did not round-trip in the native read shape")
    lookup="""
        DECLARE @item int;
        EXEC dbo.GetAttachmentItemID ?,?,@item OUTPUT;
        SELECT @item;
    """
    if [cursor.execute(lookup,mail,target).fetchval() for target in (storage,other_storage)] != [15274,0]:
        raise RuntimeError("The single-column attachment item query was wrong")
    money="""
        DECLARE @money int,@status tinyint;
        EXEC dbo.MoveAttachMoney2CharacterMoney ?,?,@money OUTPUT,@status OUTPUT;
        SELECT @money,@status;
    """
    claim="""
        DECLARE @money int,@status tinyint;
        EXEC dbo.MoveAttachItem2CarInventory ?,?,?,?,@money OUTPUT,@status OUTPUT;
        SELECT @money,@status;
    """
    if cursor.execute(money,12585,mail).fetchone()[1]!=1:
        raise RuntimeError("A different racer collected the attached currency")
    if tuple(cursor.execute(money,RACER,mail).fetchone())!=(prior_money+140,0):
        raise RuntimeError("Attached currency was not credited")
    if cursor.execute(money,RACER,mail).fetchone()[1]!=1:
        raise RuntimeError("Repeated currency collection was accepted")
    if cursor.execute(claim,RACER,mail,storage,size).fetchone()[1]!=1:
        raise RuntimeError("The item could be collected into an out-of-range cell")
    if tuple(cursor.execute(claim,RACER,mail,storage,slot).fetchone())!=(prior_money+140,0):
        raise RuntimeError("Attached inventory item did not move")
    if cursor.execute(claim,RACER,mail,storage,slot).fetchone()[1]!=1:
        raise RuntimeError("Repeated item collection was accepted")
    stored=cursor.execute("""
        SELECT ItemID,MaxEndurance,CurEndurance,ItemOption1,ItemOption2,ItemOption3
        FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """,RACER,storage,slot).fetchone()
    actual=next(row for row in cursor.execute("EXEC dbo.GetMailList ?",RACER) if row[0]==mail)
    if tuple(stored)!=(15274,50,40,21,22,23) or tuple(actual[8:10])!=(0,0):
        raise RuntimeError("Collected item metadata or mail state was not persisted")
    return {"recipient_bound_list_and_item_read":True,"korean_text_roundtrip":True,
            "item_and_rain_claims_persist_once":True,"client_mail_workflow":"untested"}


if __name__=="__main__":
    installer.install("reward-mail627.sql","GameDB00",verify,"reward-mail.json")
