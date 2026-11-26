"""Install binary-backed SQL contracts and validate them before committing."""

from collections import defaultdict
from contextlib import closing
from importlib import import_module
import hashlib
import json
from pathlib import Path
import re
from xml.etree import ElementTree

RUN = Path(__file__).resolve().parent
BASELINE = RUN / "kr-db-recovery-after-class-date-fix/procedure-audit.json"
BINDING_TYPES = {"Smalldt": "smalldatetime"}


def sql_type(binding):
    return BINDING_TYPES.get(binding, binding.lower())


def procedure_parameters(cursor, name):
    return [
        (row[0], row[1], bool(row[2]))
        for row in cursor.execute("""
            SELECT p.name, TYPE_NAME(p.system_type_id), p.is_output
            FROM sys.parameters AS p
            WHERE p.object_id=OBJECT_ID(?,'P') AND p.parameter_id>0
            ORDER BY p.parameter_id
        """, "dbo." + name)
    ]

def verify_shape(cursor, name, contracts):
    parameters = procedure_parameters(cursor, name)
    results = [
        sql_type(row[0].split("(", 1)[0]) if row[0] else row[1]
        for row in cursor.execute("""
            SELECT system_type_name,error_type_desc
            FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID(?,'P'),0)
            WHERE is_hidden=0 OR error_type_desc IS NOT NULL ORDER BY column_ordinal
        """, "dbo." + name)
    ]
    for contract in contracts:
        ordered = [
            (p["parameter"], sql_type(re.sub(r"(InOut|In|Out)$", "", p["binding"])), p["binding"].endswith("Out"))
            for p in contract["parameters"]
        ]
        expected = [[sql_type(column) for column in shape["column_bindings"]] for shape in contract["result_shapes"]]
        if parameters == ordered and ((not expected and not results) or results in expected):
            return {"parameters": parameters, "first_result_types": results}
    raise RuntimeError(f"Native contract did not match {name}: {parameters}, {results}")


def install(sql_file, database, verify, evidence_file, preserve_parameters=()):
    audit = json.loads(BASELINE.read_bytes())
    contracts = defaultdict(list)
    for contract in import_module("audit-db-recovery").native_contracts():
        contracts[contract["procedure"].casefold()].append(contract)
    config = ElementTree.parse(RUN / "server/CenterServer/config.xml").getroot()
    accounts = {node.attrib["account"] for node in config.iter()
                if node.get("dbName") == database and node.get("account")}
    if len(accounts) != 1:
        raise RuntimeError(f"Expected one configured SQL login for {database}")
    login, = accounts
    script = sql_file() if callable(sql_file) else (RUN / sql_file).read_text(encoding="utf-8-sig")
    batches = re.split(r"^GO[ \t]*$", script, flags=re.M)
    checks = {}
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        if cursor.execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
            raise RuntimeError("Expected isolated LocalDB")
        cursor.execute("USE [" + database.replace("]", "]]") + "]")
        try:
            for batch in batches:
                match = re.match(r"\s*(CREATE|ALTER) PROCEDURE dbo\.(\w+)\b", batch)
                if match is None:
                    cursor.execute(batch)
                    continue
                operation, name = match.groups()
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                comparable = lambda definition: re.sub(r"^(CREATE|ALTER) PROCEDURE", "", definition.strip(), count=1)
                prior_parameters = procedure_parameters(cursor,name) if name in preserve_parameters else None
                if operation == "CREATE" and prior is None:
                    cursor.execute(batch)
                elif prior is None:
                    raise RuntimeError(f"Missing baseline definition for {database}.dbo.{name}")
                elif comparable(prior) != comparable(batch):
                    previous = next((p for row in audit["procedures"] if row["procedure"] == name
                                     for p in row["installed"] if p["db"] == database), None)
                    if (operation != "ALTER" or previous is None or
                            hashlib.sha256(prior.encode("utf8")).hexdigest() != previous["definition_sha256"]):
                        raise RuntimeError(f"An independent {database}.dbo.{name} definition already exists")
                    cursor.execute(batch)
                if prior_parameters is None:
                    checks[name] = verify_shape(cursor, name, contracts[name.casefold()])
                elif prior_parameters == procedure_parameters(cursor,name):
                    checks[name] = {"parameters": prior_parameters, "mode": "existing_parameter_signature_preserved"}
                else:
                    raise RuntimeError(f"The existing parameter signature changed for {database}.dbo.{name}")
            cursor.execute("SAVE TRANSACTION VerifyRecovery")
            cursor.execute("EXECUTE AS LOGIN = '" + login.replace("'", "''") + "'")
            try:
                verified = verify(cursor)
            finally:
                cursor.execute("REVERT")
                cursor.execute("ROLLBACK TRANSACTION VerifyRecovery")
            connection.commit()
        except Exception:
            connection.rollback()
            raise
    output = RUN / "kr-db-recovery-batches"
    output.mkdir(exist_ok=True)
    report = {"database": database, "sql_login": login, "installed": checks,
              "sql_behavior": verified, "fixtures_rolled_back": True}
    (output / evidence_file).write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{database}: {len(checks)} contracts verified")


