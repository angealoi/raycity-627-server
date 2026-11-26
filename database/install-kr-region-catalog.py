"""Install the 627 region identities in the copied GameDefinition database."""

import argparse
from collections import Counter
from contextlib import closing
import csv
import importlib.util
import json
from pathlib import Path
import re


RUN = Path(__file__).resolve().parent
ANALYSIS = RUN.parent / "627-original-analysis"
CATALOG = ANALYSIS / "static-audit/field-db-projection/region-cached-columns.csv"
ASSETS = ANALYSIS / "resources/extracted/Data/fieldinfo"
REFERENCES = (
    ("GameDB00.dbo.RC_CharacterInfo", "StartPos_FieldCode / 65536"),
    ("GameDB00.dbo.RC_CharacterInfo", "StartPos_TownCode"),
    ("dbo.RC_GetRegenPosList", "RegionId"),
    ("dbo.RC_NpcResList", "ResRegion"),
    ("dbo.RC_GetDealShopPolList", "RegionCode"),
)
ROW_NAMES = ("code", "type", "bounds", "channel_count", "channel_load_threshold")


def load_catalog():
    with CATALOG.open(encoding="utf-8-sig", newline="") as source:
        entries = list(csv.reader(source))[1:]
    catalog = {name: (int(code), int(kind)) for code, kind, name in entries}
    if len(catalog) != len(entries) or len({v[0] for v in catalog.values()}) != len(catalog):
        raise ValueError("Duplicate 627 region name or ID")
    return catalog


def archive_bounds(name):
    region = ASSETS / f"{name}.jmd"
    tiles = []
    for path in region.glob("*/*_info.0m"):
        match = re.fullmatch(re.escape(name) + r"_(\d{4})_(\d{4})_info\.0m", path.name)
        if not match or path.parent.name != path.name.removesuffix("_info.0m"):
            raise ValueError(f"Unexpected region tile filename: {path}")
        tiles.append(tuple(map(int, match.groups())))
    if not tiles:
        raise ValueError(f"Missing fieldinfo tiles for {name}")
    xs, ys = zip(*tiles)
    return min(xs), max(xs), min(ys), max(ys)


def local_connection():
    spec = importlib.util.spec_from_file_location("local_restore", RUN / "restore-590.py")
    restore = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(restore)
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-F]+\\tsql\\query", pipe, re.IGNORECASE):
        raise ValueError("Expected the isolated LocalDB named pipe")
    return restore.pyodbc.connect(
        f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=GameDefinition;Trusted_Connection=Yes;",
        autocommit=False, timeout=5,
    )


def decode_row(row):
    code, kind, _, min_x, max_x, min_y, max_y, channels, load = row
    return code, kind, (min_x, max_x, min_y, max_y), channels, load


def as_record(row):
    return dict(zip(ROW_NAMES, row))


def reconcile(connection, apply):
    sql = connection.cursor()
    if tuple(sql.execute(
        "SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)"
    ).fetchone()) != ("GameDefinition", 1):
        raise RuntimeError("Expected the restored local definition database")
    original = [tuple(row) for row in sql.execute("""
        SELECT RegionCode, RegionType, RegionName, minX, maxX, minY, maxY, smallint1, smallint2
          FROM dbo.RC_RegionTable WITH (UPDLOCK, HOLDLOCK)
    """)]
    catalog = load_catalog()
    old = {row[2]: decode_row(row) for row in original}
    if len(old) != len(original) or set(old) != catalog.keys() - {"gr"}:
        raise ValueError("Restored region names do not match the archived 627 regions")
    expected = {}
    for name, (old_code, old_kind, bounds, channels, load) in old.items():
        region_code, region_kind = catalog[name]
        min_x, max_x, min_y, max_y = bounds
        ax0, ax1, ay0, ay1 = archive_bounds(name)
        expected[name] = (
            region_code, region_kind,
            (min(min_x, ax0), max(max_x, ax1), min(min_y, ay0), max(max_y, ay1)),
            channels, load,
        )

    legacy_codes = sorted({region[0] for name, region in old.items()
                           if region[0] != expected[name][0]})
    report_references = {}
    if legacy_codes:
        placeholders = ",".join("?" for _ in legacy_codes)
        for table, ref in REFERENCES:
            hits = [tuple(row) for row in sql.execute(f"""
                SELECT {ref}, COUNT_BIG(*)
                  FROM {table}
                 WHERE ({ref}) IN ({placeholders})
                 GROUP BY {ref}
            """, *legacy_codes)]
            report_references[f"{table}: {ref}"] = hits
            if hits:
                raise RuntimeError(f"Existing rows require individual region mapping in {table}: {hits}")
        area_regions = sql.execute("SELECT node0, COUNT_BIG(*) FROM dbo.RC_GetAreaList GROUP BY node0")
        area_hits = [(int(value.strip() or "0"), count) for value, count in area_regions
                     if value is not None and int(value.strip() or "0") in legacy_codes]
        report_references["dbo.RC_GetAreaList: node0"] = area_hits
        if area_hits:
            raise RuntimeError(f"Existing areas require individual region mapping: {area_hits}")

    changes = [
        {"name": name, "before": as_record(row), "after": as_record(expected[name])}
        for name, row in sorted(old.items()) if row != expected[name]
    ]
    if apply:
        for item in changes:
            name = item["name"]
            code, kind, coordinates, _, _ = expected[name]
            sql.execute("""
                UPDATE dbo.RC_RegionTable
                   SET RegionCode=?, RegionType=?, minX=?, maxX=?, minY=?, maxY=?
                 WHERE RegionName=?
            """, code, kind, *coordinates, name)
            if sql.rowcount != 1:
                raise RuntimeError(f"Region row changed concurrently: {name}")
        rows = [tuple(row) for row in sql.execute("EXEC dbo.GetRegionList")]
        if len(rows) != len(expected) or {row[2]: decode_row(row) for row in rows} != expected:
            raise RuntimeError("GetRegionList returned unexpected rows")
    return {
        "applied": apply, "regions": len(expected),
        "excluded_region": {"name": "gr", "code": catalog["gr"][0], "type": catalog["gr"][1]},
        "legacy_duplicate_ids": [code for code, count in Counter(r[0] for r in old.values()).items()
                                 if count > 1],
        "legacy_references": report_references, "changes": changes,
        "result": {name: as_record(row) for name, row in sorted(expected.items())},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    with closing(local_connection()) as connection:
        report = reconcile(connection, args.apply)
        if args.apply:
            connection.commit()
        else:
            connection.rollback()
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
