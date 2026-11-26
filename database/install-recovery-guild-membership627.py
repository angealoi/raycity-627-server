"""Install the guild membership procedures (guild-membership627.sql) and test them with the 580 argument order.

Run this only while the game servers are stopped. The SQL file holds the batches of two databases; GameDB00 is
installed first (it owns the new tables and the EnterGame change), then GlobalAccount. Each installation opens one
transaction, runs verify() as the server's SQL login and rolls every fixture back (the table creation, the group rows
of the guilds that already exist and the procedures stay).

Before anything is installed, the old EnterGame is run for the racers and its outputs are kept; after the GameDB00
installation every output except @GuildIDX must be equal and @GuildIDX must be the racer's guild (or 0).
"""

from contextlib import closing
from importlib import import_module
import hashlib
import json
from pathlib import Path
import re
import tempfile

installer = import_module("install-recovered-procedures")
SQL_FILE = "guild-membership627.sql"
# A prior definition is accepted for ALTER only when the shared baseline knows its hash, or when it still contains
# the marker of the text the earlier recovery installed (the installer then has the hash added to a temporary copy).
KNOWN_PRIOR = {
    ("GameDB00", "EnterGame"): "@GuildIDX = 0",
    ("GlobalAccount", "GetGuildGroupList"): "GuildGroupRole,CharacterID",
    ("GlobalAccount", "GetGuildMemberList"): "Tmp_GuildMemberList",
}
ENTER = """SET NOCOUNT ON;
    DECLARE @n nvarchar(50),@g int,@gi int,@l int,@r int,@t tinyint,@lt tinyint,@e tinyint,@k bigint;
    EXEC dbo.EnterGame ?,?,0,N'127.0.0.1',N'127.0.0.1',@n OUTPUT,@g OUTPUT,@gi OUTPUT,@l OUTPUT,@r OUTPUT,@t OUTPUT,
        @lt OUTPUT,@e OUTPUT,@k OUTPUT;
    SELECT @n,@g,@gi,@l,@r,@t,@lt,@e,@k;"""
PRE = {}


def section(database):
    text = (installer.RUN / SQL_FILE).read_text(encoding="utf-8-sig")
    parts = re.split(r"^-- @@DB (\w+)[ \t]*$", text, flags=re.M)
    return dict(zip(parts[1::2], parts[2::2]))[database]


def connect(database):
    connection = import_module("install-kr-region-catalog").local_connection()
    cursor = connection.cursor()
    cursor.execute("USE [" + database + "]")
    return connection, cursor


def enter(cursor, account, character):
    try:
        return tuple(cursor.execute(ENTER, account, character).fetchone())
    except Exception as error:  # the proc throws for racers without a last car; the text is kept for comparison
        return ("ERR", str(error)[-120:])


