"""Verify the MessengerAgent guild skill store and native GP improvement."""

from importlib import import_module

installer=import_module("install-recovered-procedures")
fuel=import_module("install-recovery-guild-fuel627")


def verify(sql):
    guild,_,character=fuel.guild_member(sql)
    lifetime=sql.execute("""
        SELECT AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
    """,guild).fetchval()
    sql.execute("UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=4500 WHERE GuildIDX=?",guild)
    learn="""
        DECLARE @status int;
        EXEC @status=dbo.AddGuildSkill ?,801,5,1;
        SELECT @status;
    """
    if sql.execute(learn,guild).fetchval()!=1:
        raise RuntimeError("Guild learned a skill below its native GP cost")
    sql.execute("UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP=6500 WHERE GuildIDX=?",guild)
    if [sql.execute(learn,guild).fetchval() for _ in range(2)]!=[0,1]:
        raise RuntimeError("Guild skill learning did not safely handle duplicate skill ownership")
    if list(map(tuple,sql.execute("EXEC dbo.GetGuildSkillList ?",guild)))!=[(801,1)]:
        raise RuntimeError("The learned guild skill was not visible in the native guild list")
    sql.execute("""
        DECLARE @life int,@balance int,@status tinyint;
        EXEC dbo.SetGuildPoint ?,?,120,-5000,@life OUTPUT,@balance OUTPUT,@status OUTPUT;
    """,guild,character)
    improve="""
        DECLARE @result tinyint,@balance int,@level smallint;
        EXEC dbo.SetGuildSkillImprove ?,801,2,1,?,@result OUTPUT,@balance OUTPUT,@level OUTPUT;
        SELECT @result,@balance,@level;
    """
    positions=[tuple(sql.execute(improve,guild,cost).fetchone()) for cost in (1501,125,225)]
    if positions!=[(1,0,0),(0,1375,2),(0,1150,3)]:
        raise RuntimeError("Skill improvement used the wrong level base or charged incorrectly")
    if list(map(tuple,sql.execute("EXEC dbo.GetSkillImproveList ?",guild)))!=[(801,2,3)]:
        raise RuntimeError("Guild skill improvement was confused with the character reader")
    balance=sql.execute("""
        SELECT CurrentGP,AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?
    """,guild).fetchone()
    if tuple(balance)!=(1150,lifetime):
        raise RuntimeError("Guild skill costs modified lifetime GP")
    bonus="""
        DECLARE @points int;
        EXEC dbo.GetBonusGuildSkillPoint ?,@points OUTPUT;
        SELECT @points;
    """
    if sql.execute(bonus,guild).fetchval()!=0:
        raise RuntimeError("A guild without an override was granted bonus points")
    sql.execute("INSERT dbo.RC627_GuildSkillBonus(GuildIDX,BonusPoint) VALUES(?,3)",guild)
    if sql.execute(bonus,guild).fetchval()!=3 or sql.execute(bonus,-1).fetchval()!=0:
        raise RuntimeError("The native guild skill bonus read did not scope the guild")
    return {"native_guild_skill_learning_and_single_debit":True,"bonus_lookup":True,
            "improvement_cost_and_default_level":True,"skill_group_reader":True,
            "client_guild_skill_effects":"untested"}


if __name__=="__main__":
    installer.install("guild-skills627.sql","GlobalAccount",verify,"guild-skills.json")
