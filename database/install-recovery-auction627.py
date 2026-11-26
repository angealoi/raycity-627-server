"""Validate single-shard auction escrow, the legacy three step purchase and the native inventory and mail contracts."""

from contextlib import closing
from datetime import datetime
from importlib import import_module
import hashlib
import json
from pathlib import Path
import tempfile

installer=import_module("install-recovered-procedures")
maintenance=import_module("install-recovery-item-maintenance627")

# Hash of the SetAuctionItem text that auction-escrow627.sql installed before the KR/580 fee rule and the
# insufficient-money result. The shared installer only replaces a procedure whose installed hash is recorded
# in its audit baseline; SetAuctionItem was installed after that baseline was taken, so this exact prior
# text is added to a temporary copy of the baseline and nothing else.
PRIOR_SET_AUCTION_ITEM="adaf9939739383c0c79fc53efdcd71ba7f96fd2de440211070b0e07565a48da5"
ITEM_NAME="시험 물품"


def installed_hash(name):
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor=connection.cursor()
        cursor.execute("USE [GameDB00]")
        definition=cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))","dbo."+name).fetchval()
    return None if definition is None else hashlib.sha256(definition.encode("utf8")).hexdigest()


def sets(cursor):
    """Every result set of the batch in order; statements without columns are skipped."""
    found=[]
    while True:
        if cursor.description is not None:
            found.append([tuple(row) for row in cursor.fetchall()])
        if not cursor.nextset():
            return found


def garage(sql,character):
    storage,capacity=sql.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """,character).fetchone()
    used={row[0] for row in sql.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """,character,storage)}
    return storage,capacity,next(index for index in range(capacity) if index not in used)


def free_cells(sql,character,count):
    storage,capacity=sql.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """,character).fetchone()
    used={row[0] for row in sql.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """,character,storage)}
    return storage,capacity,[index for index in range(capacity) if index not in used][:count]


REGISTER="""
    DECLARE @id int,@money int,@result int,@code int;
    EXEC @code=dbo.SetAuctionItem ?,?,?,?,?,?,?,?,?,@id OUTPUT,@money OUTPUT,@result OUTPUT;
    SELECT @code,@id,@money,@result;
"""


def register(sql,seller,name,store,slot,product,price,duration,tax,amount=1):
    """The arguments in the order the 580 wrapper binds them. Returns (return code, AuctionIDX, RetMoney, Result)."""
    return tuple(sets(sql.execute(REGISTER,seller,name,store,slot,product,amount,price,duration,tax))[-1][0])


