-- Inventory cell range (2026-11-26; spec specs-20261125/round23-dealer-ui-garage-range.md sections 2 and 3).  Installer: install-inventory-range-fix627.py.
-- Re-runnable: the function and every procedure are CREATE OR ALTER.  GameDB00 only.
--   1  dbo.RC627_InventoryCapacity(@CharacterID, @InventoryIDX) -> (InventoryType, Capacity): the number of cells of one inventory.  Same rule as GetInventoryItem
--      (garage = RC_CharacterInfo.InventorySize, warehouse = the same, type 10 = min(racer level, 30), types 11..15 = 30, equipped (1) = 48, any other = CarInventorySize).
--   2  GetInventoryItem: rows in a cell >= the capacity stay in the table but are neither listed nor counted (the 627 client writes the cell number into an
--      alloca(4 * capacity) array without a check, 0x487F7B).  Output contract unchanged.
--      Round 25: rows whose ItemID has no RC_GetItemList definition are neither listed nor counted either (same text as round25-fix627.sql).
--   3  MoveCarInventoryItem / ReplaceCarInventoryItem / OverwriteCarInventoryItem: both cells must lie inside their inventory, the inventory must belong to the racer
--      (refusal = @Result 1 and RETURN 1: the GameServer helper 0x00551270 treats RETURN <> 0 as failure and answers PrMoveInventoryItem result 0).
--      Move and Replace now move the WHOLE cell (every row of a stack), as the Deal procedures of round21-fix627.sql do; the old text moved one arbitrary row.
--   4  MergeCarInventoryItem: was one UPDATE.  Now checks the serial row, the item, the destination cell (range, occupant, stack limit, equipment cell = one row).
--      Refusal = @Result 1 with RETURN 0 (contract: RETURN <> 0 is a DB error, @Result <> 0 a clean refusal, 0x55EC20).
--   5  RC627_GrantInventoryReward: capacity from the function (types 10..15 had none and granted nothing).
-- NOT changed: BuyItem (checks the cell against its own capacity expression; types 11..15 stay refused there), GetTrunkItem, the Deal procedures (round21-fix627.sql).
-- This file supersedes the GetInventoryItem texts of character-selection.sql / gift-accept627.sql / live-fixes627d.sql and the RC627_GrantInventoryReward texts of
-- item-fix627.sql / enchant-conversion627.sql: do not re-run those after it.
USE [GameDB00]
GO
CREATE OR ALTER FUNCTION dbo.RC627_InventoryCapacity (@CharacterID int, @InventoryIDX bigint)
RETURNS TABLE
AS
RETURN
    SELECT TOP (1) X.InventoryType, X.Capacity
      FROM (
            SELECT 1 AS Pri, CONVERT(int, 2) AS InventoryType, CONVERT(int, CASE WHEN C.InventorySize > 255 THEN 255 ELSE C.InventorySize END) AS Capacity
              FROM dbo.RC_CharacterInfo AS C WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @InventoryIDX
            UNION ALL
            SELECT 2, 3, CASE WHEN C.InventorySize > 255 THEN 255 ELSE C.InventorySize END
              FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
             WHERE W.CharacterID = @CharacterID AND W.InventoryIDX = @InventoryIDX
            UNION ALL
            -- Type 10 (racer-level inventory) holds min(level, 30) cells; 11..15 (expansion) hold 30.  The rows carry CarIDX = GarageIDX.
            SELECT 3, L.InventoryType, CASE WHEN L.InventoryType = 10 THEN CASE WHEN C.CharacterLevel > 30 THEN 30 WHEN C.CharacterLevel < 1 THEN 1 ELSE C.CharacterLevel END ELSE 30 END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID
             WHERE L.InventoryItemIDX = @InventoryIDX AND L.CharacterID = @CharacterID AND L.InventoryType BETWEEN 10 AND 15
            UNION ALL
            -- Equipped (1) = 48 cells; every other vehicle inventory (the trunk, 2) = the vehicle's CarInventorySize.
            SELECT 4, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 48 WHEN V.CarInventorySize > 255 THEN 255 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
             WHERE L.InventoryItemIDX = @InventoryIDX AND L.CharacterID = @CharacterID
           ) AS X
     ORDER BY X.Pri;
