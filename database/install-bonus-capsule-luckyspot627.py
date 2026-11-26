"""Install bonus-capsule-luckyspot627.sql: the two capsule item definitions and five KR corrections (RC_GetItemList), the
capsule recipes 6615 / 6616 (RC_ItemTransform + RC627_TransformSteps), the lucky spot rows (LuckySpotList) and the
procedure dbo.RAY_GiveItemCount (GameDB00). Data and one procedure only: no table or column is created or changed.

Default is a dry run, nothing is written: every batch is PARSED by the server (SET PARSEONLY ON), the data in the SQL file is
checked against the 627 KR client cache dumps (analysis-v2/20-client627/data-cache/cache-rows: cache 04 item rows, cache 12
recipe lists) and against the lucky spot rules (tile = floor(coordinate / 512) + 1000, valid tiles 872..1127, >= 4 rows
per tile, >= 20 tiles), and the state of the objects in the database is reported.

Installing needs --apply and, on the shared instance, --servers-stopped (LocalDB is shared with the game servers; the
GameServer reads RC_GetItemList, the recipes and GetLuckySpotList when it starts and builds the client caches 04 and 12 from
them, so it must be RESTARTED after the install). One transaction per database:
  GameDefinition
    1. the rows that will be changed or added are saved to verify-20261125/pre-install-defs-bonus/ (never overwritten);
    2. anything already there must equal what the file would insert, else the install stops;
    3. the batches run; 4. checks: GetItemList holds the capsules and every reward item with the KR cache 04 values (one
       row each, the type is a cache 04 Item class), GetItemTransform / GetTransformProcess give the KR cache 12 lists of
       6615 / 6616 (order, quantities, weights summing to 1000, exactly one capsule recipe per capsule), GetLuckySpotList
       keeps the contract's column types and the rows follow the rules above; 5. commit; any error rolls the database back.
  GameDB00
    1. the installed definition (if any) is saved; 2. CREATE OR ALTER; the parameters are compared with CALLS;
    3. behaviour checks run in a savepoint that is rolled back, as the database's SQL login (shared instance only), on a
       racer that is not one of the test racers (12579 / 12585): stacking, the all-or-nothing rollback, refusals;
       4. commit.
--instance NAME runs the same steps on another LocalDB instance (RC627W3Scratch is a private clone); only the shared
instance needs --servers-stopped. Shared helpers: install-recovery-contract-fixes627b.py.
"""

import argparse
import ast
import csv
import datetime
import json
import math
from importlib import import_module
from pathlib import Path
import re
import subprocess
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
ROOT = RUN.parent
SQL = RUN / "bonus-capsule-luckyspot627.sql"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-bonus"
EVIDENCE = "bonus-capsule-luckyspot.json"
SHARED = base.INSTANCE
KR = ROOT / "analysis-v2" / "20-client627" / "data-cache" / "cache-rows"

CAPSULES = {6615: 19984, 6616: 19985}            # recipe -> capsule item
RAIN_ITEM = 0                                      # an output with ItemID 0 is a Rain amount
FIXED_ITEMS = [19538, 5289, 14670, 14671, 14672]   # existing rows corrected to KR cache 04
NEW_ITEMS = [19984, 19985]
LUCKY_FIRST, LUCKY_LAST = 6270101, 6270999
LUCKY_PERCENT = 30                                 # config.xml LuckySpotPercentage of the working CenterServer
# cache 04 'Item' class types (cache-to-proc.csv, GS 0x004D3E40 switch): 1-4 6-9 12-29 31-35 37 38 301-305 310-315 321
ITEM_CLASS_TYPES = set(range(1, 5)) | set(range(6, 10)) | set(range(12, 30)) | set(range(31, 36)) | {37, 38} | \
    set(range(301, 306)) | set(range(310, 316)) | {321}
CALLS = {"RAY_GiveItemCount": [("@CharacterID", "int", False), ("@CarInventoryIDX", "int", False),
                               ("@InventoryCellNo", "int", False), ("@ItemID", "int", False),
                               ("@Count", "int", False), ("@Result", "int", True)]}
NEEDS = {"BuyItem": 14}
FIXTURE_RACER = -627031                            # no racer has an id below zero


