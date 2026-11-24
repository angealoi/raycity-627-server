CREATE OR ALTER PROCEDURE dbo.GetContentRelease
    @CountryCode nvarchar(2)
AS
BEGIN
    SET NOCOUNT ON;

    SELECT CAST(Entries.ContentName AS nvarchar(64)) AS ContentName,
           CAST(N'true' AS nvarchar(64)) AS ContentValue,
           CAST(N'' AS nvarchar(64)) AS Description
      FROM (VALUES (N'timeChange'), (N'hasLegendSystem')) AS Entries(ContentName)
     ORDER BY CASE Entries.ContentName WHEN N'timeChange' THEN 0 ELSE 1 END;
END;
