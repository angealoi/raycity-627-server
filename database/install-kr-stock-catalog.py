"""Install the archived KR catalog behind the seven native shop procedures."""

import argparse
from contextlib import closing
from importlib import import_module
import json
import re


PROCEDURES = {
    "GetStockList": ("", """
        SELECT StockID, ShopCode, StockType, CONVERT(nvarchar(255), StockName) AS StockName,
               MoneyType, 0 AS unknow3, 0 AS unknow4,
               CONVERT(nvarchar(1000), Description) AS Description, QuestID AS unknow5
          FROM dbo.RC627_StockPurchasable ORDER BY StockID;
    """),
    "GetStockItemHave": ("@StockID int", """
        SELECT I.ItemID AS itemId, I.Quantity AS un1, I.Duration
          FROM dbo.RC627_StockStageItem AS I
          JOIN dbo.RC627_StockPurchasable AS P ON P.StockID=I.StockID
         WHERE I.StockID=@StockID ORDER BY I.Position;
    """),
    "GetStockReleaseList": ("@CountryCode nvarchar(16)", """
        SELECT @CountryCode AS unknow1, StockID AS StockIDX, BasePrice AS SalePrice,
               DiscountPrice AS Price, StockParam, ReleaseType AS unknow6,
               ReleaseBegin AS releaseBegin, ReleaseEnd AS releaseEnd, ReleaseFlag AS unknow7
          FROM dbo.RC627_StockPurchasable ORDER BY StockID;
    """),
    "GetStockGroupList": ("", """
        SELECT GroupID, CONVERT(nvarchar(255), GroupString) AS GroupString
          FROM dbo.RC627_StockStageGroup ORDER BY GroupID;
    """),
    "GetStockGroupReleaseList": ("@CountryCode nvarchar(16)", """
        SELECT GroupID, CONVERT(nvarchar(255), SaleName) AS shopName,
               ReleaseBegin AS [begin], ReleaseEnd AS [end]
          FROM dbo.RC627_StockStageGroup ORDER BY GroupID;
    """),
    "GetStockGroupHaverList": ("", """
        SELECT M.StockID, M.GroupID
          FROM dbo.RC627_StockStageMember AS M
          JOIN dbo.RC627_StockPurchasable AS P ON P.StockID=M.StockID
         ORDER BY M.StockID, M.Position;
    """),
    "GetStockCarInstance": ("", ""),
}


def car_query(sql):
    columns = [row[0] for row in sql.execute("""
        SELECT name FROM sys.columns WHERE object_id=OBJECT_ID('dbo.RC_GetStockCarInstance')
         ORDER BY column_id
    """)]
    if columns[:6] != ["StockCarID", "CarID", "UserLevel", "Carlevel", "un3", "CarDesc"] or len(columns) != 32:
        raise RuntimeError("Unrecognized 590 vehicle instance columns")
    # The native loader places adjacent DB columns 18 and 19 in swapped equipment slots.
    equipment_order = [*range(18), 19, 18, *range(20, 27)]
    parts = [
        f"CONVERT(int,JSON_VALUE(C.Equipment,'$[{slot}]')) AS [{name}]"
        for slot, name in zip(equipment_order, columns[4:-1], strict=True)
    ]
    return f"""
        SELECT C.StockID AS StockCarID, C.CarID, C.RequiredRacerLevel AS UserLevel,
               C.InitialCarLevel AS Carlevel, {', '.join(parts)},
               CONVERT(tinyint, C.VariationFlag) AS [{columns[-1]}]
          FROM dbo.RC627_StockStageCar AS C
          JOIN dbo.RC627_StockPurchasable AS P ON P.StockID=C.StockID
         ORDER BY C.StockID;
    """


