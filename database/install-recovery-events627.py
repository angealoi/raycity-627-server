"""Test local account-event and guild accounting contracts against the copied DB."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify_events(cursor):
    account, other, event = -627011, -627012, -627013
    query = """
        DECLARE @current int,@day int,@last smalldatetime,@login smalldatetime;
        EXEC dbo.GetAccountDiceInfo ?,@current OUTPUT,@day OUTPUT,@last OUTPUT,@login OUTPUT;
        SELECT @current,@day,@last,@login;
    """
    absent = cursor.execute(query,account).fetchone()
    if tuple(absent[:2])!=(0,0) or any(d.year!=1900 for d in absent[2:]):
        raise RuntimeError("Missing account dice should yield valid zero and native date values")
    for source,amount,date in [(121,1,"20370618"),(122,1,"20370618"),(101,3,"20370618"),
                               (102,1,"20370619"),(102,1,"20370619"),(121,1,"20370619")]:
        cursor.execute("EXEC dbo.AddDiceCount ?,?,?,?",account,source,amount,date)
    result=cursor.execute(query,account).fetchone()
    if tuple(result[:2])!=(6,2) or any(d.strftime("%Y%m%d")!="20370619" for d in result[2:]):
        raise RuntimeError("Dice acquisition counts and daily reset failed")
    cursor.execute("EXEC dbo.SetDiceState ?,?",account,"1,2,3")
    if tuple(cursor.execute("EXEC dbo.NW_GetDiceState ?",account).fetchone())!=(1,"1,2,3"):
        raise RuntimeError("Stored dice state or one-time gift flag failed")
    if cursor.execute("SELECT COUNT(*) FROM dbo.Rc_LoginEvent").fetchval()!=0:
        raise RuntimeError("Legacy login event rows require mapping before the activation route changes")
    cursor.execute("""
        INSERT dbo.RC627_LoginEvent(LoginEventIDX,EventType,EventMessage,StartsAt,EndsAt,AccountCutoff)
        VALUES(?,1,?,'20370618','20370620','20370617')
    """,event,"로그인 보상 시험")
    cursor.execute("INSERT dbo.RC627_LoginEventStock(LoginEventIDX,StockID) VALUES(?,3501),(?,3502)",event,event)
    award = tuple(row[0] for row in cursor.execute("EXEC dbo.GetLoginEventItem ?",event))
    active = next(row for row in cursor.execute("EXEC dbo.GetLoginEvent") if row[0]==event)
    if award!=(3501,3502) or tuple(active[1:3])!=(1,"로그인 보상 시험"):
        raise RuntimeError("Login event definition or stock list did not round-trip")
    claim = """
        DECLARE @status tinyint;
        EXEC dbo.ChkExistsLoginEventLog ?,?,@status OUTPUT;
        SELECT @status;
    """
    if cursor.execute(claim,account,event).fetchval()!=0:
        raise RuntimeError("A new login event unexpectedly appeared claimed")
    for character in (12579,12585):
        cursor.execute("EXEC dbo.AddLoginEventLog ?,?,?",event,account,character)
    if cursor.execute(claim,account,event).fetchval()!=1 or cursor.execute(claim,other,event).fetchval()!=0:
        raise RuntimeError("Login event claim should follow the account")
    if cursor.execute("""
        SELECT CharacterID FROM dbo.RC627_LoginEventClaim WHERE LoginEventIDX=? AND AccountID=?
    """,event,account).fetchval()!=12579:
        raise RuntimeError("A repeated claim changed the racer")
    return {"dice_state_daily_and_one_time_awards":True,
            "login_event_stock_and_claims":True,"client_login_gift_delivery":"untested"}


def verify_guild(cursor):
    guild,lifetime,current=cursor.execute("""
        SELECT TOP(1) GuildIDX,ISNULL(AccumulateGP,0),ISNULL(CurrentGP,0)
        FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX IS NOT NULL ORDER BY GuildIDX
    """).fetchone()
    award = """
        DECLARE @lifetime int,@balance int,@status tinyint;
        EXEC dbo.SetGuildPoint ?,12579,15,?,@lifetime OUTPUT,@balance OUTPUT,@status OUTPUT;
        SELECT @lifetime,@balance,@status;
    """
    granted=cursor.execute(award,guild,21).fetchone()
    spent=cursor.execute(award,guild,-13).fetchone()
    denied=cursor.execute(award,guild,-current-9).fetchone()
    if tuple(granted)!=(lifetime+21,current+21,0) or tuple(spent)!=(lifetime+21,current+8,0) or denied[-1]!=1:
        raise RuntimeError("Guild points changed their lifetime total or allowed an overdraft")
    cursor.execute("EXEC dbo.SetZoneInfo 249,?",guild)
    result=cursor.execute("""
        DECLARE @guild int;
        EXEC dbo.GetZoneInfo 249,@guild OUTPUT;
        SELECT @guild;
    """).fetchval()
    if result!=guild:
        raise RuntimeError("The 590 zone reader did not return the newly assigned owner")
    cursor.execute("EXEC dbo.SetZoneInfo 249,0")
    if cursor.execute("SELECT ZoneMasterGuildIDX FROM GameDB00.dbo.ZoneInfo WHERE ZoneID=249").fetchval()!=0:
        raise RuntimeError("Zone ownership reset did not persist")
    return {"guild_gp_credit_debit_no_overdraft":True,"zone_owner_reused_590_table":True}



def verify_zone_applications(cursor):
    guild,lifetime=cursor.execute("""
        SELECT TOP(1) GuildIDX,AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table
        WHERE GuildIDX IS NOT NULL ORDER BY GuildIDX
    """).fetchone()
    cursor.execute("UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=100 WHERE GuildIDX=?",guild)
    schedule=cursor.execute("""
        DECLARE @schedule int;
        EXEC dbo.SetZoneTournamentSchedule 2,3,'20380518 13:00','20380518 13:10',24,8,
            500,200,15,480,6,8,4,1,@schedule OUTPUT;
        SELECT @schedule;
    """).fetchval()
    apply="""
        DECLARE @status tinyint;
        EXEC dbo.SetZoneTournamentApply ?,?,?,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(apply,guild,schedule,gp).fetchval() for gp in (110,35,35)]!=[1,0,2]:
        raise RuntimeError("Tournament application accepted an overdraft or a duplicate")
    def gp():
        return tuple(cursor.execute("""
            SELECT CurrentGP,AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
        """,guild).fetchone())
    if gp()!=(65,lifetime):
        raise RuntimeError("Application should reserve current GP only")
    by_schedule=list(map(tuple,cursor.execute("EXEC dbo.GetZoneTournamentApplyList ?",schedule)))
    by_guild=list(map(tuple,cursor.execute("EXEC dbo.GetZoneTournamentApplyGuild ?,1",guild)))
    if by_schedule!=[(guild,35)] or (schedule,35) not in by_guild:
        raise RuntimeError("Tournament application read shapes didn't match the native rank and refund readers")
    for _ in range(2):
        cursor.execute("EXEC dbo.SetZoneTournamentApplyDropout ?,?",guild,schedule)
    if gp()!=(100,lifetime):
        raise RuntimeError("Dropping an application should refund once")
    if cursor.execute(apply,guild,schedule,40).fetchval()!=0:
        raise RuntimeError("Inactive tournament application could not be replaced")
    cursor.execute("EXEC dbo.SetZoneTournamentApplyConfirm ?,?",guild,schedule)
    cursor.execute("EXEC dbo.SetZoneTournamentApplyDropout ?,?",guild,schedule)
    if gp()!=(60,lifetime) or cursor.execute("EXEC dbo.GetZoneTournamentApplyList ?",schedule).fetchone() is not None:
        raise RuntimeError("A confirmed tournament bid was returned or remained pending")
    return {"application_debit_no_overdraft":True,"rank_and_guild_lookup":True,
            "dropout_returns_gp_once":True,"confirmation_retains_bid":True}