GO
CREATE OR ALTER PROCEDURE dbo.GetInventoryItem
    @CharacterID int, @CarInventoryIDX int, @InventoryType tinyint OUTPUT,
    @MaxInventorySize tinyint OUTPUT, @CurrentInventorySize tinyint OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Type int, @Cap int, @Count int;
    SELECT @Type = InventoryType, @Cap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @CarInventoryIDX);
    IF @Type IS NULL
        THROW 50033, 'The inventory does not belong to the selected character.', 1;
    SET @InventoryType = @Type;
    SET @MaxInventorySize = @Cap;
    SET @Result = 0;
    -- CELL RANGE: rows in a cell >= @MaxInventorySize stay in the table but are neither counted nor sent (same as GetTrunkItem).
    -- UNDEFINED ITEM (round 25, round25-defects.md 1.4 SQL B): the 580 GameServer looks up the definition of every row it loads (GS 0x00530F80, call 0x005314D9)
    -- and, when one is missing, discards the WHOLE inventory and logs the racer out (ClientTcpCommunicator.cpp 1836).  A row whose ItemID is not in
    -- GameDefinition.dbo.RC_GetItemList (the table the GameServer reads at start) stays in the table but is neither counted nor sent.
    SELECT @Count = COUNT(*) FROM dbo.RC_GetInventoryItem AS G
     WHERE G.CharacterID = @CharacterID AND G.CarInventoryIDX = @CarInventoryIDX AND G.InventoryCellNo < @Cap
       AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID);
    SET @CurrentInventorySize = CASE WHEN @Count > 255 THEN 255 ELSE @Count END;
    SELECT G.InventoryItemIDX, G.InventoryCellNo, G.ItemIDX, G.ItemID,
           CONVERT(smallint, G.MaxEndurance) AS MaxEndurance, CONVERT(smallint, G.CurEndurance) AS CurEndurance,
           CONVERT(smalldatetime, G.ExpireDate) AS ExpireDate, G.ItemOption1, G.ItemOption2, G.ItemOption3, G.Bonding
      FROM dbo.RC_GetInventoryItem AS G
     WHERE G.CharacterID = @CharacterID AND G.CarInventoryIDX = @CarInventoryIDX AND G.InventoryCellNo < @Cap
       AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID)
     ORDER BY G.InventoryCellNo;