def verify_tournament(cursor):
    match_date = "20370518 15:20"
    schedule, result = cursor.execute("""
        DECLARE @id int, @status tinyint;
        EXEC dbo.AddClassRaceTournamentSchedule 9,623627,?,0,@id OUTPUT,@status OUTPUT;
        SELECT @id,@status;
    """, match_date).fetchone()
    if not schedule or result != 0:
        raise RuntimeError("Schedule not inserted")
    rows = cursor.execute("EXEC dbo.GetClassRaceTournamentSchedule ?,1", "20370518").fetchall()
    row = next((tuple(row) for row in rows if row[0] == schedule), None)
    if row is None or row[:3] != (schedule, 9, 623627) or row[3].strftime("%Y%m%d %H:%M") != match_date or row[4] != 0:
        raise RuntimeError("Schedule lookup failed")
    cursor.execute("EXEC dbo.SetClassRaceTournamentSchedule ?,3,2", schedule)
    closed = cursor.execute("EXEC dbo.GetClassRaceTournamentSchedule ?,2", "20370518").fetchall()
    open_rows = cursor.execute("EXEC dbo.GetClassRaceTournamentSchedule ?,1", "20370518").fetchall()
    other_day = cursor.execute("EXEC dbo.GetClassRaceTournamentSchedule ?,2", "20370519").fetchall()
    if not any(tuple(item) == row[:4] + (3,) for item in closed) or any(item[0] == schedule for item in open_rows + other_day):
        raise RuntimeError("Schedule state or day filter failed")
    teams = []
    for ids, names in (
        ((12579, 12585, 0), ("로컬 레이서", "한글레이서", "")),
        ((627001, 0, 0), ("두번째 팀", "", "")),
    ):
        team, result = cursor.execute("""
            DECLARE @id int, @status tinyint;
            EXEC dbo.AddClassRaceTournamentTeam ?,?,?,?,?,?,?,@id OUTPUT,@status OUTPUT;
            SELECT @id,@status;
        """, schedule, *ids, *names).fetchone()
        if not team or result != 0:
            raise RuntimeError("Team not inserted")
        teams.append((team, *ids, *names))
    if list(map(tuple, cursor.execute("EXEC dbo.GetClassRaceTournamentTeam ?", schedule).fetchall())) != teams:
        raise RuntimeError("Team roster did not round-trip")
    first, second = [team[0] for team in teams]
    result_id, status = cursor.execute("""
        DECLARE @id int,@status tinyint;
        EXEC dbo.AddClassRaceTournamentResult ?,1,?,?,0,0,1,@id OUTPUT,@status OUTPUT;
        SELECT @id,@status;
    """, schedule, first, second).fetchone()
    if not result_id or status != 0:
        raise RuntimeError("Round not inserted")
    original = cursor.execute("EXEC dbo.GetClassRaceTournamentResult ?,1", schedule).fetchall()
    if list(map(tuple, original)) != [(result_id, 1, first, second, 0, 0)]:
        raise RuntimeError("Pending round did not round-trip")
    cursor.execute("EXEC dbo.SetClassRaceTournamentResult ?,?,?,0,0,2", result_id, second, first)
    final = cursor.execute("EXEC dbo.GetClassRaceTournamentResult ?,2", schedule).fetchall()
    if list(map(tuple, final)) != [(result_id, 1, second, first, 0, 0)] or cursor.execute(
        "EXEC dbo.GetClassRaceTournamentResult ?,1", schedule
    ).fetchone() is not None:
        raise RuntimeError("Round resolution or result filter failed")
    return {"schedule_day_and_state_filters": True, "unicode_team_rosters": len(teams),
            "round_reordered_and_state_changed": True, "client_match_and_rewards": "untested",
            "re_tools_evidence": "ev_867a4d2515c82c00d39f3c3b12942955531dd07c62a622e4fc71b68d220dc77a"}



