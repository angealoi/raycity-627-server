"""Use archived 627 Korean labels for matching products and item definitions."""

import argparse
from collections import Counter, defaultdict
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path
import sys


RUN = Path(__file__).resolve().parent
AUDIT = RUN.parent / "627-original-analysis/static-audit"
sys.path.insert(0, str(RUN.parent / "627-original-analysis/tools"))
from export_db_seeds import Reader
from export_remaining_caches import stocks


def text_fits(value, capacity):
    return len(value.encode("utf-16le")) <= capacity * 2


def archived_items():
    path = AUDIT / "item-db-projection/get-item-list-values.csv"
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    counts = Counter(int(row["col01"]) for row in rows)
    return {
        (int(row["col01"]), int(row["col03"])): (row["col02"], row["col08"])
        for row in rows if row["580_type_handled"] == "1" and counts[int(row["col01"])] == 1
    }


def archived_products():
    path = RUN.parent / "627-original-analysis/resources/loose/DataSub/data08.0m.decoded.bin"
    reader = Reader(path.read_bytes())
    cache = stocks(reader)
    reader.check_end()
    return {key: cache["objects"][ref]["record"] for key, ref in cache["stock_index"].items()}


def item_rows(sql):
    kr_items = archived_items()
    rows = []
    for item, kind, old_name, old_description in sql.execute(
        "SELECT id, type, name, Descc FROM dbo.RC_GetItemList"
    ):
        text = kr_items.get((item, kind))
        if text and text[0] and text != (old_name, old_description):
            if text_fits(text[0], 255) and text_fits(text[1], 1000):
                rows.append((item, kind, *text))
    return rows


def product_rows(sql):
    kr_products = archived_products()
    contents = defaultdict(list)
    for stock, item, quantity, days in sql.execute("SELECT StockID, itemId, un1, Duration FROM dbo.RC_GetStockItemHave"):
        contents[stock].append((item, quantity, days))
    records = list(sql.execute("SELECT StockID, StockType, StockName, Description FROM dbo.RC_GetStockList"))
    counts = Counter(row[0] for row in records)
    rows = []
    for stock, kind, old_name, old_description in records:
        product = kr_products.get(stock)
        if product is None or counts[stock] != 1 or product["kind"] != kind:
            continue
        if not contents[stock] or sorted(contents[stock]) != sorted(product["contents"]):
            continue
        name, description = product["names"]
        if name and (name, description) != (old_name, old_description):
            if text_fits(name, 255) and text_fits(description, 1000):
                rows.append((stock, kind, name, description))
    return rows


def install_view_source(sql, base, overlay, procedure, key, kind, name, description, rows):
    columns = [row[0] for row in sql.execute(
        "SELECT name FROM sys.columns WHERE object_id=OBJECT_ID(?) ORDER BY column_id", "dbo." + base
    )]
    if not {key, kind, name, description}.issubset(columns):
        raise RuntimeError(f"Unexpected columns for {base}")
    sql.execute(f"""
        IF OBJECT_ID('dbo.{overlay}', 'U') IS NULL
            CREATE TABLE dbo.{overlay} (
                SourceID bigint NOT NULL, SourceType int NOT NULL, KoreanName nvarchar(255) NOT NULL,
                KoreanDescription nvarchar(1000) NOT NULL, PRIMARY KEY(SourceID, SourceType)
            )
    """)
    sql.execute(f"DELETE FROM dbo.{overlay}")
    if rows:
        sql.executemany(f"INSERT INTO dbo.{overlay} VALUES (?,?,?,?)", rows)
    text_columns = {name: "KoreanName", description: "KoreanDescription"}
    fields = []
    for column in columns:
        quoted = "[" + column.replace("]", "]]") + "]"
        if column in text_columns:
            fields.append(f"COALESCE(K.{text_columns[column]}, S.{quoted}) AS {quoted}")
        else:
            fields.append(f"S.{quoted}")
    sql.execute(f"""
        ALTER PROCEDURE dbo.{procedure} AS
        BEGIN
            SET NOCOUNT ON;
            SELECT {', '.join(fields)}
              FROM dbo.{base} AS S
              LEFT JOIN dbo.{overlay} AS K ON K.SourceID=S.[{key}] AND K.SourceType=S.[{kind}];
        END
    """)
    key_index, kind_index = columns.index(key), columns.index(kind)
    name_index, description_index = columns.index(name), columns.index(description)
    result = sql.execute(f"EXEC dbo.{procedure}")
    if [column[0] for column in result.description] != columns:
        raise RuntimeError(f"Return columns changed for {procedure}")
    expected = {(item, item_type): (title, body) for item, item_type, title, body in rows}
    returned = {}
    for row in result:
        identity = row[key_index], row[kind_index]
        if identity in expected:
            returned[identity] = row[name_index], row[description_index]
    if returned != expected:
        raise RuntimeError(f"Korean text round trip failed for {procedure}")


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
            products = product_rows(sql)
            definitions = item_rows(sql)
            install_view_source(
                sql, "RC_GetStockList", "RC627_KoreanStockText", "GetStockList",
                "StockID", "StockType", "StockName", "Description", products,
            )
            install_view_source(
                sql, "RC_GetItemList", "RC627_KoreanItemText", "GetItemList",
                "id", "type", "name", "Descc", definitions,
            )
            if args.apply:
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, "stock_text_rows": len(products), "item_text_rows": len(definitions)}))


if __name__ == "__main__":
    main()
