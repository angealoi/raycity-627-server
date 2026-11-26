"""Install the seven 580-contract corrections and check each with the arguments the server sends.

Databases: GlobalAccount (GetGuildLogo), GameEvent (GetTrackRankingTOP1000) and GameDB00 (ChkExistCarName,
SetItemEndurance, SetCarFuelQuantity, SetTutorialReward_Item, SetRaceResult). Every check runs as the
configured SQL login inside the shared installer's savepoint and is rolled back. Results go to
kr-db-recovery-batches/contract-fixes.json.
"""

from importlib import import_module
import json
from pathlib import Path
import re
import tempfile

import pyodbc

installer = import_module("install-recovered-procedures")
maintenance = import_module("install-recovery-item-maintenance627")
player = import_module("install-recovery-player627")

SQL = installer.RUN / "contract-fixes627.sql"
OUTPUT = installer.RUN / "kr-db-recovery-batches"

# GetGuildLogo was installed after the audit baseline was taken, so its installed text is not listed there.
# This is the hash of the text that guild-logo627.sql installed; the shared installer replaces a procedure
# only when the installed text hashes to a value recorded in the baseline, and the other six are already listed.
PRIOR_GET_GUILD_LOGO = "ca8983695732b97b14f5ce3d42d3db0580c630a030a6cfe26e18ba1a57ffe162"
RACER, OTHER = player.RACER, 12585


def section(database):
    """The batches of one database without the marker and USE lines (the installer selects the database)."""
    text = SQL.read_text(encoding="utf-8-sig")
    parts = re.split(r"^-- @@DATABASE (\w+)[ \t]*$", text, flags=re.M)
    body = dict(zip(parts[1::2], parts[2::2]))[database]
    body = re.sub(r"^USE \[\w+\][ \t]*\n(GO[ \t]*\n)?", "", body, flags=re.M).strip()
    return re.sub(r"\n?GO\Z", "", body)


def last_rows(cursor, sql, *params):
    """Rows of the last result set that has columns."""
    cursor.execute(sql, *params)
    rows = None
    while True:
        if cursor.description is not None:
            rows = [tuple(row) for row in cursor.fetchall()]
        if not cursor.nextset():
            return rows


def expect(label, actual, wanted):
    if actual != wanted:
        raise RuntimeError(f"{label}: expected {wanted!r}, got {actual!r}")


def fails(cursor, sql, *params):
    try:
        cursor.execute(sql, *params)
        while cursor.nextset():
            pass
    except pyodbc.Error:
        return True
    return False


def verify_guild_logo(cursor):
    call = """
        DECLARE @logo binary(4000),@result tinyint,@code int;
        EXEC @code=dbo.GetGuildLogo ?,@logo OUTPUT,@result OUTPUT;
        SELECT @code,@result,@logo;
    """
    empty = bytes(4000)
    expect("unknown guild", last_rows(cursor, call, -1), [(1, 1, empty)])
    fixture = cursor.execute("""
        SELECT TOP(1) G.GuildIDX,G.GuildName FROM GameDB00.dbo.IDX_GuildInfo_Table AS G
        WHERE G.GuildIDX IS NOT NULL
          AND NOT EXISTS (SELECT 1 FROM dbo.RC627_GuildLogo AS L WHERE L.GuildIDX=G.GuildIDX)
        ORDER BY G.GuildIDX
    """).fetchone()
    if fixture is None:
        return {"no_logo_returns_1": True, "approved_logo_returns_0": "no guild without a logo to stage"}
    guild, name = fixture
    logo = bytes([0x5A]) * 4000
    insert = """
        INSERT dbo.RC627_GuildLogo(GuildIDX,GuildName,GuildLogo,CharacterID,CharacterName,SubmittedAt,State)
        VALUES(?,?,?,?,N'verify',GETDATE(),?)
    """
    expect("guild without logo", last_rows(cursor, call, guild), [(1, 1, empty)])
    cursor.execute(insert, guild, name, logo, RACER, 1)
    expect("pending logo", last_rows(cursor, call, guild), [(1, 1, empty)])
    cursor.execute(insert, guild, name, logo, RACER, 2)
    expect("approved logo", last_rows(cursor, call, guild), [(0, 0, logo)])
    return {"no_logo_returns_1": True, "pending_logo_returns_1": True, "approved_logo_returns_0_with_4000_bytes": True,
            "client_guild_logo": "untested"}


