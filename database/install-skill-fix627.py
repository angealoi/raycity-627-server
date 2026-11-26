"""Skill fixes D1..D6 of specs-20261125/skill-inventory-and-test-matrix.md (2026-11-25).  SQL: skill-fix627.sql.  ARBITRARY rules are listed there.

  D1  GameDefinition.GetContentRelease sends newCarSkill, newUserSkill, hasSkillCancel too (text identical to time-change627-content.sql)
  D2  GameDB00.RC_GetSkillListOwnerallUSER gets skills 10, 13, 14, 22 (SkillType 0, no acquisition route)
  D3  GameDB00.RC_GetSkillListOwnerallUSER levels 0 -> 1 (multi level racer skills could not be levelled up)
  D4  GameDB00.BuyMoneySkill      rewritten to the call contract (money, level, @CharacterMoney, @Result)
  D5  GameDB00.BuyAPSkill / BuyLegendAPSkill rewritten (AP / legend AP, owner row + improvement rows, outputs)
  D6  GameDB00.SetSkillImprove    rewritten (SkillID condition, contract argument order, no result set)

    python install-skill-fix627.py              # READ-ONLY (same as --dry-run): current state, what would change, parse-only syntax check
    python install-skill-fix627.py --apply      # refuses while server processes run; one transaction over GameDefinition + GameDB00
    python install-skill-fix627.py --apply --guild-testdata [--guild-reset-daily]
                                                # also runs verify-20261125/s22-guild-testdata.sql (test guild 2: NP, zone owner, fuel additives)

  D1 now also carries hasNewGuild2010 / hasNewGuild2011 (19 keys); D7 = the point ledger GameDB00.RC627_SkillPointSpend written by D5 / D6
  (skill-refund-fix627.sql / install-skill-refund-fix627.py install the refund side).  Install order: this script, then the refund installer
  (the refund installer re-applies the three procedures of this file itself, so the order is not enforced).

Backup before --apply: verify-20261125/pre-install-skill-fix-<stamp>/ (procedure definitions as .sql, RC_GetSkillListOwnerallUSER.csv).
--apply runs the real statements first, then a self-test inside a SAVEPOINT that is rolled back (it uses test racer 12585 / 12579 and changes
nothing that stays), then a second pass that must find nothing to change, then commits.  Restart GameServer and CenterServer afterwards
(GetContentRelease is read by the CS at start-up; the GS reads the skill tables at log-in).
"""
import argparse
import csv
import datetime
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "skill-fix627.sql"
CONTENT_SQL = RUN / "time-change627-content.sql"
BACKUP_ROOT = RUN / "verify-20261125"
GUILD_SQL = RUN / "verify-20261125" / "s22-guild-testdata.sql"
GUILD_ID = 2
GUILD_NP = 1000000
GUILD_ZONES = tuple(range(1, 11))
PROCS = {  # procedure -> database
    "GetContentRelease": "GameDefinition",
    "BuyMoneySkill": "GameDB00",
    "BuyAPSkill": "GameDB00",
    "BuyLegendAPSkill": "GameDB00",
    "SetSkillImprove": "GameDB00",
}
NEW_SKILLS = (10, 13, 14, 22)
KEYS_WANTED = ["timeChange", "hasLegendSystem", "newUserLevelTable", "newCarLevelTable", "newCarSkill", "newUserSkill", "hasSkillCancel",
               "Saver", "EquipEmblem", "TurboCharger", "TPart", "Exterior2Open", "Exterior2Key", "boosterPaint", "coatingPaint", "Underneon", "VIPSystem",
               "hasNewGuild2010", "hasNewGuild2011", "exteriorJewel",
               # round 28 (2026-11-26): bundle A of specs-20261125/content-keys-full.md 4.4; the list is kept in round28-fix627.sql, which also owns the Race.* keys
               "DealPw", "hasCashShop", "hasAuction", "hasDealSystem", "hasUserShop", "hasArenaTrack", "hasBusanTrack", "hasCarSkill", "SellTaxinOpenMarket",
               "transformWideWheel", "zonetonerment", "grade", "lampEffect", "tournamentPoint", "InformYouNeedToTakeARest", "seasonShop", "NWPcBang",
               "hasRentacarSystem", "helpBeginnerSystem", "QuestAutoComplete", "newMatchReward", "chkStoragePwd", "reportRUNBug", "BullsShop", "metalicPaint",
               "noPolish", "auction2Menu", "f1GuildTagEnable", "showResidentalDistrict"]
