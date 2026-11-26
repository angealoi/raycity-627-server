"""Install the archived 627 vehicle display names and default part data."""

import argparse
from contextlib import closing
import csv
from importlib import import_module
import json
from pathlib import Path
import xml.etree.ElementTree as ET


RUN = Path(__file__).resolve().parent
SEEDS = RUN.parent / "627-original-analysis/db-seeds"
COPY_XML = RUN / "server/GameServer/cardefaultequip.xml"


def equip_rows(xml):
    return {
        (int(cell.attrib["cellNo"]), int(part.attrib["level"]), int(part.attrib["itemId"]),
         *(int(part.get(f"option{i}", 0)) for i in (1, 2, 3)))
        for cell in ET.fromstring(xml).findall("equipList")
        for part in cell.findall("part") if int(part.attrib["itemId"])
    }


def load_equipment():
    with (SEEDS / "default-car-equipment.csv").open(encoding="utf-8-sig", newline="") as stream:
        fields = ("cell_no", "level", "item_id", "option_1", "option_2", "option_3")
        rows = {tuple(int(row[field]) for field in fields) for row in csv.DictReader(stream)}
    if len(rows) != 50 or {row[0] for row in rows} != {11, 14, 15, 16}:
        raise RuntimeError("Unexpected archived KR default equipment")
    root = ET.Element("list")
    for cell_number in sorted({row[0] for row in rows}):
        group = ET.SubElement(root, "equipList", cellNo=str(cell_number))
        for _, level, item, first, second, third in sorted(row for row in rows if row[0] == cell_number):
            part = ET.SubElement(group, "part", level=str(level), itemId=str(item))
            for index, value in enumerate((first, second, third), 1):
                if value:
                    part.set(f"option{index}", str(value))
    ET.indent(root, space="\t")
    exact = ET.tostring(root, encoding="utf-8") + b"\n"
    if equip_rows(exact) != rows:
        raise RuntimeError("Unable to serialize the archived KR default equipment")
    return exact, rows


def archived_names():
    with (SEEDS / "car-display-names.csv").open(encoding="utf-8-sig", newline="") as stream:
        records = [
            (int(row["car_type_id"]), row["display_text_1"], row["display_text_2"])
            for row in csv.DictReader(stream)
        ]
    rows = {row[0]: row[1:] for row in records}
    if len(records) != len(rows) or rows.get(61) != ("Zen", "Zen"):
        raise RuntimeError("Unexpected archived KR display names")
    return records


def install_names(sql, names):
    sql.execute("""
        IF OBJECT_ID('dbo.RC627_CarDisplayName', 'U') IS NULL
            CREATE TABLE dbo.RC627_CarDisplayName (
                CarID smallint NOT NULL PRIMARY KEY,
                CarName nvarchar(128) NOT NULL,
                CarDisplayName nvarchar(128) NOT NULL
            );
        DELETE FROM dbo.RC627_CarDisplayName;
    """)
    sql.executemany("INSERT INTO dbo.RC627_CarDisplayName VALUES (?,?,?)", names)
    # In the KR shop, Zen is sold in the same mid-size class as Pike and Mazgata6.
    sql.execute("""
        INSERT INTO dbo.RC_GetCarList (CarID, CarName, CarDisplayName, CarClass)
        SELECT K.CarID, K.CarName, K.CarDisplayName, 3
          FROM dbo.RC627_CarDisplayName AS K
         WHERE K.CarID=61
           AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetCarList AS L WHERE L.CarID=K.CarID);
    """)
    sql.execute("""
        ALTER PROCEDURE dbo.GetCarDisplayName AS
        BEGIN
            SET NOCOUNT ON;
            SELECT CarID, CarName COLLATE DATABASE_DEFAULT, CarDisplayName COLLATE DATABASE_DEFAULT
              FROM dbo.RC627_CarDisplayName
            UNION ALL
            SELECT L.CarID, L.CarName, L.CarDisplayName
              FROM dbo.RC_GetCarList AS L
             WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_CarDisplayName AS K WHERE K.CarID=L.CarID);
        END;
    """)
    expected = {row[0]: row[1:] for row in names}
    received = {row[0]: tuple(row)[1:] for row in sql.execute("EXEC dbo.GetCarDisplayName") if row[0] in expected}
    if received != expected:
        raise RuntimeError("Car display names failed the SQL round trip")
    zen = [tuple(row) for row in sql.execute("EXEC dbo.GetCarList") if row[0] == 61]
    if zen != [(61, "Zen", 3)]:
        raise RuntimeError("The native car list does not classify Zen as a mid-size vehicle")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    names = archived_names()
    expected_xml, equipment = load_equipment()
    before = COPY_XML.read_bytes()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDefinition", 1
        ):
            raise RuntimeError("Expected the restored local definition database")
        try:
            install_names(sql, names)
            if args.apply:
                COPY_XML.write_bytes(expected_xml)
                if COPY_XML.read_bytes() != expected_xml:
                    raise RuntimeError("Default parts did not persist")
                connection.commit()
            else:
                connection.rollback()
        except BaseException:
            if COPY_XML.read_bytes() != before:
                COPY_XML.write_bytes(before)
            connection.rollback()
            raise
    print(json.dumps({"applied": args.apply, "names": len(names), "default_part_rows": len(equipment), "car_61": "Zen"}))


if __name__ == "__main__":
    main()