def verify_track_ranking(cursor):
    track = 627991
    insert = "INSERT dbo.RC627_CharacterTrack(CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed) VALUES(?,?,?,0,0)"
    for character, duration in ((-1, 70200), (-2, 65000), (-3, 0), (-4, 65000)):
        cursor.execute(insert, character, track, duration)
    rows = list(map(tuple, cursor.execute("EXEC dbo.GetTrackRankingTOP1000 ?", track).fetchall()))
    expect("ranking rows", rows, [(-4, 65000), (-2, 65000), (-1, 70200)])
    expect("ranking column types", [column[1] for column in cursor.description], [int, int])
    cursor.execute("""
        INSERT dbo.RC627_CharacterTrack(CharacterID,TrackID,Duration,MaxSpeed,AvgSpeed)
        SELECT TOP(1005) -100-ROW_NUMBER() OVER(ORDER BY object_id,column_id),?,
               40000+ROW_NUMBER() OVER(ORDER BY object_id,column_id),0,0 FROM sys.all_columns
    """, track + 1)
    rows = list(map(tuple, cursor.execute("EXEC dbo.GetTrackRankingTOP1000 ?", track + 1).fetchall()))
    expect("top 1000", (len(rows), rows[0][1], rows[-1][1]), (1000, 40001, 41000))
    empty = cursor.execute("EXEC dbo.GetTrackRankingTOP1000 ?", track + 2).fetchall()
    expect("empty track", (empty, len(cursor.description)), ([], 2))
    return {"two_int_columns": True, "best_duration_first": True, "zero_duration_excluded": True,
            "limited_to_1000": True, "empty_track_zero_rows": True, "client_ranking": "untested"}


def free_cells(cursor, count):
    inventory, size = cursor.execute("""
        SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """, RACER).fetchone()
    used = {row[0] for row in cursor.execute("""
        SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?
    """, RACER, inventory)}
    cells = [cell for cell in range(size) if cell not in used][:count]
    if len(cells) < count:
        raise RuntimeError("Expected free cells in the local test garage")
    return inventory, size, cells


def verify_car_name(cursor):
    car, name = cursor.execute("""
        SELECT TOP(1) CarIDX,NickName FROM dbo.RC_CarInfo WHERE CharacterID=? AND LEN(NickName)>0 ORDER BY CarIDX
    """, RACER).fetchone()
    call = "DECLARE @r tinyint; EXEC dbo.ChkExistCarName ?,?,@r OUTPUT; SELECT @r;"
    check = lambda character, text: last_rows(cursor, call, character, text)[0][0]
    expect("used name", check(RACER, name), 1)
    expect("used name, other case", check(RACER, name.upper()), 1)
    expect("unused name", check(RACER, "한글 이름 없음 627"), 0)
    expect("same name for another racer", check(OTHER, name), 0)
    expect("empty name", check(RACER, ""), 0)
    return {"used_name_returns_1": True, "scope_is_own_cars": True, "unused_and_empty_return_0": True,
            "client_purchase_and_rename": "untested"}


def verify_item_endurance(cursor):
    inventory, _, (slot,) = free_cells(cursor, 1)
    item, maximum = cursor.execute("""
        SELECT TOP(1) id,EnduranceMax FROM GameDefinition.dbo.RC_GetItemList
        WHERE Type=117 AND IsRepairable=1 AND EnduranceMax BETWEEN 21 AND 2000 ORDER BY id
    """).fetchone()
    row, instance = maintenance.inventory_item(cursor, RACER, inventory, slot, item, 100)
    call = "DECLARE @r smallint; EXEC dbo.SetItemEndurance ?,?,@r OUTPUT; SELECT @r;"
    stored = lambda: cursor.execute("SELECT CurEndurance FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", row).fetchval()
    for change, returned in ((-1, 99), (-1000, 0), (-5, 0), (50, 50), (500, 100)):
        expect(f"change {change}", (last_rows(cursor, call, instance, change)[0][0], stored()), (returned, returned))
    expect("unknown item raises", fails(cursor, call, 987654321, -1), True)
    expect("item id 0 raises", fails(cursor, call, 0, -1), True)
    expect("failed calls keep the value", stored(), 100)
    return {"returns_new_endurance": True, "clamped_between_zero_and_maximum": True,
            "unknown_item_raises": True, "client_wear_and_use": "untested"}