def verify_guild_recruiting(cursor):
    guild,name,lifetime,level,count=cursor.execute("""
        SELECT TOP(1) GuildIDX,GuildName,AccumulateGP,ISNULL(GuildLevel,0),ISNULL(CurGuildMember,0)
        FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX IS NOT NULL ORDER BY GuildIDX
    """).fetchone()
    cursor.execute("UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=99 WHERE GuildIDX=?",guild)
    message="함께 달릴 길드원을 모집합니다"
    add="""
        DECLARE @id int,@status tinyint;
        EXEC dbo.AddGuildJoinPR ?,?,100,@id OUTPUT,@status OUTPUT;
        SELECT @id,@status;
    """
    if tuple(cursor.execute(add,guild,message).fetchone())!=(0,2):
        raise RuntimeError("Guild recruitment allowed an overdraft")
    cursor.execute("UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=150 WHERE GuildIDX=?",guild)
    index,status=cursor.execute(add,guild,message).fetchone()
    if index<1 or status!=0 or tuple(cursor.execute(add,guild,message).fetchone())!=(0,1):
        raise RuntimeError("Guild recruitment did not create exactly one active listing")
    totals=cursor.execute("""
        SELECT CurrentGP,AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
    """,guild).fetchone()
    if tuple(totals)!=(50,lifetime):
        raise RuntimeError("Guild recruitment should only debit current GP once")
    view=next(row for row in cursor.execute("EXEC dbo.GetGuildJoinPR") if row[0]==index)
    if tuple(view[1:7])!=(guild,name,level,count,message,180) or view[-1] is None:
        raise RuntimeError("Guild recruitment does not match the native row")
    tick="""
        DECLARE @status tinyint,@remaining tinyint;
        EXEC dbo.SetGuildJoinPR ?,?,?,@status OUTPUT,@remaining OUTPUT;
        SELECT @status,@remaining;
    """
    if [tuple(cursor.execute(tick,index,member,amount).fetchone()) for member,amount in
        [(guild+1,20),(guild,30),(guild,150),(guild,1)]]!=[(1,0),(0,150),(0,0),(1,0)]:
        raise RuntimeError("Recruitment countdown or guild ownership failed")
    if any(row[0]==index for row in cursor.execute("EXEC dbo.GetGuildJoinPR")):
        raise RuntimeError("Expired recruitment returned to the client roster")
    return {"unicode_recruitment_list":True,"single_gp_debit":True,"native_duration_and_expiry":True,
            "client_guild_recruitment":"untested"}


