USE GameDefinition;
GO
ALTER PROCEDURE dbo.GetCarLevelTable
AS
BEGIN
    SET NOCOUNT ON;

    -- Starter cars are persisted at level 1 with zero cumulative EXP.
    SELECT 0, CarLevel, CASE WHEN CarLevel=1 THEN 0 ELSE LevelExp END
      FROM dbo.RC_CarLevelTable
     ORDER BY CarLevel;
END;
