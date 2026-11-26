"""Behavior checks of worklist-new627-c.sql."""
from wave3_common import call_named, need, scalar


def verify_global(cursor):
    cursor.execute("""INSERT GameDB00.dbo.IDX_GuildInfo_Table(GuildIDX,GuildName,GuildMessage,MaxGuildMember,CurGuildMember,RemainNextItemCount,GuildLevel,GuildExp,AccumulateGP,CurrentGP)
                      VALUES(-888,N'w3undo',N'',10,1,0,1,0,0,1000)""")
    cursor.execute("INSERT dbo.RC627_GuildSkill(GuildIDX,SkillID,SkillType,SkillLevel) VALUES(-888,801,5,1),(-888,802,5,1)")
    cursor.execute("INSERT dbo.RC627_GuildSkillImprove(GuildIDX,SkillID,ImproveType,ImproveLevel) VALUES(-888,801,1,2),(-888,802,1,1)")
    # improvement: level 2 -> 1, then 1 -> removed
    code, out, _ = call_named(cursor, "UndoGuildSkillImprove", GuildIDX=-888, SkillID=801, ImproveType=1, GuildPoint=100)
    need(code == 0 and out == {"Result": 0, "RetGuildPoint": 1100, "RetImproveLevel": 1}, f"improve undo {out}")
    code, out, _ = call_named(cursor, "UndoGuildSkillImprove", GuildIDX=-888, SkillID=801, ImproveType=1, GuildPoint=100)
    need(out == {"Result": 0, "RetGuildPoint": 1200, "RetImproveLevel": 0}, f"improve undo 2 {out}")
    code, out, _ = call_named(cursor, "UndoGuildSkillImprove", GuildIDX=-888, SkillID=801, ImproveType=1, GuildPoint=100)
    need(code == 0 and out["Result"] == 1 and out["RetGuildPoint"] == 0, f"missing improvement {out}")
    need(scalar(cursor, "SELECT CurrentGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=-888") == 1200, "refused undo changes nothing")
    # one skill, with its improvements
    code, out, _ = call_named(cursor, "UndoGuildSkill", GuildIDX=-888, SkillID=802, GuildPoint=500, IncludeSkillImprove=1)
    need(out == {"Result": 0, "RetGuildPoint": 1700}, f"skill undo {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_GuildSkillImprove WHERE GuildIDX=-888 AND SkillID=802") == 0, "improvements gone")
    # all skills
    code, out, _ = call_named(cursor, "UndoAllGuildSkill", GuildIDX=-888, GuildPoint=300)
    need(out == {"Result": 0, "RetGuildPoint": 2000}, f"undo all {out}")
    need(scalar(cursor, "SELECT COUNT(*) FROM dbo.RC627_GuildSkill WHERE GuildIDX=-888") == 0, "skills gone")
    code, out, _ = call_named(cursor, "UndoAllGuildSkill", GuildIDX=-888, GuildPoint=300)
    need(code == 0 and out["Result"] == 1, f"nothing to undo {out}")
    # kick list
    cursor.execute("INSERT dbo.RC_Account(EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Ban,Session) "
                   "VALUES(N'w3ban',N'x',0,5,1990,0,GETDATE(),0,1,1)")
    account = scalar(cursor, "SELECT AccountID FROM dbo.RC_Account WHERE EmailID=N'w3ban'")
    need((account,) in call_named(cursor, "GS_GetLockUserList")[2][0], "banned online account listed")
    return {"guild_undo": "improve/skill/all with GP refund, refusal changes nothing", "GS_GetLockUserList": "banned and online"}


def verify_event(cursor):
    code, _, _ = call_named(cursor, "AddFacebook", CharacterID=77, PublishType=1, Content="hello", ImageName="a.jpg", FacebookState=0)
    need(code == 0, "AddFacebook")
    sets = call_named(cursor, "GetFacebook", CharacterID=77)[2]
    need(len(sets[0]) == 1 and len(sets[0][0]) == 8 and sets[0][0][3] == "hello", f"GetFacebook {sets}")
    idx = sets[0][0][0]
    call_named(cursor, "SetFacebook", FacebookIDX=idx, CharacterID=77, FacebookState=9)
    need(call_named(cursor, "GetFacebook", CharacterID=77)[2][0] == [], "deleted entries are not listed")
    return {"facebook": "add, list, delete"}


VERIFIERS = {"GlobalAccount": verify_global, "GameEvent": verify_event}