TEST_CHARACTERS = (12585, 12579)


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDefinition;Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)


def squash(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


def batches():
    """[(database or None, batch text)] in file order; a `USE [db]` batch only switches the database."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out, database = [], None
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if not body:
            continue
        use = re.fullmatch(r"USE \[(\w+)\]", body)
        if use:
            database = use.group(1)
            out.append((database, raw.strip(), True))
        else:
            out.append((database, raw.strip(), False))
    return out


def procedure_texts(parts):
    found = {}
    for database, text, is_use in parts:
        match = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", text)
        if match and not is_use:
            found[match.group(1)] = (database, text)
    return found


def check_sources(parts):
    new = procedure_texts(parts)
    for name, database in PROCS.items():
        if name not in new or new[name][0] != database:
            raise SystemExit(f"{SQL.name}: procedure {name} missing or in the wrong database section")
    other = re.search(r"CREATE OR ALTER PROCEDURE dbo\.GetContentRelease.*?\nEND;", CONTENT_SQL.read_text(encoding="utf-8").replace("\r\n", "\n"), re.S)
    mine = re.search(r"CREATE OR ALTER PROCEDURE dbo\.GetContentRelease.*?\nEND;", new["GetContentRelease"][1], re.S)
    if other is None or mine is None or squash(other.group(0)) != squash(mine.group(0)):
        raise SystemExit("GetContentRelease in skill-fix627.sql differs from time-change627-content.sql: make them identical first")
    keys = re.findall(r"\(N'([^']+)',\s*\d+\)", mine.group(0))
    if keys != KEYS_WANTED:
        raise SystemExit(f"GetContentRelease key list {keys} != {KEYS_WANTED}")
    return new


def live_definition(cur, database, name):
    # OBJECT_DEFINITION only sees the current database, so read sys.sql_modules of the target database.
    return cur.execute(f"SELECT m.definition FROM {database}.sys.sql_modules m WHERE m.object_id=OBJECT_ID(N'{database}.dbo.{name}')").fetchval()


def param_list(cur, database, name):
    rows = cur.execute(f"SELECT p.name, TYPE_NAME(p.user_type_id), p.is_output FROM {database}.sys.parameters p WHERE p.object_id=OBJECT_ID(N'{database}.dbo.{name}') ORDER BY p.parameter_id").fetchall()
    return [f"{r[0]}:{r[1]}{' OUT' if r[2] else ''}" for r in rows]


def content_rows(cur, country):
    return [tuple(r) for r in cur.execute("EXEC GameDefinition.dbo.GetContentRelease ?", country)]


def state(cur):
    """What the install would change right now (read-only)."""
    skills = {r[0]: r[1] for r in cur.execute("SELECT SkillID, unknow1 FROM GameDB00.dbo.RC_GetSkillListOwnerallUSER")}
    return {
        "missing_all_racer": [s for s in NEW_SKILLS if s not in skills],
        "level_below_1": sorted(s for s, l in skills.items() if l < 1),
        "all_racer_rows": len(skills),
    }


def norm(text):
    text = re.sub(r"CREATE\s+(OR\s+ALTER\s+)?PROC(EDURE)?", "CREATE PROCEDURE", text, count=1, flags=re.I)
    return squash(re.sub(r"\[(\w+)\]", r"\1", text)).rstrip("; ")


def content_keys_ok(keys):
    """The live key list is KEYS_WANTED, optionally followed by the Race.* keys of install-round28-fix627.py --with-race-keys (never dropped)."""
    return keys[:len(KEYS_WANTED)] == KEYS_WANTED and all(k.startswith("Race.") for k in keys[len(KEYS_WANTED):])


def content_keep(cur):
    return content_keys_ok([r[0] for r in content_rows(cur, "KR")])


def plan(cur, new):
    """{procedure: live definition} for the procedures whose live text differs from skill-fix627.sql."""
    changes = {}
    for name, database in PROCS.items():
        if name == "GetContentRelease" and content_keep(cur):
            continue
        live = live_definition(cur, database, name)
        if live is None or norm(live) != norm(new[name][1]):
            changes[name] = live
    return changes


def parse_check(cur, parts):
    """Syntax check only: SET PARSEONLY ON, nothing is executed or created."""
    cur.execute("SET PARSEONLY ON")
    try:
        for database, text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def show_dry_run(cur, parts, new):
    print("== D1 GetContentRelease")
    for country in ("KR", "ZZ"):
        print(f"  now {country}: {[r[0] for r in content_rows(cur, country)]}")
    print(f"  then       : {KEYS_WANTED}")
    st = state(cur)
    print("== D2 skills missing from the all-racer table (will be inserted at level 1):", st["missing_all_racer"] or "none")
    print("   not added on purpose: 154-160 (bought with money via BuyMoneySkill), 603-605 (server-synthesised PC bang / VIP buffs)")
    print(f"== D3 all-racer rows ({st['all_racer_rows']}) with level < 1 (will be set to 1): {len(st['level_below_1'])} {st['level_below_1']}")
    print("== D4-D6 procedures")
    changes = plan(cur, new)
    for name, database in PROCS.items():
        if name == "GetContentRelease":
            continue
        want = [f"@{m[0]}:{m[1]}{' OUT' if m[2] else ''}" for m in re.findall(r"^\s+@(\w+) (\w+)( OUTPUT)?,?\s*$", re.search(rf"CREATE OR ALTER PROCEDURE dbo\.{name}(.*?)\nAS\n", new[name][1], re.S).group(1), re.M)]
        print(f"  {database}.{name}: {'will be replaced' if name in changes else 'already installed'}")
        print(f"     now : {', '.join(param_list(cur, database, name))}")
        print(f"     then: {', '.join(want)}")
    print("   GetContentRelease:", "will be replaced" if "GetContentRelease" in changes else "already installed")
    parse_check(cur, parts)
    print("== syntax check (SET PARSEONLY ON) of every batch in skill-fix627.sql: passed")
    return changes, st


def backup(cur, stamp, changes, st, root):
    target = root / f"pre-install-skill-fix-{stamp}"
    target.mkdir(parents=True, exist_ok=False)
    for name in PROCS:
        definition = live_definition(cur, PROCS[name], name)
        (target / f"{PROCS[name]}.{name}.sql").write_text(definition or "", encoding="utf-8")
    rows = cur.execute("SELECT SkillID, unknow1 FROM GameDB00.dbo.RC_GetSkillListOwnerallUSER ORDER BY SkillID").fetchall()
    with (target / "GameDB00.RC_GetSkillListOwnerallUSER.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["SkillID", "unknow1"])
        writer.writerows([tuple(r) for r in rows])
    print("backup:", target)
    return target


def run_sets(cur, batch, params=()):
    """Runs a batch and returns every result set (a list of row lists); the batch must end in exactly one SELECT of the outputs."""
    cur.execute(batch, *params)
    sets = []
    while True:
        if cur.description:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def call(cur, text, *args):
    """EXEC one procedure with the OUTPUT parameters declared by `text` ('name:type' pairs after the ';'); returns (outputs, result set count)."""
    head, outs = text.split(";")  # 'dbo.Name;Out1:type,Out2:type'
    declare = "".join(f"DECLARE @{o.split(':')[0]} {o.split(':')[1]}; " for o in outs.split(","))
    names = [o.split(":")[0] for o in outs.split(",")]
    exec_args = ", ".join(["?"] * len(args) + [f"@{n} OUTPUT" for n in names])
    sets = run_sets(cur, f"SET NOCOUNT ON; {declare}EXEC {head} {exec_args}; SELECT {', '.join('@' + n for n in names)}", args)
    if len(sets) != 1:
        raise RuntimeError(f"{head} returned {len(sets)} result sets (the contract says none)")
    return tuple(sets[0][0])


def self_test(cur):
    """Behaviour test on a racer; the caller rolls back to the savepoint.  Everything is addressed through the real server argument order."""
    char = next((c for c in TEST_CHARACTERS if cur.execute("SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?", c).fetchval()), None)
    if char is None:
        raise RuntimeError("no test racer found for the self-test")
    cur.execute("USE GameDB00")
    cur.execute("DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=?", char)
    cur.execute("DELETE dbo.GetSkillImprove WHERE CharacterID=?", char)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=1000000 WHERE CharacterID=?", char)
    cur.execute("UPDATE dbo.RC_CharacterState SET AcquirePoint=3, LegendAcquirePoint=1, ImprovePoint=10 WHERE CharacterID=?", char)
    cur.execute("DELETE dbo.RC_GetSkillListOwnerallUSER WHERE SkillID IN (509, 703)")
    cur.execute("DELETE dbo.RC627_SkillPointSpend WHERE CharacterID=?", char)   # inside the savepoint, rolled back
    result = {"racer": char}

    def level(skill):
        return cur.execute("SELECT CONVERT(int,MAX(SkillLevel)) FROM (SELECT unknow1 AS SkillLevel FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID=? UNION ALL "
                           "SELECT unknow1 FROM dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID=?) x", skill, char, skill).fetchval()

    def money():
        return cur.execute("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", char).fetchval()

    def points():
        return tuple(cur.execute("SELECT AcquirePoint, LegendAcquirePoint, ImprovePoint FROM dbo.RC_CharacterState WHERE CharacterID=?", char).fetchone())

    def ledger():
        return [tuple(r) for r in cur.execute("SELECT SkillID, ImproveType, Stage, PointKind, Amount FROM dbo.RC627_SkillPointSpend WHERE CharacterID=? ORDER BY SpendIDX", char)]

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    buy = "dbo.BuyMoneySkill;CharacterMoney:int,Result:tinyint"
    # 154 level 1 costs 100000 (not owned by anybody before)
    need("D2 154 not owned", level(154), None)
    need("D4 buy 154 lv1", call(cur, buy, char, 100000, 154, 1, 1), (900000, 0))
    need("D4 154 level now", level(154), 1)
    need("D4 buy 154 lv1 again refused", call(cur, buy, char, 100000, 154, 1, 1), (900000, 1))
    need("D4 154 lv3 skipping a level refused", call(cur, buy, char, 2000000, 154, 1, 3), (900000, 1))
    need("D4 154 lv2 wrong price refused", call(cur, buy, char, 1, 154, 1, 2), (900000, 1))
    need("D4 154 lv2 money short refused", call(cur, buy, char, 1000000, 154, 1, 2), (900000, 1))
    need("D4 no improve rows for a racer skill", cur.execute("SELECT COUNT(*) FROM dbo.GetSkillImprove WHERE CharacterID=?", char).fetchval(), 0)
    need("D4 unknown racer", call(cur, buy, -987654, 100000, 154, 1, 1), (0, 1))
    # D3: 150 is owned by everybody, level 1 after the fix, level 2 costs 50000
    need("D3 150 level", level(150), 1)
    need("D3 buy 150 lv2", call(cur, buy, char, 50000, 150, 1, 2), (850000, 0))
    need("D3 150 level now", level(150), 2)
    need("D3 GetSkillList shows 150 at 2", [tuple(r) for r in cur.execute("EXEC dbo.GetSkillList ?", char) if r[0] == 150], [(150, 2)])
    need("D2 skills 10 13 14 22 owned", sorted(r[0] for r in cur.execute("SELECT SkillID FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID IN (10,13,14,22)")), [10, 13, 14, 22])
    need("D3 no level < 1 left", cur.execute("SELECT COUNT(*) FROM dbo.RC_GetSkillListOwnerallUSER WHERE unknow1<1").fetchval(), 0)
    # D5 car skill 509 (taken out of the all-racer table inside this savepoint), AP 2
    ap = "dbo.BuyAPSkill;Result:tinyint,RetAcquirePoint:smallint"
    need("D5 AP buy 509", call(cur, ap, char, 509, 2, 1, 2), (0, 1))
    need("D5 AP state (cost = the @AcquirePoint of the call)", points(), (1, 1, 10))
    need("D7 ledger after the AP purchase", ledger(), [(509, 255, 1, 0, 2)])
    need("D5 509 owner level", level(509), 1)
    need("D5 509 improve rows 0..6 at stage 1", [tuple(r) for r in cur.execute("SELECT SkillType, SkillLeve FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID=509 ORDER BY SkillType", char)], [(t, 1) for t in range(7)])
    need("D5 AP buy 509 again refused", call(cur, ap, char, 509, 2, 1, 1), (2, 1))
    need("D5 AP buy legend id through BuyAPSkill refused", call(cur, ap, char, 703, 2, 1, 1), (3, 1))
    need("D5 AP buy unknown skill refused", call(cur, ap, char, 14, 2, 1, 1), (3, 1))
    cur.execute("UPDATE dbo.RC_CharacterState SET AcquirePoint=0 WHERE CharacterID=?", char)
    cur.execute("DELETE dbo.RC_GetSkillListOwnerallUSER WHERE SkillID=510")
    need("D5 AP buy with no points refused", call(cur, ap, char, 510, 2, 1, 1), (1, 0))
    need("D5 AP buy of cost 0 is free and leaves no ledger row", (call(cur, ap, char, 510, 2, 1, 0), ledger()), ((0, 0), [(509, 255, 1, 0, 2)]))
    cur.execute("DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID=510", char)
    cur.execute("DELETE dbo.GetSkillImprove WHERE CharacterID=? AND SkillID=510", char)
    cur.execute("DELETE dbo.RC_GetSkillListOwnerallUSER WHERE SkillID=510")
    leg = "dbo.BuyLegendAPSkill;Result:tinyint,RetLegendAcquirePoint:smallint"
    need("D5 legend buy 703", call(cur, leg, char, 703, 2, 1, 1), (0, 0))
    need("D5 legend state", points(), (0, 0, 10))
    need("D7 ledger after the legend purchase", ledger(), [(509, 255, 1, 0, 2), (703, 255, 1, 1, 1)])
    need("D5 legend 703 owner level", level(703), 1)
    need("D5 legend 703 improve rows", cur.execute("SELECT COUNT(*) FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID=703", char).fetchval(), 7)
    need("D5 legend buy 703 again refused", call(cur, leg, char, 703, 2, 1, 1), (1, 0))
    cur.execute("UPDATE dbo.RC_CharacterState SET LegendAcquirePoint=3 WHERE CharacterID=?", char)
    need("D5 legend buy of a normal car skill refused", call(cur, leg, char, 510, 2, 1, 1), (3, 3))
    # D6 improvement of 509 slot 0: stage 1 -> 2 costs 1, 2 -> 3 costs 2
    imp = "dbo.SetSkillImprove;Result:tinyint,RetImprovePoint:smallint,RetImproveLevel:smallint"
    other = tuple(cur.execute("SELECT SkillID, SkillType, SkillLeve FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID<>509 ORDER BY SkillID, SkillType", char).fetchall())
    need("D6 improve 509 slot 0 (stage 1 -> 2, cost 1)", call(cur, imp, char, 509, 0, 1, 1), (0, 9, 2))
    need("D7 ledger after the first improvement", ledger()[2:], [(509, 0, 2, 2, 1)])
    need("D6 wrong cost refused", call(cur, imp, char, 509, 0, 1, 1), (1, 9, 2))
    need("D6 improve 509 slot 0 (stage 2 -> 3, cost 2)", call(cur, imp, char, 509, 0, 1, 2), (0, 7, 3))
    need("D7 ledger after the second improvement", ledger()[2:], [(509, 0, 2, 2, 1), (509, 0, 3, 2, 2)])
    need("D6 only that skill and slot changed", [tuple(r) for r in cur.execute("SELECT SkillType, SkillLeve FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID=509 ORDER BY SkillType", char)], [(0, 3)] + [(t, 1) for t in range(1, 7)])
    need("D6 other skills untouched", tuple(cur.execute("SELECT SkillID, SkillType, SkillLeve FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID<>509 ORDER BY SkillID, SkillType", char).fetchall()), other)
    need("D6 ImprovePoint", points()[2], 7)
    need("D6 slot 7 refused", call(cur, imp, char, 509, 7, 1, 1), (1, 7, 1))
    need("D6 not a car skill refused", call(cur, imp, char, 150, 0, 1, 1), (1, 7, 1))
    need("D6 slot without a row: first step inserts stage 2", call(cur, imp, char, 501, 2, 1, 1), (0, 6, 2))
    need("D7 ledger of the inserted slot", ledger()[4:], [(501, 2, 2, 2, 1)])
    need("D6 inserted row", [tuple(r) for r in cur.execute("SELECT SkillLeve FROM dbo.GetSkillImprove WHERE CharacterID=? AND SkillID=501 AND SkillType=2", char)], [(2,)])
    cur.execute("UPDATE dbo.RC_CharacterState SET ImprovePoint=100000 WHERE CharacterID=?", char)
    cur.execute("UPDATE dbo.GetSkillImprove SET SkillLeve=10 WHERE CharacterID=? AND SkillID=509 AND SkillType=0", char)
    need("D6 stage above the definition refused", call(cur, imp, char, 509, 0, 1, 512), (1, 32767, 10))
    for country in ("KR", "ZZ"):
        keys = [r[0] for r in content_rows(cur, country)]
        need(f"D1 GetContentRelease {country}", content_keys_ok(keys), True)
    return result


# ---- guild test data (s22) ---------------------------------------------------------------------------------------------------------------
def guild_batches():
    text = GUILD_SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append(raw.strip())
    return out


def guild_state(cur):
    """What s22-guild-testdata.sql would change right now (read-only)."""
    row = cur.execute("SELECT CurrentGP, AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?", GUILD_ID).fetchone()
    owners = {r[0]: r[1] for r in cur.execute("SELECT ZoneID, ZoneMasterGuildIDX FROM GameDB00.dbo.ZoneInfo")}
    oil_rows = cur.execute("SELECT COUNT(*) FROM GameDB00.dbo.GuildOilSkill WHERE GuildIDX=?", GUILD_ID).fetchval()
    oil_off = cur.execute(
        "SELECT COUNT(*) FROM GameDB00.dbo.GuildOilSkill WHERE GuildIDX=? AND (ISNULL(Smallint1,-1)<>100 OR ISNULL(Smallint2,-1)<>100 "
        "OR ISNULL(int4,-1)<>20 OR ISNULL(int5,-1)<>20 OR ISNULL(int6,-1)<>20 OR ISNULL(int7,-1)<>20 OR ISNULL(int8,-1)<>20 OR ISNULL(int9,-1)<>20 "
        "OR ISNULL(int10,-1)<>20 OR ISNULL(int11,-1)<>20 OR ISNULL(int12,-1)<>20 OR ISNULL(int13,-1)<>20 "
        "OR ISNULL(smalldatetime14,CONVERT(smalldatetime,'19000101',112))<DATEADD(DAY,7,GETDATE()))", GUILD_ID).fetchval()
    state = {
        "guild": tuple(row) if row else None,
        "np_low": bool(row) and ((row[0] or 0) < GUILD_NP or (row[1] or 0) < (row[0] or 0)),
        "zones_to_change": [z for z in GUILD_ZONES if owners.get(z) != GUILD_ID],
        "oil_rows": oil_rows,
        "oil_to_change": oil_rows == 0 or oil_off > 0,
        "daily_today": cur.execute("SELECT COUNT(*) FROM GlobalAccount.dbo.RC627_GuildDailyLog WHERE GuildIDX=? AND LogDate=CONVERT(date,GETDATE())", GUILD_ID).fetchval(),
    }
    state["pending"] = state["guild"] is not None and (state["np_low"] or bool(state["zones_to_change"]) or state["oil_to_change"])
    return state


def sql_literal(value):
    if value is None:
        return "NULL"
    if isinstance(value, datetime.datetime):
        return f"CONVERT(datetime,'{value:%Y-%m-%d %H:%M:%S}',120)"
    if isinstance(value, datetime.date):
        return f"CONVERT(date,'{value:%Y-%m-%d}',120)"
    if isinstance(value, str):
        return "N'" + value.replace("'", "''") + "'"
    return str(int(value))


def guild_backup(cur, target, reset_daily):
    """Saves the rows s22 touches and writes undo-guild-testdata.sql (UPDATE / INSERT back; the one DELETE removes the row s22 inserts)."""
    undo = ["-- Undo of install-skill-fix627.py --apply --guild-testdata (servers stopped).  Values are the ones before the install."]
    row = cur.execute("SELECT CurrentGP, AccumulateGP FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=?", GUILD_ID).fetchone()
    if row:
        undo.append(f"UPDATE GameDB00.dbo.IDX_GuildInfo_Table SET CurrentGP={sql_literal(row[0])}, AccumulateGP={sql_literal(row[1])} WHERE GuildIDX={GUILD_ID};")
    zones = cur.execute("SELECT ZoneID, ZoneMasterGuildIDX FROM GameDB00.dbo.ZoneInfo ORDER BY ZoneID").fetchall()
    have = {z[0] for z in zones}
    for zone, owner in zones:
        undo.append(f"UPDATE GameDB00.dbo.ZoneInfo SET ZoneMasterGuildIDX={sql_literal(owner)} WHERE ZoneID={zone};")
    undo.extend(f"DELETE GameDB00.dbo.ZoneInfo WHERE ZoneID={z} AND ZoneMasterGuildIDX={GUILD_ID};  -- the zone row did not exist" for z in GUILD_ZONES if z not in have)
    cur.execute("SELECT * FROM GameDB00.dbo.GuildOilSkill WHERE GuildIDX=?", GUILD_ID)
    cols = [d[0] for d in cur.description]
    oil = [tuple(r) for r in cur.fetchall()]
    if not oil:
        undo.append(f"DELETE GameDB00.dbo.GuildOilSkill WHERE GuildIDX={GUILD_ID};  -- the row was inserted by the install")
    for r in oil:
        sets = ", ".join(f"{c}={sql_literal(v)}" for c, v in zip(cols, r) if c != "GuildIDX")
        undo.append(f"UPDATE GameDB00.dbo.GuildOilSkill SET {sets} WHERE GuildIDX={GUILD_ID};")
    with (target / "GameDB00.GuildOilSkill-guild2-before.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows(oil)
    if reset_daily:
        cur.execute("SELECT * FROM GlobalAccount.dbo.RC627_GuildDailyLog WHERE GuildIDX=? AND LogDate=CONVERT(date,GETDATE())", GUILD_ID)
        dcols = [d[0] for d in cur.description]
        daily = [tuple(r) for r in cur.fetchall()]
        for r in daily:
            undo.append(f"INSERT GlobalAccount.dbo.RC627_GuildDailyLog({', '.join(dcols)}) VALUES ({', '.join(sql_literal(v) for v in r)});")
    (target / "undo-guild-testdata.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")


def guild_self_check(cur):
    """After s22: the servers' own view of guild 2 (read-only)."""
    out = {}

    def need(name, got, want):
        out[name] = got
        if got != want:
            raise RuntimeError(f"guild test data {name}: {got!r} != {want!r}")

    info = cur.execute("SET NOCOUNT ON; DECLARE @n nvarchar(50),@m smallint,@c smallint,@r smallint,@l smallint,@e int,@a int,@g int; "
                       "EXEC GlobalAccount.dbo.GetGuildInfo ?, @n OUT,@m OUT,@c OUT,@r OUT,@l OUT,@e OUT,@a OUT,@g OUT; SELECT @n,@g", GUILD_ID).fetchone()
    need("GetGuildInfo(2) name, CurrentGP >= NP", (info[0], info[1] >= GUILD_NP), ("Test20Guild", True))
    oil = cur.execute("EXEC GlobalAccount.dbo.GetGuildOilSkill ?", GUILD_ID).fetchall()
    need("GetGuildOilSkill(2): rows x columns", (len(oil), len(oil[0])), (1, 17))
    need("GetGuildOilSkill(2): prices, tax, additives 901..910", tuple(oil[0][:13]), (100, 100, 0) + (20,) * 10)
    need("GetGuildOilSkill(2): expiry at least 7 days away", oil[0][13] >= datetime.datetime.now() + datetime.timedelta(days=7), True)
    for zone in GUILD_ZONES:
        owner = cur.execute("SET NOCOUNT ON; DECLARE @g int; EXEC GlobalAccount.dbo.GetZoneInfo ?, @g OUT; SELECT @g", zone).fetchval()
        need(f"GetZoneInfo({zone}) owner", owner, GUILD_ID)
    need("GetGuildSkillList(2) rows", len(cur.execute("EXEC GlobalAccount.dbo.GetGuildSkillList ?", GUILD_ID).fetchall()), 13)
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--guild-testdata", action="store_true", help="also run verify-20261125/s22-guild-testdata.sql (test guild 2)")
    parser.add_argument("--guild-reset-daily", action="store_true", help="with --guild-testdata: delete today's RC627_GuildDailyLog rows of guild 2 (login bonus can run again)")
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    if args.guild_reset_daily and not args.guild_testdata:
        raise SystemExit("--guild-reset-daily needs --guild-testdata")
    parts = batches()
    new = check_sources(parts)
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        changes, st = show_dry_run(cur, parts, new)
        ledger_missing = not cur.execute("SELECT OBJECT_ID('GameDB00.dbo.RC627_SkillPointSpend', 'U')").fetchval()
        print("== D7 ledger table GameDB00.dbo.RC627_SkillPointSpend:", "will be created" if ledger_missing else "exists")
        gs = guild_state(cur)
        print(f"== guild test data (s22, only with --guild-testdata): guild 2 (CurrentGP, AccumulateGP) = {gs['guild']}; NP below {GUILD_NP}: {gs['np_low']}; "
              f"zones not owned by guild 2: {gs['zones_to_change']}; GuildOilSkill rows of guild 2: {gs['oil_rows']} (change: {gs['oil_to_change']}); "
              f"daily-log rows today: {gs['daily_today']}")
        if gs["guild"] is None:
            print("   guild 2 does not exist: s22 would change nothing")
        cur.execute("SET PARSEONLY ON")
        try:
            for text in guild_batches():
                cur.execute(text)
        finally:
            cur.execute("SET PARSEONLY OFF")
        print("== syntax check (SET PARSEONLY ON) of s22-guild-testdata.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-skill-fix627.py --apply [--guild-testdata [--guild-reset-daily]]")
            return
        guild_work = args.guild_testdata and (gs["pending"] or (args.guild_reset_daily and gs["daily_today"]))
        if not changes and not st["missing_all_racer"] and not st["level_below_1"] and not ledger_missing and not guild_work:
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup(cur, stamp, changes, st, Path(args.backup_root))
        keep_content = content_keep(cur)
        for database, text, is_use in parts:
            if keep_content and "CREATE OR ALTER PROCEDURE dbo.GetContentRelease" in text:
                continue  # round 28: the live key list already has these keys (maybe with the Race.* keys): do not rewrite it
            cur.execute(text)
        cur.execute("USE GameDefinition")
        if args.guild_testdata:
            guild_backup(cur, Path(args.backup_root) / f"pre-install-skill-fix-{stamp}", args.guild_reset_daily)
            for text in guild_batches():
                cur.execute(text)
            if args.guild_reset_daily:
                cur.execute("DELETE GlobalAccount.dbo.RC627_GuildDailyLog WHERE GuildIDX=? AND LogDate=CONVERT(date,GETDATE())", GUILD_ID)
            print("guild test data:", guild_self_check(cur))
            if guild_state(cur)["pending"]:
                raise RuntimeError("guild test data: a second pass would still change something")
        cur.execute("SAVE TRANSACTION skill_fix_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION skill_fix_selftest")
        cur.execute("USE GameDefinition")
        again, st_again = plan(cur, new), state(cur)
        if again or st_again["missing_all_racer"] or st_again["level_below_1"]:
            raise RuntimeError(f"second pass would still change {sorted(again)} {st_again}")
        print("second pass changes: 0")
        conn.commit()
        print("committed.  Restart CenterServer and GameServer.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
