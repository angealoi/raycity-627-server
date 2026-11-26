"""Install the recovered shell procedures and exercise them as the server login before rolling back."""

from importlib import import_module
import json
import re

installer=import_module("install-recovered-procedures")
auction=import_module("install-recovery-auction627")
maintenance=import_module("install-recovery-item-maintenance627")

SENDER,RECIPIENT,PRODUCT=12579,12585,6724
WHEN="20370518 12:00"
SEND="""
    DECLARE @money int,@result tinyint,@code int;
    EXEC @code=dbo.SendMail ?,?,?,?,?,?,?,?,?,?,?,@money OUTPUT,@result OUTPUT;
    SELECT @code,@money,@result;
"""
MONEY="""
    DECLARE @money int,@status tinyint;
    EXEC dbo.MoveAttachMoney2CharacterMoney ?,?,@money OUTPUT,@status OUTPUT;
    SELECT @money,@status;
"""
CLAIM="""
    DECLARE @money int,@status tinyint;
    EXEC dbo.MoveAttachItem2CarInventory ?,?,?,?,@money OUTPUT,@status OUTPUT;
    SELECT @money,@status;
"""
STATE="""
    DECLARE @result tinyint;
    EXEC dbo.SetMailState ?,?,@result OUTPUT;
    SELECT @result;
"""


def section(database):
    """The batches of one database; the installer matches the first statement of every batch."""
    text=(installer.RUN/"stub-restore627.sql").read_text(encoding="utf-8-sig")
    parts=re.split(r"^-- DATABASE: (\w+)[ \t]*$",text,flags=re.M)
    body=dict(zip(parts[1::2],parts[2::2]))[database]
    return re.sub(r"\s*^GO[ \t]*\s*\Z","",body.strip(),flags=re.M)


def check(label,actual,wanted):
    if actual!=wanted:
        raise RuntimeError(f"{label}: expected {wanted!r}, got {actual!r}")


def send(cursor,sender,name,subject,content,mail_type,attach,money,inventory,cell,money_type=121):
    return tuple(cursor.execute(SEND,sender,name,subject,content,mail_type,WHEN,attach,money,inventory,
                                cell,money_type).fetchone())


def money_of(cursor,character):
    return cursor.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?",character).fetchval()


