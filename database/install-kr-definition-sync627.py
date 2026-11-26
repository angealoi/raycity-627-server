"""Installer for kr-definition-sync627-items.sql: item definitions, transform recipes and shop availability aligned with
the 627 KR client cache (2026-11-25).

WRITTEN, NOT RUN AGAINST THE SHARED INSTANCE.  Default mode is a dry run that only reads (SELECT / EXEC of the
definition procedures) and parse-checks the SQL file (SET PARSEONLY): it prints, per cache, how many rows would be
added / changed / left alone, and nothing is created, written or locked for writing.

--apply (one database transaction on GameDefinition):
  1. every table the file writes is saved row by row to verify-20261125/pre-install-kr-definition-sync/<instance>/<time>/
     (CSV, UTF-8; an existing backup is never overwritten);
  2. session temp tables are filled from the KR cache dumps (analysis-v2/20-client627/data-cache/cache-rows);
  3. the batches of kr-definition-sync627-items.sql run;
  4. the real procedures (GetItemList, GetItemEquipOptionList, GetItemLimitLevel, GetEnchantList, GetStock*,
     GetItemTransform, GetTransformProcess) are compared with the KR cache dumps: any KR item missing, any item whose
     cache fields differ, any missing recipe, a stock product that stopped matching -> rollback;
  5. commit.
--apply on the shared instance needs --servers-stopped (the LocalDB instance is shared with the running servers).
Other instances (for example RC627W3Fresh, a private clone) need only --apply.

    python install-kr-definition-sync627.py                                   # dry run on the shared instance
    python install-kr-definition-sync627.py --instance RC627W3Fresh --apply   # test on the private clone
    python install-kr-definition-sync627.py --apply --servers-stopped         # the real installation

Options:
  --skip-recipes 6615,6616    recipes owned by bonus-capsule-luckyspot627.sql (default)
  --unlock-unhandled-types    mark stock items of types 39/128-130 as defined.  ONLY after the server EXE accepts those
                              item types; the 580 loader drops them ("Unhandled item") and a product that lists one
                              would reach it as a missing component.
  --keep-base-text            do not rewrite RC_GetItemList.name/Descc of rows whose served text is already KR (the
                              Korean override table hides the 590 text); by default they are normalized too
  --emit-standalone FILE      write the staging data + the logic as one .sql file (several MB) and exit
"""

import argparse
import csv
from datetime import datetime
import json
from pathlib import Path
import re
import sys

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN / "tools-defsync"))
sys.path.insert(0, str(RUN))
import defsync_lib as L  # noqa: E402
import compare_items  # noqa: E402
import compare_stock  # noqa: E402
import compare_transform  # noqa: E402

SQL_FILE = RUN / "kr-definition-sync627-items.sql"
BACKUP_ROOT = RUN / "verify-20261125" / "pre-install-kr-definition-sync"
RESULT_DIR = RUN / "verify-20261125" / "kr-definition-sync"
TABLES = ["RC_GetItemList", "RC_GetItemEquipOptionList", "RC627_BindEquipOptionOrder", "RC627_KoreanItemText",
          "RC_ItemLimitLevelList", "RC_ItemTransform", "RC627_TransformSteps", "RC627_StockStageItem"]

