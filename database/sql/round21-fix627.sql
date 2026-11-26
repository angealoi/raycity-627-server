-- Round 21 fixes of GameDB00 (2026-11-26; spec specs-20261125/round21-defects.md sections 1, 2, 3).  Installer: install-round21-fix627.py (also changes data, see there).
-- Re-runnable: every procedure is CREATE OR ALTER.
--   1  MoveDealInventoryItem / MergeDealInventoryItem / ReplaceDealInventoryItem / GetTrunkItem: trunk cell range (cell >= CarInventorySize is refused / not returned).
--      Same text as deal-trunk-fix627.sql.  BuyDealItem and SetDealReward_Item already refuse cell >= size (deal-shop-fix627.sql), unchanged.
--   2  SetQuestReward_DealClient: does not depend on the incoming OUT value (same text as in deal-shop-fix627.sql).
--   3  SetCarExtState: new bit mask 1/2/4/8 (cells 36/37/38/44) instead of 1/2/4.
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
CREATE OR ALTER PROCEDURE dbo.SetQuestReward_DealClient
    @CharacterID int, @DealClientID int, @DealClientIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Quest reward kind 5 (GS 0x00569B90): contracts the dealer (idempotent).  The OUT value the caller passes in is never read: the server sends no
    -- initial value and a harness may send 0 (round 21: with 0 no row was inserted).  RETURN 1 for a dealer that has no definition (the server logs
    -- "SetQuestReward_DealClient failed" and sends no contract packet).
    SET @DealClientIDX = NULL;
    IF @CharacterID IS NULL OR @DealClientID IS NULL
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetDealShopList WHERE DealShopID = @DealClientID)
    BEGIN
        SET @DealClientIDX = 0;
        RETURN 1;
    END;
    SELECT @DealClientIDX = DealClientIDX FROM dbo.RC627_DealClient WHERE CharacterID = @CharacterID AND DealClientID = @DealClientID;
    IF @DealClientIDX IS NULL
    BEGIN
        INSERT dbo.RC627_DealClient (CharacterID, DealClientID) VALUES (@CharacterID, @DealClientID);
        SET @DealClientIDX = CONVERT(int, SCOPE_IDENTITY());
    END;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetCarExtState
    @CarIDX int, @CharacterID int, @CarInventoryItemIDX bigint, @ItemIDX bigint, @ItemID int,
    @CarOLDExtState tinyint, @CarExtState tinyint
AS
BEGIN
    -- PqOpenExteriorCell (GameServer 0x005AB7A0). The server sees only whether the call raised an error (it answers
    -- the client 4 on an error), so every refusal is a THROW. @CarExtState is the new bit (1/2/4/8 for cells 36/37/38/44; 627 has four cells)
    -- ORed with the state the server holds. The stored state is the source of truth and the bits are ORed into it,
    -- so a stale @CarOLDExtState does not fail the call. The cell item is consumed here: the server removes it only
    -- from its own memory.
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetCarExtState;
    BEGIN TRY
        IF @CarIDX IS NULL OR @CharacterID IS NULL OR @CarInventoryItemIDX IS NULL OR @ItemID IS NULL
           OR @CarExtState IS NULL OR (@CarExtState & ~15)<>0
            THROW 50810,'SetCarExtState: invalid arguments.',1;
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInfo WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID)
            THROW 50811,'SetCarExtState: the racer does not own the car.',1;
        DECLARE @Stored int;
        SELECT @Stored=CarExtState FROM dbo.RC627_CarExt WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX;
        SET @Stored=ISNULL(@Stored,0);
        IF (@CarExtState & ~@Stored)=0
            THROW 50812,'SetCarExtState: the cell is already open.',1;
        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID AND ItemID=@ItemID;
        IF @@ROWCOUNT<>1
            THROW 50813,'SetCarExtState: the cell item is not the racer''s.',1;
        UPDATE dbo.RC627_CarExt SET CarExtState=@Stored|@CarExtState WHERE CarIDX=@CarIDX;
        IF @@ROWCOUNT=0
            INSERT dbo.RC627_CarExt (CarIDX,CharacterID,CarExtState) VALUES (@CarIDX,@CharacterID,@CarExtState);
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetCarExtState;
        THROW;
    END CATCH;
END;
GO
