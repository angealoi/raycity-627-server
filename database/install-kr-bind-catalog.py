"""Load the archived 627 binding recipes and reconcile their item definitions."""

import argparse
from collections import Counter, defaultdict
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path


RUN = Path(__file__).resolve().parent
ARCHIVE = RUN.parent / "627-original-analysis"


def binding_recipes():
    rows = json.loads((ARCHIVE / "static-audit/caches/data12.json").read_bytes())["rows"]
    return [row for row in rows if row[0][1] == 2]


def recipe_item_ids(recipes):
    return {item for _, inputs, products in recipes for item, _ in inputs + products}


def equipment_options(rows, ids):
    groups = defaultdict(Counter)
    for item, index, kind in rows:
        if item in ids:
            groups[item][(index, kind)] += 1
    return groups


def equipped_paints(sql, candidates):
    ids = set(candidates)
    if not ids:
        return set()
    marks = ",".join("?" for _ in ids)
    return {row[0] for row in sql.execute(f"""
        SELECT DISTINCT P.ItemID
          FROM GameDB00.dbo.RC_CarInfo AS C WITH (UPDLOCK,HOLDLOCK)
         CROSS APPLY (VALUES (C.PaintID_0),(C.PaintID_1),(C.PaintID_2)) AS P(ItemID)
         WHERE P.ItemID IN ({marks});
    """, *sorted(ids))}


def install(sql, recipes):
    items = import_module("install-kr-shop-items")
    repair = import_module("repair-kr-stock-item-conflicts")
    stock = import_module("install-kr-stock-catalog")
    quest = import_module("install-kr-quest-content")
    ids = recipe_item_ids(recipes)
    source, cache = items.archived_definitions()
    unsupported = {item for item in ids if source.get(item, {}).get("580_type_handled") != "1"}
    if unsupported:
        raise RuntimeError(f"Binding catalog includes unresolved item definitions: {sorted(unsupported)}")

    native_before = {row[0]: tuple(row) for row in sql.execute("EXEC dbo.GetItemList") if row[0] in ids}
    current_options = equipment_options(sql.execute("EXEC dbo.GetItemEquipOptionList"), ids)
    definitions, options = items.project_items(source, cache, sorted(ids))
    observed_options = equipment_options(options, ids)
    columns = [column.strip() for column in items.COLUMNS.split(",")]
    repairable = columns.index("IsRepairable")
    plans = {}
    field_changes = {}
    for definition in definitions:
        item = definition[0]
        current = native_before.get(item)
        if current is None:
            plans[item] = definition
            field_changes[item] = ["missing"]
            continue
        if not source[item]["col19"]:
            # data04 does not serialize repairability for non-equipment classes.
            definition = (*definition[:repairable], current[repairable], *definition[repairable + 1:])
        changes = [column for column, old, new in zip(columns, current, definition) if old != new]
        if current_options.get(item) != observed_options.get(item):
            changes.append("equip_options")
        if changes:
            plans[item] = definition
            field_changes[item] = changes

    checked = set(plans)
    owned = repair.owned_items(sql, sorted(checked)) | equipped_paints(sql, checked)
    # Dedupe the copied option catalog only when every existing option value survives.
    incompatible_owned = {
        item for item in owned
        if field_changes[item] != ["equip_options"]
        or current_options[item].keys() != observed_options[item].keys()
    }
    if incompatible_owned:
        raise RuntimeError(f"Reconciliation would reinterpret existing player items: {sorted(incompatible_owned)}")

    stock_before = stock.verify(sql)["active_products"]
    if plans:
        repair.save_definitions(
            sql, list(plans.values()), [row for row in options if row[0] in plans],
            items.COLUMNS, "RC627_LegacyBindItem",
        )
    if equipment_options(sql.execute("EXEC dbo.GetItemEquipOptionList"), ids) != observed_options:
        raise RuntimeError("The binding item option rows did not round-trip")
    if stock.verify(sql)["active_products"] != stock_before:
        raise RuntimeError("Changing the binding catalog affected the existing stock staging")

    quest.install_recipes(sql, recipes)
    stored = {tuple(row) for row in sql.execute("EXEC dbo.GetItemTransform") if row[1] == 2}
    if stored != {tuple(header) for header, _, _ in recipes}:
        raise RuntimeError("The native recipe headers did not round-trip")
    return {
        "type2_recipes": len(recipes),
        "type2_with_materials": sum(bool(inputs) for _, inputs, _ in recipes),
        "referenced_items": len(ids),
        "new_definitions": sorted(ids - native_before.keys()),
        "changed_definitions": field_changes,
        "owned_items_with_option_multiplicity_corrected": sorted(owned),
        "active_stock_products": stock_before,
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
            raise RuntimeError("Expected the isolated local content database")
        try:
            result = install(sql, binding_recipes())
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
