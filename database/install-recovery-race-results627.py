"""Install field, item and guild race result persistence and quest item-rate reads."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
RACER=12579


def verify_race(cursor):
    car=cursor.execute("SELECT LastUseCarIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?",RACER).fetchval()
    wrong_car=cursor.execute("SELECT LastUseCarIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=12585").fetchval()
    cursor.execute("""
        UPDATE dbo.RC_CharacterInfo SET CurrentRP=101,AccumulatedRP=200,CharacterMoney=50 WHERE CharacterID=?
    """,RACER)
    cursor.execute("""
        UPDATE dbo.RC_CharacterState SET FieldSoloRaceWin=0,FieldSoloRaceLose=0,FieldSoloRaceRetire=0,
               FieldTeamRaceWin=0,FieldTeamRaceLose=0,ItemSoloRaceWin=0,ItemTeamRaceLose=0
        WHERE CharacterID=?
    """,RACER)
    field="""
        DECLARE @win int,@lose int,@retire int,@teamwin int,@teamlose int,@rain int,@rp int,@total int,@updated tinyint;
        EXEC dbo.SetFieldRaceResult ?,?,?,?,200,40,10,25,?,?,?,
             @win OUTPUT,@lose OUTPUT,@retire OUTPUT,@teamwin OUTPUT,@teamlose OUTPUT,@rain OUTPUT,
             @rp OUTPUT,@total OUTPUT,@updated OUTPUT;
        SELECT @win,@lose,@retire,@teamwin,@teamlose,@rain,@rp,@total,@updated;
    """
    def record(car_idx,race,mode,rank,time,result):
        return tuple(cursor.execute(field,RACER,car_idx,race,mode,rank,time,result).fetchone())
    solo=record(car,2147483610,1,1,51000,0)
    if solo!=(1,0,0,0,0,75,151,250,1) or record(car,2147483610,1,1,51000,0)!=solo:
        raise RuntimeError("Field solo reward or replay did not preserve native totals")
    if record(wrong_car,2147483611,2,1,60000,1)[-1]!=0:
        raise RuntimeError("Field race result accepted another racer's active car")
    if record(car,2147483611,2,2,60000,1)!=(1,0,0,1,0,100,201,300,1):
        raise RuntimeError("Team result incorrectly used solo finish rank")
    if record(car,2147483612,1,-1,-1,0)!=(1,0,1,1,0,100,201,300,1):
        raise RuntimeError("Field retirement counted a win or paid a reward")
    item="""
        DECLARE @rain int,@updated tinyint;
        EXEC dbo.SetItemRaceResult ?,45,?,2147483613,18,57,80,15,5,30,2,61000,2,@rain OUTPUT,@updated OUTPUT;
        SELECT @rain,@updated;
    """
    paid=tuple(cursor.execute(item,RACER,car).fetchone())
    if paid!=(130,1) or tuple(cursor.execute(item,RACER,car).fetchone())!=paid:
        raise RuntimeError("Item race did not pay the native amount once")
    state=cursor.execute("""
        SELECT S.ItemSoloRaceWin,S.ItemTeamRaceLose,C.CurrentRP,C.AccumulatedRP
        FROM dbo.RC_CharacterState S JOIN dbo.RC_CharacterInfo C ON C.CharacterID=S.CharacterID
        WHERE S.CharacterID=?
    """,RACER).fetchone()
    if tuple(state)!=(0,1,221,320):
        raise RuntimeError("Item race counts or RP did not persist through the matching character state")
    rows=list(map(tuple,cursor.execute("""
        SELECT ResultKind,RaceType,TrackID,GrantedRP,GrantedRain
        FROM dbo.RC627_RacerResult
        WHERE CharacterID=? AND RaceID BETWEEN 2147483610 AND 2147483613
        ORDER BY RaceID
    """,RACER)))
    if rows!=[(1,1,None,50,25),(1,2,None,50,25),(1,1,None,0,0),(2,18,57,20,30)]:
        raise RuntimeError("Field and item race journals disagree with character balances")
    return {"field_solo_team_retirement":True,"item_track_and_result":True,
            "native_balances_and_counters":True,"replay_without_double_reward":True,
            "client_field_or_item_match_completion":"untested"}


def verify_guild(cursor):
    guild=cursor.execute("""
        SELECT TOP(1) GuildIDX FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX>0 ORDER BY GuildIDX
    """).fetchval()
    prior=cursor.execute("SELECT ISNULL(MAX(ResultIDX),0) FROM dbo.RC627_GuildRaceResult").fetchval()
    for who,kind,result in [(guild,1,1),(guild,2,2),(guild,2,0),(-1,2,1),(guild,3,0)]:
        cursor.execute("EXEC dbo.SetGuildRaceResult ?,?,?",who,kind,result)
    rows=list(map(tuple,cursor.execute("""
        SELECT GuildIDX,RaceType,RaceResult FROM dbo.RC627_GuildRaceResult WHERE ResultIDX>? ORDER BY ResultIDX
    """,prior)))
    if rows!=[(guild,1,1),(guild,2,2),(guild,2,0)]:
        raise RuntimeError("Guild race result did not distinguish the native types or ignored an invalid guild")
    return {"guild_and_zone_modes_persisted":True,"three_result_values_preserved":True,
            "client_guild_race_completion":"untested"}


def verify_quest(cursor):
    quest=cursor.execute("SELECT TOP(1) Int1 FROM dbo.RC_GetQuestList WHERE Int1>0 ORDER BY Int1").fetchval()
    other=quest+1000000000
    cursor.execute("""
        INSERT dbo.RC627_QuestMissionItemRate VALUES(?,927001,15274,75),(?,927002,15275,100),(?,927001,15276,50)
    """,quest,quest,other)
    rows=list(map(tuple,cursor.execute("EXEC dbo.GetQuestMissionRewardItemRate ?",quest)))
    if rows!=[(927001,15274,75),(927002,15275,100)]:
        raise RuntimeError("Quest reward rate leaked rows or changed the native rate scale")
    if cursor.execute("EXEC dbo.GetQuestMissionRewardItemRate ?",other).fetchone():
        raise RuntimeError("Rates were returned for a quest without a game definition")
    return {"native_mission_item_smallint_rate":True,"quest_scope":True,
            "production_627_quest_rate_rows":"unavailable","client_reward_roll":"untested"}


if __name__=="__main__":
    installer.install("field-item-race627.sql","GameDB00",verify_race,"field-item-race.json")
    installer.install("guild-race-results627.sql","GlobalAccount",verify_guild,"guild-race-results.json")
    installer.install("quest-mission-item-rate627.sql","GameDefinition",verify_quest,"quest-mission-item-rate.json")
