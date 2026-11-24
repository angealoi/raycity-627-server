CREATE OR ALTER PROCEDURE dbo.RC627_InitializeEquippedPaint
    @CharacterID int, @CarIDX int,
    @PaintEndurance_0 int = 0, @PaintEndurance_1 int = 0, @PaintEndurance_2 int = 0
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    DECLARE @Storage TABLE (IndexID bigint PRIMARY KEY);
    BEGIN TRANSACTION;

    INSERT dbo.RC_GetInventoryItem (
        CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance,
        ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate
    )
    OUTPUT INSERTED.InventoryItemIDX INTO @Storage (IndexID)
    SELECT C.CharacterID, C.LastEquipInventoryIDX, P.Cell, 0, D.id, P.Endurance, P.Endurance,
           0, 0, 0, 0, DATEADD(year, 10, GETDATE())
      FROM dbo.RC_CarInfo AS C
      JOIN dbo.RC_CarInventoryList AS L
        ON L.CharacterID=C.CharacterID AND L.CarIDX=C.CarIDX AND L.InventoryItemIDX=C.LastEquipInventoryIDX
     CROSS APPLY (VALUES
        (24, C.PaintID_0, @PaintEndurance_0), (25, C.PaintID_1, @PaintEndurance_1), (26, C.PaintID_2, @PaintEndurance_2)
     ) AS P(Cell, PaintID, Endurance)
      JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=P.PaintID AND D.type=101
     WHERE C.CharacterID=@CharacterID AND C.CarIDX=@CarIDX AND L.InventoryType=1
       AND P.PaintID > 0 AND P.Endurance BETWEEN 0 AND 32767
       AND NOT EXISTS (
            SELECT 1 FROM dbo.RC_GetInventoryItem AS I WITH (UPDLOCK, HOLDLOCK)
             WHERE I.CharacterID=C.CharacterID AND I.CarInventoryIDX=C.LastEquipInventoryIDX AND I.InventoryCellNo=P.Cell
       );

    UPDATE I SET ItemIDX=I.InventoryItemIDX
      FROM dbo.RC_GetInventoryItem AS I JOIN @Storage AS S ON S.IndexID=I.InventoryItemIDX;
    COMMIT TRANSACTION;
END;
