"""Install the native guild lookup contracts into the restored local databases."""

import argparse
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import re
from xml.etree import ElementTree

RUN = Path(__file__).resolve().parent
NAMES = ("GetCharacterID2GuildIDX", "GetGuildIDX2GuildName")


def normal_definition(text):
    return re.sub(r"^(?:CREATE\s+OR\s+ALTER|CREATE|ALTER)\s+", "", text.strip(), flags=re.I)


def verify(cursor, login):
    row = cursor.execute("""
        SELECT TOP (1) M.CharacterID,M.GuildIDX,CONVERT(nvarchar(20),G.GuildName)
        FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M
        JOIN GameDB00.dbo.IDX_GuildInfo_Table AS G ON G.GuildIDX=M.GuildIDX
        ORDER BY M.CharacterID
    """).fetchone()
    if row is None:
        raise RuntimeError("No existing guild membership for the DB check")
    character, guild, name = row
    no_guild = cursor.execute("""
        SELECT TOP (1) C.CharacterID
        FROM GameDB00.dbo.RC_CharacterInfo AS C
        WHERE NOT EXISTS (
            SELECT 1 FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M WHERE M.CharacterID=C.CharacterID
        )
        ORDER BY C.CharacterID
    """).fetchval()
    if no_guild is None:
        raise RuntimeError("No existing racer without a guild for the DB check")
    if cursor.execute("SELECT SUSER_ID(?)", login).fetchval() is None:
        raise RuntimeError("The configured local SQL login does not exist")
    cursor.execute("EXECUTE AS LOGIN = '" + login.replace("'", "''") + "'")
    try:
        found = cursor.execute("""
            DECLARE @guild int, @name nvarchar(20), @status int;
            EXEC dbo.GetCharacterID2GuildIDX @CharacterID=?, @GuildIDX=@guild OUTPUT;
            EXEC @status = dbo.GetGuildIDX2GuildName @GuildIDX=@guild, @GuildName=@name OUTPUT;
            SELECT @guild,@name,@status;
        """, character).fetchone()
        absent = cursor.execute("""
            DECLARE @guild int=-1, @name nvarchar(20)=N'fixture', @status int;
            EXEC dbo.GetCharacterID2GuildIDX @CharacterID=?, @GuildIDX=@guild OUTPUT;
            EXEC @status = dbo.GetGuildIDX2GuildName @GuildIDX=-1, @GuildName=@name OUTPUT;
            SELECT @guild,@name,@status;
        """, no_guild).fetchone()
    finally:
        cursor.execute("REVERT")
    if tuple(found) != (guild, name, 0) or tuple(absent) != (0, None, 1):
        raise RuntimeError("The local guild lookup contract did not match the existing rows")
    return {"existing_membership_and_name": True, "no_membership": True, "unknown_guild": True,
            "verified_with_server_sql_login": True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report_folder")
    args = parser.parse_args()
    folder = (RUN / args.report_folder).resolve()
    if folder.parent != RUN or not folder.is_dir():
        raise ValueError("Expected a local audit directory")
    config = ElementTree.parse(RUN / "server/CenterServer/config.xml").getroot()
    login = config.find("./slaveNote/globalDb").attrib["account"]
    script = (RUN / "guild-lookup627.sql").read_text(encoding="utf-8")
    batches = re.split(r"^GO\s*$", script, flags=re.M)
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        sql = connection.cursor()
        if sql.execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
            raise RuntimeError("Expected isolated LocalDB")
        sql.execute("USE GlobalAccount")
        try:
            installed = []
            for name, batch in zip(NAMES, batches, strict=True):
                prior = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,N'P'))", f"dbo.{name}").fetchval()
                if prior is not None and normal_definition(prior) != normal_definition(batch):
                    raise RuntimeError(f"An independent procedure already exists for {name}")
                if prior is None:
                    sql.execute(batch)
                installed.append(name)
            verified = verify(sql, login)
            connection.commit()
        except Exception:
            connection.rollback()
            raise
    evidence = {"database": "GlobalAccount", "installed": installed, **verified}
    (folder / "guild-lookups-verification.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(evidence))


if __name__ == "__main__":
    main()