def verify_global_lookups(cursor):
    character, account = cursor.execute("""
        SELECT TOP(1) CharacterID,AccountID FROM GameDB00.dbo.RC_CharacterInfo ORDER BY CharacterID
    """).fetchone()
    actual = cursor.execute("""
        DECLARE @account int;
        EXEC dbo.GetCharacterID2AccountID ?,@account OUTPUT;
        SELECT @account;
    """, character).fetchval()
    if actual != account:
        raise RuntimeError("Account lookup mismatched the restored character")
    member, group, guild = cursor.execute("""
        SELECT TOP (1) M.CharacterID,M.GuildGroupIDX,M.GuildIDX
        FROM GameDB00.dbo.IDX_GuildGroupList_Table AS M
        JOIN GameDB00.dbo.IDX_GuildInfo_Table AS G ON G.GuildIDX=M.GuildIDX
        WHERE M.GuildGroupIDX IS NOT NULL
        ORDER BY M.CharacterID
    """).fetchone()
    found, absent = cursor.execute("""
        DECLARE @group int, @absent int;
        EXEC dbo.GetCharacterID2GuildGroupIDX ?,@group OUTPUT;
        EXEC dbo.GetCharacterID2GuildGroupIDX -1,@absent OUTPUT;
        SELECT @group,@absent;
    """, member).fetchone()
    if (found, absent) != (group, 0):
        raise RuntimeError("Guild group lookup failed")
    expected = "한국어 길드 공지 확인"
    cursor.execute("EXEC dbo.SetGuildMessage ?,?", guild, expected)
    stored = cursor.execute("""
        DECLARE @message nvarchar(500);
        EXEC dbo.GetGuildMessage ?,@message OUTPUT;
        SELECT @message;
    """, guild).fetchval()
    if stored != expected:
        raise RuntimeError("The stored guild message did not round-trip")
    return {"character_account_lookup": True, "guild_group_and_no_membership": True, "unicode_guild_message": True}


def verify_inventory(cursor):
    row, instance, item, bonding, max_endurance, endurance, opt1, opt2, opt3 = cursor.execute("""
        SELECT TOP(1) InventoryItemIDX,ItemIDX,ItemID,Bonding,MaxEndurance,CurEndurance,ItemOption1,ItemOption2,ItemOption3
        FROM dbo.RC_GetInventoryItem ORDER BY InventoryItemIDX
    """).fetchone()
    changed = bonding ^ 1
    status, stale = cursor.execute("""
        DECLARE @status tinyint, @stale tinyint;
        EXEC dbo.SetItemBonding ?,?,?,@status OUTPUT;
        EXEC dbo.SetItemBonding ?,-1,255,@stale OUTPUT;
        SELECT @status,@stale;
    """, row, instance, changed, row).fetchone()
    info = cursor.execute("""
        DECLARE @instance bigint, @item int, @bonding tinyint, @max smallint, @current smallint,
                @date smalldatetime, @opt1 int, @opt2 int, @opt3 int;
        EXEC dbo.GetCarInventoryItemIDX2ItemInfo ?,@instance OUTPUT,@item OUTPUT,@bonding OUTPUT,
            @max OUTPUT,@current OUTPUT,@date OUTPUT,@opt1 OUTPUT,@opt2 OUTPUT,@opt3 OUTPUT;
        SELECT @instance,@item,@bonding,@max,@current,@date,@opt1,@opt2,@opt3;
    """, row).fetchone()
    if (status, stale) != (0, 1) or tuple(info[:5]) != (instance, item, changed, max_endurance, endurance) or (
        tuple(info[6:]) != (opt1, opt2, opt3) or info[5] is None
    ):
        raise RuntimeError("Stored inventory bonding and item fields did not round-trip")
    return {"valid_identity_updated": True, "mismatched_item_instance_rejected": True,
            "native_item_fields_roundtrip": True}



