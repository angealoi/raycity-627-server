USE GameDefinition;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50103, 'Expected the isolated local definition database.', 1;

IF OBJECT_ID('dbo.RC627_EnchantItemGroup','U') IS NULL
    CREATE TABLE dbo.RC627_EnchantItemGroup (
        ItemID int NOT NULL, Ordinal int NOT NULL, GroupID int NOT NULL,
        PRIMARY KEY (ItemID,Ordinal)
    );
IF OBJECT_ID('dbo.RC627_EnchantRule','U') IS NULL
    CREATE TABLE dbo.RC627_EnchantRule (
        GroupID int NOT NULL, SourceOrdinal int NOT NULL, Col3 smallint NOT NULL, Col4 int NOT NULL,
        Col5 smallint NOT NULL, Col6 smallint NOT NULL, Col7 tinyint NOT NULL,
        Col8 int NOT NULL, Col9 int NOT NULL, Col10 tinyint NOT NULL,
        PRIMARY KEY (GroupID,SourceOrdinal)
    );
IF OBJECT_ID('dbo.RC627_RuneItemGroup','U') IS NULL
    CREATE TABLE dbo.RC627_RuneItemGroup (
        ItemID int NOT NULL, Ordinal int NOT NULL, GroupID int NOT NULL,
        PRIMARY KEY (ItemID,Ordinal)
    );
IF OBJECT_ID('dbo.RC627_RuneGroupOption','U') IS NULL
    CREATE TABLE dbo.RC627_RuneGroupOption (
        GroupID int NOT NULL, Ordinal int NOT NULL, OptionID int NOT NULL,
        PRIMARY KEY (GroupID,Ordinal)
    );
IF OBJECT_ID('dbo.RC627_BindEquipOptionOrder','U') IS NULL
    CREATE TABLE dbo.RC627_BindEquipOptionOrder (
        ItemID int NOT NULL, Ordinal int NOT NULL, OptionID int NOT NULL, OptionSlot int NOT NULL,
        PRIMARY KEY (ItemID,Ordinal)
    );
GO
ALTER PROCEDURE dbo.GetEnchantList @ItemID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT R.SourceOrdinal,R.GroupID,R.Col3,R.Col4,R.Col5,R.Col6,R.Col7,R.Col8,R.Col9,R.Col10
      FROM dbo.RC627_EnchantItemGroup AS G JOIN dbo.RC627_EnchantRule AS R ON R.GroupID=G.GroupID
     WHERE G.ItemID=@ItemID ORDER BY G.Ordinal,R.SourceOrdinal;
END;
GO
ALTER PROCEDURE dbo.GetRuneOptionHave
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Ordinal,GroupID,ItemID FROM dbo.RC627_RuneItemGroup ORDER BY ItemID,Ordinal;
END;
GO
ALTER PROCEDURE dbo.GetRuneOptionGroupHave
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Ordinal,GroupID,OptionID FROM dbo.RC627_RuneGroupOption ORDER BY GroupID,Ordinal;
END;
GO
ALTER PROCEDURE dbo.GetItemEquipOptionList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT A.ItemID,A.OptionID AS optionIDX,A.OptionSlot AS [option]
      FROM (
        SELECT O.ItemID,O.optionIDX AS OptionID,O.[option] AS OptionSlot,
               ROW_NUMBER() OVER (PARTITION BY O.ItemID ORDER BY (SELECT NULL)) AS Ordinal
          FROM dbo.RC_GetItemEquipOptionList AS O
         WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_BindEquipOptionOrder AS K WHERE K.ItemID=O.ItemID)
        UNION ALL
        SELECT ItemID,OptionID,OptionSlot,Ordinal FROM dbo.RC627_BindEquipOptionOrder
      ) AS A
     ORDER BY A.ItemID,A.Ordinal;
END;