STAGE_DDL = [
    """CREATE TABLE #KrItem (
        id int NOT NULL PRIMARY KEY, cls nvarchar(24) COLLATE DATABASE_DEFAULT NOT NULL, native tinyint NOT NULL,
        name nvarchar(max) COLLATE DATABASE_DEFAULT NOT NULL, [type] int NOT NULL, BuyPrice int NULL, SellPrice int NULL,
        MaxStackCnt int NULL, Bonding int NULL, Descc nvarchar(max) COLLATE DATABASE_DEFAULT NOT NULL, unknow6 int NULL,
        IconID int NULL, ItemGrade int NULL, IconName nvarchar(max) COLLATE DATABASE_DEFAULT NULL, ReqUserLevel int NULL,
        ReqCarLevel int NULL, ReqCarClass int NULL, CanUse2 int NULL, EnduranceMax int NULL, EnduranceDecRate int NULL,
        IsRepairable int NULL, CarID int NULL, EquipID bigint NULL, BingoID int NULL, QuestID int NULL, SkillID int NULL,
        CharmType int NULL)""",
    "CREATE TABLE #KrItemOpt (ItemID int NOT NULL, Slot tinyint NOT NULL, Ordinal int NOT NULL, OptionID int NOT NULL, "
    "PRIMARY KEY (ItemID, Ordinal))",
    "CREATE TABLE #KrLimit (ItemID int NOT NULL PRIMARY KEY, U1 int NOT NULL, U2 int NOT NULL, U3 int NOT NULL, U4 int NOT NULL)",
    "CREATE TABLE #KrRecipe (RecipeID int NOT NULL PRIMARY KEY, Kind int NOT NULL, Param int NOT NULL)",
    "CREATE TABLE #KrRecipeStep (RecipeID int NOT NULL, Ordinal int NOT NULL, ProcessKind tinyint NOT NULL, "
    "ItemID int NOT NULL, Quantity int NOT NULL, Weight smallint NOT NULL, PRIMARY KEY (RecipeID, Ordinal))",
    "CREATE TABLE #KrSyncOptions (UnlockUnhandledTypes bit NOT NULL, NormalizeBaseText bit NOT NULL)",
    "CREATE TABLE #KrSyncLog (Step nvarchar(100) COLLATE DATABASE_DEFAULT NOT NULL, [Rows] int NOT NULL)",
]


def batches():
    source = SQL_FILE.read_text(encoding="utf-8")
    return [part.strip() for part in re.split(r"(?im)^GO[ \t]*$", source) if part.strip()]


def staging_data(skip):
    items = L.load_kr_items()
    item_rows = [L.stage_item_row(record) for _, record in sorted(items.items())]
    headers, steps = L.stage_recipes(skip)
    return {
        "#KrItem": (L.STAGE_COLUMNS[:2] + ["native"] + L.STAGE_COLUMNS[3:], item_rows),
        "#KrItemOpt": (["ItemID", "Slot", "Ordinal", "OptionID"], L.stage_options(items)),
        "#KrLimit": (["ItemID", "U1", "U2", "U3", "U4"], L.stage_limits(items)),
        "#KrRecipe": (["RecipeID", "Kind", "Param"], headers),
        "#KrRecipeStep": (["RecipeID", "Ordinal", "ProcessKind", "ItemID", "Quantity", "Weight"], steps),
    }


def stage_columns_sql(columns):
    return [("[type]" if c == "type" else c) for c in columns]


def stage(cur, skip, unlock, normalize=True):
    for ddl in STAGE_DDL:
        cur.execute(ddl)
    cur.execute("INSERT #KrSyncOptions VALUES (?, ?)", 1 if unlock else 0, 1 if normalize else 0)
    counts = {}
    for table, (columns, rows) in staging_data(skip).items():
        for statement in L.insert_batches(table, stage_columns_sql(columns), rows):
            cur.execute(statement)
        counts[table] = len(rows)
    return counts


def parse_check(cur):
    cur.execute("SET PARSEONLY ON")
    try:
        for index, batch in enumerate(batches(), 1):
            cur.execute(batch)
    finally:
        cur.execute("SET PARSEONLY OFF")
    return len(batches())


