-- Local test locations on the two ground-validated road tiles by Seolleung.
-- The restored definitions contain two placeholder records with invalid tile coordinates.
USE GameDefinition;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50070, 'Expected the isolated local definition database.', 1;
IF (SELECT COUNT(*) FROM dbo.LuckySpotList) <> 2 OR EXISTS (
    SELECT Int1, Tinyint2, Smallint3, Int4, Int5, Nvarchar6 FROM dbo.LuckySpotList
    EXCEPT
    SELECT * FROM (VALUES (1, 1, 1, 1, 1, N'1'), (2, 2, 2, 2, 2, N'2')) AS V(a,b,c,d,e,f)
)
    THROW 50071, 'Lucky spot source is no longer the expected two placeholder rows.', 1;
GO
ALTER PROCEDURE dbo.GetLuckySpotList
AS
BEGIN
    SET NOCOUNT ON;

    SELECT SlotID, CONVERT(tinyint, Tier) AS Tier, CONVERT(smallint, RegionCode) AS RegionCode,
           TileX, TileY, CONVERT(nvarchar(50), Position) AS Position
      FROM (VALUES
          (6270001, 0, 0, 999, 1000, N'-15.29 -1.88 22.45'),
          (6270002, 1, 0, 999, 1000, N'-22.66 -12.30 22.40'),
          (6270003, 2, 0, 1000, 999, N'4 -3.75 22.60'),
          (6270004, 0, 0, 1000, 999, N'4 -7 22.60'),
          (6270005, 2, 0, 999, 1000, N'-18.98 -7.09 22.42'),
          (6270006, 0, 0, 999, 1000, N'-24.03 -14.18 22.40'),
          (6270007, 1, 0, 1000, 999, N'4 -10 22.60'),
          (6270008, 2, 0, 1000, 999, N'4 -13 22.60')
      ) AS Slots(SlotID, Tier, RegionCode, TileX, TileY, Position)
     ORDER BY SlotID;
END;
