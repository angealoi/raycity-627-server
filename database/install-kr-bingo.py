"""Load the archived 627 Bingo definitions through the legacy SQL interface."""

import argparse
from contextlib import closing
from hashlib import sha256
from importlib import import_module
import json
from pathlib import Path
import sys


RUN = Path(__file__).resolve().parent
ANALYSIS = RUN.parent / "627-original-analysis"
sys.path.insert(0, str(ANALYSIS / "tools"))
from export_db_seeds import Reader
from export_remaining_caches import bingo

CACHE = ANALYSIS / "resources/loose/DataSub/data00.0m.decoded.bin"
CACHE_DIGEST = "b2f96db26a82c4f543840f27228045d4c46108d0de423e274f91354a59a8de46"
TABLES = {
    "RC627_BingoCard": (
        "CardID int NOT NULL PRIMARY KEY, Title nvarchar(100) NOT NULL, ItemID int NOT NULL, "
        "FlagA tinyint NOT NULL, FlagB tinyint NOT NULL, FlagC tinyint NOT NULL", 6,
    ),
    "RC627_BingoItem": (
        "CardID int NOT NULL, Ordinal int NOT NULL, "
        "Code int NOT NULL, ItemID int NOT NULL, Amount tinyint NOT NULL, Text nvarchar(100) NOT NULL, "
        "PRIMARY KEY (CardID, Ordinal)", 6,
    ),
    "RC627_BingoCell": (
        "CardID int NOT NULL, Ordinal int NOT NULL, "
        "Kind tinyint NOT NULL, Value int NOT NULL, CellIndex tinyint NOT NULL, PRIMARY KEY (CardID, Ordinal)", 5,
    ),
    "RC627_BingoReward": (
        "CardID int NOT NULL, Ordinal int NOT NULL, "
        "Kind tinyint NOT NULL, ValueA int NOT NULL, ValueB int NOT NULL, ValueC int NOT NULL, "
        "PRIMARY KEY (CardID, Ordinal)", 6,
    ),
}
QUERIES = {
    "GetBingoCardIDList": "SELECT CardID FROM dbo.RC627_BingoCard ORDER BY CardID",
    # The 580 loader reverses the last two card flags and the first two cell bytes.
    "GetBingoCard": (
        "SELECT Title, ItemID, FlagA, FlagC, FlagB FROM dbo.RC627_BingoCard WHERE CardID=@BingoCardID"
    ),
    "GetBingoReqItemList": (
        "SELECT Code, ItemID, Amount, Text FROM dbo.RC627_BingoItem WHERE CardID=@BingoCardID ORDER BY Ordinal"
    ),
    "GetBingoCellList": (
        "SELECT Ordinal, CellIndex, Value, Kind FROM dbo.RC627_BingoCell WHERE CardID=@BingoCardID ORDER BY Ordinal"
    ),
    "GetBingoRewardList": (
        "SELECT Ordinal, Kind, ValueA, ValueB, ValueC FROM dbo.RC627_BingoReward "
        "WHERE CardID=@BingoCardID ORDER BY Ordinal"
    ),
}


def archive_rows():
    payload = CACHE.read_bytes()
    if sha256(payload).hexdigest() != CACHE_DIGEST:
        raise ValueError("Unexpected unpacked 627 Bingo cache")
    reader = Reader(payload)
    source = bingo(reader)
    reader.check_end()
    groups = {name: [] for name in TABLES}
    for card_id, ref in sorted(source["cards"].items()):
        card = source["objects"][ref]["record"]
        groups["RC627_BingoCard"].append((card_id, card["title"], card["kind"], *card["flags"]))
        for ordinal, item in enumerate(card["items"]):
            groups["RC627_BingoItem"].append((card_id, ordinal, *source["objects"][item]["record"]))
        for ordinal, cell in enumerate(card["cells"]):
            index, kind, value = source["objects"][cell]["record"]
            groups["RC627_BingoCell"].append((card_id, ordinal, kind, value, index))
        for ordinal, reward in enumerate(card["rewards"]):
            groups["RC627_BingoReward"].append((card_id, ordinal, *source["objects"][reward]["record"]))
    if [len(rows) for rows in groups.values()] != [850, 13606, 13969, 2665]:
        raise ValueError("Unexpected number of 627 Bingo records")
    return groups


def install(connection, groups, apply):
    sql = connection.cursor()
    if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
        "GameDefinition", 1
    ):
        raise RuntimeError("Expected the restored local definition database")
    try:
        for table, (definition, width) in TABLES.items():
            sql.execute(f"IF OBJECT_ID('dbo.{table}', 'U') IS NULL CREATE TABLE dbo.{table} ({definition})")
            sql.execute(f"DELETE FROM dbo.{table}")
            params = ",".join("?" for _ in range(width))
            sql.executemany(f"INSERT INTO dbo.{table} VALUES ({params})", groups[table])
        for name, query in QUERIES.items():
            params = "" if name == "GetBingoCardIDList" else " @BingoCardID int"
            sql.execute(f"ALTER PROCEDURE dbo.{name}{params} AS BEGIN SET NOCOUNT ON; {query}; END")

        ids = [item[0] for item in groups["RC627_BingoCard"]]
        actual_ids = [row[0] for row in sql.execute("EXEC dbo.GetBingoCardIDList")]
        if actual_ids != ids:
            raise RuntimeError("Bingo ID list differs from the archive")
        for table, expected in groups.items():
            order = "CardID" if table == "RC627_BingoCard" else "CardID, Ordinal"
            actual = [tuple(row) for row in sql.execute(f"SELECT * FROM dbo.{table} ORDER BY {order}")]
            if actual != expected:
                raise RuntimeError(f"Round trip failed for {table}")
        if apply:
            connection.commit()
        else:
            connection.rollback()
    except BaseException:
        connection.rollback()
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    groups = archive_rows()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        install(connection, groups, args.apply)
    print(json.dumps({"applied": args.apply, "records": {table: len(rows) for table, rows in groups.items()}}))


if __name__ == "__main__":
    main()
