"""Install and exercise native log writers and readers through the server SQL accounts."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify_crash(cursor):
    if cursor.execute("SELECT COUNT(*) FROM dbo.AddCrashDumpLog").fetchval()!=0:
        raise RuntimeError("The original numeric crash log requires a separate migration")
    address=-207001
    version=2147483627
    record="""
        DECLARE @id int;
        EXEC dbo.AddCrashDump ?,12579,?,?,@id OUTPUT;
        SELECT @id;
    """
    first=cursor.execute(record,version,address,"접속 오류 시험").fetchval()
    duplicate=cursor.execute(record,version,address,"다른 오류 상세").fetchval()
    earlier=cursor.execute(record,version-1,address,"이전 버전 시험").fetchval()
    if min(first,duplicate,earlier)<1 or len({first,duplicate,earlier})!=3:
        raise RuntimeError("Crash report did not return an independent native identifier")
    cursor.execute("EXEC dbo.SetCrashDump ?,?",first,"한글 오류 설명")
    rows=list(cursor.execute("EXEC dbo.GetCrashDump"))
    row=next(r for r in rows if r[0]==version and r[1]==address)
    if tuple(row[:4])!=(version,address,"한글 오류 설명",2) or row[4]>row[5]:
        raise RuntimeError("Crash report group fields, ordering or Korean text failed")
    if any(r[0]==version-1 for r in rows):
        raise RuntimeError("Report contains rows from multiple versions")
    return {"report_index_and_detail":True,"native_grouped_count_and_dates":True,
            "unicode_message":True,"client_crash_reporting":"untested"}


def verify_thanks(cursor):
    helper,beginner=12579,12585
    for target,points in [(beginner,1),(beginner,73),(helper,1),(-1,1)]:
        cursor.execute("EXEC dbo.SetThanksPoint ?,45,?,2,?,1",helper,target,points)
    rows=list(map(tuple,cursor.execute("""
        SELECT CharacterID,CharacterLevel,BeginnerCharacterID,BeginnerCharacterLevel,Point,PointType
        FROM dbo.RC627_ThanksPoint WHERE CharacterID=? ORDER BY ThanksPointIDX DESC
    """,helper)))
    expected=[(helper,45,beginner,2,73,1),(helper,45,beginner,2,1,1)]
    if rows[:2]!=expected or any(row[2] in (-1,helper) for row in rows):
        raise RuntimeError("Beginner help history did not preserve the sender and receiver")
    return {"beginner_and_helper_levels":True,"point_amount_and_type":True,
            "self_and_unknown_character_denied":True,"client_beginner_reward":"untested"}


def verify_free_log(cursor):
    who,stock=12579,2147483627
    check="""
        DECLARE @status tinyint,@day datetime=CONVERT(date,GETDATE());
        DECLARE @from smalldatetime=DATEADD(day,?,@day),@to smalldatetime;
        SET @to=DATEADD(minute,1439,@from);
        EXEC dbo.ChkExistFreeItem ?,?,@from,@to,@status OUTPUT;
        SELECT @status;
    """
    write="""
        DECLARE @id int;
        EXEC dbo.AddFreeItemLog ?,?,@id OUTPUT;
        SELECT @id;
    """
    if cursor.execute(check,0,who,stock).fetchval()!=0:
        raise RuntimeError("Fresh free item appeared already registered")
    row=cursor.execute(write,who,stock).fetchval()
    if row<1 or cursor.execute(write,who,stock).fetchval()!=row:
        raise RuntimeError("Free item daily log did not produce one durable identity")
    results=[cursor.execute(check,offset,character,stock).fetchval()
             for offset,character in [(0,who),(-1,who),(1,who),(0,12585)]]
    if results!=[1,0,0,0]:
        raise RuntimeError("Free item daily periods or character scopes are incorrect")
    return {"daily_readback":True,"duplicate_log_is_idempotent":True,
            "date_and_character_scopes":True,"client_free_stock_grant":"untested"}


def verify_extreme(cursor):
    schedule=2147483627
    check="""
        DECLARE @status tinyint;
        EXEC dbo.ChkExistExtreme ?,?,?,@status OUTPUT;
        SELECT @status;
    """
    add="""
        DECLARE @id int,@status tinyint;
        EXEC dbo.AddExtreme ?,23,'20370518 15:20','20370518 15:40',3,@id OUTPUT,@status OUTPUT;
        SELECT @id,@status;
    """
    if cursor.execute(check,schedule,23,"20370518").fetchval()!=0:
        raise RuntimeError("A fresh Extreme race schedule appeared already completed")
    race,status=cursor.execute(add,schedule).fetchone()
    if race<1 or status!=0 or tuple(cursor.execute(add,schedule).fetchone())!=(race,0):
        raise RuntimeError("Extreme race daily identifier did not survive a repeat submission")
    completed=[cursor.execute(check,schedule,channel,day).fetchval() for channel,day in
               [(23,"20370518"),(23,"20370519"),(24,"20370518")]]
    if completed!=[1,0,0]:
        raise RuntimeError("Extreme schedule completion is scoped to the wrong day or channel")
    report="""
        DECLARE @status tinyint;
        EXEC dbo.AddExtremeLog ?,12579,?,?,87530,45,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(report,race,round,rank).fetchval() for round,rank in
        [(1,1),(1,1),(1,2),(2,1)]]!=[0,0,1,0]:
        raise RuntimeError("Extreme round replay unexpectedly changed a finished rank")
    rows=list(map(tuple,cursor.execute("""
        SELECT CharacterID,RoundID,Rank,FinishTime,CharacterLevel
        FROM dbo.RC627_ExtremeRaceResult WHERE ExtremeIDX=? ORDER BY RoundID
    """,race)))
    if rows!=[(12579,1,1,87530,45),(12579,2,1,87530,45)]:
        raise RuntimeError("Extreme result details failed to round-trip")
    return {"schedule_day_and_channel":True,"result_per_round":True,"replay_is_idempotent":True,
            "client_extreme_completion":"untested"}


if __name__=="__main__":
    installer.install("crash-reports627.sql","GameStat",verify_crash,"crash-reports.json")
    installer.install("thanks-points627.sql","GameDB00",verify_thanks,"thanks-points.json")
    installer.install("free-item-log627.sql","GlobalAccount",verify_free_log,"free-item-log.json")
    installer.install("extreme-race627.sql","GlobalAccount",verify_extreme,"extreme-race.json")