def verify_guild_logo(cursor):
    guild,name,character=cursor.execute("""
        SELECT TOP(1) G.GuildIDX,G.GuildName,M.CharacterID
        FROM GameDB00.dbo.IDX_GuildInfo_Table AS G
        JOIN GameDB00.dbo.IDX_GuildGroupList_Table AS M ON M.GuildIDX=G.GuildIDX
        WHERE G.GuildName IS NOT NULL AND M.CharacterID>0 ORDER BY G.GuildIDX,M.CharacterID
    """).fetchone()
    logo=bytes(range(250))*16
    name_kr="길드로고시험"
    submit="""
        DECLARE @status tinyint;
        EXEC dbo.SetGuildLogo ?,?,?,?,?,@status OUTPUT;
        SELECT @status;
    """
    statuses=[cursor.execute(submit,guild,name,logo,member,name_kr).fetchval()
              for member in (-1,character,character)]
    if statuses!=[1,0,2]:
        raise RuntimeError("Logo submission failed to check membership or a pending application")
    review=next(row for row in cursor.execute("EXEC dbo.GM_GetGuildLogo 1,'19000101','19000101',?",name)
                if row[1]==guild and row[3]==character and row[4]==name_kr)
    read="""
        DECLARE @logo binary(4000),@status tinyint;
        EXEC dbo.GetGuildLogo ?,@logo OUTPUT,@status OUTPUT;
        SELECT @logo,@status;
    """
    pending=cursor.execute(read,guild).fetchone()
    if pending[-1]!=1:
        raise RuntimeError("Pending guild logo was publicly visible")
    cursor.execute("EXEC dbo.GM_SetGuildLogo ?,1,12579",review[0])
    approved=cursor.execute(read,guild).fetchone()
    if tuple(approved)!=(logo,0):
        raise RuntimeError("Logo bytes did not round-trip through approval")
    if cursor.execute(submit,guild,name,logo[::-1],character,name_kr).fetchval()!=0:
        raise RuntimeError("An approved logo prevented a new submission")
    next_logo=next(row[0] for row in cursor.execute("EXEC dbo.GM_GetGuildLogo 1,'19000101','19000101',?",name)
                   if row[1]==guild)
    cursor.execute("EXEC dbo.GM_SetGuildLogo ?,2,12579",next_logo)
    if tuple(cursor.execute(read,guild).fetchone())!=(logo,0):
        raise RuntimeError("Rejecting a replacement removed the current logo")
    return {"binary_4000_round_trip":True,"korean_moderation_names":True,
            "pending_submission_and_public_approval":True,"rejection_preserves_current_logo":True,
            "client_guild_logo":"untested"}


if __name__=="__main__":
    installer.install("account-events627.sql","GameEvent",verify_events,"account-events.json")
    installer.install("guild-points-zone627.sql","GlobalAccount",verify_guild,"guild-points-zone.json")
    installer.install("zone-tournament-applications627.sql","GlobalAccount",verify_zone_applications,"zone-tournament-applications.json")
    installer.install("guild-recruiting627.sql","GlobalAccount",verify_guild_recruiting,"guild-recruiting.json")
    installer.install("guild-logo627.sql","GlobalAccount",verify_guild_logo,"guild-logo.json")