# ---------------------------------------------------------------------------------------------------------------
# connection (shared instance by default)
# ---------------------------------------------------------------------------------------------------------------
def pipe(instance):
    if instance == SHARED:
        return base.pipe_name()
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        raise RuntimeError(f"LocalDB instance {instance} is not running (sqllocaldb start {instance})")
    return found.group(0)


def connect(instance, database, autocommit=False):
    import pyodbc
    connection = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={pipe(instance)};DATABASE={database};"
                                "Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
    if connection.cursor().execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
        connection.close()
        raise RuntimeError("Expected a LocalDB instance")
    return connection


# ---------------------------------------------------------------------------------------------------------------
# the data in the SQL file and in the KR cache dumps
# ---------------------------------------------------------------------------------------------------------------
def split_values(text):
    """Fields of one VALUES row: numbers, N'strings' (no quotes inside), as python values."""
    fields = []
    for token in re.findall(r"N'[^']*'|-?\d+(?:\.\d+)?", text):
        fields.append(token[2:-1] if token.startswith("N'") else (float(token) if "." in token else int(token)))
    return fields


def value_rows(batch):
    """Rows `        (a, b, N'c')` of a VALUES list in a batch."""
    return [split_values(m.group(1)) for m in re.finditer(r"^\s{8}\((.*)\),?\s*$", batch, re.M)]


def kr_items():
    out = {}
    for kind in ("Item", "Charm", "Enchant", "Equip"):
        with open(KR / f"data04.obj_at_ItemDef{kind}.csv", encoding="utf-8-sig", newline="") as handle:
            for row in csv.DictReader(handle):
                out[int(row["id"])] = {"class": kind, "name": row["name"], "type": int(row["w22"]),
                                       "buy": int(row["d28"]), "sell": int(row["d32"]), "max": int(row["b36"]),
                                       "bond": int(row["b52"]), "icon": int(row["d56"]) if row.get("d56") else None,
                                       "desc": row["s40"]}
    return out


def kr_recipes():
    with open(KR / "data12.csv", encoding="utf-8-sig", newline="") as handle:
        rows = {int(r["key"]): r for r in csv.DictReader(handle) if r["key"]}
    return {k: {"kind": int(rows[k]["f0_u32"]), "f4": int(rows[k]["f4_u32"]),
                "inputs": [tuple(x) for x in ast.literal_eval(rows[k]["list8"])],
                "outputs": [tuple(x) for x in ast.literal_eval(rows[k]["list20"])]} for k in CAPSULES}


def file_data():
    """The rows of bonus-capsule-luckyspot627.sql, grouped: {'items': [...], 'steps': {recipe: [...]}, 'lucky': [...]}."""
    definition = base.sections(SQL)["GameDefinition"]
    items = value_rows(next(b for b in definition if "INSERT dbo.RC_GetItemList" in b))
    steps = value_rows(next(b for b in definition if "INSERT dbo.RC627_TransformSteps" in b))
    lucky = value_rows(next(b for b in definition if "INSERT dbo.LuckySpotList" in b))
    grouped = {}
    for row in steps:
        grouped.setdefault(row[0], []).append(tuple(row))
    return {"items": items, "steps": grouped, "lucky": lucky}


def tile_of(value):
    return int(math.floor(value / 512.0)) + 1000


