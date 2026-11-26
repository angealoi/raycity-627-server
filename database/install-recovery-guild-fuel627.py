"""Validate the shared 590 guild fuel table and RaceAgent GP reservations."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def guild_member(cursor):
    return tuple(cursor.execute("""
        SELECT TOP(1) G.GuildIDX,M.GuildGroupIDX,M.CharacterID
        FROM GameDB00.dbo.IDX_GuildInfo_Table G
        JOIN GameDB00.dbo.IDX_GuildGroupList_Table M ON M.GuildIDX=G.GuildIDX
        WHERE G.GuildIDX>0 AND M.GuildGroupIDX>0 AND M.CharacterID>0
        ORDER BY G.GuildIDX,M.GuildGroupIDX
    """).fetchone())


def verify_guild_fuel(cursor):
    guild,_,_=guild_member(cursor)
    add="""
        DECLARE @status tinyint;
        EXEC dbo.AddGuildOilSkill ?,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(add,who).fetchval() for who in (-1,guild,guild)]!=[1,0,0]:
        raise RuntimeError("Guild fuel initialization was invalid or not idempotent")
    status=cursor.execute("""
        DECLARE @status tinyint;
        EXEC dbo.SetGuildOilSkill ?,114,2,3,4,5,6,7,8,9,10,11,@status OUTPUT;
        IF @status=0 EXEC dbo.SetGuildOilPrice ?,180,@status OUTPUT;
        IF @status=0 EXEC dbo.SetGuildOilSkillExpireDate ?,2,'20380518 15:42',@status OUTPUT;
        SELECT @status;
    """,guild,guild,guild).fetchval()
    if status!=0:
        raise RuntimeError("Guild fuel benefit, price or date failed to persist")
    tax="""
        DECLARE @balance int,@status tinyint;
        EXEC dbo.SetGuildOilTax ?,?,?,@balance OUTPUT,@status OUTPUT;
        SELECT @balance,@status;
    """
    changes=[tuple(cursor.execute(tax,guild,amount,source).fetchone()) for amount,source in
             [(-91,151),(32,152),(60,152),(-32,151)]]
    if changes!=[(91,0),(59,0),(0,1),(91,0)]:
        raise RuntimeError("Guild fuel tax signs, collection or rollback were incorrect")
    rows=list(cursor.execute("EXEC dbo.GetGuildOilSkill ?",guild))
    if len(rows)!=1 or tuple(rows[0][:13])!=(114,180,91,*range(2,12)):
        raise RuntimeError("The native 17-column guild fuel record was out of order")
    if rows[0][13].strftime("%Y%m%d %H:%M")!="20380518 15:42" or rows[0][14]!=2:
        raise RuntimeError("Guild fuel expiration or source did not round-trip")
    if cursor.execute("EXEC dbo.GetGuildOilSkill 91").fetchone() and guild!=91:
        raise RuntimeError("Guild fuel lookup matched a tax amount as a guild key")
    return {"existing_590_table_reused":True,"explicit_guild_key_and_tax":True,
            "skill_price_and_expiry_roundtrip":True,"tax_collection_and_compensation":True,
            "client_guild_fuel_benefits":"untested"}


def verify_car_fuel(cursor):
    racer=12579
    car=cursor.execute("SELECT LastUseCarIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?",racer).fetchval()
    for who,quantity in [(12585,5),(racer,16),(racer,0)]:
        cursor.execute("EXEC dbo.AddOilSkill ?,?,?,?,?,?,?,?,?,?,?,?",who,car,*((quantity,)*10))
        if who==12585 and cursor.execute("""
            SELECT COUNT(*) FROM dbo.RC627_CarFuelSkill WHERE CarIDX=? AND CharacterID=?
        """,car,who).fetchval():
            raise RuntimeError("Fuel skill entry was written against another racer's car")
        if who==racer:
            row=cursor.execute("""
                SELECT RedRPM,MaxRPM,Torque,Buo,Buji,ClearMind,MissionEXP,RP,Jewelry,GLPrayer
                FROM dbo.RC627_CarFuelSkill WHERE CarIDX=? AND CharacterID=?
            """,car,racer).fetchone()
            if tuple(row)!=(quantity,)*10:
                raise RuntimeError("Standard fuel did not replace the previous guild fuel state")
    return {"fuel_skill_values_replaced":True,"ordinary_fuel_clears_values":True,
            "car_ownership_scoped":True,"client_refuelling_effects":"untested"}


def verify_progression(cursor):
    guild,group,character=guild_member(cursor)
    current,lifetime,level,xp=cursor.execute("""
        SELECT CurrentGP,AccumulateGP,GuildLevel,GuildExp FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
    """,guild).fetchone()
    cursor.execute("""
        UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=100,GuildLevel=2,GuildExp=180 WHERE GuildIDX=?
    """,guild)
    hold="""
        DECLARE @id int,@balance int,@status tinyint;
        EXEC dbo.AddGuildPointDecreaseLog ?,?,141,@id OUTPUT,@balance OUTPUT,@status OUTPUT;
        SELECT @id,@balance,@status;
    """
    invalid=tuple(cursor.execute(hold,guild,-105).fetchone())
    row,balance,status=cursor.execute(hold,guild,-31).fetchone()
    if invalid!=(0,0,1) or row<1 or (balance,status)!=(69,0):
        raise RuntimeError("Tournament GP reservation could not reject an overdraft or debit the wallet")
    close="""
        DECLARE @status tinyint;
        EXEC dbo.DelGuildPointDecreaseLog ?,?,@status OUTPUT;
        SELECT @status;
    """
    if [cursor.execute(close,who,row).fetchval() for who in (-1,guild,guild)]!=[1,0,0]:
        raise RuntimeError("Tournament GP reservation could not be closed by its owning guild")
    after=cursor.execute("""
        SELECT CurrentGP,AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
    """,guild).fetchone()
    if tuple(after)!=(69,lifetime):
        raise RuntimeError("Closing a reservation incorrectly moved guild points")
    growth="""
        DECLARE @level smallint,@exp int;
        EXEC dbo.SetGuildLevelInfo ?,?,?,1,40,@level OUTPUT,@exp OUTPUT;
        SELECT @level,@exp;
    """
    if tuple(cursor.execute(growth,guild,group,character).fetchone())!=(3,220):
        raise RuntimeError("Guild level or experience delta did not persist")
    if tuple(cursor.execute(growth,guild,group+1,character).fetchone())!=(3,220):
        raise RuntimeError("Invalid guild group could grant guild experience")
    return {"reservation_debit_and_owner_close":True,"lifetime_points_preserved":True,
            "guild_level_and_exp_deltas":True,"client_tournament_or_guild_level":"untested"}


if __name__=="__main__":
    installer.install("guild-fuel627.sql","GlobalAccount",verify_guild_fuel,"guild-fuel.json")
    installer.install("player-fuel627.sql","GameDB00",verify_car_fuel,"player-fuel.json")
    installer.install("guild-progression627.sql","GlobalAccount",verify_progression,"guild-progression.json")