def verify_bingo(cursor):
    character = 12579
    inventory, size = cursor.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """, character).fetchone()
    used = {row[0] for row in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """, character, inventory)}
    free = [cell for cell in range(size) if cell not in used]
    if len(free) < 2:
        raise RuntimeError("Expected two free slots in the local test garage")

    def buy(item, slot):
        status = cursor.execute("""
            DECLARE @money int,@status tinyint;
            EXEC dbo.BuyItem ?,?,?,10,0,?,0,0,0,0,0,0,@money OUTPUT,@status OUTPUT;
            SELECT @status;
        """, character, inventory, slot, item).fetchval()
        if status:
            raise RuntimeError("Could not stage the bingo fixture")
        return cursor.execute("""
            SELECT InventoryItemIDX FROM dbo.RC_GetInventoryItem
            WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=?
        """, character, inventory, slot, item).fetchval()

    def missing(item_row):
        return cursor.execute("""
            SELECT InventoryItemIDX FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?
        """, item_row).fetchone() is None

    verified = []
    for width in (3,4,5):
        card, ticket, code, stamp_item = cursor.execute("""
            SELECT TOP(1) C.CardID,C.ItemID,I.Code,I.ItemID
            FROM GameDefinition.dbo.RC627_BingoCard AS C
            JOIN GameDefinition.dbo.RC627_BingoItem AS I ON C.CardID=I.CardID
            WHERE C.FlagB=? AND I.ItemID>0
            ORDER BY C.CardID,I.Ordinal
        """, width).fetchone()
        consumed = buy(ticket, free[0])
        slots = width * width
        cells = [code] + [0] * (slots-1)
        counts = [1] + [0] * (slots-1)
        states = [0] + [1] * (slots-1)
        values = (character,consumed,ticket,card,1,stamp_item,1,*cells,*counts,*states)
        marks = ",".join("?" for _ in values)
        card_idx, status = cursor.execute(f"""
            DECLARE @card int,@status tinyint;
            EXEC dbo.AddBingoCard_{width}x{width} {marks},@card OUTPUT,@status OUTPUT;
            SELECT @card,@status;
        """, values).fetchone()
        if status != 0 or not missing(consumed):
            raise RuntimeError(f"Bingo card {width}x{width} creation did not consume the ticket")
        if (card_idx,card) not in list(map(tuple,cursor.execute("EXEC dbo.GetBingoCardList ?",character))):
            raise RuntimeError("Bingo list did not return instance and definition in native order")
        cursor.execute("""
            DECLARE @kind tinyint, @reward int, @amount tinyint;
            EXEC dbo.GetBingoCellList ?,@kind OUTPUT,@reward OUTPUT,@amount OUTPUT;
            SELECT @kind,@reward,@amount;
        """, card_idx)
        rows = cursor.fetchall()
        if len(rows)!=slots or tuple(rows[0][1:]) != (0,code,1,0,0):
            raise RuntimeError("Bingo card cell numbering or requirements changed")
        if not cursor.nextset() or tuple(cursor.fetchone()) != (1,stamp_item,1):
            raise RuntimeError("Bingo card reward metadata changed")
        stamp_row = buy(stamp_item, free[0])
        cursor.execute("EXEC dbo.SetStampBingoCell ?,?,?", rows[0][0],stamp_row,stamp_item)
        if not missing(stamp_row) or cursor.execute("""
            SELECT StampCount FROM dbo.RC627_PlayerBingoCell WHERE BingoCellIDX=?
        """, rows[0][0]).fetchval() != 1:
            raise RuntimeError("Bingo stamp did not consume one item and persist the count")
        if width == 3:
            reward_sql = """
                DECLARE @status tinyint;
                EXEC dbo.SetBingoReward_Item ?,?,?,?,10,?,0,0,0,0,0,0,@status OUTPUT;
                SELECT @status;
            """
            output = (character,card_idx,inventory,free[1],stamp_item)
            first = cursor.execute(reward_sql, output).fetchval()
            second = cursor.execute(reward_sql, output).fetchval()
            reward_count = cursor.execute("""
                SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
                WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=?
            """, character,inventory,free[1],stamp_item).fetchval()
            if (first,second,reward_count)!=(0,1,1):
                raise RuntimeError("Bingo item reward missing or granted twice")
        else:
            cursor.execute("EXEC dbo.SetBingoCardState ?,0",card_idx)
        if cursor.execute("SELECT 1 FROM dbo.BingoCardList WHERE BingoCardIDX=?",card_idx).fetchone():
            raise RuntimeError("The closed card remains on the active card list")
        verified.append(width)
    return {"card_widths": verified, "persisted_and_reloaded_cells": True, "stamp_consumed": True,
            "item_reward_once": True, "client_card_and_rewards": "untested"}