def verify_mail(cursor):
    name_from,name_to=[cursor.execute("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?",c).fetchval()
                       for c in (SENDER,RECIPIENT)]
    store,_,cells=auction.free_cells(cursor,SENDER,3)
    dest,_,dest_cells=auction.free_cells(cursor,RECIPIENT,2)
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=1000 WHERE CharacterID=?",SENDER)
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=200 WHERE CharacterID=?",RECIPIENT)
    row,_=maintenance.inventory_item(cursor,SENDER,store,cells[0],PRODUCT,50)
    cursor.execute("""
        UPDATE dbo.RC_GetInventoryItem SET CurEndurance=37,ItemOption1=21,ItemOption2=22,ItemOption3=23
        WHERE InventoryItemIDX=?
    """,row)
    previous=cursor.execute("SELECT ISNULL(MAX(MailIDX),0) FROM dbo.RC627_Mail").fetchval()
    subject,content="한글 우편 제목","첨부와 레인을 함께 보냅니다."

    # The server reads RetMoney only when Result is 0 (0x5882D0), so the balance returned with a refusal is a
    # convention of this procedure (the sender's current balance whenever the sender exists), not a contract value.
    check("unknown name",send(cursor,SENDER,"없는이름 627",subject,content,2,0,0,0,0)[1:],(1000,1))
    check("empty cell",send(cursor,SENDER,name_to,subject,content,2,2,0,store,cells[1])[1:],(1000,2))
    check("money without amount",send(cursor,SENDER,name_to,subject,content,2,1,0,0,0)[1:],(1000,2))
    check("unknown currency",send(cursor,SENDER,name_to,subject,content,2,1,10,0,0,5)[1:],(1000,2))
    check("unknown sender",send(cursor,-5,name_to,subject,content,2,0,0,0,0)[1:],(0,2))
    check("insufficient money keeps item",send(cursor,SENDER,name_to,subject,content,2,3,5000,store,cells[0])[1:],(1000,3))
    check("nothing stored by refusals",cursor.execute(
        "SELECT COUNT(*) FROM dbo.RC627_Mail WHERE MailIDX>?",previous).fetchval(),0)
    check("item kept after refusals",cursor.execute(
        "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",row).fetchval(),1)

    code,balance,status=send(cursor,SENDER,name_to,subject,content,2,3,140,store,cells[0])
    check("item and money mail",(code,balance,status),(0,860,0))
    check("sender balance",money_of(cursor,SENDER),860)
    check("item left the sender",cursor.execute(
        "SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",row).fetchval(),0)
    listed=next(r for r in cursor.execute("EXEC dbo.GetMailList ?",RECIPIENT) if r[0]>previous)
    mail=listed[0]
    check("native list row",(listed[1],listed[2],listed[3],listed[4],tuple(listed[6:])),
          (SENDER,name_from,subject,content,(2,2,3,140,0)))
    if any(r[0]==mail for r in cursor.execute("EXEC dbo.GetMailList ?",SENDER)):
        raise RuntimeError("The sender can read the recipient's mail")
    attachment=cursor.execute("EXEC dbo.GetAttachmentItem ?,?",mail,dest).fetchone()
    check("attachment fields",(tuple(attachment[:4]),tuple(attachment[5:])),((mail,PRODUCT,50,37),(21,22,23)))
    check("money claim",tuple(cursor.execute(MONEY,RECIPIENT,mail).fetchone()),(340,0))
    check("item claim",cursor.execute(CLAIM,RECIPIENT,mail,dest,dest_cells[0]).fetchone()[1],0)
    check("claimed item metadata",tuple(cursor.execute("""
        SELECT ItemID,MaxEndurance,CurEndurance,ItemOption1,ItemOption2,ItemOption3 FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """,RECIPIENT,dest,dest_cells[0]).fetchone()),(PRODUCT,50,37,21,22,23))

    guild=send(cursor,SENDER,name_to,"길드 가입 신청 %s"%name_from,"123",103,0,0,0,0)
    check("guild application mail",guild[1:],(860,0))
    applied=next(r for r in cursor.execute("EXEC dbo.GetMailList ?",RECIPIENT) if r[0]>mail)
    check("guild application row",(applied[1],applied[4],tuple(applied[6:])),(SENDER,"123",(103,2,0,0,0)))

    # Auto return: an unclaimed money attachment and an item attachment older than three days.
    row2,_=maintenance.inventory_item(cursor,SENDER,store,cells[1],PRODUCT,50)
    check("money only mail",send(cursor,SENDER,name_to,"반송 시험 레인","",2,1,50,0,0)[1:],(810,0))
    check("item only mail",send(cursor,SENDER,name_to,"반송 시험 물품","",2,2,0,store,cells[1])[1:],(810,0))
    fresh=send(cursor,SENDER,name_to,"반송 대상 아님","",2,1,10,0,0)
    check("fresh mail accepted",fresh[1:],(800,0))
    old=[r[0] for r in cursor.execute("""
        SELECT MailIDX FROM dbo.RC627_Mail WHERE FromCharacterID=? AND CharacterID=? AND Subject IN(N'반송 시험 레인',N'반송 시험 물품')
        ORDER BY MailIDX
    """,SENDER,RECIPIENT)]
    check("two old mails",len(old),2)
    fresh_idx=cursor.execute("SELECT MAX(MailIDX) FROM dbo.RC627_Mail WHERE Subject=N'반송 대상 아님'").fetchval()
    cursor.execute("UPDATE dbo.RC627_Mail SET ReceiveDate=DATEADD(day,-4,GETDATE()) WHERE MailIDX IN(?,?)",*old)
    check("guard before return",[cursor.execute(STATE,m,0).fetchval() for m in old],[1,1])
    returned=[r[0] for r in cursor.execute("EXEC dbo.PM_MailAutoReturn")]
    if not set(old)<=set(returned) or fresh_idx in returned or mail in returned:
        raise RuntimeError("Auto return picked the wrong mail")
    check("closing the returned mail",[cursor.execute(STATE,m,0).fetchval() for m in old],[0,0])
    if any(r[0] in old for r in cursor.execute("EXEC dbo.GetMailList ?",RECIPIENT)):
        raise RuntimeError("A returned mail stayed in the recipient list")
    check("a second run does not return them again",[m for m in (r[0] for r in cursor.execute("EXEC dbo.PM_MailAutoReturn")) if m in old],[])
    back=[r for r in cursor.execute("EXEC dbo.GetMailList ?",SENDER) if r[3] in("[반송] 반송 시험 레인","[반송] 반송 시험 물품")]
    check("return mails",sorted((r[1],r[2],r[6],r[8],r[9]) for r in back),
          sorted([(0,name_to,102,1,50),(0,name_to,102,2,0)]))
    item_back=next(r[0] for r in back if r[8]==2)
    money_back=next(r[0] for r in back if r[8]==1)
    check("returned money",tuple(cursor.execute(MONEY,SENDER,money_back).fetchone()),(850,0))
    check("returned item",cursor.execute(CLAIM,SENDER,item_back,store,cells[2]).fetchone()[1],0)
    return {"unknown_name_is_1":True,"bad_attachment_is_2_and_insufficient_money_is_3":True,
            "refusals_store_nothing":True,"sender_item_and_money_taken":True,
            "native_list_and_claims_roundtrip":True,"guild_application_mail_103":True,
            "auto_return_money_and_item_then_state_0":True,"fresh_mail_not_returned":True,
            "client_mail_workflow":"untested"}