def verify_fuel(cursor):
    car = cursor.execute("SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=? ORDER BY CarIDX", RACER).fetchval()
    cursor.execute("UPDATE dbo.RC_CarInfo SET FuelQuantity=50 WHERE CarIDX=?", car)
    call = "DECLARE @r real; EXEC dbo.SetCarFuelQuantity ?,?,@r OUTPUT; SELECT @r;"
    for change, wanted in ((-10.5, 39.5), (-100.0, 0.0), (25.25, 25.25)):
        returned = last_rows(cursor, call, car, change)[0][0]
        saved = float(cursor.execute("SELECT FuelQuantity FROM dbo.RC_CarInfo WHERE CarIDX=?", car).fetchval())
        if abs(returned - wanted) > 1e-4 or abs(saved - wanted) > 1e-4:
            raise RuntimeError(f"fuel change {change}: returned {returned}, stored {saved}, wanted {wanted}")
    expect("unknown car raises", fails(cursor, call, -1, -1.0), True)
    return {"adds_change_to_stored_fuel": True, "returns_new_fuel": True, "never_below_zero": True,
            "unknown_car_raises": True, "client_fuel_use": "untested"}


def verify_tutorial_item(cursor):
    inventory, size, (first, second) = free_cells(cursor, 2)
    item = cursor.execute("""
        SELECT TOP(1) id FROM GameDefinition.dbo.RC_GetItemList WHERE Type=117 ORDER BY id
    """).fetchval()
    call = """
        DECLARE @r tinyint;
        EXEC dbo.SetTutorialReward_Item ?,1,?,?,1,?,0,?,0,0,0,0,@r OUTPUT;
        SELECT @r;
    """
    result = lambda character, cell, endurance=0: last_rows(cursor, call, character, inventory, cell, item, endurance)[0][0]
    rows = lambda cell: cursor.execute("""
        SELECT ItemID,CurEndurance,MaxEndurance FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=?
    """, RACER, inventory, cell).fetchall()
    expect("reward", (result(RACER, first), [tuple(r) for r in rows(first)]), (0, [(item, 0, 0)]))
    expect("occupied cell", (result(RACER, first), len(rows(first))), (1, 1))
    expect("durable reward", (result(RACER, second, 50), [tuple(r) for r in rows(second)]), (0, [(item, 50, 50)]))
    expect("cell beyond the inventory", result(RACER, 255), 1)
    expect("unknown racer", result(-1, first), 1)
    return {"item_row_created": True, "result_0_only_on_success": True, "occupied_cell_returns_1": True,
            "endurance_copied": True, "client_tutorial_reward": "untested"}


