"""Recover item definitions referenced by 627 stock that the 580 loader supports."""

import argparse
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path
import sys


RUN = Path(__file__).resolve().parent
ARCHIVE = RUN.parent / "627-original-analysis"
sys.path.insert(0, str(ARCHIVE / "tools"))
from export_db_seeds import Reader
from export_remaining_caches import items

COLUMNS = """
    id, name, type, BuyPrice, SellPrice, MaxStackCnt, Bonding, Descc, unknow6,
    IconID, ItemGrade, IconName, ReqUserLevel, ReqCarLevel, ReqCarClass, CanUse2,
    EnduranceMax, EnduranceDecRate, IsRepairable, CarID, EquipID, BingoID, QuestID,
    SkillID, CharmType
""".replace("\n", "")


def references():
    cache = import_module("cache627-stock")
    wire, _ = cache.reference_stock_preview()
    stock = cache.decode_stock(cache.decode_wrapper(wire, 0)[0], cache.KR_SLOTS)
    return {
        item
        for ref in stock["stock_index"].values()
        for item, _, _ in stock["objects"][ref]["record"]["contents"]
    }


def archived_definitions():
    path = ARCHIVE / "static-audit/item-db-projection/get-item-list-values.csv"
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = {int(row["col01"]): row for row in csv.DictReader(stream)}
    path = ARCHIVE / "resources/loose/DataSub/data04.0m.decoded.bin"
    reader = Reader(path.read_bytes())
    decoded = items(reader)
    reader.check_end()
    if set(rows) != set(decoded["item_index"]):
        raise RuntimeError("SQL projection and 627 item archive differ")
    return rows, decoded


def project_items(rows, cache, item_ids):
    definitions = []
    options = []
    for item in item_ids:
        projected = rows[item]
        values = [projected[f"col{index:02d}"] for index in range(1, 26)]
        definition = tuple(
            value if index in (2, 8, 12) else int(value or 0)
            for index, value in enumerate(values, 1)
        )
        definitions.append(definition)
        if projected["item_class"] == "ItemDefEquip":
            source = cache["objects"][cache["item_index"][item]]["record"]["class_fields"]
            for group, members in enumerate(source[3:], 1):
                options.extend((item, option, group) for option in members)
    return definitions, options


def install(sql, product_refs):
    columns = [row[0] for row in sql.execute(
        "SELECT name FROM sys.columns WHERE object_id=OBJECT_ID('dbo.RC_GetItemList') ORDER BY column_id"
    )]
    if columns != [word.strip() for word in COLUMNS.split(",")]:
        raise RuntimeError("Unexpected legacy item result columns")
    existing = {row[0] for row in sql.execute("SELECT id FROM dbo.RC_GetItemList WITH (UPDLOCK,HOLDLOCK)")}
    missing = product_refs - existing
    rows, cache = archived_definitions()
    unknown = sorted(missing - rows.keys())
    unsupported = sorted(
        (item, int(rows[item]["col03"]))
        for item in missing & rows.keys() if rows[item]["580_type_handled"] != "1"
    )
    installable = sorted(item for item in missing & rows.keys() if rows[item]["580_type_handled"] == "1")
    definitions, options = project_items(rows, cache, installable)

    if definitions:
        params = ",".join("?" for _ in definitions[0])
        sql.executemany(f"INSERT INTO dbo.RC_GetItemList ({COLUMNS}) VALUES ({params})", definitions)
    if options:
        old_options = {row[0] for row in sql.execute("SELECT DISTINCT ItemID FROM dbo.RC_GetItemEquipOptionList")}
        if old_options & {row[0] for row in options}:
            raise RuntimeError("Missing items already have older equipment options")
        sql.executemany("INSERT INTO dbo.RC_GetItemEquipOptionList (ItemID, optionIDX, [option]) VALUES (?,?,?)", options)

    actual = {row[0] for row in sql.execute("SELECT id FROM dbo.RC_GetItemList")}
    if actual != existing | set(installable):
        raise RuntimeError("Item ID verification failed")
    return {"loaded": len(definitions), "option_rows": len(options), "unsupported": unsupported, "not_in_archive": unknown}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    product_refs = references()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDefinition", 1
        ):
            raise RuntimeError("Expected the restored local definition database")
        try:
            proof = install(sql, product_refs)
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, **proof}))


if __name__ == "__main__":
    main()