END;
GO
CREATE OR ALTER PROCEDURE [dbo].[MoveCarInventoryItem]
(
@CharacterID int,
@FromCarInventoryIDX int,
@FromInventoryCellNo int ,
@FromItemID int,
@ToCarInventoryIDX int,
@ToInventoryCellNo int,
@Bonding int,
@Result int output
)
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    -- CELL RANGE: the 580 GameServer checks only which inventory kinds may exchange items (0x00535D70), never the cell number against the size.
    -- Both cells are checked against their own inventory: a swap puts the destination content into the from cell.
    DECLARE @FromType int, @FromCap int, @ToType int, @ToCap int;
    SELECT @FromType = InventoryType, @FromCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @FromCarInventoryIDX);
    SELECT @ToType = InventoryType, @ToCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @ToCarInventoryIDX);
    IF @FromCap IS NULL OR @ToCap IS NULL OR @FromInventoryCellNo < 0 OR @ToInventoryCellNo < 0
       OR @FromInventoryCellNo >= @FromCap OR @ToInventoryCellNo >= @ToCap
        RETURN 1;
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    -- An equipment cell (inventory type 1) holds one row: a stack cannot be swapped into it.
    IF (@ToType = 1 AND (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo) > 1)
       OR (@FromType = 1 AND (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo) > 1)
        RETURN 1;
    -- Swap every row of the two cells (an empty cell is a plain move; nothing in the from cell is silently ok, as before).
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToCarInventoryIDX ELSE @FromCarInventoryIDX END,
           InventoryCellNo = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToInventoryCellNo ELSE @FromInventoryCellNo END
     WHERE CharacterID = @CharacterID
       AND ((CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
         OR (CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo));
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE [dbo].[ReplaceCarInventoryItem]
(
@CharacterID int,
@FromCarInventoryIDX int ,
@FromInventoryCellNo int,
@FromItemID int,
@ToCarInventoryIDX int,
@ToInventoryCellNo int,
@ToItemID INT,
@Bonding int,
@Result int output
)
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    DECLARE @FromType int, @FromCap int, @ToType int, @ToCap int;
    SELECT @FromType = InventoryType, @FromCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @FromCarInventoryIDX);
    SELECT @ToType = InventoryType, @ToCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @ToCarInventoryIDX);
    IF @FromCap IS NULL OR @ToCap IS NULL OR @FromInventoryCellNo < 0 OR @ToInventoryCellNo < 0
       OR @FromInventoryCellNo >= @FromCap OR @ToInventoryCellNo >= @ToCap
        RETURN 1;
    -- The destination cell must hold what the caller says it holds (the client sends the item id of the cell it drops onto).
    IF EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo AND ItemID <> @ToItemID)
       OR (@ToItemID <> 0 AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo AND ItemID = @ToItemID))
        RETURN 1;
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    IF (@ToType = 1 AND (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo) > 1)
       OR (@FromType = 1 AND (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo) > 1)
        RETURN 1;
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToCarInventoryIDX ELSE @FromCarInventoryIDX END,
           InventoryCellNo = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToInventoryCellNo ELSE @FromInventoryCellNo END
     WHERE CharacterID = @CharacterID
       AND ((CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
         OR (CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo));
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE [dbo].[OverwriteCarInventoryItem]
(
@FromCarInventoryItemIDX bigint,
@FromCarInventoryIDX int,
@FromInventoryCellNo int ,
@FromItemID int,
@ToCarInventoryIDX int,
@ToInventoryCellNo int,
@Result int output
)
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    -- The paint (kind 101) of the from cell replaces the row of the to cell (equipment cell 39/40).  No CharacterID argument: the owner is the owner of the from row.
    DECLARE @InventoryIdFrom bigint = 0, @InventoryIdTo bigint = 0, @Char bigint, @ToCap int;
    SELECT @InventoryIdFrom = InventoryItemIDX, @Char = CharacterID FROM dbo.RC_GetInventoryItem
     WHERE InventoryCellNo = @FromInventoryCellNo AND CarInventoryIDX = @FromCarInventoryIDX;
    IF @InventoryIdFrom = 0 OR @Char IS NULL
        RETURN 1;
    SELECT @ToCap = Capacity FROM dbo.RC627_InventoryCapacity(CONVERT(int, @Char), @ToCarInventoryIDX);
    IF @ToCap IS NULL OR @ToInventoryCellNo < 0 OR @ToInventoryCellNo >= @ToCap
        RETURN 1;
    SELECT @InventoryIdTo = InventoryItemIDX FROM dbo.RC_GetInventoryItem
     WHERE InventoryCellNo = @ToInventoryCellNo AND CarInventoryIDX = @ToCarInventoryIDX;
    DELETE FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = @InventoryIdTo;
    UPDATE dbo.RC_GetInventoryItem SET InventoryCellNo = @ToInventoryCellNo, CarInventoryIDX = @ToCarInventoryIDX WHERE InventoryItemIDX = @InventoryIdFrom;
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE [dbo].[MergeCarInventoryItem]
(
@CharacterID int,
@FromCarInventoryItemIDX int,
@FromCarInventoryIDX int ,
@FromInventoryCellNo int,
@FromItemID int,
@ToCarInventoryIDX int,
@ToInventoryCellNo int,
@MaxStackCnt int,
@Result int output
)
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;     -- every refusal below leaves RETURN 0 and @Result 1 (the server stops its loop and answers PrMoveInventoryItem result 0)
    -- 1  the serial must be a row of this racer, in the from inventory and cell, with the item the caller names
    DECLARE @RowItem int;
    SELECT @RowItem = ItemID FROM dbo.RC_GetInventoryItem
     WHERE InventoryItemIDX = @FromCarInventoryItemIDX AND CharacterID = @CharacterID
       AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo;
    IF @RowItem IS NULL OR @RowItem <> @FromItemID
        RETURN 0;
    -- 2  cell range of both inventories
    DECLARE @FromCap int, @ToType int, @ToCap int;
    SELECT @FromCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @FromCarInventoryIDX);
    SELECT @ToType = InventoryType, @ToCap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @ToCarInventoryIDX);
    IF @FromCap IS NULL OR @ToCap IS NULL OR @ToInventoryCellNo < 0 OR @FromInventoryCellNo >= @FromCap OR @ToInventoryCellNo >= @ToCap
        RETURN 0;
    -- 3  same place: nothing to do, success
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    -- 4  the destination cell: empty, or only rows of the same item below the stack limit; an equipment cell holds one row
    --    Stack limit = the item definition (authoritative); @MaxStackCnt is the fallback when the definition has none.
    DECLARE @Limit int, @Rows int, @Others int;
    SELECT @Limit = MaxStackCnt FROM GameDefinition.dbo.RC_GetItemList WHERE id = @RowItem;
    IF @Limit IS NULL OR @Limit < 1 SET @Limit = CASE WHEN @MaxStackCnt > 1 THEN @MaxStackCnt ELSE 1 END;
    IF @ToType = 1 SET @Limit = 1;
    SELECT @Rows = COUNT(*), @Others = ISNULL(SUM(CASE WHEN ItemID <> @RowItem THEN 1 ELSE 0 END), 0)
      FROM dbo.RC_GetInventoryItem
     WHERE CharacterID = @CharacterID AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo;
    IF @Others > 0 OR @Rows + 1 > @Limit
        RETURN 0;
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = @ToCarInventoryIDX, InventoryCellNo = @ToInventoryCellNo
     WHERE InventoryItemIDX = @FromCarInventoryItemIDX;
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.RC627_GrantInventoryReward
    @CharacterID int, @InventoryIDX bigint, @ItemID int, @Amount int, @PreferredCell int, @Granted int OUTPUT