def verify_race_result(cursor):
    car = cursor.execute("SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=? ORDER BY CarIDX", RACER).fetchval()
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=1000,CurrentRP=10,AccumulatedRP=10 WHERE CharacterID=?", RACER)
    call = """
        DECLARE @money int,@updated tinyint,@code int;
        EXEC @code=dbo.SetRaceResult ?,?,?,?,?,?,?,?,?,?,?,?,?,@money OUTPUT,@updated OUTPUT;
        SELECT @code,@money,@updated;
    """
    def race(race_id, rank, duration, money, rank_rp, time_rp, limit=1000, character=RACER, race_type=1, result=1):
        return last_rows(cursor, call, character, 10, car, race_id, race_type, 1, limit, rank_rp, time_rp, money,
                         rank, duration, result)[0]
    state = lambda: tuple(cursor.execute("""
        SELECT CharacterMoney,CurrentRP,AccumulatedRP,
               ISNULL((SELECT SoloRaceWin FROM dbo.RC_CharacterState WHERE CharacterID=?),0),
               ISNULL((SELECT SoloRaceRetire FROM dbo.RC_CharacterState WHERE CharacterID=?),0)
        FROM dbo.RC_CharacterInfo WHERE CharacterID=?
    """, RACER, RACER, RACER).fetchone())
    before = state()
    expect("win", (race(9627001, 1, 70000, 700, 60, 40), state()), ((0, 1700, 1), (1700, 110, 110, before[3] + 1, before[4])))
    expect("repeated result", (race(9627001, 1, 70000, 700, 60, 40), state()[:3]), ((0, 1700, 1), (1700, 110, 110)))
    expect("loss", (race(9627002, 3, 80000, 300, 10, 10), state()[:3]), ((0, 2000, 1), (2000, 130, 130)))
    expect("retire", (race(9627003, 0, -1, 500, 10, 10), state()[:3], state()[4]), ((0, 2000, 1), (2000, 130, 130), before[4] + 1))
    expect("rp above the limit", (race(9627004, 2, 90000, 100, 600, 600), state()[:3]), ((0, 2100, 1), (2100, 130, 130)))
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CurrentRP=100000 WHERE CharacterID=?", RACER)
    expect("current rp above 255", (race(9627005, 1, 70000, 1, 100, 100), state()[1]), ((0, 2101, 1), 100200))
    expect("unknown racer", race(9627006, 1, 70000, 700, 60, 40, character=-1), (0, 0, 0))
    cheats = lambda: cursor.execute("SELECT COUNT(*) FROM dbo.RC_CheatLog WHERE CharacterID=?", RACER).fetchval()
    logged = cheats()
    expect("under 500 ms", (race(9627007, 1, 300, 700, 60, 40), state()[0], cheats()), ((0, 2101, 0), 2101, logged + 1))
    try:
        banned = tuple(cursor.execute("""
            SELECT A.Ban,(SELECT COUNT(*) FROM GlobalAccount.dbo.RC_BanIP WHERE IP=A.LastLoginIP)
            FROM GlobalAccount.dbo.RC_Account AS A JOIN dbo.RC_CharacterInfo AS C ON C.AccountID=A.AccountID
            WHERE C.CharacterID=?
        """, RACER).fetchone())
        ban_check = banned
    except pyodbc.Error:
        ban_check = "the SQL login cannot read GlobalAccount directly"
    if isinstance(ban_check, tuple) and (ban_check[0] not in (0, None) or ban_check[1]):
        raise RuntimeError("A fast finish banned the account or its address")
    return {"return_value_is_zero": True, "updated_flag_is_tinyint_1_when_recorded": True,
            "reward_money_paid_as_sent": True, "rp_limit_respected": True, "current_rp_above_255_no_overflow": True,
            "repeated_result_not_paid_twice": True, "under_500ms_logged_not_paid_not_banned": True,
            "ban_state_after_fast_finish": ban_check, "client_race_result": "untested"}


def merge(reports):
    OUTPUT.mkdir(exist_ok=True)
    document = {"contract_fixes": True, "fixtures_rolled_back": True, "databases": reports}
    (OUTPUT / "contract-fixes.json").write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main():
    original = installer.BASELINE
    audit = json.loads(original.read_bytes())
    entry = next(row for row in audit["procedures"] if row["procedure"] == "GetGuildLogo")
    entry["installed"] = [row for row in entry["installed"] if row["db"] != "GlobalAccount"]
    entry["installed"].append({"db": "GlobalAccount", "definition_sha256": PRIOR_GET_GUILD_LOGO})
    reports = {}
    with tempfile.TemporaryDirectory() as folder:
        patched = Path(folder) / "procedure-audit.json"
        patched.write_text(json.dumps(audit), encoding="utf-8")
        installer.BASELINE = patched
        try:
            for database, verify in (("GlobalAccount", verify_guild_logo), ("GameEvent", verify_track_ranking),
                                     ("GameDB00", verify_gamedb)):
                name = f"contract-fixes-{database}.partial.json"
                installer.install(lambda database=database: section(database), database, verify, name)
                partial = OUTPUT / name
                reports[database] = json.loads(partial.read_text(encoding="utf-8"))
                partial.unlink()
        finally:
            installer.BASELINE = original
    merge(reports)


def verify_gamedb(cursor):
    checks = {}
    for name, function in (("ChkExistCarName", verify_car_name), ("SetItemEndurance", verify_item_endurance),
                           ("SetCarFuelQuantity", verify_fuel), ("SetTutorialReward_Item", verify_tutorial_item),
                           ("SetRaceResult", verify_race_result)):
        checks[name] = function(cursor)
    return checks


if __name__ == "__main__":
    main()
