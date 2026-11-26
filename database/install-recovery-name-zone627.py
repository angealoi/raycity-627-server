"""Verify the local Unicode name registry and global zone reset contract."""

from importlib import import_module

installer=import_module("install-recovered-procedures")


def verify(cursor):
    first,second=12579,12585
    account,old_name=cursor.execute("""
        SELECT AccountID,CharacterName FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?
    """,first).fetchone()
    other_account,other_name=cursor.execute("""
        SELECT AccountID,CharacterName FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?
    """,second).fetchone()
    command="""
        DECLARE @status smallint;
        EXEC dbo.SetCharacterNameForGame ?,?,?,@status OUTPUT;
        SELECT @status;
    """
    new_name="시험레이서구륙"
    attempts=[cursor.execute(command,who,first,name).fetchval()
              for who,name in [(other_account,new_name),(account,other_name),(account,new_name)]]
    if attempts!=[-1,0,1]:
        raise RuntimeError("The name registry did not report ownership, duplicate or success correctly")
    found,name=cursor.execute("""
        DECLARE @character int,@name nvarchar(50);
        EXEC dbo.GetCharacterName2CharacterID ?,@character OUTPUT;
        EXEC dbo.GetCharacterID2CharacterName ?,@name OUTPUT;
        SELECT @character,@name;
    """,new_name,first).fetchone()
    if (found,name)!=(first,new_name) or cursor.execute("""
        SELECT COUNT(*) FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterName=? AND CharacterID=?
    """,old_name,first).fetchval()!=0:
        raise RuntimeError("The new Korean racer name was not visible through both native lookups")
    cursor.execute("EXEC dbo.SetZoneInfo 248,12")
    cursor.execute("EXEC dbo.SetZoneInfo 249,13")
    if cursor.execute("""
        SELECT COUNT(*) FROM GameDB00.dbo.ZoneInfo WHERE ZoneID IN(248,249) AND ZoneMasterGuildIDX<>0
    """).fetchval()!=2:
        raise RuntimeError("Cannot stage local zone owners for the reset test")
    cursor.execute("EXEC dbo.GM_SetZoneInfo")
    if cursor.execute("SELECT COUNT(*) FROM GameDB00.dbo.ZoneInfo WHERE ZoneMasterGuildIDX<>0").fetchval()!=0:
        raise RuntimeError("The GM clear retained a zone owner")
    if cursor.execute("""
        SELECT COUNT(*) FROM GameDB00.dbo.ZoneInfo WHERE ZoneID IN(248,249) AND ZoneMasterGuildIDX=0
    """).fetchval()!=2:
        raise RuntimeError("The GM clear removed zone definitions")
    return {"korean_racer_name_native_lookup":True,"duplicate_and_account_scope":True,
            "gm_zone_owner_reset_keeps_zones":True,"client_rename_and_gm_command":"untested"}


if __name__=="__main__":
    installer.install("global-name-zone627.sql","GlobalAccount",verify,"global-name-zone.json")