def install(sql):
    if sql.execute("SELECT COUNT(*) FROM dbo.RC627_StockStageProduct").fetchval() != 7244:
        raise RuntimeError("The archived KR catalog is not staged")
    sql.execute("""
        IF OBJECT_ID('dbo.RC627_StockOriginalProcedure', 'U') IS NULL
            CREATE TABLE dbo.RC627_StockOriginalProcedure (
                ProcedureName sysname PRIMARY KEY, Definition nvarchar(max) NOT NULL
            );
    """)
    sql.execute("""
        CREATE OR ALTER VIEW dbo.RC627_StockPurchasable AS
        SELECT P.*
          FROM dbo.RC627_StockStageProduct AS P
         WHERE NOT EXISTS (
             SELECT 1 FROM dbo.RC627_StockStageItem AS I
              WHERE I.StockID=P.StockID AND I.HasDefinition=0
         );
    """)
    for name, (parameters, query) in PROCEDURES.items():
        original = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?))", "dbo." + name).fetchval()
        if not original:
            raise RuntimeError(f"Missing native procedure {name}")
        sql.execute("""
            INSERT INTO dbo.RC627_StockOriginalProcedure (ProcedureName, Definition)
            SELECT ?, ? WHERE NOT EXISTS (
                SELECT 1 FROM dbo.RC627_StockOriginalProcedure WHERE ProcedureName=?
            );
        """, name, original, name)
        query = query or car_query(sql)
        sql.execute(f"ALTER PROCEDURE dbo.{name} {parameters} AS BEGIN SET NOCOUNT ON; {query} END;")


def verify(sql):
    products = [tuple(row) for row in sql.execute("EXEC dbo.GetStockList")]
    release = [tuple(row) for row in sql.execute("EXEC dbo.GetStockReleaseList N'KR'")]
    cars = [tuple(row) for row in sql.execute("EXEC dbo.GetStockCarInstance")]
    groups = [tuple(row) for row in sql.execute("EXEC dbo.GetStockGroupList")]
    members = [tuple(row) for row in sql.execute("EXEC dbo.GetStockGroupHaverList")]
    group_release = [tuple(row) for row in sql.execute("EXEC dbo.GetStockGroupReleaseList N'KR'")]
    active = {row[0] for row in products}
    missing = {row[0] for row in sql.execute("SELECT StockID FROM dbo.RC627_StockStageItem WHERE HasDefinition=0")}
    if active & missing or len(active) + len(missing) != 7244 or active != {row[1] for row in release}:
        raise RuntimeError("Product and release lookups disagree with the staged catalog")
    if len(cars) != 1153 or any(len(row) != 32 or row[0] not in active or None in row for row in cars):
        raise RuntimeError("The native 32-column vehicle result changed")
    if len(groups) != 262 or {row[0] for row in groups} != {row[0] for row in group_release}:
        raise RuntimeError("Group and release lookups disagree")
    if not all(stock in active for stock, _ in members):
        raise RuntimeError("Group references an unavailable product")
    contents = [tuple(row) for row in sql.execute("EXEC dbo.GetStockItemHave 11733")]
    if contents != [(13961, 1, 0)] or next(row[2] for row in release if row[1] == 11733) != 900:
        raise RuntimeError("Golden key product differs from the KR archive")
    if next(row[:4] for row in cars if row[0] == 15650) != (15650, 61, 24, 60):
        raise RuntimeError("Zen vehicle variant differs from the KR archive")
    return {"active_products": len(active), "unresolved_products": sorted(missing), "vehicles": len(cars),
            "groups": len(groups), "memberships": len(members)}


def restore(sql):
    for name in PROCEDURES:
        original = sql.execute("""
            SELECT Definition FROM dbo.RC627_StockOriginalProcedure WHERE ProcedureName=?
        """, name).fetchval()
        if not original:
            raise RuntimeError(f"No saved procedure for {name}")
        statement, replacements = re.subn(r"^\s*CREATE\s+PROC(?:EDURE)?\b", "ALTER PROCEDURE",
                                          original, count=1, flags=re.I)
        if replacements != 1 and not re.match(r"^\s*ALTER\s+PROC(?:EDURE)?\b", statement, re.I):
            raise RuntimeError(f"Unreadable saved procedure for {name}")
        sql.execute(statement)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--apply", action="store_true")
    modes.add_argument("--restore", action="store_true")
    args = parser.parse_args()
    local = import_module("install-kr-region-catalog")
    with closing(local.local_connection()) as connection:
        sql = connection.cursor()
        if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != (
            "GameDefinition", 1
        ):
            raise RuntimeError("Expected the restored local definition database")
        try:
            if args.restore:
                restore(sql)
                result = {"restored": True}
                connection.commit()
            else:
                install(sql)
                result = verify(sql)
                if args.apply:
                    connection.commit()
                else:
                    connection.rollback()
                result["applied"] = args.apply
        except BaseException:
            connection.rollback()
            raise
    print(json.dumps(result))


if __name__ == "__main__":
    main()
