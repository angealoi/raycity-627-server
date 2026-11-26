"""Restore the verified 627 cook, wheel, and single-outcome lottery recipes."""

import argparse
from collections import defaultdict
from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
from xml.etree import ElementTree


RUN = Path(__file__).resolve().parent


def recipes():
    archive = RUN.parent / "627-original-analysis/static-audit/caches/data12.json"
    by_kind = defaultdict(list)
    for row in json.loads(archive.read_bytes())["rows"]:
        by_kind[row[0][1]].append(row)
    return by_kind


def generated_wheels(cook, item_types):
    # GameServer 0x6C1ED0 builds type 6 from a type-1 recipe's first
    # material when it is a wheel and the original recipe has one product.
    return sorted(
        [[header[0] + 100000, 6, 100000], inputs[:1], outputs]
        for header, inputs, outputs in cook
        if len(inputs) == 2 and len(outputs) == 1 and item_types.get(inputs[0][0]) == 103
    )


def single_outcome_lotteries(catalog):
    # The native lottery draw uses RNG modulo the last cumulative weight.
    # A single outcome always wins, for any positive weight.
    return [row for row in catalog[3] if len(row[1]) == len(row[2]) == 1 and row[1][0][1] == 1]


def options_by_item(rows, ids):
    result = defaultdict(list)
    for item, option, slot in rows:
        if item in ids:
            result[item].append((option, slot))
    return result


def install(sql):
    catalog = recipes()
    cook = catalog[1]
    lotteries = single_outcome_lotteries(catalog)
    binding = import_module("install-kr-bind-catalog")
    items = import_module("install-kr-shop-items")
    repair = import_module("repair-kr-stock-item-conflicts")
    stock = import_module("install-kr-stock-catalog")
    source, cache = items.archived_definitions()
    published = cook + lotteries
    ids = binding.recipe_item_ids(published) - {0}
    missing = ids - source.keys()
    supported = ids - missing
    if any(source[item]["580_type_handled"] != "1" for item in supported):
        raise RuntimeError("The item loader does not handle a referenced 627 definition")
    if any(item in missing for _, _, outputs in published for item, _ in outputs):
        raise RuntimeError("Some cook products are missing from the item archive")
    if generated_wheels(cook, {item: int(source[item]["col03"]) for item in supported}) != sorted(catalog[6]):
        raise RuntimeError("Native wheel derivation differs from the archived 627 recipes")

    definitions, options = items.project_items(source, cache, sorted(supported))
    projected = {row[0]: row for row in definitions}
    desired_options = options_by_item(options, supported)
    current = {row[0]: tuple(row) for row in sql.execute("EXEC dbo.GetItemList") if row[0] in ids}
    current_options = options_by_item(sql.execute("EXEC dbo.GetItemEquipOptionList"), supported)
    if missing & current.keys():
        raise RuntimeError("A legacy item shares an ID with an unresolved 627 material")
    columns = [name.strip() for name in items.COLUMNS.split(",")]
    repairable = columns.index("IsRepairable")
    for item, old in current.items():
        if not source[item]["col19"]:
            row = projected[item]
            projected[item] = (*row[:repairable], old[repairable], *row[repairable + 1:])
    changed = sorted(
        item for item, row in projected.items()
        if row != current.get(item) or sorted(current_options[item]) != sorted(desired_options[item])
    )
    owned = repair.owned_items(sql, changed) | binding.equipped_paints(sql, changed)
    corrected_owned_models = {}
    for item in owned:
        old, new = current[item], projected[item]
        if old[2] != new[2]:
            raise RuntimeError(f"Item {item} is already owned with an incompatible class")
        if set(current_options[item]) - set(desired_options[item]):
            raise RuntimeError(f"Item {item} is already owned with incompatible equipment options")
        if old[20] != new[20]:
            if item != 10681 or (old[19], new[19], new[2]) != (87, 87, 110):
                raise RuntimeError(f"Item {item} already exists with an unverified equipment model")
            parts = items.ARCHIVE / "resources/extracted/Data/car/je98.jmd/headlight"
            model = ElementTree.parse(parts / "list.xml").find(f"./part[@id='{new[20]}']")
            if model is None or not all((parts / f"{model.attrib['mesh']}_{lod}.0m").is_file() for lod in range(3)):
                raise RuntimeError("The archived JE98 headlight asset was not found")
            corrected_owned_models[item] = {"old_EquipID": old[20], "new_EquipID": new[20], "mesh": model.attrib["mesh"]}

    plans = [
        projected[item] for item in changed
        if projected[item] != current.get(item) or sorted(current_options[item]) != sorted(desired_options[item])
    ]
    plan_ids = {row[0] for row in plans}
    stock_before = stock.verify(sql)["active_products"]
    if plans:
        repair.save_definitions(
            sql, plans, [row for row in options if row[0] in plan_ids],
            items.COLUMNS, "RC627_LegacyCookItem",
        )

    stored_order = options_by_item(
        sql.execute(
            "SELECT ItemID,OptionID,OptionSlot FROM dbo.RC627_BindEquipOptionOrder ORDER BY ItemID,Ordinal"
        ), supported,
    )
    order_rows = []
    for item, order in desired_options.items():
        if stored_order.get(item, []) == order:
            continue
        if item in stored_order:
            raise RuntimeError(f"Existing 627 equipment order conflicts for item {item}")
        order_rows.extend((item, ordinal, option, slot) for ordinal, (option, slot) in enumerate(order))
    if order_rows:
        sql.executemany("INSERT dbo.RC627_BindEquipOptionOrder VALUES (?,?,?,?)", order_rows)
    actual = options_by_item(sql.execute("EXEC dbo.GetItemEquipOptionList"), supported)
    if any(actual[item] != desired_options[item] for item in supported):
        raise RuntimeError("The cook equipment option order did not round-trip")
    if stock.verify(sql)["active_products"] != stock_before:
        raise RuntimeError("The cook catalog changed the active shop stock count")

    import_module("install-kr-quest-content").install_recipes(sql, published)
    stored = {tuple(row) for row in sql.execute("EXEC dbo.GetItemTransform") if row[1] in (1, 3, 6)}
    if stored != {tuple(header) for header, _, _ in published}:
        raise RuntimeError("The native recipe headers are incomplete or contain explicit wheel rows")

    return {
        "cook_recipes": len(cook), "wheel_recipes_generated_by_native_loader": len(catalog[6]),
        "single_outcome_lotteries": [header[0] for header, _, _ in lotteries],
        "referenced_definitions": len(ids), "imported_definitions": sorted(supported - current.keys()),
        "updated_definitions": sorted(plan_ids & current.keys()), "ordered_option_rows_added": len(order_rows),
        "corrected_owned_item_models": corrected_owned_models, "active_stock_products": stock_before,
        "undefined_original_materials": sorted(missing),
        "recipes_with_undefined_materials": [
            header[0] for header, inputs, _ in cook if any(item in missing for item, _ in inputs)
        ],
    }