def verify_escrow(sql):
    seller,buyer,product=12579,12585,6724
    store,_,slot=garage(sql,seller)
    dest,capacity,dest_slot=garage(sql,buyer)
    name=sql.execute("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?",seller).fetchval()
    sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=2000 WHERE CharacterID=?",seller)
    sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=1000 WHERE CharacterID=?",buyer)
    first,instance=maintenance.inventory_item(sql,seller,store,slot,product,50)
    sql.execute("""
        UPDATE dbo.RC_GetInventoryItem SET CurEndurance=37,ItemOption1=11,ItemOption2=22,ItemOption3=33
        WHERE InventoryItemIDX=?
    """,first)
    def listing(tax,price=500,duration=12):
        return register(sql,seller,name,store,slot,product,price,duration,tax)
    if listing(299)!=(0,0,0,1):
        raise RuntimeError("Auction listing accepted a forged duration tax")
    if listing(500,price=100000,duration=24)!=(0,0,0,1):
        raise RuntimeError("Auction listing accepted a fee that neither client formula produces")
    sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=299 WHERE CharacterID=?",seller)
    if listing(300)!=(0,0,299,2):
        raise RuntimeError("Auction listing did not answer 2 for a balance below the registration fee")
    if sql.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",first).fetchval()!=1:
        raise RuntimeError("A listing refused for money still took the item")
    sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=2000 WHERE CharacterID=?",seller)
    _,auction,money,status=listing(300)
    if auction<1 or (money,status)!=(1700,0):
        raise RuntimeError("Auction posting failed to escrow or debit the registration fee")
    if sql.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?",first).fetchval()!=0:
        raise RuntimeError("The seller retained a registered item")
    detail=sql.execute("EXEC dbo.GetAuctionIDX2Auction ?",auction).fetchone()
    if tuple(detail[:5])!=(seller,name,product,1,500) or detail[-1]!=37:
        raise RuntimeError("Single auction metadata used the wrong item attributes")
    group=sql.execute("EXEC dbo.GetAuctionList ?,1",auction).fetchone()
    if group[0]!=auction or tuple(group[1:])!=tuple(detail):
        raise RuntimeError("Auction lookup and startup list did not agree")
    native=sql.execute("EXEC dbo.GetAuctionItemList ?",auction).fetchone()
    if tuple(native)!=(instance,50,37,11,22,33):
        raise RuntimeError("Auction detail lost the underlying item identity or options")
    state="""
        DECLARE @state tinyint;
        EXEC dbo.GetAuctionState ?,@state OUTPUT;
        SELECT @state;
    """
    def read_state(listing):
        return sql.execute(state,listing).fetchval()
    if not read_state(auction):
        raise RuntimeError("Unexpired auction was not visible as active")
    buy="""
        DECLARE @money int,@result int;
        EXEC dbo.BuyAuctionItem ?,?,?,?,?,N'시험 물품',1,@money OUTPUT,@result OUTPUT;
        SELECT @money,@result;
    """
    if tuple(sql.execute(buy,seller,auction,buyer,dest,capacity).fetchone())!=(1000,1):
        raise RuntimeError("Auction purchase debited money for an out-of-range slot")
    if tuple(sql.execute(buy,seller,auction,buyer,dest,dest_slot).fetchone())!=(500,0):
        raise RuntimeError("Transfer to the winning bidder failed")
    if tuple(sql.execute(buy,seller,auction,buyer,dest,dest_slot).fetchone())!=(500,1) or read_state(auction):
        raise RuntimeError("Auction sale remained active or repeatable")
    winner=sql.execute("""
        SELECT ItemIDX,ItemID,MaxEndurance,CurEndurance,ItemOption1,ItemOption2,ItemOption3
        FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """,buyer,dest,dest_slot).fetchone()
    if tuple(winner)!=(instance,product,50,37,11,22,33):
        raise RuntimeError("The winning bidder received a different item instance")
    proceeds=sql.execute("SELECT SellerMailIDX FROM dbo.RC627_Auction WHERE AuctionIDX=?",auction).fetchval()
    receive="""
        DECLARE @money int,@status tinyint;
        EXEC dbo.MoveAttachMoney2CharacterMoney ?,?,@money OUTPUT,@status OUTPUT;
        SELECT @money,@status;
    """
    if tuple(sql.execute(receive,seller,proceeds).fetchone())!=(2200,0):
        raise RuntimeError("Auction proceeds did not reach the seller through mail")
    if sql.execute(receive,seller,proceeds).fetchone()[1]!=1:
        raise RuntimeError("Auction proceeds could be claimed twice")
    maintenance.inventory_item(sql,seller,store,slot,product,45)
    second=listing(300)[1]
    cancel="""
        DECLARE @status tinyint;
        EXEC dbo.CancelAuctionItem ?,?,?,@status OUTPUT;
        SELECT @status;
    """
    prior=sql.execute("SELECT ISNULL(MAX(MailIDX),0) FROM dbo.RC627_Mail").fetchval()
    results=[sql.execute(cancel,who,second,expired).fetchval()
             for who,expired in [(seller,1),(buyer,0),(seller,0),(seller,0)]]
    if results!=[1,1,0,1] or read_state(second):
        raise RuntimeError("Cancellation failed to scope the seller, expiry condition or one-time return")
    returned=sql.execute("""
        SELECT ItemID,MaxEndurance,CurEndurance FROM dbo.RC627_Mail WHERE MailIDX>? AND CharacterID=?
    """,prior,seller).fetchall()
    if list(map(tuple,returned))!=[(product,45,45)]:
        raise RuntimeError("Cancelled listing lost the escrowed equipment")
    # The 627 KR client charges max(price/100,300) whatever the duration, the 580 client f times as much.
    sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=50000 WHERE CharacterID=?",seller)
    for tax in (1000,2000):
        maintenance.inventory_item(sql,seller,store,slot,product,45)
        code,created,balance,status=listing(tax,price=100000,duration=24)
        if code!=0 or created<1 or (balance,status)!=(50000-tax,0):
            raise RuntimeError(f"Auction listing refused the {tax} registration fee of a 100000 sale for 24 hours")
        sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=50000 WHERE CharacterID=?",seller)
    return {"native_headers_and_details":True,"tax_and_item_escrow":True,"one_winning_bidder":True,
            "mail_proceeds_and_cancellation_return":True,"kr_and_580_registration_fee":True,
            "insufficient_money_result":2,"forged_fee_result":1,"client_auction_sale":"untested",
            "multi_shard_auction_steps":"pending"}


