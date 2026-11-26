"""Verify the AuctionAgent's Motor Show persistence and SQL bind orders."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify(sql):
    owner,voter=12579,12585
    title="627 자동차 전시회 검증"
    name,car=sql.execute("""
        SELECT C.CharacterName,V.CarID FROM GameDB00.dbo.RC_CharacterInfo C
        JOIN GameDB00.dbo.RC_CarInfo V ON V.CarIDX=C.LastUseCarIDX AND V.CharacterID=C.CharacterID
        WHERE C.CharacterID=?
    """,owner).fetchone()
    voter_account=sql.execute("SELECT AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?",voter).fetchval()
    schedule,res=sql.execute("""
        DECLARE @schedule int,@result tinyint,@from smalldatetime=DATEADD(minute,-5,GETDATE()),
                @to smalldatetime=DATEADD(minute,20,GETDATE());
        EXEC dbo.AddMotorShowSchedule ?,0,20,15274,5,9,@from,@to,@result OUTPUT,@schedule OUTPUT;
        SELECT @schedule,@result;
    """,title).fetchone()
    lines=list(sql.execute("EXEC dbo.GetMotorShowScheduleList"))
    entry=next(row for row in lines if row[0]==schedule)
    if res!=0 or tuple(entry[1:7])!=(title,0,20,15274,5,9) or entry[8]<=entry[7]:
        raise RuntimeError("Motor Show schedule tuple or dates did not round-trip")
    sql.execute("UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterMoney=200 WHERE CharacterID=?",owner)

    def reward(kind,item):
        return sql.execute("""
            DECLARE @result tinyint;
            EXEC dbo.AddMotorShowReward ?,?,?,@result OUTPUT;
            SELECT @result;
        """,schedule,kind,item).fetchval()
    if [reward(kind,item) for kind,item in [(1,15274),(2,15275),(1,15274),(0,15274)]]!=[0,0,0,1]:
        raise RuntimeError("Motor Show reward configuration permits missing ranks or duplicates")
    if list(map(tuple,sql.execute("EXEC dbo.GetMotorShowRewardList ?",schedule)))!=[(1,15274),(2,15275)]:
        raise RuntimeError("Rank reward slots did not round-trip")
    add="""
        DECLARE @status tinyint,@id int,@rain int,@pot int,@date smalldatetime;
        EXEC dbo.AddMotorShow ?,?,?,45,1,?,?,?,-20,9,@status OUTPUT,@id OUTPUT,@rain OUTPUT,@pot OUTPUT,@date OUTPUT;
        SELECT @id,@status,@rain,@pot,@date;
    """
    subject,appearance="한글 전시 차량","color=0,1,2"
    show,status,balance,pot,date=sql.execute(add,schedule,owner,name,car,subject,appearance).fetchone()
    duplicate=tuple(sql.execute(add,schedule,owner,name,car,subject,appearance).fetchone())
    if show<=0 or (status,balance,pot)!=(0,180,9) or duplicate[:4]!=(0,1,0,0):
        raise RuntimeError("Motor Show entry did not register and charge once")
    read=sql.execute("EXEC dbo.GetMotorShow ?",schedule).fetchone()
    if tuple(read[:8])!=(show,owner,name,45,1,car,subject,appearance) or read[8]!=date:
        raise RuntimeError("Native Motor Show list order or owner label failed")
    rename="변경된 전시 차량"
    edited="color=3,2,1"
    edit="""
        DECLARE @status tinyint,@rain int,@pot int,@date smalldatetime;
        EXEC dbo.SetMotorShow ?,?,?,?, ?,?,-10,4,@status OUTPUT,@rain OUTPUT,@pot OUTPUT,@date OUTPUT;
        SELECT @status,@rain,@pot;
    """
    results=[tuple(sql.execute(edit,show,schedule,who,car,rename,edited).fetchone()) for who in (voter,owner)]
    if results!=[(1,0,0),(0,170,13)] or sql.execute("EXEC dbo.GetMotorShowDetail ?",show).fetchval()!=edited:
        raise RuntimeError("Vehicle detail revision did not validate ownership, fees or prize pot")

    vote="""
        DECLARE @rec int,@obj int,@result tinyint;
        EXEC dbo.AddMotorShowRecommendLog ?,?,?,?,?,?,1,@rec OUTPUT,@obj OUTPUT,@result OUTPUT;
        SELECT @rec,@obj,@result;
    """
    changes=[tuple(sql.execute(vote,schedule,show,voter_account,voter,47,check).fetchone()) for check in (1,0,0)]
    if changes!=[(0,0,2),(1,0,0),(0,0,1)]:
        raise RuntimeError("Motor Show vote replay or vote counter failed")
    if sql.execute("""
        DECLARE @result tinyint,@day smalldatetime=CONVERT(date,GETDATE());
        EXEC dbo.GetMotorShowRecommendLog ?,?,@day,@result OUTPUT;
        SELECT @result;
    """,voter_account,schedule).fetchval()!=1:
        raise RuntimeError("The native daily vote checker did not see the vote")
    history=list(sql.execute("EXEC dbo.GetMotorShowCharacterLog ?",owner))
    recent=next(row for row in history if row[0]==schedule)
    if tuple(recent[:7])!=(schedule,show,name,45,1,car,rename) or tuple(recent[-2:])!=(1,0):
        raise RuntimeError("Character exhibition history did not retain scores or appearance title")
    rank="""
        DECLARE @result tinyint;
        EXEC dbo.AddMotorShowRankLog ?,?,?,@result OUTPUT;
        SELECT @result;
    """
    if [sql.execute(rank,schedule,show,position).fetchval() for position in (1,1,2)]!=[0,0,1]:
        raise RuntimeError("Motor Show rank could be written twice")
    final=sql.execute("EXEC dbo.GetMotorShowRankLog ?",schedule).fetchone()
    if tuple(final[:8])!=(show,owner,name,45,1,car,1,rename) or tuple(final[-2:])!=(1,0):
        raise RuntimeError("Rank row did not round-trip through the exact native shape")
    return {"schedule_and_rewards":True,"entry_and_revision_fees_and_prize_pot":True,
            "unicode_racer_and_vehicle_details":True,"daily_vote_and_rank_history":True,
            "client_motor_show_and_final_reward":"untested",
            "re_tools_evidence":"ev_004b45bbad233f6939431194238ab0f609ab1c936e9ccc644142cd3436ac753a"}


if __name__=="__main__":
    installer.install("motor-show627.sql","GameEvent",verify,"motor-show.json")