def verify_history_notices(cursor):
    guild = cursor.execute("SELECT TOP(1) GuildIDX FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX IS NOT NULL").fetchval()
    title = "길드 기록 검증"
    history = cursor.execute("""
        DECLARE @history int;
        EXEC dbo.AddGuildHistory ?,31,?,-10,254,@history OUTPUT;
        SELECT @history;
    """,guild,title).fetchval()
    actual = next((row for row in cursor.execute("EXEC dbo.GetGuildHistory ?,254",guild) if row[0] == history),None)
    if actual is None or tuple(actual[:4]) != (history,31,title,-10) or actual[4] is None:
        raise RuntimeError("Guild history did not round-trip")
    if any(row[0] == history for row in cursor.execute("EXEC dbo.GetGuildHistory ?,253",guild)):
        raise RuntimeError("Guild update source filter failed")
    notice = cursor.execute("""
        INSERT dbo.RC627_Notice (StartsAt,EndsAt,IntervalSeconds,RepeatCount,NoticeMessage)
        OUTPUT inserted.NoticeIDX VALUES ('20380518 12:00','20380518 12:10',20,5,?)
    """, "로컬 공지").fetchval()
    restored = next((row for row in cursor.execute("EXEC dbo.GetNoticeList") if row[0] == notice),None)
    if restored is None or tuple(restored[3:]) != (20,5,"로컬 공지"):
        raise RuntimeError("Notice data did not round-trip")
    cursor.execute("EXEC dbo.SetNoticeState ?,0",notice)
    if any(row[0] == notice for row in cursor.execute("EXEC dbo.GetNoticeList")):
        raise RuntimeError("A disabled notice remained in the active list")
    return {"guild_history_id": True, "guild_source_filters": True,
            "notices_with_interval_and_count": True, "disabled_notice_filtered": True}



def verify_character_track(cursor):
    character, track = -627001, 25
    command = """
        DECLARE @result tinyint;
        EXEC dbo.SetCharacterTrack ?,?,?,?,?,@result OUTPUT;
        SELECT @result;
    """
    for duration, maximum, average in ((70200,185,147),(0,201,0),(69500,0,154),(75000,150,120)):
        if cursor.execute(command,character,track,duration,maximum,average).fetchval()!=0:
            raise RuntimeError("Character track result was not recorded")
    rows = list(map(tuple,cursor.execute("EXEC dbo.GetCharacterTrackInfo ?",character).fetchall()))
    if rows!=[(track,69500,201,154)] or cursor.execute(
        "EXEC dbo.GetCharacterTrackInfo ?",character-1
    ).fetchone() is not None:
        raise RuntimeError("The track records did not keep each best value")
    return {"track_best_duration_and_speeds": True, "zero_no_change_marker": True, "empty_character": True}


def verify_time_attack(cursor):
    rows = cursor.execute("""
        SELECT TOP(6) CharacterID,CharacterName FROM GameDB00.dbo.RC_CharacterInfo
        WHERE CharacterName IS NOT NULL AND CharacterID>0 ORDER BY CharacterID
    """).fetchall()
    mission = -627001
    command = """
        DECLARE @result tinyint;
        EXEC dbo.SetTimeAttackLog ?,?,?,?,@result OUTPUT;
        SELECT @result;
    """
    for index,(character,_) in enumerate(rows):
        if cursor.execute(command,mission,character,90+index,50000-index*100).fetchval()!=0:
            raise RuntimeError("Time-attack record was not accepted")
    character,name = rows[0]
    faster = cursor.execute(command,mission,character,99,46000).fetchval()
    slower = cursor.execute(command,mission,character,88,64000).fetchval()
    actual = list(map(tuple,cursor.execute("EXEC dbo.GetTimeAttackLog ?",mission).fetchall()))
    if (faster,slower)!=(0,1) or len(actual)!=5 or actual[0]!=(character,name,99,46000):
        raise RuntimeError("Time-attack ranking or personal record failed")
    if [row[3] for row in actual] != sorted(row[3] for row in actual):
        raise RuntimeError("Time-attack ranking is not ordered")
    return {"top_five": True, "faster_replaces_record": True, "slower_does_not_replace": True,
            "names_and_cars_round_trip": True}



