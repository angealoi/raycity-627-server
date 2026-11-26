"""Restore exact 627 under-neon and emblem item definitions in LocalDB."""

import argparse
from collections import Counter
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path


RUN = Path(__file__).resolve().parent


def install_emblem_options(sql):
    path = RUN.parent / "627-original-analysis/db-seeds/option-values.csv"
    definitions = {763: [], 764: []}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            group = int(row["option_group_id"])
            if group in definitions:
                ordinal, key = int(row["ordinal"]), row["db_key_candidate"]
                if ordinal != len(definitions[group]) or row["serialized_key"] != "op" + key:
                    raise RuntimeError("The original emblem option order or key changed")
                definitions[group].append((key, float(row["value"])))
    if [len(values) for values in definitions.values()] != [6, 7]:
        raise RuntimeError("The original emblem option groups changed")

    sql.execute("""
        IF OBJECT_ID('dbo.RC627_EmblemOption', 'U') IS NULL
            CREATE TABLE dbo.RC627_EmblemOption (
                GroupID int NOT NULL, Ordinal int NOT NULL,
                Ops nvarchar(255) NOT NULL, Value real NOT NULL,
                PRIMARY KEY (GroupID, Ordinal)
            );
        DELETE FROM dbo.RC627_EmblemOption;
    """)
    sql.executemany("INSERT INTO dbo.RC627_EmblemOption VALUES (?,?,?,?)", [
        (group, ordinal, key, value)
        for group, values in definitions.items() for ordinal, (key, value) in enumerate(values)
    ])
    sql.execute("""
        ALTER PROCEDURE dbo.GetOptionDef @PerfOptionGroupIDX int AS
        BEGIN
            SET NOCOUNT ON;
            IF EXISTS (SELECT 1 FROM dbo.RC627_EmblemOption WHERE GroupID=@PerfOptionGroupIDX)
                SELECT Ops, Value FROM dbo.RC627_EmblemOption WHERE GroupID=@PerfOptionGroupIDX ORDER BY Ordinal;
            ELSE
                SELECT Ops, Value FROM dbo.RC_GetOptionDef WHERE PerfOptionGroupIDX=@PerfOptionGroupIDX;
        END;
    """)
    for group, expected in definitions.items():
        actual = [tuple(row) for row in sql.execute("EXEC dbo.GetOptionDef ?", group)]
        if actual != expected:
            raise RuntimeError(f"Emblem option group {group} did not round trip")
    return {group: len(values) for group, values in definitions.items()}


def install(sql):
    source = import_module("install-kr-shop-items")
    repair = import_module("repair-kr-stock-item-conflicts")
    archive, cache = source.archived_definitions()
    item_ids = sorted(
        item for item, definition in archive.items()
        if definition["item_class"] == "ItemDefEquip" and definition["col03"] in {"126", "127"}
    )
    definitions, options = source.project_items(archive, cache, item_ids)
    if Counter(row[2] for row in definitions) != {126: 121, 127: 2}:
        raise RuntimeError("The archived KR appearance catalog changed")
    scope = set(item_ids)
    old_definitions = {row[0]: tuple(row) for row in sql.execute("EXEC dbo.GetItemList") if row[0] in scope}
    old_options = Counter(tuple(row) for row in sql.execute("""
        SELECT ItemID, optionIDX, [option] FROM dbo.RC_GetItemEquipOptionList
    """) if row[0] in scope)
    expected_options = Counter(options)
    changed = {row[0] for row in definitions if old_definitions.get(row[0]) != row}
    changed.update(row[0] for row in (old_options - expected_options) | (expected_options - old_options))
    owned = repair.owned_items(sql, sorted(changed))
    if owned:
        raise RuntimeError(f"Appearance definition repairs would change owned items: {sorted(owned)}")
    if changed:
        repair.save_definitions(
            sql, [row for row in definitions if row[0] in changed],
            [row for row in options if row[0] in changed], source.COLUMNS, "RC627_LegacyAppearanceItem",
        )
    return {"definitions": len(definitions), "changed": len(changed), "option_rows": len(options),
            "emblem_effects": install_emblem_options(sql)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDefinition", 1
        ):
            raise RuntimeError("Expected the restored local definition database")
        try:
            result = install(sql)
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, **result}))


if __name__ == "__main__":
    main()