AS
BEGIN
    -- Puts @Amount single-unit rows of @ItemID into the racer's own inventory, as the other recovered grants do
    -- (BuyItem, AcceptGiftItem): one row per unit, ItemIDX = InventoryItemIDX, permanent expiry 2079-06-06.
    -- Cell order: @PreferredCell, then a cell that already holds the item and is not full, then the lowest empty cell.
    -- What does not fit is dropped. Call it inside the caller's transaction; it never throws for a business reason.
    -- Since 2026-11-25 (item spec D2) every unit gets its own ItemOption1..3 from RC627_RollItemOptions instead of 0,0,0.
    -- Since 2026-11-26 the cell count comes from dbo.RC627_InventoryCapacity (types 10..15 included).
    SET NOCOUNT ON;
    SET @Granted = 0;
    IF @Amount IS NULL OR @Amount <= 0 OR @ItemID IS NULL OR @ItemID <= 0 OR @InventoryIDX IS NULL OR @InventoryIDX <= 0 RETURN;

    DECLARE @MaxStack int, @Endurance int, @Bonding int, @Capacity int;
    SELECT @MaxStack = CASE WHEN MaxStackCnt > 0 THEN MaxStackCnt ELSE 1 END, @Endurance = ISNULL(EnduranceMax, 0),
           @Bonding = ISNULL(Bonding, 0)
      FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID;
    IF @MaxStack IS NULL RETURN;

    SELECT @Capacity = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @InventoryIDX);
    IF @Capacity IS NULL OR @Capacity <= 0 RETURN;
    IF @Capacity > 256 SET @Capacity = 256;

    DECLARE @Left int = CASE WHEN @Amount > 255 THEN 255 ELSE @Amount END, @Cell int, @ID bigint,
            @Expire datetime = CONVERT(datetime, '20790606', 112), @O1 int, @O2 int, @O3 int;
    WHILE @Left > 0
    BEGIN
        SET @Cell = NULL;
        WITH Cells AS (
            SELECT Cell FROM (SELECT CONVERT(int, ROW_NUMBER() OVER (ORDER BY object_id, column_id) - 1) AS Cell
                                FROM sys.all_columns) AS Numbers
             WHERE Cell < @Capacity
        ), Used AS (
            SELECT InventoryCellNo AS Cell, COUNT(*) AS N, MIN(ItemID) AS Lo, MAX(ItemID) AS Hi
              FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
             WHERE CharacterID = @CharacterID AND CarInventoryIDX = @InventoryIDX GROUP BY InventoryCellNo
        )
        SELECT TOP (1) @Cell = C.Cell
          FROM Cells AS C LEFT JOIN Used AS U ON U.Cell = C.Cell
         WHERE U.Cell IS NULL OR (U.Lo = @ItemID AND U.Hi = @ItemID AND U.N < @MaxStack)
         ORDER BY CASE WHEN C.Cell = @PreferredCell THEN 0 WHEN U.Cell IS NOT NULL THEN 1 ELSE 2 END, C.Cell;
        IF @Cell IS NULL BREAK;

        EXEC dbo.RC627_RollItemOptions @ItemID, @O1 OUTPUT, @O2 OUTPUT, @O3 OUTPUT;
        INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, MaxEndurance,
                                        CurEndurance, ExpireDate, ItemOption1, ItemOption2, ItemOption3, Bonding)
        VALUES (@CharacterID, @InventoryIDX, CONVERT(tinyint, @Cell), 0, @ItemID, @Endurance, @Endurance, @Expire, @O1, @O2, @O3,
                CONVERT(tinyint, @Bonding));
        SET @ID = SCOPE_IDENTITY();
        UPDATE dbo.RC_GetInventoryItem SET ItemIDX = @ID WHERE InventoryItemIDX = @ID;
        SET @Left -= 1;
        SET @Granted += 1;
    END;
END;
GO