def verify_roadfight(cursor):
    char = -627003
    def set_state(before, after):
        return cursor.execute("""
            DECLARE @result tinyint;
            EXEC dbo.SetRoadFight ?,78031,2,?,?,@result OUTPUT;
            SELECT @result;
        """,char,before,after).fetchval()
    if [set_state(15,15),set_state(15,13),set_state(15,12)] != [0,0,1]:
        raise RuntimeError("RoadFight state did not apply its expected transition")
    row = cursor.execute("EXEC dbo.GetRoadFight ?",char).fetchone()
    if tuple(row[:2])!=(78031,13) or row[2] is None:
        raise RuntimeError("RoadFight state and date did not round-trip")
    if set_state(15,15) != 0:
        raise RuntimeError("RoadFight initialization failed to reset a changed state")
    for kind,value in ((8,100),(9,15),(8,110)):
        if cursor.execute("""
            DECLARE @result tinyint;
            EXEC dbo.SetRoadFightEventLog ?,?,?,@result OUTPUT;
            SELECT @result;
        """,char,kind,value).fetchval()!=0:
            raise RuntimeError("RoadFight event did not persist")
    if set(map(tuple,cursor.execute("EXEC dbo.GetRoadFightEventLog ?",char))) != {(8,110),(9,15)}:
        raise RuntimeError("RoadFight event write overwrote another event type")
    cursor.execute("EXEC dbo.DelRoadFightData ?",char)
    cursor.execute("EXEC dbo.DelRoadFightEventLogData ?",char)
    if any(cursor.execute("EXEC dbo."+name+" ?",char).fetchone() for name in ("GetRoadFight","GetRoadFightEventLog")):
        raise RuntimeError("RoadFight cleanup missed state or events")
    return {"bit_state_transition_and_reset": True, "event_values_isolated_by_type": True,
            "roundtrip_and_deletion": True}



