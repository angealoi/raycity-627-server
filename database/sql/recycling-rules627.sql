IF OBJECT_ID(N'dbo.RC627_RepairRecipe',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_RepairRecipe (
        TargetItemID int NOT NULL PRIMARY KEY,
        MaterialItemID int NOT NULL,
        MaterialCount tinyint NOT NULL,
        NativeDefault bit NOT NULL
    );
END;
GO
ALTER PROCEDURE dbo.GetItemRecyclingList
AS
BEGIN
    SET NOCOUNT ON;
    -- These explicit entries precede the built-in equipment defaults in both native readers.
    SELECT TargetItemID,MaterialItemID,MaterialCount
    FROM dbo.RC627_RepairRecipe
    WHERE NativeDefault=0
    ORDER BY TargetItemID;
END;