def verify_shortcuts_and_logs(cursor):
    other=RECIPIENT
    keep=cursor.execute("SELECT COUNT(*) FROM dbo.RC_Shortcut WHERE CharacterId=?",other).fetchval()
    index="""
        DECLARE @index int;
        EXEC dbo.SetShortCut ?,?,?,?,@index OUTPUT;
        SELECT @index;
    """
    first=cursor.execute(index,SENDER,30001,1,555).fetchval()
    again=cursor.execute(index,SENDER,30001,2,556).fetchval()
    second=cursor.execute(index,SENDER,30002,1,557).fetchval()
    check("repeated key keeps its index",(again,second>first),(first,True))
    rows=[tuple(r) for r in cursor.execute("EXEC dbo.GetShortcut ?",SENDER) if r[1] in(30001,30002)]
    check("native shortcut row",rows,[(first,30001,2,556),(second,30002,1,557)])
    cursor.execute("EXEC dbo.DelShortcut ?",first)
    rows=[tuple(r) for r in cursor.execute("EXEC dbo.GetShortcut ?",SENDER) if r[1] in(30001,30002)]
    check("deleted shortcut",rows,[(second,30002,1,557)])
    check("other character untouched",cursor.execute(
        "SELECT COUNT(*) FROM dbo.RC_Shortcut WHERE CharacterId=?",other).fetchval(),keep)

    car=cursor.execute("SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=? ORDER BY CarIDX",SENDER).fetchval()
    cursor.execute("EXEC dbo.AddOilSkill ?,?,1,2,3,4,5,6,7,8,9,10",SENDER,car)
    oil=cursor.execute("EXEC dbo.GetOilSkillUsing ?,?",SENDER,car).fetchall()
    check("oil skill row",(len(oil),tuple(oil[0][:10]),oil[0][10] is not None),(1,tuple(range(1,11)),True))
    check("no row for another car",cursor.execute("EXEC dbo.GetOilSkillUsing ?,?",SENDER,-1).fetchall(),[])

    cursor.execute("EXEC dbo.AddMission ?,10,1,?,5,1,2,100,10,10,10,10",SENDER,car)
    check("mission log has no result set",cursor.description,None)
    check("empty auction recovery log",(cursor.execute("EXEC dbo.GetAuctionSellLog ?",WHEN).fetchall(),
                                         len(cursor.description)),([],8))
    return {"shortcut_index_roundtrip_and_delete":True,"oil_skill_use_counts":True,
            "mission_log_signature_only":True,"auction_sell_log_empty":True}


def verify_bonus_time(cursor):
    check("rows",cursor.execute("EXEC dbo.GetBonusTime").fetchall(),[])
    check("columns",len(cursor.description),13)
    return {"bonus_time_shape_13_columns_no_rows":True}


def main():
    installer.install(lambda:section("GameDB00"),"GameDB00",
                      lambda cursor:{**verify_mail(cursor),**verify_shortcuts_and_logs(cursor)},
                      "stub-restore-gamedb00.json")
    installer.install(lambda:section("GlobalAccount"),"GlobalAccount",verify_bonus_time,
                      "stub-restore-globalaccount.json")
    folder=installer.RUN/"kr-db-recovery-batches"
    merged={}
    for part in ("gamedb00","globalaccount"):
        file=folder/f"stub-restore-{part}.json"
        merged[part]=json.loads(file.read_text(encoding="utf-8"))
        file.unlink()
    (folder/"stub-restore.json").write_text(json.dumps(merged,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")


if __name__=="__main__":
    main()
