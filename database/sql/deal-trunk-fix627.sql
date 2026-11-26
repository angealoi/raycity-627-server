-- Deal trunk procedures of GameDB00 (2026-11-26, cell range checks added in round 21 = round21-fix627.sql; spec specs-20261125/sql-deal-trunk-fix.md).  Installer: install-deal-trunk-fix627.py (also moves the data, see there).
-- Re-runnable: every procedure is CREATE OR ALTER.
--
-- Why: the 580 GameServer keeps the vehicle inventory of RC_CarInventoryList.InventoryType 2 as the "deal trunk" (only deal goods = item type 3 may be in it;
-- GS 0x00531D90 hits __debugbreak for any other type).  The old Move/MergeDealInventoryItem updated the IDENTITY column InventoryItemIDX (error 8102, always
-- failed), ReplaceDealInventoryItem was a refusing stub and GetTrunkItem returned an empty table.
--
-- Contract (GS 0x0055EC20 callers; db-procedures.csv rows 123/195/196/197; spec section 1.5):
--   MoveDealInventoryItem   (@FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int, @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @Bonding tinyint, @Result tinyint OUT)
--   MergeDealInventoryItem  (@FromDealInventoryItemIDX bigint, @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int, @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @MaxStackCnt tinyint, @Result tinyint OUT)
--   ReplaceDealInventoryItem(@FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int, @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @ToItemID int, @Bonding tinyint, @Result tinyint OUT)
--   GetTrunkItem            (@CarInventoryIDX int, @InventoryType tinyint OUT, @MaxInventorySize tinyint OUT, @CurrentInventorySize tinyint OUT) + rowset bigint, tinyint, int, int
-- Server success test (GS 0x00551270): exec ok and RETURN 0.  Merge additionally reads @Result (<> 0 -> error log, answer 0).  Move/Replace: @Result is not read
-- by the server, so a refused request also RETURNs 1 (the server then answers 0 instead of pretending success).
--
-- Decisions the contract does not give (ARBITRARY, listed in the spec): a trunk "cell" holds a stack of rows (same CarInventoryIDX + InventoryCellNo), so Move
-- and Replace move/swap the whole cell; both inventories must belong to the same character (the procedures get no CharacterID, it is read from
-- RC_CarInventoryList); Merge refuses a destination cell that holds another ItemID or already holds @MaxStackCnt rows (when @MaxStackCnt > 0).
-- The row identity InventoryItemIDX / ItemIDX is never changed.
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.MoveDealInventoryItem
    @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int,
    @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @Bonding tinyint, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS A JOIN dbo.RC_CarInventoryList AS B ON B.CharacterID = A.CharacterID
                    WHERE A.InventoryItemIDX = @FromCarInventoryIDX AND B.InventoryItemIDX = @ToCarInventoryIDX)
        RETURN 1;
    -- CELL RANGE (round 21): the 580 GameServer does not check trunk cells, so a cell >= the vehicle's CarInventorySize (the client's +21 size) must be refused here.
    -- Both cells are checked against their own trunk: a swap puts the destination content into the from cell.
    DECLARE @FromSize int, @ToSize int;
    SELECT @FromSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @FromCarInventoryIDX AND L.InventoryType = 2;
    SELECT @ToSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @ToCarInventoryIDX AND L.InventoryType = 2;
    IF @FromSize IS NULL OR @ToSize IS NULL OR @FromInventoryCellNo >= @FromSize OR @ToInventoryCellNo >= @ToSize
        RETURN 1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
        RETURN 1;
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    -- one statement: the from cell goes to the destination, whatever is in the destination goes to the from cell (swap; empty destination = plain move)
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToCarInventoryIDX ELSE @FromCarInventoryIDX END,
           InventoryCellNo = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToInventoryCellNo ELSE @FromInventoryCellNo END
     WHERE (CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
        OR (CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo);
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.MergeDealInventoryItem
    @FromDealInventoryItemIDX bigint, @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int,
    @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @MaxStackCnt tinyint, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    DECLARE @ItemID int;
    SELECT @ItemID = ItemID FROM dbo.RC_GetInventoryItem
     WHERE InventoryItemIDX = @FromDealInventoryItemIDX AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo;
    IF @ItemID IS NULL
        RETURN 0;      -- no such row at that place: @Result 1 (server logs "DbSpMergeDealInventoryItem Error", answers 0)
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS A JOIN dbo.RC_CarInventoryList AS B ON B.CharacterID = A.CharacterID
                    WHERE A.InventoryItemIDX = @FromCarInventoryIDX AND B.InventoryItemIDX = @ToCarInventoryIDX)
        RETURN 0;
    -- CELL RANGE (round 21): the 580 GameServer does not check trunk cells, so a cell >= the vehicle's CarInventorySize (the client's +21 size) must be refused here.
    -- Both cells are checked against their own trunk: a swap puts the destination content into the from cell.
    DECLARE @FromSize int, @ToSize int;
    SELECT @FromSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @FromCarInventoryIDX AND L.InventoryType = 2;
    SELECT @ToSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @ToCarInventoryIDX AND L.InventoryType = 2;
    IF @FromSize IS NULL OR @ToSize IS NULL OR @FromInventoryCellNo >= @FromSize OR @ToInventoryCellNo >= @ToSize
        RETURN 0;
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    IF EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo AND ItemID <> @ItemID)
        RETURN 0;
    IF @MaxStackCnt > 0 AND (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo) >= @MaxStackCnt
        RETURN 0;
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = @ToCarInventoryIDX, InventoryCellNo = @ToInventoryCellNo
     WHERE InventoryItemIDX = @FromDealInventoryItemIDX;
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.ReplaceDealInventoryItem
    @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int,
    @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @ToItemID int, @Bonding tinyint, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS A JOIN dbo.RC_CarInventoryList AS B ON B.CharacterID = A.CharacterID
                    WHERE A.InventoryItemIDX = @FromCarInventoryIDX AND B.InventoryItemIDX = @ToCarInventoryIDX)
        RETURN 1;
    -- CELL RANGE (round 21): the 580 GameServer does not check trunk cells, so a cell >= the vehicle's CarInventorySize (the client's +21 size) must be refused here.
    -- Both cells are checked against their own trunk: a swap puts the destination content into the from cell.
    DECLARE @FromSize int, @ToSize int;
    SELECT @FromSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @FromCarInventoryIDX AND L.InventoryType = 2;
    SELECT @ToSize = V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @ToCarInventoryIDX AND L.InventoryType = 2;
    IF @FromSize IS NULL OR @ToSize IS NULL OR @FromInventoryCellNo >= @FromSize OR @ToInventoryCellNo >= @ToSize
        RETURN 1;
    -- both cells must hold what the server says they hold (the client sends the item ids of both cells)
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo AND ItemID = @FromItemID)
        RETURN 1;
    IF @ToItemID <> 0 AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo AND ItemID = @ToItemID)
        RETURN 1;
    IF @FromCarInventoryIDX = @ToCarInventoryIDX AND @FromInventoryCellNo = @ToInventoryCellNo
    BEGIN
        SET @Result = 0;
        RETURN 0;
    END;
    UPDATE dbo.RC_GetInventoryItem
       SET CarInventoryIDX = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToCarInventoryIDX ELSE @FromCarInventoryIDX END,
           InventoryCellNo = CASE WHEN CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo THEN @ToInventoryCellNo ELSE @FromInventoryCellNo END
     WHERE (CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
        OR (CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo);
    SET @Result = 0;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetTrunkItem
    @CarInventoryIDX int, @InventoryType tinyint OUTPUT, @MaxInventorySize tinyint OUTPUT, @CurrentInventorySize tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Type 2 like GetInventoryItem answers for the vehicle inventory of type 2 (inference, spec U1).  Size = the vehicle's CarInventorySize.
    SET @InventoryType = 2;
    SET @MaxInventorySize = 0;
    SELECT @MaxInventorySize = CASE WHEN V.CarInventorySize > 255 THEN 255 ELSE V.CarInventorySize END
      FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
     WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.InventoryType = 2;
    -- CELL RANGE (round 21): rows in a cell >= @MaxInventorySize stay in the table but are not sent (the client writes the cell into a +21 sized array).
    -- DEFENCE: the GameServer stops the process (__debugbreak) for any item whose definition type is not 3, so only deal goods are returned.
    SELECT @CurrentInventorySize = COUNT(*)
      FROM dbo.RC_GetInventoryItem AS G JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id = G.ItemID
     WHERE G.CarInventoryIDX = @CarInventoryIDX AND D.type = 3 AND G.InventoryCellNo < @MaxInventorySize;
    SELECT G.InventoryItemIDX, G.InventoryCellNo, G.ItemID, CONVERT(int, 0) AS Reserved
      FROM dbo.RC_GetInventoryItem AS G JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id = G.ItemID
     WHERE G.CarInventoryIDX = @CarInventoryIDX AND D.type = 3 AND G.InventoryCellNo < @MaxInventorySize
     ORDER BY G.InventoryCellNo, G.InventoryItemIDX;
END;
GO
