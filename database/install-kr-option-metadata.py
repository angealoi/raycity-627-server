"""Restore the linked enchant and saver-rune definitions from the local 627 caches."""

import argparse
from collections import Counter, defaultdict
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent


def install_rows(sql, table, rows):
    existing = [tuple(row) for row in sql.execute(f"SELECT * FROM dbo.{table}")]
    if existing:
        if Counter(existing) != Counter(rows):
            raise RuntimeError(f"{table} differs from the archived metadata")
        return
    if rows:
        marks = ",".join("?" for _ in rows[0])
        sql.executemany(f"INSERT INTO dbo.{table} VALUES ({marks})", rows)


def install(sql):
    items = import_module("install-kr-shop-items")
    binding = import_module("install-kr-bind-catalog")
    _, reference = items.archived_definitions()
    item_definitions = {
        item: reference["objects"][object_id]
        for item, object_id in reference["item_index"].items()
    }
    enchant_item_groups = {
        item: entry["record"]["class_fields"][1] for item, entry in item_definitions.items()
        if entry["class"] == "ItemDefEnchant"
    }
    rune_item_groups = {
        item: entry["record"]["class_fields"][1] for item, entry in item_definitions.items()
        if entry["class"] == "ItemDefSaverRune"
    }
    rule_groups = defaultdict(list)
    with (items.ARCHIVE / "db-seeds/enchant-projection.csv").open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            group = int(row["enchant_group_id"])
            ordinal = int(row["ordinal"])
            rule_groups[group].append((group, ordinal, *(int(row[f"db_col{i}"]) for i in range(3, 11))))
    if {group for groups in enchant_item_groups.values() for group in groups} != set(rule_groups):
        raise RuntimeError("The item definitions and enchant rule groups do not agree")
    rune_options = {}
    for groups in rune_item_groups.values():
        for group, options in groups:
            if group in rune_options and rune_options[group] != options:
                raise RuntimeError(f"Saver-rune group {group} has inconsistent options")
            rune_options[group] = options

    recipes = binding.binding_recipes()
    equipment_order = {
        item: [(option, slot) for slot, choices in enumerate(entry["record"]["class_fields"][3:], 1)
               for option in choices]
        for item in sorted(binding.recipe_item_ids(recipes))
        if (entry := item_definitions[item])["class"] == "ItemDefEquip"
    }
    raw_options = binding.equipment_options(sql.execute(
        "SELECT ItemID,optionIDX,[option] FROM dbo.RC_GetItemEquipOptionList"
    ), equipment_order)
    if any(raw_options[item] != Counter(order) for item, order in equipment_order.items()):
        raise RuntimeError("The type-2 equipment options need reconciliation before setting their order")

    source = (RUN / "item627-option-metadata.sql").read_text(encoding="utf-8")
    commands = [part.strip() for part in re.split(r"(?im)^GO[ \t]*$", source) if part.strip()]
    for command in commands[:2]:
        sql.execute(command)
    tables = {
        "RC627_EnchantItemGroup": [(item, ordinal, group) for item, groups in enchant_item_groups.items()
                                   for ordinal, group in enumerate(groups)],
        "RC627_EnchantRule": [rule for rules in rule_groups.values() for rule in rules],
        "RC627_RuneItemGroup": [(item, ordinal, group) for item, groups in rune_item_groups.items()
                                for ordinal, (group, _) in enumerate(groups)],
        "RC627_RuneGroupOption": [(group, ordinal, option) for group, options in rune_options.items()
                                  for ordinal, option in enumerate(options)],
        "RC627_BindEquipOptionOrder": [(item, ordinal, option, slot) for item, order in equipment_order.items()
                                       for ordinal, (option, slot) in enumerate(order)],
    }
    for table, rows in tables.items():
        install_rows(sql, table, rows)
    for command in commands[2:]:
        sql.execute(command)

    for item, groups in enchant_item_groups.items():
        actual = [tuple(row) for row in sql.execute("EXEC dbo.GetEnchantList ?", item)]
        expected = [(rule[1], rule[0], *rule[2:]) for group in groups for rule in rule_groups[group]]
        if actual != expected:
            raise RuntimeError(f"Enchant item {item} did not round-trip through its native SQL procedure")
    for procedure, expected in (
        ("GetRuneOptionHave", [(ordinal, group, item) for item, ordinal, group in tables["RC627_RuneItemGroup"]]),
        ("GetRuneOptionGroupHave", tables["RC627_RuneGroupOption"]),
    ):
        indices = (2, 0) if procedure == "GetRuneOptionHave" else (1, 0)
        if procedure == "GetRuneOptionGroupHave":
            expected = [(ordinal, group, option) for group, ordinal, option in expected]
        rows = [tuple(row) for row in sql.execute(f"EXEC dbo.{procedure}")]
        if rows != sorted(expected, key=lambda row: tuple(row[i] for i in indices)):
            raise RuntimeError(f"{procedure} differs from the ordered rune definitions")
    actual_options = defaultdict(list)
    for item, option, slot in sql.execute("EXEC dbo.GetItemEquipOptionList"):
        if item in equipment_order:
            actual_options[item].append((option, slot))
    if any(actual_options[item] != order for item, order in equipment_order.items()):
        raise RuntimeError("Equipment option order differs from the archived item definition")
    return {
        "enchant_items": len(enchant_item_groups),
        "enchant_groups": len(rule_groups),
        "rune_items": len(rune_item_groups),
        "rune_groups": len(rune_options),
        "rows": {table: len(rows) for table, rows in tables.items()},
    }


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
            raise RuntimeError("Expected the isolated local definition database")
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