def enter_pairs(cursor):
    pairs = [tuple(r) for r in cursor.execute(
        "SELECT CONVERT(int,AccountID),CONVERT(int,CharacterID) FROM dbo.RC_CharacterInfo ORDER BY CharacterID")]
    step = max(1, len(pairs) // 4000)
    keep = set(pairs[::step])
    keep |= {tuple(r) for r in cursor.execute("""
        SELECT CONVERT(int,C.AccountID),CONVERT(int,C.CharacterID) FROM dbo.RC_CharacterInfo AS C
         WHERE C.CharacterID IN (12579,12585) OR C.CharacterID IN (SELECT CharacterID FROM dbo.IDX_GuildGroupList_Table)""")}
    return sorted(keep)


def baseline_with_prior_hashes():
    """A temporary copy of the audit baseline that also knows the hash of each recovered prior definition."""
    audit = json.loads(installer.BASELINE.read_bytes())
    for (database, name), marker in KNOWN_PRIOR.items():
        connection, cursor = connect(database)
        with closing(connection):
            prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
            connection.rollback()
        if prior is None or marker not in prior:
            continue
        digest = hashlib.sha256(prior.encode("utf8")).hexdigest()
        entry = next((row for row in audit["procedures"] if row["procedure"] == name), None)
        if entry is None:
            entry = {"procedure": name, "installed": []}
            audit["procedures"].append(entry)
        known = next((p for p in entry["installed"] if p["db"] == database), None)
        if known is None:
            entry["installed"].append({"db": database, "definition_sha256": digest})
        else:
            known["definition_sha256"] = digest  # the installer compares against the first entry of the database
    return audit


def helpers(cursor):
    def need(condition, message):
        if not condition:
            raise RuntimeError(message)

    def sets(sql, *args):
        """Every result set of the batch in order; statements without columns are skipped."""
        cursor.execute(sql, *args)
        found = []
        while True:
            if cursor.description is not None:
                found.append([tuple(row) for row in cursor.fetchall()])
            if not cursor.nextset():
                return found

    def call(sql, args, outputs):
        marks = ",".join("?" * len(args))
        declare = "".join(f"DECLARE @o{i} {kind};" for i, kind in enumerate(outputs))
        bind = ",".join(f"@o{i} OUTPUT" for i in range(len(outputs)))
        select = ",".join(f"@o{i}" for i in range(len(outputs)))
        return tuple(sets(f"SET NOCOUNT ON; {declare} EXEC {sql} {marks}{',' if args else ''}{bind}; SELECT {select};",
                          *args)[-1][0])

    def rows(sql, *args):
        return [tuple(r) for r in cursor.execute(sql, *args).fetchall()]

    def one(sql, *args):
        return cursor.execute(sql, *args).fetchval()

    return need, sets, call, rows, one


def verify_game(cursor):
    need, sets, call, rows, one = helpers(cursor)
    # EnterGame: everything but @GuildIDX is what the previous definition returned
    changed, compared, with_guild = [], 0, 0
    for (account, character), old in PRE["enter"].items():
        new = enter(cursor, account, character)
        expected = one("""SELECT TOP(1) L.GuildIDX FROM dbo.IDX_GuildGroupList_Table AS L
                           JOIN dbo.IDX_GuildInfo_Table AS I ON I.GuildIDX=L.GuildIDX WHERE L.CharacterID=?
                           ORDER BY L.GuildIDX""", character) or 0
        compared += 1
        if old[0] == "ERR":
            need(new == old, f"EnterGame error behaviour changed for racer {character}")
            continue
        need(old[2] == 0, "The previous EnterGame returned a guild")
        need(new[:2] == old[:2] and new[3:] == old[3:] and new[2] == expected,
             f"EnterGame output other than @GuildIDX changed for racer {character}: {old} -> {new}")
        with_guild += 1 if expected else 0
    # ChkGuildJoinMail needs a stored application mail; the mail itself is built by the flow test in GlobalAccount.
    need(call("dbo.ChkGuildJoinMail", [-1, -2, 7], ["tinyint"]) == (0,), "ChkGuildJoinMail found a mail that is not there")
    return {"enter_game_racers_compared": compared, "enter_game_other_outputs_identical": True,
            "enter_game_racers_with_guild": with_guild, "pre_install_enter_game_guild_always_0": True,
            "guild_mail_check_without_mail": 0}


def verify_global(cursor):
    need, sets, call, rows, one = helpers(cursor)
    GD = "GameDB00.dbo."
    cand = rows(f"""
        SELECT TOP(6) CONVERT(int,C.CharacterID),CONVERT(int,C.AccountID),C.CharacterName
          FROM {GD}RC_CharacterInfo AS C
          JOIN dbo.RC_Account AS A ON A.AccountID=C.AccountID
          JOIN {GD}RC_CarInfo AS V ON V.CarIDX=C.LastUseCarIDX AND V.CharacterID=C.CharacterID
         WHERE C.CharacterID>0 AND C.AccountID>0 AND LEN(ISNULL(C.CharacterName,N''))>0 AND C.CharacterID NOT IN (12579,12585)
           AND NOT EXISTS (SELECT 1 FROM {GD}IDX_GuildGroupList_Table AS M WHERE M.CharacterID=C.CharacterID)
           AND (SELECT COUNT(*) FROM {GD}RC_CharacterInfo AS X WHERE X.CharacterName=C.CharacterName)=1
         ORDER BY C.CharacterID""")
    need(len(cand) >= 5, "Fewer than five racers without a guild and with a unique name")
    (A, acc_a, name_a), (B, acc_b, name_b), (C, _, _), (D, _, name_d), (E, _, _) = cand[:5]
    cursor.execute(f"UPDATE {GD}RC_CharacterInfo SET CharacterMoney=1000000 WHERE CharacterID IN (?,?,?,?,?)", A, B, C, D, E)
    money = lambda who: one(f"SELECT CharacterMoney FROM {GD}RC_CharacterInfo WHERE CharacterID=?", who)
    legacy_name = one(f"SELECT TOP(1) GuildName FROM {GD}IDX_GuildInfo_Table ORDER BY GuildIDX")
    NAME, NAME2 = "복원시험길드", "복원시험길드이름바꿈"

    def add_guild(who, name, maximum=0, fee=300000):
        return call("dbo.AddGuild", [who, name, maximum, fee, 1], ["int", "int", "tinyint"])

    # ---- creation ----
    need(add_guild(A, legacy_name)[2] == 1, "AddGuild accepted a taken name")
    for label, args in (("empty name", (A, "   ")), ("name over 20 characters", (A, "가" * 21)),
                        ("negative commission", (A, NAME, 0, -1))):
        need(add_guild(*args)[2] == 4, f"AddGuild accepted {label}")
    need(add_guild(-1, NAME)[2] == 4, "AddGuild accepted an unknown racer")
    cursor.execute(f"UPDATE {GD}RC_CharacterInfo SET CharacterMoney=299999 WHERE CharacterID=?", A)
    need(add_guild(A, NAME) == (0, 299999, 2) and money(A) == 299999, "AddGuild did not refuse a short balance cleanly")
    cursor.execute(f"UPDATE {GD}RC_CharacterInfo SET CharacterMoney=1000000 WHERE CharacterID=?", A)
    member_of_legacy = one(f"""SELECT TOP(1) M.CharacterID FROM {GD}IDX_GuildGroupList_Table AS M
                                JOIN {GD}RC_CharacterInfo AS C ON C.CharacterID=M.CharacterID""")
    if member_of_legacy is not None:
        need(add_guild(member_of_legacy, NAME)[2] == 3, "AddGuild accepted a racer that is in a guild")
    before_guilds = one(f"SELECT COUNT(*) FROM {GD}IDX_GuildInfo_Table")
    guild, balance, result = add_guild(A, NAME)
    need(result == 0 and guild > 1 and balance == 700000 and money(A) == 700000, f"AddGuild failed: {(guild, balance, result)}")
    G0, G1, G2, G3 = guild * 4, guild * 4 + 1, guild * 4 + 2, guild * 4 + 3
    need(rows(f"""SELECT GuildName,MaxGuildMember,CurGuildMember,RemainNextItemCount,GuildLevel,GuildExp,AccumulateGP,CurrentGP
                    FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?""", guild) == [(NAME, 20, 1, 0, 1, 0, 0, 0)],
         "The new guild row is wrong")
    need(rows(f"SELECT GuildGroupIDX,GroupType,GroupRole FROM {GD}RC627_GuildGroup WHERE GuildIDX=? ORDER BY GroupType", guild)
         == [(G0, 252, 0), (G1, 253, 0), (G2, 254, 3), (G3, 255, 255)], "The four guild groups are wrong")
    need(rows(f"SELECT GuildIDX,GuildGroupIDX,GuildGroupRole,CharacterID FROM {GD}IDX_GuildGroupList_Table WHERE GuildIDX=?",
              guild) == [(guild, G3, 255, A)], "The master member row is wrong")
    need(one(f"SELECT COUNT(*) FROM {GD}RC627_GuildMember WHERE CharacterID=? AND JoinDate IS NOT NULL", A) == 1,
         "The master has no join date")
    need(add_guild(A, NAME + "2")[2] == 3 and add_guild(B, NAME)[2] == 1 and
         one(f"SELECT COUNT(*) FROM {GD}IDX_GuildInfo_Table") == before_guilds + 1, "AddGuild double creation or name check failed")
    cursor.execute(f"UPDATE {GD}RC_CharacterInfo SET CharacterMoney=1000000 WHERE CharacterID=?", A)

    def group_list(g):
        found = sets("""SET NOCOUNT ON; DECLARE @n nvarchar(50),@m nvarchar(500),@x smallint,@c smallint;
                        EXEC dbo.GetGuildGroupList ?,@n OUTPUT,@m OUTPUT,@x OUTPUT,@c OUTPUT; SELECT @n,@m,@x,@c;""", g)
        return found[0] if len(found) == 2 else [], found[-1][0]

    def member_list(g):
        return rows("SET NOCOUNT ON; EXEC dbo.GetGuildMemberList ?", g)

    # ---- the two reads the server uses to rebuild the guild window ----
    listing, header = group_list(guild)
    need(listing == [(G0, 0, 252), (G1, 0, 253), (G2, 3, 254), (G3, 255, 255)] and header == (NAME, "", 20, 1),
         f"GetGuildGroupList does not match the server contract: {listing} {header}")
    members = member_list(guild)
    need(len(members) == 1 and len(members[0]) == 12 and members[0][1:4] == (G3, A, name_a) and members[0][5] == 0
         and members[0][6] is not None and members[0][7:] == (0, 0, 0, 0, 0), f"GetGuildMemberList is wrong: {members}")
    old_listing, old_header = group_list(1)
    legacy_member = rows(f"SELECT CharacterID,GuildGroupIDX FROM {GD}IDX_GuildGroupList_Table WHERE GuildIDX=1")
    need(len(old_listing) == 4 and [r[2] for r in old_listing] == [252, 253, 254, 255]
         and old_header[0] == legacy_name, "The legacy guild does not read as four groups")
    if legacy_member:
        need(old_listing[3][0] == legacy_member[0][1] and old_listing[3][1] == 255, "The legacy master group was not adopted")
        need(any(m[1:3] == (legacy_member[0][1], legacy_member[0][0]) for m in member_list(1)),
             "The legacy member does not read with its stored group")
        need(call("dbo.ChkGuildJoinDate", [legacy_member[0][1], legacy_member[0][0]], ["smallint"]) == (32767,),
             "A legacy member without a join date was not counted as old")
    need(call("dbo.GetCharacterID2GuildIDX", [A], ["int"]) == (guild,)
         and call("dbo.GetCharacterID2GuildGroupIDX", [A], ["int"]) == (G3,)
         and call("dbo.GetCharacterID2GuildInfo", [A], ["int", "tinyint", "smallint", "int"]) == (G3, 255, 1, guild),
         "The installed lookups do not follow the new guild")
    enter_a = tuple(sets(ENTER.replace("dbo.EnterGame", "GameDB00.dbo.EnterGame"), acc_a, A)[-1][0])
    need(enter_a[2] == guild and enter_a[0] == name_a, f"EnterGame did not return the guild after a reconnect: {enter_a}")

    # ---- joining: invitation, full guild, already in a guild, 3 day limit ----
    def join(group, who):
        return call("dbo.AddGuildMember", [group, who], ["int", "int", "tinyint"])

    ok = join(G0, B)
    need(ok[0] == guild and ok[1] > 0 and ok[2] == 0, f"AddGuildMember failed: {ok}")
    need(rows(f"SELECT GuildIDX,GuildGroupIDX,GuildGroupRole,CharacterID FROM {GD}IDX_GuildGroupList_Table WHERE CharacterID=?", B)
         == [(guild, G0, 0, B)] and one(f"SELECT CurGuildMember FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?", guild) == 2,
         "The joined member row or the member count is wrong")
    need(join(G1, B)[2] == 1, "A racer in a guild joined again")
    need(join(99999999, C)[2] == 4 and join(G3, C)[2] == 4 and join(G0, -1)[2] == 4, "AddGuildMember accepted bad input")
    cursor.execute(f"UPDATE {GD}IDX_GuildInfo_Table SET MaxGuildMember=2 WHERE GuildIDX=?", guild)
    need(join(G0, C) == (0, 0, 2), "A full guild accepted a member")
    cursor.execute(f"UPDATE {GD}IDX_GuildInfo_Table SET MaxGuildMember=20 WHERE GuildIDX=?", guild)
    need(len(member_list(guild)) == 2 and member_list(guild)[0][1] == G3, "The member list does not list master first with two members")
    names = {r[2]: r[3] for r in member_list(guild)}
    need(names == {A: name_a, B: name_b}, "The member list names are wrong")

    def leave(group, who, source=1, close=0):
        return call("dbo.DelGuildMember", [group, who, source, close], ["tinyint"])[0]

    need(call("dbo.ChkGuildJoinDate", [G0, B], ["smallint"]) == (0,), "A new member's join age is not 0 days")
    need(leave(G0, B, 2) == 2, "A member was kicked on the day it joined")
    need(leave(G1, B) == 1 and leave(G0, -1) == 1, "DelGuildMember accepted a wrong group or racer")
    need(leave(G3, A) == 1 and leave(G3, A, 2) == 1, "The master left or was kicked without closing the guild")
    need(leave(G0, B) == 0 and one(f"SELECT CurGuildMember FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?", guild) == 1
         and one(f"SELECT COUNT(*) FROM {GD}RC627_GuildMember WHERE CharacterID=?", B) == 0
         and rows(f"SELECT GuildIDX,SourceType FROM {GD}RC627_GuildLeave WHERE CharacterID=?", B) == [(guild, 1)],
         "Leaving the guild did not remove the member and record the leave")
    need(join(G0, B)[2] == 3, "A racer rejoined within 3 days")
    cursor.execute(f"UPDATE {GD}RC627_GuildLeave SET LeftAt=DATEADD(day,-4,GETDATE()) WHERE CharacterID=?", B)
    need(join(G0, B)[2] == 0 and one(f"SELECT COUNT(*) FROM {GD}RC627_GuildLeave WHERE CharacterID=?", B) == 0,
         "A racer could not rejoin after 3 days")
    cursor.execute(f"UPDATE {GD}RC627_GuildMember SET JoinDate=DATEADD(day,-8,GETDATE()) WHERE CharacterID=?", B)
    need(call("dbo.ChkGuildJoinDate", [G0, B], ["smallint"]) == (8,), "ChkGuildJoinDate does not count days")
    need(leave(G0, B, 2) == 0 and rows(f"SELECT SourceType FROM {GD}RC627_GuildLeave WHERE CharacterID=?", B) == [(2,)],
         "The kick of a member of more than 7 days failed")
    cursor.execute(f"UPDATE {GD}RC627_GuildLeave SET LeftAt=DATEADD(day,-4,GETDATE()) WHERE CharacterID=?", B)

    # ---- authority groups, daily and log records ----
    need(join(G0, B)[2] == 0 and join(G0, C)[2] == 0, "Could not seat the members for the group tests")

    def move(who, source, target):
        return call("dbo.SetGuildMemberGroup", [who, source, target], ["tinyint"])[0]

    need(move(B, G0, G2) == 0 and rows(f"SELECT GuildGroupIDX,GuildGroupRole FROM {GD}IDX_GuildGroupList_Table WHERE CharacterID=?", B)
         == [(G2, 3)], "A member was not made a manager")
    need(move(B, G0, G1) == 1, "SetGuildMemberGroup trusted a wrong source group")
    need(move(C, G0, G3) == 1 and move(A, G3, G1) == 1, "SetGuildMemberGroup touched the master group")
    other_group = old_listing[0][0]
    need(move(C, G0, other_group) == 1, "SetGuildMemberGroup moved a member to another guild")
    need(move(C, G0, G1) == 0 and move(C, G1, G1) == 0, "SetGuildMemberGroup could not move a member to the regular group")
    need(call("dbo.ChkGuildDailyLog", [guild, 152, A, 2], ["tinyint"]) == (0,)
         and call("dbo.ChkGuildDailyLog", [guild, 152, A, 2], ["tinyint"]) == (1,)
         and call("dbo.ChkGuildDailyLog", [guild, 130, A, 1], ["tinyint"]) == (0,)
         and call("dbo.ChkGuildDailyLog", [guild, 152, B, 2], ["tinyint"]) == (0,)
         and call("dbo.ChkGuildDailyLog", [guild, 152, D, 2], ["tinyint"]) == (1,)
         and call("dbo.ChkGuildDailyLog", [guild + 1000, 152, A, 2], ["tinyint"]) == (1,), "ChkGuildDailyLog once-a-day rule failed")
    cursor.execute("UPDATE dbo.RC627_GuildDailyLog SET LogDate=DATEADD(day,-1,LogDate) WHERE GuildIDX=?", guild)
    need(call("dbo.ChkGuildDailyLog", [guild, 152, A, 2], ["tinyint"]) == (0,), "A daily record of yesterday blocked today")
    plays = one("SELECT COUNT(*) FROM dbo.RC627_GuildPlayLog")
    need(call("dbo.NW_AddGuildPlayLog", [guild, A, name_a, "시험 기록", 2], ["tinyint"]) == (0,)
         and one("SELECT COUNT(*) FROM dbo.RC627_GuildPlayLog") == plays + 1, "NW_AddGuildPlayLog did not store the record")
    battles = one("SELECT COUNT(*) FROM dbo.RC627_GuildBattleLog")
    cursor.execute("EXEC dbo.AddGuildBattleLog ?,3,5,120,?,2,?,4,90,1", guild, guild + 1000, "상대길드")
    need(rows("SELECT TOP(1) GuildIDX,GuildLevel,MemberCount,MatchPoint,RivalGuildName,MatchResult FROM dbo.RC627_GuildBattleLog "
              "ORDER BY BattleLogIDX DESC") == [(guild, 3, 5, 120, "상대길드", 1)]
         and one("SELECT COUNT(*) FROM dbo.RC627_GuildBattleLog") == battles + 1, "AddGuildBattleLog did not store the record")

    # ---- items: expansion (both forms), rename, shop purchase ----
    inventory, capacity = rows(f"SELECT GarageIDX,InventorySize FROM {GD}RC_CharacterInfo WHERE CharacterID=?", A)[0]
    used = {r[0] for r in cursor.execute(f"SELECT InventoryCellNo FROM {GD}RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?",
                                         A, inventory)}
    cells = iter([c for c in range(capacity) if c not in used])

    def item(who=A, inv=inventory, cell=None, item_id=9990002):
        cell = next(cells) if cell is None else cell
        row = cursor.execute(f"""INSERT {GD}RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,
                                    CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
                                 OUTPUT INSERTED.InventoryItemIDX VALUES (?,?,?,0,?,0,0,'20790606',0,0,0,0)""",
                             who, inv, cell, item_id).fetchval()
        cursor.execute(f"UPDATE {GD}RC_GetInventoryItem SET ItemIDX=InventoryItemIDX WHERE InventoryItemIDX=?", row)
        return row

    present = lambda row: one(f"SELECT COUNT(*) FROM {GD}RC_GetInventoryItem WHERE InventoryItemIDX=?", row)
    max_member = lambda: one(f"SELECT MaxGuildMember FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?", guild)
    first, second, foreign = item(), item(), item(B, rows(f"SELECT GarageIDX FROM {GD}RC_CharacterInfo WHERE CharacterID=?", B)[0][0], 0)
    need(call("dbo.SetIncreaseGuildMember", [A, guild, first, 30], ["tinyint"]) == (0,) and max_member() == 30 and present(first) == 0,
         "The fixed-size expansion did not raise the size and consume the item")
    need(call("dbo.SetIncreaseGuildMember", [A, guild, second, 25], ["tinyint"]) == (1,) and present(second) == 1 and max_member() == 30,
         "A smaller size was accepted")
    need(call("dbo.SetIncreaseGuildMember", [A, guild, foreign, 40], ["tinyint"]) == (1,) and present(foreign) == 1
         and call("dbo.SetIncreaseGuildMember", [D, guild, second, 40], ["tinyint"]) == (1,) and max_member() == 30,
         "An expansion with another racer's item or a non-member was accepted")
    cursor.execute(f"UPDATE {GD}IDX_GuildInfo_Table SET RemainNextItemCount=2 WHERE GuildIDX=?", guild)
    need(call(GD + "SetIncreaseGuildMember", [A, guild, second], ["smallint", "int"]) == (1, 0) and present(second) == 0
         and max_member() == 30, "The accumulating expansion did not count one item")
    third = item()
    need(call(GD + "SetIncreaseGuildMember", [A, guild, third], ["smallint", "int"]) == (10, 0) and max_member() == 40,
         "The accumulating expansion did not grow the guild and restart the count")
    need(call(GD + "SetIncreaseGuildMember", [A, guild, third], ["smallint", "int"]) == (0, 1), "A consumed item was accepted again")

    ticket = item()
    rename = lambda who, row, name: call(GD + "SetGuildNameFromItem", [who, row, guild, name], ["tinyint"])[0]
    guild_name = lambda: one(f"SELECT GuildName FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?", guild)
    need(rename(A, ticket, legacy_name) == 1 and rename(A, ticket, "   ") == 1 and present(ticket) == 1 and guild_name() == NAME,
         "A taken or empty guild name was accepted")
    need(rename(B, ticket, NAME2) == 2 and rename(A, -5, NAME2) == 3 and present(ticket) == 1, "A rename was not refused for rank or item")
    need(rename(A, ticket, NAME2) == 0 and guild_name() == NAME2 and present(ticket) == 0, "The rename did not apply and consume the item")

    cursor.execute(f"UPDATE {GD}IDX_GuildInfo_Table SET CurrentGP=1000,AccumulateGP=5000 WHERE GuildIDX=?", guild)
    free = next(cells)
    buy = lambda who, price, cell, amount=1, stack=1, item_id=7001: call(
        GD + "BuyGuildItem", [who, 45, guild, 1, price, inventory, cell, stack, amount, item_id, 0, 10, 0, 0, 0, 0],
        ["int", "int", "tinyint"])
    need(buy(A, 400, free) == (5000, 600, 0), "BuyGuildItem did not spend the guild points")
    need(rows(f"""SELECT COUNT(*),MIN(CurEndurance),SUM(CASE WHEN ItemIDX=InventoryItemIDX THEN 1 ELSE 0 END)
                    FROM {GD}RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=7001""",
              A, inventory, free) == [(1, 10, 1)], "The purchased item row is wrong")
    need(buy(A, 700, next(cells)) == (5000, 600, 1) and buy(D, 1, next(cells)) == (5000, 600, 1) and buy(A, 1, free) == (5000, 600, 1),
         "BuyGuildItem accepted a short balance, a non-member or an occupied cell")
    wide = next(cells)
    need(buy(A, 100, wide, amount=3, stack=5)[2] == 0 and buy(A, 100, wide, amount=3, stack=5)[2] == 1
         and one(f"SELECT CurrentGP FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?", guild) == 500,
         "BuyGuildItem stacking limit failed")

    # ---- application mail check (MessengerAgent) ----
    mail = call(GD + "SendMail", [D, name_a, "신청", str(guild), 103, None, 0, 0, 0, 0, 121], ["int", "tinyint"])
    need(mail[1] == 0, f"SendMail could not store the application mail: {mail}")
    chk = lambda who, applicant, g: call(GD + "ChkGuildJoinMail", [who, applicant, g], ["tinyint"])[0]
    need(chk(A, D, guild) == 1 and chk(A, D, guild + 1) == 0 and chk(B, D, guild) == 0 and chk(A, E, guild) == 0,
         "ChkGuildJoinMail does not follow the stored application mail")

    # ---- hand over and dissolve ----
    master = lambda old, new, mg, ug: call("dbo.SetGuildMaster", [old, new, mg, ug], ["tinyint"])[0]
    need(master(A, A, G3, G1) == 1 and master(A, D, G3, G1) == 1 and master(B, A, G3, G1) == 1 and master(A, B, G3, G3) == 1
         and master(A, B, G3, other_group) == 1, "SetGuildMaster accepted a bad request")
    need(master(A, B, G3, G1) == 0, "SetGuildMaster refused a valid hand over")
    need(rows(f"SELECT CharacterID,GuildGroupIDX,GuildGroupRole FROM {GD}IDX_GuildGroupList_Table WHERE GuildIDX=? AND CharacterID IN (?,?)"
              " ORDER BY CharacterID", guild, *sorted((A, B))) == sorted([(A, G1, 0), (B, G3, 255)]), "The master groups were not swapped")
    need(master(A, B, G3, G1) == 1, "The former master handed over again")
    need(member_list(guild)[0][2] == B, "The new master is not listed first")
    need(leave(G3, B, 1, 1) == 3 and leave(G1, A, 1, 1) == 1, "The guild was dissolved with members left or by a non-master")
    cursor.execute(f"UPDATE {GD}RC627_GuildMember SET JoinDate=DATEADD(day,-8,GETDATE()) WHERE CharacterID IN (?,?)", A, C)
    need(leave(G1, A, 2) == 0 and leave(G1, C, 2) == 0, "The members could not be removed before dissolving")
    need(leave(G3, B, 1, 1) == 0, "A lone master could not dissolve the guild")
    need(one(f"""SELECT (SELECT COUNT(*) FROM {GD}IDX_GuildInfo_Table WHERE GuildIDX=?)
                      +(SELECT COUNT(*) FROM {GD}RC627_GuildGroup WHERE GuildIDX=?)
                      +(SELECT COUNT(*) FROM {GD}IDX_GuildGroupList_Table WHERE GuildIDX=?)
                      +(SELECT COUNT(*) FROM {GD}RC627_GuildMember WHERE CharacterID=?)""", guild, guild, guild, B) == 0,
         "Dissolving left rows behind")
    listing, header = group_list(guild)
    need(listing == [] and header == ("", "", 0, 0) and member_list(guild) == [], "The dissolved guild still reads")
    need(add_guild(D, NAME2)[2] == 0, "The name of a dissolved guild was not free again")
    need(call("dbo.GetCharacterID2GuildIDX", [A], ["int"]) == (0,), "A removed member still has a guild")
    return {"guild_create_rules": ["name taken (case insensitive)", "empty or over 20 characters", "short balance",
                                   "already in a guild", "commission debited, balance returned"],
            "default_max_guild_member_when_server_sends_0": 20,
            "groups_per_guild": "4 (252..255), group number = GuildIDX*4+(type-252); legacy guild keeps its own master group",
            "join_rules": ["already member 1", "full 2", "3 day limit 3", "unknown group 4"],
            "leave_kick_close_rules": ["kick before 7 days 2", "master cannot leave 1", "close needs lone master 3"],
            "group_and_master_changes": True, "daily_log_once_per_day": True, "expansion_both_forms": True,
            "rename_from_item": True, "shop_purchase_spends_guild_points": True, "application_mail_check": True,
            "enter_game_returns_guild_after_reconnect": True, "group_list_third_column_is_type": True,
            "member_list_columns_8_to_12": "0 (meaning unconfirmed)", "get_country_release": "not changed",
            "client_acceptance": "untested"}


def main():
    connection, cursor = connect("GameDB00")
    with closing(connection):
        PRE["enter"] = {pair: enter(cursor, *pair) for pair in enter_pairs(cursor)}
        connection.rollback()
    original = installer.BASELINE
    with tempfile.TemporaryDirectory() as folder:
        patched = Path(folder) / "procedure-audit.json"
        patched.write_text(json.dumps(baseline_with_prior_hashes()), encoding="utf-8")
        installer.BASELINE = patched
        try:
            installer.install(lambda: section("GameDB00"), "GameDB00", verify_game, "guild-membership-gamedb00.json")
            installer.install(lambda: section("GlobalAccount"), "GlobalAccount", verify_global,
                              "guild-membership-globalaccount.json")
        finally:
            installer.BASELINE = original
    out = installer.RUN / "kr-db-recovery-batches"
    parts = {name: json.loads((out / f"guild-membership-{name}.json").read_text(encoding="utf-8"))
             for name in ("gamedb00", "globalaccount")}
    (out / "guild-membership.json").write_text(json.dumps(parts, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("guild-membership: both databases verified")


if __name__ == "__main__":
    main()