SELL="""
    DECLARE @mail int,@subject nvarchar(255),@date smalldatetime,@result tinyint,@code int;
    EXEC @code=dbo.AuctionSellItem ?,?,?,?,?,?,?,0,@mail OUTPUT,@subject OUTPUT,@date OUTPUT,@result OUTPUT;
    SELECT @code,@mail,@subject,@date,@result;
"""
BUY="""
    DECLARE @money int,@result tinyint,@code int;
    EXEC @code=dbo.AuctionBuyItem {},@money OUTPUT,@result OUTPUT;
    SELECT @code,@money,@result;
""".format(",".join("?"*38))
COMPLETE="""
    DECLARE @result tinyint,@code int;
    EXEC @code=dbo.AuctionComplete ?,?,?,0,?,@result OUTPUT;
    SELECT @code,@result;
"""
CANCEL="""
    DECLARE @result tinyint,@code int;
    EXEC @code=dbo.AuctionCancelSellStep ?,?,?,?,?,@result OUTPUT;
    SELECT @code,@result;
"""
SINGLE="""
    DECLARE @money int,@result int;
    EXEC dbo.BuyAuctionItem ?,?,?,?,?,?,1,@money OUTPUT,@result OUTPUT;
    SELECT @money,@result;
"""
STATE="""
    DECLARE @state tinyint;
    EXEC dbo.GetAuctionState ?,@state OUTPUT;
    SELECT @state;
"""
RECEIVE="""
    DECLARE @money int,@status tinyint;
    EXEC dbo.MoveAttachMoney2CharacterMoney ?,?,@money OUTPUT,@status OUTPUT;
    SELECT @money,@status;
"""