def verify_cache(folder):
    binding = import_module("install-kr-bind-catalog")
    items = import_module("install-kr-shop-items")
    native = import_module("verify-kr-stock-cache")
    codec = import_module("cache627-stock")
    transform = import_module("export_remaining_caches").transform
    pid, packed = native.read_native(folder, 12)
    reader = items.Reader(codec.decode_wrapper(packed, 0)[0])
    live = json.loads(json.dumps(transform(reader)["rows"]))
    reader.check_end()
    catalog = recipes()
    results = {}
    for kind in (1, 2, 3, 6):
        reference = single_outcome_lotteries(catalog) if kind == 3 else catalog[kind]
        expected = {row[0][0]: row for row in reference}
        actual_rows = [row for row in live if row[0][1] == kind]
        actual = {row[0][0]: row for row in actual_rows}
        results[kind] = {
            "reference_count": len(expected), "archive_total": len(catalog[kind]), "live_count": len(actual_rows),
            "duplicates": len(actual_rows) - len(actual),
            "missing": sorted(expected.keys() - actual.keys()), "extra": sorted(actual.keys() - expected.keys()),
            "different": sorted(item for item in expected.keys() & actual.keys() if expected[item] != actual[item]),
        }
    item_pid, packed_items = native.read_native(folder, 4)
    if item_pid != pid:
        raise RuntimeError("The server restarted between recipe and item cache checks")
    reader = items.Reader(codec.decode_wrapper(packed_items, 0)[0])
    live_items = items.items(reader)
    reader.check_end()
    _, original = items.archived_definitions()
    differences = {}
    unresolved = []
    item_ids = binding.recipe_item_ids(catalog[1] + single_outcome_lotteries(catalog)) - {0}
    for item in sorted(item_ids):
        reference_index = original["item_index"].get(item)
        if reference_index is None:
            unresolved.append(item)
            continue
        expected = original["objects"][reference_index]
        actual = live_items["objects"].get(live_items["item_index"].get(item))
        if actual is None:
            differences[item] = ["missing"]
        elif actual["class"] != expected["class"]:
            differences[item] = ["class"]
        elif actual != expected:
            differences[item] = [
                field for field, value in expected["record"].items() if actual["record"][field] != value
            ]
    return {"game_server_pid": pid, "types": results,
            "items": {"referenced": len(item_ids), "undefined_in_reference": unresolved, "different": differences}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--apply", action="store_true")
    modes.add_argument("--verify-attempt")
    args = parser.parse_args()
    if args.verify_attempt:
        folder = (RUN / args.verify_attempt).resolve()
        if folder.parent != RUN:
            raise RuntimeError("Expected an isolated server run directory")
        result = verify_cache(folder)
    else:
        local = import_module("install-kr-region-catalog")
        with closing(local.local_connection()) as connection:
            sql = connection.cursor()
            check = sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()
            if tuple(check) != ("GameDefinition", 1):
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
        result["applied"] = args.apply
    print(json.dumps(result))
    if args.verify_attempt and (
        result["items"]["different"] or any(
            row["duplicates"] or row["missing"] or row["extra"] or row["different"]
            for row in result["types"].values()
        )
    ):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
