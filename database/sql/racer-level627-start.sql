USE GameDefinition;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50076, 'Expected the isolated local definition database.', 1;
IF NOT EXISTS (SELECT 1 FROM dbo.RC_UserLevel WHERE UserLevel=1 AND LevelExp=100)
   OR NOT EXISTS (SELECT 1 FROM dbo.RC_UserLevel WHERE UserLevel=2 AND LevelExp=200)
    THROW 50077, 'Unexpected restored racer experience table.', 1;
GO
ALTER PROCEDURE dbo.GetUserLevelTable
AS
BEGIN
    SET NOCOUNT ON;

    -- Both restored starter racers are persisted at level 1 with zero EXP.
    SELECT UserLevel, CASE WHEN UserLevel=1 THEN 0 ELSE LevelExp END AS LevelExp
      FROM dbo.RC_UserLevel
     ORDER BY UserLevel;
END;