def verify_settlement(sql):
    """Runs the steps in the order and with the arguments the 580 handler 0x0059FCD0 uses for country kr."""
    trace=[]
    def check(label,actual,wanted):
        trace.append({"step":label,"observed":json.loads(json.dumps(actual,default=str)),
                      "expected":json.loads(json.dumps(wanted,default=str))})
        if actual!=wanted:
            raise RuntimeError(f"{label}: expected {wanted!r}, observed {actual!r}")
    def sell(seller,auction,price,count,buyer,buyer_name):
        parts=sets(sql.execute(SELL,seller,auction,ITEM_NAME,price,count,buyer,buyer_name))
        outs=parts[-1][0]
        if outs[0]!=0:
            raise RuntimeError("AuctionSellItem returned a non-zero RETURN value")
        return (parts[0] if len(parts)>1 else []),outs[1:]
    def buy(buyer,car,cell,auction,seller,seller_name,price,count,mail,subject,rows):
        cells=[]
        for index in range(10):
            cells+=[rows[index][0],rows[index][7]] if index<len(rows) else [None,None]
        first=rows[0] if rows else (0,0,0,0,0,0,0,None)
        params=[buyer,car,cell,auction,seller,seller_name,0,price,ITEM_NAME,count,mail,subject]
        params+=cells+list(first[1:7])
        outs=sets(sql.execute(BUY,*params))[-1][0]
        if outs[0]!=0:
            raise RuntimeError("AuctionBuyItem returned a non-zero RETURN value")
        return tuple(outs[1:])
    def finish(command,*args):
        outs=sets(sql.execute(command,*args))[-1][0]
        if outs[0]!=0:
            raise RuntimeError("An auction step returned a non-zero RETURN value")
        return outs[1]
    def money(character):
        return sql.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?",character).fetchval()
    def set_money(character,amount):
        sql.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=? WHERE CharacterID=?",amount,character)
    def auction_row(auction):
        return tuple(sql.execute("""
            SELECT State,BuyerID,SellerMailIDX FROM dbo.RC627_Auction WHERE AuctionIDX=?
        """,auction).fetchone())
    def mail_row(mail):
        return tuple(sql.execute("""
            SELECT MailState,CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,AttachMoney,ItemID
            FROM dbo.RC627_Mail WHERE MailIDX=?
        """,mail).fetchone())
    def listed(auction):
        return sql.execute(STATE,auction).fetchval()
    def delivered(buyer,car,cell):
        return [tuple(row) for row in sql.execute("""
            SELECT ItemIDX,ItemID,MaxEndurance,CurEndurance,ItemOption1,ItemOption2,ItemOption3,ExpireDate
            FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
        """,buyer,car,cell)]
    def stage(seller,store,slot,product):
        row,instance=maintenance.inventory_item(sql,seller,store,slot,product,50)
        sql.execute("""
            UPDATE dbo.RC_GetInventoryItem SET CurEndurance=37,ItemOption1=11,ItemOption2=22,ItemOption3=33
            WHERE InventoryItemIDX=?
        """,row)
        return instance

    seller,buyer,product=12579,12585,6724
    store,_,(slot,)=free_cells(sql,seller,1)
    dest,capacity,(cell_a,cell_b)=free_cells(sql,buyer,2)
    seller_name=sql.execute("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?",seller).fetchval()
    buyer_name=sql.execute("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?",buyer).fetchval()
    other,other_name=sql.execute("""
        SELECT TOP(1) CharacterID,CharacterName FROM dbo.RC_CharacterInfo
        WHERE CharacterID NOT IN(?,?) ORDER BY CharacterID
    """,seller,buyer).fetchone()
    set_money(seller,100000)
    set_money(buyer,100000)
    set_money(other,100000)
    subject="경매 판매대금"

    instance_a=stage(seller,store,slot,product)
    code,auction,left,status=register(sql,seller,seller_name,store,slot,product,500,12,300)
    check("register A1 (580 and KR fee are both 300 here)",(code,auction>0,left,status),(0,True,99700,0))
    instance_b=stage(seller,store,slot,product)
    code,reference,left,status=register(sql,seller,seller_name,store,slot,product,500,12,300)
    check("register A2",(code,reference>auction,left,status),(0,True,99400,0))

    # Reference: the installed single procedure BuyAuctionItem on A2.
    before=money(buyer)
    check("BuyAuctionItem reference",tuple(sql.execute(SINGLE,seller,reference,buyer,dest,cell_b,ITEM_NAME).fetchone()),
          (before-500,0))
    reference_item=delivered(buyer,dest,cell_b)
    reference_auction=auction_row(reference)
    reference_mail=mail_row(reference_auction[2])

    # Step 1 refusals leave the auction listed.
    rows,outs=sell(seller,auction,499,1,buyer,buyer_name)
    check("SellItem wrong price: rows, Result",(rows,outs[3]),([],1))
    rows,outs=sell(seller,auction,500,2,buyer,buyer_name)
    check("SellItem wrong count: rows, Result",(rows,outs[3]),([],1))
    rows,outs=sell(seller,auction,500,1,seller,seller_name)
    check("SellItem buyer is seller: rows, Result",(rows,outs[3]),([],2))
    rows,outs=sell(seller,auction+100000,500,1,buyer,buyer_name)
    check("SellItem unknown auction: rows, Result",(rows,outs[3]),([],1))
    check("auction still listed after refusals",(auction_row(auction)[0],listed(auction)),(1,1))

    # Step 1.
    rows,outs=sell(seller,auction,500,1,buyer,buyer_name)
    mail,reply_subject,reply_date,result=outs
    check("SellItem Result, MailSubject",(result,reply_subject),(0,subject))
    check("SellItem row count and columns 1-7",(len(rows),[tuple(rows[0][:7])] if rows else []),
          (1,[(instance_a,product,50,37,11,22,33)]))
    check("SellItem row column 8 is a date",isinstance(rows[0][7],datetime) and isinstance(reply_date,datetime),True)
    check("auction reserved: State, BuyerID, SellerMailIDX",auction_row(auction),(4,buyer,mail))
    check("reserved auction is not listed",listed(auction),0)
    check("proceeds mail is hidden",mail_row(mail),(3,seller,buyer,buyer_name,102,15,subject,ITEM_NAME,500,0))
    check("hidden mail is not in GetMailList",
          sql.execute("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE MailIDX=? AND MailState IN(1,2)",mail).fetchval(),0)
    # The same call again repeats the answer and creates nothing.
    again_rows,again=sell(seller,auction,500,1,buyer,buyer_name)
    check("SellItem repeated: rows and outputs equal",(again_rows==rows,tuple(again[:2])+(again[3],)),
          (True,(mail,subject,0)))
    check("SellItem repeated: no second mail",
          sql.execute("""
              SELECT COUNT(*) FROM dbo.RC627_Mail WHERE MailIDX>=? AND CharacterID=? AND FromCharacterID=?
          """,mail,seller,buyer).fetchval(),1)
    # Another buyer is refused while the reservation is fresh and takes over once it is stale.
    rows_other,outs_other=sell(seller,auction,500,1,other,other_name)
    check("SellItem second buyer while reserved: rows, Result",(rows_other,outs_other[3]),([],3))
    sql.execute("UPDATE dbo.RC627_Mail SET ReceiveDate=DATEADD(minute,-11,ReceiveDate) WHERE MailIDX=?",mail)
    rows_other,outs_other=sell(seller,auction,500,1,other,other_name)
    other_mail=outs_other[0]
    check("SellItem second buyer after ten minutes: Result, new mail",(outs_other[3],other_mail>mail),(0,True))
    check("stale reservation was retired",(auction_row(auction),mail_row(mail)[0]),((4,other,other_mail),0))
    check("old buyer cannot buy a reservation it lost",
          buy(buyer,dest,cell_a,auction,seller,seller_name,500,1,mail,reply_subject,rows)[1:],(1,))
    check("old buyer's cancel leaves the new reservation alone",
          (finish(CANCEL,seller,auction,1,buyer,mail),auction_row(auction)),(0,(4,other,other_mail)))
    check("new buyer cancels: back to listed",
          (finish(CANCEL,seller,auction,1,other,other_mail),auction_row(auction),listed(auction)),
          (0,(1,None,None),1))

    # Step 2 failures, each followed by the cancel step.
    rows,outs=sell(seller,auction,500,1,buyer,buyer_name)
    mail=outs[0]
    check("re-reserved for the buyer with a new mail",(outs[3],auction_row(auction)),(0,(4,buyer,mail)))
    now=money(buyer)
    check("BuyItem into a cell beyond the inventory: RetMoney, Result",
          buy(buyer,dest,capacity,auction,seller,seller_name,500,1,mail,outs[1],rows),(now,1))
    check("nothing delivered, still reserved",(delivered(buyer,dest,capacity),auction_row(auction)),
          ([],(4,buyer,mail)))
    set_money(buyer,499)
    check("BuyItem without enough money: RetMoney, Result",
          buy(buyer,dest,cell_a,auction,seller,seller_name,500,1,mail,outs[1],rows),(499,3))
    set_money(buyer,now)
    check("CancelSellStep: Result, State, mail",(finish(CANCEL,seller,auction,1,buyer,mail),auction_row(auction),
                                                  mail_row(mail)[0]),(0,(1,None,None),0))
    check("CancelSellStep repeated: Result, State",(finish(CANCEL,seller,auction,1,buyer,mail),auction_row(auction)),
          (0,(1,None,None)))
    check("cancelled step leaves the auction listed",listed(auction),1)

    # Steps 1 to 3 on the good path.
    rows,outs=sell(seller,auction,500,1,buyer,buyer_name)
    mail,reply_subject=outs[0],outs[1]
    check("third reservation: Result",outs[3],0)
    check("BuyItem: RetMoney, Result",buy(buyer,dest,cell_a,auction,seller,seller_name,500,1,mail,reply_subject,rows),
          (now-500,0))
    check("delivered row equals the escrowed item",
          [row[:7] for row in delivered(buyer,dest,cell_a)],[(instance_a,product,50,37,11,22,33)])
    check("State 5 after BuyItem",(auction_row(auction),listed(auction)),((5,buyer,mail),0))
    check("BuyItem repeated: same RetMoney, Result 0, one item, no second charge",
          (buy(buyer,dest,cell_a,auction,seller,seller_name,500,1,mail,reply_subject,rows),
           len(delivered(buyer,dest,cell_a)),money(buyer)),((now-500,0),1,now-500))
    check("CancelSellStep after delivery is refused",(finish(CANCEL,seller,auction,1,buyer,mail),auction_row(auction)[0]),
          (1,5))
    check("SellItem on a delivered auction: Result",sell(seller,auction,500,1,buyer,buyer_name)[1][3],3)
    check("AuctionComplete with a foreign mail is refused",
          (finish(COMPLETE,seller,auction,buyer,mail+1000),auction_row(auction)[0],mail_row(mail)[0]),(1,5,3))
    check("AuctionComplete: Result, State, mail visible",
          (finish(COMPLETE,seller,auction,buyer,mail),auction_row(auction),mail_row(mail)[0]),(0,(2,buyer,mail),2))
    check("AuctionComplete repeated: Result",(finish(COMPLETE,seller,auction,buyer,mail),auction_row(auction)[0]),(0,2))
    check("SellItem on a completed auction: Result",sell(seller,auction,500,1,buyer,buyer_name)[1][3],3)
    check("BuyAuctionItem on a completed auction: Result",
          tuple(sql.execute(SINGLE,seller,auction,buyer,dest,cell_b,ITEM_NAME).fetchone()),(now-500,1))

    # The proceeds reach the seller exactly once.
    held=money(seller)
    check("proceeds claim",tuple(sql.execute(RECEIVE,seller,mail).fetchone()),(held+500,0))
    check("proceeds claim repeated",sql.execute(RECEIVE,seller,mail).fetchone()[1],1)

    # The three steps and BuyAuctionItem end in the same state.
    result_item=delivered(buyer,dest,cell_a)[0]
    expected_item=reference_item[0]
    check("same delivered attributes as BuyAuctionItem",
          (result_item[1:],result_item[0]==instance_a,expected_item[0]==instance_b),(expected_item[1:],True,True))
    check("same auction and mail end state as BuyAuctionItem",
          (auction_row(auction)[:2],mail_row(mail)),(reference_auction[:2],reference_mail))
    return {"steps_checked":len(trace),"three_step_equals_single_step":True,"steps_are_repeatable":True,
            "stale_reservation_takeover":True,"return_value_is_zero":True,
            "client_auction_purchase":"untested","multi_shard_auction_steps":"single_shard_only","trace":trace}


def main():
    upgrade=installed_hash("SetAuctionItem")==PRIOR_SET_AUCTION_ITEM
    original=installer.BASELINE
    with tempfile.TemporaryDirectory() as folder:
        if upgrade:
            audit=json.loads(original.read_bytes())
            entry=next(row for row in audit["procedures"] if row["procedure"]=="SetAuctionItem")
            entry["installed"].append({"db":"GameDB00","definition_sha256":PRIOR_SET_AUCTION_ITEM})
            patched=Path(folder)/"procedure-audit.json"
            patched.write_text(json.dumps(audit),encoding="utf-8")
            installer.BASELINE=patched
        def escrow():
            text=(installer.RUN/"auction-escrow627.sql").read_text(encoding="utf-8-sig")
            return text.replace("CREATE PROCEDURE dbo.SetAuctionItem","ALTER PROCEDURE dbo.SetAuctionItem",1) if upgrade else text
        try:
            installer.install(escrow,"GameDB00",verify_escrow,"auction-escrow.json")
        finally:
            installer.BASELINE=original
    installer.install("auction-settlement627.sql","GameDB00",verify_settlement,"auction-settlement.json")


if __name__=="__main__":
    main()