def plan(cur, skip):
    """Counts per cache from the live procedures (read only)."""
    items = compare_items.compare(cur)
    stock = compare_stock.compare(cur)
    recipes = compare_transform.compare(cur, skip)
    types = {}
    kr = L.load_kr_items()
    for item in items["missing_ids"]:
        types[kr[item]["w22"]] = types.get(kr[item]["w22"], 0) + 1
    return {
        "cache04_items": {
            "kr": items["kr"], "server_rows": items["server_rows"], "kr_only(add)": len(items["missing_ids"]),
            "kr_only_unhandled_type(add, native loader drops)": len(items["missing_unhandled_type"]),
            "both": items["common"], "values_differ(update)": items["diff_items"], "field_counts": items["diff_fields"],
            "server_only(kept)": len(items["server_only"]), "limit_rows_kr": items["kr_limit_rows"],
            "limit_rows_server": items["server_limit_rows"], "enchant_mismatch": len(items["enchant_mismatch"]),
        },
        "cache08_stock": {
            "kr_products": stock["kr"], "server_products": stock["server"], "diff_products": stock["diff_products"],
            "blocked_products": stock["blocked_products"], "blocked_items": stock["blocked_items"],
            "group_mismatch": len(stock["group_mismatch"]), "car_id_mismatch": len(stock["car_id_mismatch"]),
        },
        "cache12_transform": {
            "kr_db_recipes": recipes["kr"], "server": recipes["server"], "kr_only(add)": len(recipes["missing"]),
            "values_differ(update)": len(recipes["diff"]), "server_only(kept)": len(recipes["server_only"]),
            "skipped": recipes["skipped"],
        },
    }, items, stock, recipes