def static_problems():
    """Checks of the file's data that need no database."""
    problems, facts = [], {}
    data, items, recipes = file_data(), kr_items(), kr_recipes()
    # capsule rows against KR cache 04, column by column (the neighbouring capsule fills the rest with zeros)
    for row in data["items"]:
        kr = items[row[0]]
        wanted = (kr["name"], kr["type"], kr["buy"], kr["sell"], kr["max"], kr["bond"], kr["desc"], kr["icon"])
        got = (row[1], row[2], row[3], row[4], row[5], row[6], row[7], row[9])
        if wanted != got or any(v != 0 for v in row[8:9] + row[10:11] + row[12:]) or row[11] != "":
            problems.append(f"item {row[0]}: file {got} != KR cache 04 {wanted}")
    if sorted(r[0] for r in data["items"]) != NEW_ITEMS:
        problems.append("the file must add exactly the two capsule items")
    # recipes against KR cache 12 (order and quantities; the weights are arbitrary but must be positive and sum to 1000)
    pool = set()
    for recipe, capsule in CAPSULES.items():
        rows, kr = data["steps"].get(recipe, []), recipes[recipe]
        inputs = [(r[3], r[4]) for r in rows if r[2] < 3]
        outputs = [(r[3], r[4]) for r in rows if r[2] >= 3]
        if kr["kind"] != 3 or inputs != [(capsule, 1)] or kr["inputs"] != [(capsule, 1)]:
            problems.append(f"recipe {recipe}: input {inputs} / KR {kr['inputs']}")
        if outputs != kr["outputs"]:
            problems.append(f"recipe {recipe}: outputs differ from KR cache 12")
        if [r[1] for r in rows] != list(range(len(rows))) or [r[2] for r in rows][0] != 1 or \
                any(r[2] != 3 for r in rows[1:]):
            problems.append(f"recipe {recipe}: ordinals / process kinds")
        weights = [r[5] for r in rows[1:]]
        if sum(weights) != 1000 or min(weights) <= 0:
            problems.append(f"recipe {recipe}: weights sum {sum(weights)}")
        pool |= {i for i, _ in kr["outputs"] if i != RAIN_ITEM}
        facts[f"recipe {recipe}"] = {"outputs": len(outputs), "weight_sum": sum(weights),
                                     "rain_weight_share": sum(r[5] for r in rows[1:] if r[3] == 0) / 1000.0}
    for item in sorted(pool):
        if item not in items:
            problems.append(f"reward item {item} is not in KR cache 04")
    facts["reward_items"] = len(pool)
    # lucky spots
    lucky = data["lucky"]
    ids = [r[0] for r in lucky]
    if len(set(ids)) != len(ids) or not all(LUCKY_FIRST <= i <= LUCKY_LAST for i in ids):
        problems.append("lucky spot ids are not unique or outside the owned range")
    groups = {}
    for spot, tier, region, tx, ty, position in lucky:
        parts = position.split(" ")
        if len(parts) != 3 or not all(re.fullmatch(r"-?\d+\.\d\d", p) for p in parts):
            problems.append(f"spot {spot}: position '{position}' is not 'x y z' separated by blanks")
            continue
        x, y, z = (float(p) for p in parts)
        if (tile_of(x), tile_of(y)) != (tx, ty):
            problems.append(f"spot {spot}: tile ({tx},{ty}) != tile of the position ({tile_of(x)},{tile_of(y)})")
        if not (872 <= tx <= 1127 and 872 <= ty <= 1127) or tier not in (0, 1, 2) or region != 0:
            problems.append(f"spot {spot}: tile / tier / region out of range")
        if min(x - (tx - 1000) * 512, (tx - 999) * 512 - x, y - (ty - 1000) * 512, (ty - 999) * 512 - y) < 10:
            problems.append(f"spot {spot}: closer than 10 m to its tile border")
        groups.setdefault((region, tx, ty), []).append(spot)
    spawn = sum(len(v) * LUCKY_PERCENT // 100 for v in groups.values())
    if len(groups) < 20 or min(len(v) for v in groups.values()) < 4 or spawn < 20:
        problems.append(f"lucky spots: {len(groups)} tiles, smallest group {min(len(v) for v in groups.values())}")
    facts["lucky"] = {"rows": len(lucky), "tiles": len(groups), "spawn_at_30_percent": spawn,
                      "tiers": {t: sum(1 for r in lucky if r[1] == t) for t in (0, 1, 2)}}
    return problems, facts


# ---------------------------------------------------------------------------------------------------------------
# state, parse checks
# ---------------------------------------------------------------------------------------------------------------
def parameter_count(cursor, name):
    return cursor.execute("SELECT COUNT(*) FROM sys.parameters WHERE object_id = OBJECT_ID(?, 'P') AND parameter_id > 0",
                          "dbo." + name).fetchval()


def header_problems(batch):
    name = base.procedure_name(batch)
    if name not in CALLS:
        return [f"{name}: nothing calls this procedure"]
    declared = [(p[0].lower(), p[1].lower(), p[3]) for p in base.declared_params(batch)]
    wanted = [(p[0].lower(), p[1], p[2]) for p in CALLS[name]]
    return [] if declared == wanted else [f"{name}: declared {declared} != wanted {wanted}"]


def item_row(cursor, item):
    return cursor.execute("SELECT id,name,type,BuyPrice,SellPrice,MaxStackCnt,Bonding,Descc,IconID FROM dbo.RC_GetItemList "
                          "WHERE id=?", item).fetchone()


def dry_run(instance):
    problems, report = static_problems()
    report = {"file_data": report}
    batches = base.sections(SQL)
    for name, batch in ((base.procedure_name(b), b) for b in batches["GameDB00"]):
        issues = header_problems(batch)
        report[f"GameDB00.{name}.header"] = issues or "matches the wanted parameters"
        problems += issues
    try:
        for database, items in batches.items():
            connection = connect(instance, database, autocommit=True)
            cursor = connection.cursor()
            try:
                cursor.execute("SET PARSEONLY ON")
                for index, batch in enumerate(items, 1):
                    try:
                        cursor.execute(batch)
                        report[f"{database}.batch{index}.parse"] = "ok"
                    except Exception as error:
                        report[f"{database}.batch{index}.parse"] = str(error)[-300:]
                        problems.append(f"{database} batch {index}: parse error {error}")
            finally:
                cursor.execute("SET PARSEONLY OFF")
            if database == "GameDefinition":
                kr = kr_items()
                state = {}
                for item in NEW_ITEMS + FIXED_ITEMS:
                    row = item_row(cursor, item)
                    wanted = kr[item]
                    state[item] = "missing (will be added)" if row is None else (
                        "equals KR cache 04" if (row[2], row[3], row[4], row[5], row[6], row[8]) ==
                        (wanted["type"], wanted["buy"], wanted["sell"], wanted["max"], wanted["bond"], wanted["icon"])
                        else f"differs: {tuple(row[2:7]) + (row[8],)} (KR {wanted['type'], wanted['buy'], wanted['sell'], wanted['max'], wanted['bond'], wanted['icon']})")
                report["GameDefinition.items"] = state
                report["GameDefinition.recipes"] = {
                    r: {"header": cursor.execute("SELECT COUNT(*) FROM dbo.RC_ItemTransform WHERE ItemId=?", r).fetchval(),
                        "steps": cursor.execute("SELECT COUNT(*) FROM dbo.RC627_TransformSteps WHERE RecipeID=?", r).fetchval()}
                    for r in CAPSULES}
                report["GameDefinition.LuckySpotList"] = {
                    "rows_total": cursor.execute("SELECT COUNT(*) FROM dbo.LuckySpotList").fetchval(),
                    "rows_of_this_file": cursor.execute("SELECT COUNT(*) FROM dbo.LuckySpotList WHERE Int1 BETWEEN ? AND ?",
                                                         LUCKY_FIRST, LUCKY_LAST).fetchval()}
                report["GameDefinition.GetLuckySpotList"] = re.sub(
                    r"\s+", " ", cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.GetLuckySpotList'))").fetchval() or "")
            else:
                for name in CALLS:
                    prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                    report[f"GameDB00.{name}"] = "missing (will be created)" if prior is None else "present (will be altered)"
                for name, count in NEEDS.items():
                    have = parameter_count(cursor, name)
                    report[f"GameDB00.{name} (needed)"] = f"{have} parameters"
                    if have != count:
                        problems.append(f"GameDB00.dbo.{name}: {have} parameters, expected {count}")
                if instance == SHARED:
                    report["GameDB00.login"] = base.sql_login(database)
            connection.close()
    except Exception as error:
        report["server"] = f"parse and catalog checks skipped: {error}"
        problems.append(f"server checks skipped: {error}")
    print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
    return problems


# ---------------------------------------------------------------------------------------------------------------
# apply
# ---------------------------------------------------------------------------------------------------------------
def save_rows(instance, cursor):
    """The rows that the install changes, as they are now. Never overwrites an earlier backup."""
    BACKUP.mkdir(parents=True, exist_ok=True)
    columns = [r[0] for r in cursor.execute("SELECT name FROM sys.columns WHERE object_id=OBJECT_ID('dbo.RC_GetItemList') "
                                            "ORDER BY column_id").fetchall()]
    saved = {"instance": instance, "at": datetime.datetime.now().isoformat(timespec="seconds"),
             "RC_GetItemList.columns": columns,
             "RC_GetItemList.rows": [list(r) for r in cursor.execute(
                 "SELECT * FROM dbo.RC_GetItemList WHERE id IN (%s) ORDER BY id" % ",".join(
                     str(i) for i in NEW_ITEMS + FIXED_ITEMS)).fetchall()],
             "counts_before": {t: cursor.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval()
                               for t in ("RC_GetItemList", "RC_ItemTransform", "RC627_TransformSteps", "LuckySpotList")}}
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    path = BACKUP / f"{instance}.GameDefinition.RC_GetItemList.{stamp}.json"
    path.write_text(json.dumps(saved, indent=1, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    return path


def conflicts(cursor):
    """Anything of this file's ids that exists with other values: the install must not overwrite it."""
    data, found = file_data(), []
    for row in data["items"]:
        have = cursor.execute("SELECT id,name,type,BuyPrice,SellPrice,MaxStackCnt,Bonding,Descc,unknow6,IconID,ItemGrade,"
                              "IconName,ReqUserLevel,ReqCarLevel,ReqCarClass,CanUse2,EnduranceMax,EnduranceDecRate,"
                              "IsRepairable,CarID,EquipID,BingoID,QuestID,SkillID,CharmType FROM dbo.RC_GetItemList "
                              "WHERE id=?", row[0]).fetchone()
        if have is not None and [(v or 0) if not isinstance(v, str) else v for v in have] != row:
            found.append(f"item {row[0]} exists with other values: {tuple(have)}")
    for recipe, rows in data["steps"].items():
        header = cursor.execute("SELECT Unknow1,Unknow2 FROM dbo.RC_ItemTransform WHERE ItemId=?", recipe).fetchall()
        steps = [tuple(r) for r in cursor.execute("SELECT RecipeID,Ordinal,ProcessKind,ItemID,Quantity,Weight FROM "
                                                  "dbo.RC627_TransformSteps WHERE RecipeID=? ORDER BY Ordinal", recipe)]
        if (header and [tuple(h) for h in header] != [(3, 0)]) or (steps and steps != rows):
            found.append(f"recipe {recipe} exists with other contents")
        if bool(header) != bool(steps) and (header or steps):
            found.append(f"recipe {recipe}: header and steps are not both present")
    expected = {r[0]: r for r in data["lucky"]}
    for row in cursor.execute("SELECT Int1,Tinyint2,Smallint3,Int4,Int5,Nvarchar6 FROM dbo.LuckySpotList "
                              "WHERE Int1 BETWEEN ? AND ?", LUCKY_FIRST, LUCKY_LAST):
        if list(row) != expected.get(row[0]):
            found.append(f"lucky spot {row[0]} exists with other values: {tuple(row)}")
    text = re.sub(r"\s+", " ", cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.GetLuckySpotList'))").fetchval() or "")
    if "SELECT * FROM dbo.LuckySpotList" not in text:
        found.append("GetLuckySpotList is no longer 'SELECT * FROM dbo.LuckySpotList'; the rows would not be returned as they are")
    return found


def verify_definition(cursor):
    f = base.Fixture(cursor)
    kr, recipes = kr_items(), kr_recipes()
    data = file_data()
    report = {}
    total = f.one("SELECT COUNT(*) FROM dbo.RC_GetItemList")
    listed = {}
    for row in f.rows("EXEC dbo.GetItemList"):
        listed.setdefault(row[0], []).append(row)
    f.need(len(listed) == total and all(len(v) == 1 for v in listed.values()), "GetItemList does not return one row per item")
    pool = {i for r in recipes.values() for i, _ in r["outputs"] if i != RAIN_ITEM}
    checked = 0
    for item in sorted(pool | set(CAPSULES.values())):
        f.need(item in listed, f"item {item} is missing from GetItemList (it would not be in cache 04)")
        row, want = listed[item][0], kr[item]
        got = (row[2], row[3], row[4], row[5], row[6], row[9])
        f.need(got == (want["type"], want["buy"], want["sell"], want["max"], want["bond"], want["icon"]),
               f"item {item}: GetItemList {got} != KR cache 04")
        f.need(row[1] == want["name"] or item not in set(NEW_ITEMS) | {19538},
               f"item {item}: name '{row[1]}' != KR '{want['name']}'")
        checked += 1
    for item in NEW_ITEMS:
        f.need(listed[item][0][2] in ITEM_CLASS_TYPES, f"item {item}: type is not a cache 04 Item class")
        f.need(listed[item][0][7] == kr[item]["desc"], f"item {item}: description")
    report["reward_and_capsule_items_equal_to_KR_cache_04"] = checked
    # cache 12
    headers = [tuple(r) for r in f.rows("EXEC dbo.GetItemTransform")]
    for recipe, capsule in CAPSULES.items():
        f.need(headers.count((recipe, 3, 0)) == 1 and sum(1 for h in headers if h[0] == recipe) == 1,
               f"GetItemTransform: recipe {recipe}")
        rows = [tuple(r) for r in f.rows("EXEC dbo.GetTransformProcess ?", recipe)]
        f.need(rows == data["steps"][recipe], f"GetTransformProcess {recipe} differs from the file")
        outputs = [(r[3], r[4]) for r in rows if r[2] >= 3]
        f.need(outputs == recipes[recipe]["outputs"], f"recipe {recipe}: outputs != KR cache 12")
        cumulative, last = [], 0
        for r in rows:
            if r[2] >= 3:
                last += r[5]
                cumulative.append(last)
        f.need(cumulative[-1] == 1000 and cumulative == sorted(cumulative), f"recipe {recipe}: weights")
        f.need(all(f.one("SELECT COUNT(*) FROM dbo.RC_GetItemList WHERE id=?", i) == 1 for i, _ in outputs if i != RAIN_ITEM),
               f"recipe {recipe}: an output item is not defined")
        # the client looks for exactly one kind-3 recipe whose input list is [capsule x 1]
        count = f.one("SELECT COUNT(*) FROM dbo.RC627_TransformSteps AS S JOIN dbo.RC_ItemTransform AS H ON H.ItemId=S.RecipeID "
                      "WHERE H.Unknow1=3 AND S.ProcessKind<3 AND S.ItemID=?", capsule)
        f.need(count == 1, f"{count} kind-3 recipes take capsule {capsule}; the client needs exactly one")
    report["recipes"] = {r: "equal to KR cache 12 (order, quantities); weights sum 1000; one recipe per capsule"
                         for r in CAPSULES}
    # lucky spots
    problems = base.live_shape(cursor, "GetLuckySpotList")
    f.need(not problems, f"GetLuckySpotList no longer matches the contract: {problems}")
    rows = [tuple(r) for r in f.rows("EXEC dbo.GetLuckySpotList")]
    ours = [r for r in rows if LUCKY_FIRST <= r[0] <= LUCKY_LAST]
    f.need(sorted(ours) == sorted(tuple(r) for r in data["lucky"]), "GetLuckySpotList does not return the rows of the file")
    groups = {}
    for r in rows:
        key = ((r[3] - 872) & 0xFFFFFFFF) | (((r[4] - 872) << 8) & 0xFFFFFFFF) | (r[2] << 16)
        groups.setdefault(key, []).append(r)
    live_spawn = sum(len(v) * LUCKY_PERCENT // 100 for v in groups.values())
    f.need(live_spawn >= 20, f"only {live_spawn} spots would be generated at 30 percent")
    report["lucky"] = {"rows_returned": len(rows), "groups": len(groups), "spots_generated_at_30_percent": live_spawn,
                       "placeholder_rows_left": sum(1 for r in rows if r[0] in (1, 2))}
    return report


def fixture_character(f, instance):
    """(CharacterID, GarageIDX, InventorySize, created). A racer that is not a test racer; on a private instance without
    racers one is created inside the savepoint."""
    try:
        racer, _, garage, size = f.other_character()
        return racer, garage, size, False
    except IndexError:
        if instance == SHARED:
            raise RuntimeError("no racer other than the test racers exists for the behaviour checks")
    f.cursor.execute("INSERT dbo.RC_CharacterInfo (AccountID,CharacterType,InventorySize,CharacterLevel,CharacterExp,"
                     "CharacterMileage,MaxSP,MaxCombo,CurrentRP,AccumulatedRP,StartPos_TownCode,StartPos_FieldCode,"
                     "StartPos_X,StartPos_Y,StartPos_Z,GarageIDX,CharacterMoney) VALUES (-627031,1,30,1,0,0,100,0,0,0,0,0,0,0,0,"
                     "9000031,0)")
    racer = f.one("SELECT CharacterID FROM dbo.RC_CharacterInfo WHERE AccountID=-627031")
    return racer, 9000031, 30, True


def verify_gamedb(cursor, instance):
    f = base.Fixture(cursor)
    racer, garage, size, created = fixture_character(f, instance)

    def give(character, inventory, cell, item, count):
        code, out, _ = f.call("RAY_GiveItemCount", [character, inventory, cell, item, count, None])
        f.need(code == 0, f"RAY_GiveItemCount returned {code}")
        return out[0]

    def cell_rows(cell):
        return f.rows("SELECT ItemID,ItemIDX,InventoryItemIDX,ExpireDate FROM dbo.RC_GetInventoryItem "
                      "WHERE CharacterID=? AND CarInventoryIDX=? AND InventoryCellNo=? ORDER BY InventoryItemIDX",
                      racer, garage, cell)

    used = {r[0] for r in cursor.execute("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND "
                                         "CarInventoryIDX=?", racer, garage)}
    free = [c for c in range(min(size, 255)) if c not in used]
    f.need(len(free) >= 3, f"racer {racer} has fewer than three free cells")
    a, b, c = free[:3]
    before = f.one("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=?", racer)
    result = {"racer": racer if not created else "created inside the savepoint"}
    f.need(give(racer, garage, a, 19326, 5) == 0 and [r[0] for r in cell_rows(a)] == [19326] * 5,
           "5 copies of 19326 were not stacked in one cell")
    rows = cell_rows(a)
    f.need(all(r[1] == r[2] and r[3].year == 2079 for r in rows), "ItemIDX / permanent expiry of the given rows")
    f.need(give(racer, garage, a, 19326, 6) == 2 and len(cell_rows(a)) == 5,
           "a stack that overflows must give nothing of that call (all or nothing)")
    f.need(give(racer, garage, a, 19072, 1) == 2 and len(cell_rows(a)) == 5, "a cell with another item must refuse")
    f.need(give(racer, garage, b, 19326, 11) == 2 and not cell_rows(b), "more than MaxStackCnt must be refused")
    f.need(give(racer, garage, b, 5289, 6) == 0 and len(cell_rows(b)) == 6, "6 gem fragments (gold capsule) did not fit one cell")
    f.need(give(racer, garage, c, 19984, 1) == 0 and [r[0] for r in cell_rows(c)] == [19984], "one capsule")
    for label, args in {"unknown racer": [FIXTURE_RACER, garage, 200, 19326, 1], "unknown inventory": [racer, -1, 200, 19326, 1],
                        "cell out of range": [racer, garage, 300, 19326, 1], "no item": [racer, garage, 200, 0, 1],
                        "unknown item": [racer, garage, 200, 999999999, 1], "count 0": [racer, garage, 200, 19326, 0],
                        "count 256": [racer, garage, 200, 19326, 256], "NULL racer": [None, garage, 200, 19326, 1]}.items():
        f.need(give(*args) == 2, f"RAY_GiveItemCount '{label}' must answer 2")
    # the cell of an inventory beyond its size (the racer has `size` cells)
    f.need(give(racer, garage, size, 19326, 1) == 2, "a cell beyond the inventory size must be refused")
    after = f.one("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=?", racer)
    f.need(after == before + 12, f"rows of the racer: {before} -> {after}, expected +12")
    result.update({"stacking": "5 x 19326 in one cell, ItemIDX = InventoryItemIDX, permanent", "overflow": "all or nothing",
                   "other_item_in_cell": "refused", "above_max_stack": "refused", "gold_capsule_pays_6_gem_fragments": "fit",
                   "bad_arguments": "result 2, RETURN 0", "rolled_back": True})
    return result


def apply(instance, only=None):
    base.OUTPUT.mkdir(exist_ok=True)
    results = {}
    batches = base.sections(SQL)
    for name, batch in ((base.procedure_name(b), b) for b in batches["GameDB00"]):
        problems = header_problems(batch)
        if problems:
            raise RuntimeError(str(problems))
    static, _ = static_problems()
    if static:
        raise RuntimeError(f"the data of the SQL file does not pass its checks: {static}")
    for database, items in batches.items():
        if only and database != only:
            continue
        connection = connect(instance, database)
        cursor = connection.cursor()
        try:
            if database == "GameDefinition":
                found = conflicts(cursor)
                if found:
                    raise RuntimeError("; ".join(found))
                saved = save_rows(instance, cursor)
                for batch in items:
                    cursor.execute(batch)
                verified = verify_definition(cursor)
                results[database] = {"saved_rows": str(saved), "checks": verified,
                                     "after": {t: cursor.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval()
                                               for t in ("RC_GetItemList", "RC_ItemTransform", "RC627_TransformSteps",
                                                         "LuckySpotList")}}
            else:
                for name, count in NEEDS.items():
                    if parameter_count(cursor, name) != count:
                        raise RuntimeError(f"{database}.dbo.{name} is missing or does not take {count} parameters")
                BACKUP.mkdir(parents=True, exist_ok=True)
                installed = {}
                for batch in items:
                    name = base.procedure_name(batch)
                    prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                    if prior is not None:
                        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
                        (BACKUP / f"{instance}.{database}.{name}.{stamp}.sql").write_bytes(prior.encode("utf-8"))
                    cursor.execute(batch)
                    live = [(r[0].lower(), r[1], bool(r[2])) for r in cursor.execute(
                        "SELECT p.name, TYPE_NAME(p.system_type_id), p.is_output FROM sys.parameters AS p "
                        "WHERE p.object_id = OBJECT_ID(?, 'P') AND p.parameter_id > 0 ORDER BY p.parameter_id",
                        "dbo." + name).fetchall()]
                    wanted = [(p[0].lower(), p[1], p[2]) for p in CALLS[name]]
                    if live != wanted:
                        raise RuntimeError(f"{database}.dbo.{name}: installed parameters {live} != {wanted}")
                    installed[name] = "created" if prior is None else "altered (prior definition saved)"
                cursor.execute("SAVE TRANSACTION VerifyBonusCapsule")
                impersonate = instance == SHARED
                if impersonate:
                    cursor.execute("EXECUTE AS LOGIN = '" + base.sql_login(database).replace("'", "''") + "'")
                try:
                    verified = verify_gamedb(cursor, instance)
                finally:
                    try:
                        if impersonate:
                            cursor.execute("REVERT")
                    except Exception:
                        pass
                    if cursor.execute("SELECT @@TRANCOUNT").fetchval() == 0:
                        raise RuntimeError("the verification ended the install transaction (a bare ROLLBACK inside a procedure?)")
                    if cursor.execute("SELECT XACT_STATE()").fetchval() == 1:
                        cursor.execute("ROLLBACK TRANSACTION VerifyBonusCapsule")
                leftovers = cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterInfo WHERE AccountID=-627031").fetchval()
                if leftovers:
                    raise RuntimeError("the fixture racer remains")
                results[database] = {"procedures": installed, "sql_behavior": verified, "run_as_sql_login": impersonate,
                                     "fixtures_rolled_back": True}
            sys.path.insert(0, str(RUN))
            from wave3_common import assert_no_lob_result_columns
            assert_no_lob_result_columns(cursor)  # post-install: no MAX/LOB result column (server row buffer)
            connection.commit()
        except Exception:
            connection.rollback()
            raise
        finally:
            connection.close()
        print(f"{instance}.{database}: installed and verified")
    out = base.OUTPUT / (EVIDENCE if instance == SHARED else EVIDENCE.replace(".json", f"-{instance}.json"))
    out.write_text(json.dumps({"instance": instance, "results": results, "server_checks": "none (not run against a server)"},
                              indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    return results


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true", help="install (default: dry run)")
    parser.add_argument("--servers-stopped", action="store_true", help="confirm that the game servers are down")
    parser.add_argument("--instance", default=SHARED, help="LocalDB instance (default: the shared one)")
    parser.add_argument("--database", help="GameDefinition or GameDB00 only")
    args = parser.parse_args(argv)
    if not args.apply:
        problems = dry_run(args.instance)
        for problem in problems:
            print("PROBLEM", problem, file=sys.stderr)
        return 1 if problems else 0
    if args.instance == SHARED and not args.servers_stopped:
        parser.error("--apply on the shared instance needs --servers-stopped: LocalDB is shared with the game servers, "
                     "and the GameServer must be restarted afterwards to rebuild caches 04 and 12")
    apply(args.instance, args.database)
    return 0


if __name__ == "__main__":
    sys.exit(main())