def verify_active_skills(cursor):
    character = 12579
    inventory,size = cursor.execute("SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?",character).fetchone()
    used = {row[0] for row in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """,character,inventory)}
    slot = next(index for index in range(size) if index not in used)
    item = 15274
    status = cursor.execute("""
        DECLARE @balance int,@status tinyint;
        EXEC dbo.BuyItem ?,?,?,1,0,?,0,0,0,0,0,0,@balance OUTPUT,@status OUTPUT;
        SELECT @status;
    """,character,inventory,slot,item).fetchval()
    if status!=0:
        raise RuntimeError("Cannot stage the active-skill inventory fixture")
    item_row = cursor.execute("""
        SELECT InventoryItemIDX FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? AND ItemID=?
    """,character,inventory,slot,item).fetchval()
    start = """
        DECLARE @status tinyint,@id int;
        EXEC dbo.AddSkillUsingWithItem ?,?,32000,6,30,60,1.25,2.5,3.75,5,30000,60000,@status OUTPUT,@id OUTPUT;
        SELECT @status,@id;
    """
    status,skill = cursor.execute(start,character,item_row).fetchone()
    replay = cursor.execute(start,character,item_row).fetchone()
    if status!=0 or skill<1 or tuple(replay)!=(1,0):
        raise RuntimeError("Item skill could not be activated once")
    expected = (skill,32000,6,30000,60000,30,60,1.25,2.5,3.75,5)
    rows = cursor.execute("EXEC dbo.GetSkillUsingList ?",character).fetchall()
    if expected not in list(map(tuple,rows)):
        raise RuntimeError("Active skill does not round-trip through the login read")
    def tick(amount):
        return tuple(cursor.execute("""
            DECLARE @wait int,@affect int;
            EXEC dbo.SetSkillUsingRemainTick ?,?,?,@wait OUTPUT,@affect OUTPUT;
            SELECT @wait,@affect;
        """,character,skill,amount).fetchone())
    if tick(10000)!=(20000,50000):
        raise RuntimeError("Active skill tick did not decrement both timers")
    status = cursor.execute("""
        DECLARE @status tinyint;
        EXEC dbo.SetSkillUsingCancel ?,?,3000,@status OUTPUT;
        SELECT @status;
    """,character,skill).fetchval()
    if status!=0 or any(row[0]==skill for row in cursor.execute("EXEC dbo.GetSkillUsingList ?",character)):
        raise RuntimeError("Active skill cancellation or timer expiry failed")
    if any(row[0]==skill for row in cursor.execute("EXEC dbo.GetSkillUsingList ?",character)):
        raise RuntimeError("The expired skill was retained")
    return {"item_consumption_once": True, "login_readback": True, "remaining_ticks": True,
            "cancellation_and_expiry": True, "client_buff_execution": "untested"}



def verify_zone_tournament(cursor):
    schedule = cursor.execute("""
        DECLARE @schedule int;
        EXEC dbo.SetZoneTournamentSchedule 2,3,'20380518 13:00','20380518 13:10',24,8,
            500,200,15,480,6,8,4,1,@schedule OUTPUT;
        SELECT @schedule;
    """).fetchval()
    row = next(row for row in cursor.execute("EXEC dbo.GetZoneTournamentSchedule") if row[0]==schedule)
    if tuple(row[1:3])!=(2,3) or tuple(row[5:])!=(24,8,500,200,15,480,6,8,4,1):
        raise RuntimeError("The restored schedule reader did not preserve native field order")
    cursor.execute("EXEC dbo.SetZoneTournamentScheduleState ?,'20380518 13:20',2",schedule)
    updated = next(row for row in cursor.execute("EXEC dbo.GetZoneTournamentSchedule") if row[0]==schedule)
    if updated[4].strftime("%H:%M")!="13:20" or updated[-1]!=2:
        raise RuntimeError("The stored zone schedule did not update")
    index = cursor.execute("""
        DECLARE @round int;
        EXEC dbo.SetZoneTournamentRound ?,1,'20380518 13:20',40,41,@round OUTPUT;
        SELECT @round;
    """,schedule).fetchval()
    row = cursor.execute("EXEC dbo.GetZoneTournamentRound ?",schedule).fetchone()
    if row[0]!=index or row[1]!=1 or tuple(row[3:6])!=(40,41,0) or row[7].year!=1900:
        raise RuntimeError("Pending zone round did not round-trip")
    cursor.execute("EXEC dbo.SetZoneTournamentRoundResult ?,420,40,40,8,6,150,41,7,3,50",index)
    row = cursor.execute("EXEC dbo.GetZoneTournamentRound ?",schedule).fetchone()
    total = cursor.execute("""
        SELECT RoundDuration,GuildAMembers,GuildAPasses,GuildARewardGP,GuildBMembers,GuildBPasses,GuildBRewardGP
        FROM dbo.RC627_ZoneTournamentRound WHERE RoundIDX=?
    """,index).fetchone()
    if row[5]!=40 or row[7].year==1900 or tuple(total)!=(420,8,6,150,7,3,50):
        raise RuntimeError("Zone winner and result data did not persist")
    return {"590_schedule_table_reused": True, "round_and_winner_readback": True,
            "member_counts_passes_and_reward_values_held": True, "guild_wallet_credit": "untested"}


if __name__ == "__main__":
    install("tournament-brackets627.sql", "GlobalAccount", verify_tournament, "tournament-brackets.json")
    install("global-lookup627.sql", "GlobalAccount", verify_global_lookups, "global-lookup.json")
    install("inventory-lookup627.sql", "GameDB00", verify_inventory, "inventory-lookup.json")
    bingo = import_module("bingo-player627")
    install(bingo.migration, "GameDB00", verify_bingo, "bingo-player.json")
    install("guild-history-notice627.sql", "GlobalAccount", verify_history_notices, "guild-history-notice.json")
    install("character-track627.sql", "GameEvent", verify_character_track, "character-track.json")
    install("time-attack627.sql", "GlobalAccount", verify_time_attack, "time-attack.json")
    install("roadfight627.sql", "GameDB00", verify_roadfight, "road-fight.json")
    install("active-skills627.sql", "GameDB00", verify_active_skills, "active-skills.json")
    install("zone-tournament627.sql", "GlobalAccount", verify_zone_tournament, "zone-tournament.json")