def backup(cur, instance):
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    folder = BACKUP_ROOT / instance / stamp
    folder.mkdir(parents=True, exist_ok=False)
    manifest = {}
    for table in TABLES:
        if cur.execute("SELECT OBJECT_ID(?, 'U')", "dbo." + table).fetchval() is None:
            manifest[table] = None
            continue
        cur.execute(f"SELECT * FROM dbo.[{table}]")
        names = [d[0] for d in cur.description]
        count = 0
        with (folder / f"{table}.csv").open("x", encoding="utf-8-sig", newline="") as out:
            writer = csv.writer(out)
            writer.writerow(names)
            while True:
                chunk = cur.fetchmany(2000)
                if not chunk:
                    break
                writer.writerows([["" if v is None else v for v in row] for row in chunk])
                count += len(chunk)
        manifest[table] = count
    (folder / "manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    return folder, manifest


def verify(cur, skip, unlock):
    """Real procedures against the KR cache dumps.  Returns (summary, problems)."""
    problems = []
    items = compare_items.compare(cur)
    if items["missing_ids"]:
        problems.append(f"{len(items['missing_ids'])} KR items still missing from GetItemList")
    if items["diff_items"]:
        problems.append(f"{items['diff_items']} items differ from the KR cache: {items['diff_fields']}")
    if items["enchant_mismatch"]:
        problems.append(f"enchant groups differ for {items['enchant_mismatch']}")
    stock = compare_stock.compare(cur)
    if stock["diff_products"] or stock["group_mismatch"] or stock["car_id_mismatch"]:
        problems.append(f"shop catalog no longer matches: {stock['diff_products']} products, "
                        f"{len(stock['group_mismatch'])} groups, {len(stock['car_id_mismatch'])} vehicles")
    expected_blocked = {25341, 26494} | ({26919, 26920, 26921, 27466} if not unlock else set())
    if set(stock["blocked_products"]) - expected_blocked:
        problems.append(f"unexpected blocked products {sorted(set(stock['blocked_products']) - expected_blocked)}")
    recipes = compare_transform.compare(cur, skip)
    if recipes["missing"] or recipes["diff"]:
        problems.append(f"recipes: {len(recipes['missing'])} missing, {len(recipes['diff'])} differ")
    summary = {
        "items": {"kr": items["kr"], "server_rows": items["server_rows"], "missing": len(items["missing_ids"]),
                  "differing": items["diff_items"], "server_only_kept": len(items["server_only"])},
        "stock": {"server_products": stock["server"], "kr_products": stock["kr"], "diff": stock["diff_products"],
                  "blocked_products": stock["blocked_products"], "blocked_items": stock["blocked_items"]},
        "recipes": {"server": recipes["server"], "kr": recipes["kr"], "missing": len(recipes["missing"]),
                    "differing": len(recipes["diff"])},
    }
    return summary, problems


def emit_standalone(path, skip, unlock, normalize=True):
    out = ["-- Generated by install-kr-definition-sync627.py --emit-standalone: staging data + kr-definition-sync627-items.sql",
           "-- Run in the GameDefinition database.  Not for the shared instance while servers run.", "GO"]
    for ddl in STAGE_DDL:
        out.append(ddl + ";")
    out.append(f"INSERT #KrSyncOptions VALUES ({1 if unlock else 0}, {1 if normalize else 0});")
    out.append("GO")
    for table, (columns, rows) in staging_data(skip).items():
        out.extend(L.insert_batches(table, stage_columns_sql(columns), rows))
        out.append("GO")
    out.append(SQL_FILE.read_text(encoding="utf-8"))
    out.append("GO\nSELECT * FROM #KrSyncLog;\nGO")
    Path(path).write_text("\n".join(out), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--instance", default=L.SHARED)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    parser.add_argument("--skip-recipes", default="6615,6616")
    parser.add_argument("--unlock-unhandled-types", action="store_true")
    parser.add_argument("--keep-base-text", action="store_true")
    parser.add_argument("--emit-standalone")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    skip = tuple(int(x) for x in args.skip_recipes.split(",") if x.strip())
    if args.emit_standalone:
        emit_standalone(args.emit_standalone, skip, args.unlock_unhandled_types, not args.keep_base_text)
        print("written", args.emit_standalone)
        return
    if args.apply and args.instance == L.SHARED and not args.servers_stopped:
        parser.error("--apply on the shared instance needs --servers-stopped")
    RESULT_DIR.mkdir(parents=True, exist_ok=True)
    connection = L.connect(args.instance, "GameDefinition")
    cur = connection.cursor()
    result = {"instance": args.instance, "mode": "apply" if args.apply else "dry-run", "skip_recipes": skip,
              "unlock_unhandled_types": args.unlock_unhandled_types}
    try:
        result["batches_parse_checked"] = parse_check(cur)
        connection.rollback()
        result["plan"], *_ = plan(cur, skip)
        connection.rollback()
        if not args.apply:
            print(json.dumps(result, ensure_ascii=False, indent=1))
            (RESULT_DIR / f"{args.instance}-dry-run.json").write_text(
                json.dumps(result, ensure_ascii=False, indent=1), encoding="utf-8")
            return
        folder, manifest = backup(cur, args.instance)
        connection.rollback()
        result["backup"] = {"folder": str(folder), "rows": manifest}
        cur.execute("SET XACT_ABORT ON")
        result["staged"] = stage(cur, skip, args.unlock_unhandled_types, not args.keep_base_text)
        for batch in batches():
            cur.execute(batch)
        result["log"] = {step: rows for step, rows in
                         [tuple(r) for r in cur.execute("SELECT Step, [Rows] FROM #KrSyncLog")]}
        result["verify"], problems = verify(cur, skip, args.unlock_unhandled_types)
        if problems:
            connection.rollback()
            result["problems"] = problems
            result["committed"] = False
        else:
            from wave3_common import assert_no_lob_result_columns  # post-install: no MAX/LOB result column (server row buffer)
            assert_no_lob_result_columns(cur)
            connection.commit()
            result["committed"] = True
    except BaseException:
        connection.rollback()
        raise
    finally:
        connection.close()
    out = RESULT_DIR / f"{args.instance}-apply-{datetime.now().strftime('%Y%m%d-%H%M%S')}.json"
    out.write_text(json.dumps(result, ensure_ascii=False, indent=1), encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False, indent=1))
    if result.get("problems"):
        sys.exit(1)


if __name__ == "__main__":
    main()
