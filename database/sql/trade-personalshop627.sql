IF OBJECT_ID(N'dbo.RC627_TradeWait',N'U') IS NULL
    CREATE TABLE dbo.RC627_TradeWait (
        InventoryItemIDX bigint NOT NULL CONSTRAINT PK_RC627_TradeWait PRIMARY KEY,
        TradeSessionIDX int NOT NULL,
        OwnerCharacterID int NOT NULL,
        FromCarInventoryIDX bigint NOT NULL,
        FromInventoryCellNo tinyint NOT NULL,
        TradeWaitCellNo tinyint NOT NULL,
        TargetCarInventoryIDX bigint NULL,
        TargetInventoryCellNo tinyint NULL,
        INDEX IX_RC627_TradeWait_Session (TradeSessionIDX, TradeWaitCellNo)
    );
GO
IF OBJECT_ID(N'dbo.RC627_TradeDone',N'U') IS NULL
    CREATE TABLE dbo.RC627_TradeDone (
        TradeSessionIDX int NOT NULL CONSTRAINT PK_RC627_TradeDone PRIMARY KEY,
        CompletedAt datetime NOT NULL CONSTRAINT DF_RC627_TradeDone_At DEFAULT (GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_PersonalShop',N'U') IS NULL
    CREATE TABLE dbo.RC627_PersonalShop (
        CharacterID int NOT NULL CONSTRAINT PK_RC627_PersonalShop PRIMARY KEY,
        PersonalShopIDX int NOT NULL CONSTRAINT UQ_RC627_PersonalShop_IDX UNIQUE,
        ShopTitle nvarchar(100) NOT NULL CONSTRAINT DF_RC627_PersonalShop_Title DEFAULT (N''),
        PersonalShopState tinyint NOT NULL CONSTRAINT DF_RC627_PersonalShop_State DEFAULT (0)
    );
GO
IF OBJECT_ID(N'dbo.RC627_PersonalShopPrice',N'U') IS NULL
    CREATE TABLE dbo.RC627_PersonalShopPrice (
        PersonalShopIDX int NOT NULL,
        InventoryCellNo tinyint NOT NULL,
        SellPrice int NOT NULL,
        CONSTRAINT PK_RC627_PersonalShopPrice PRIMARY KEY (PersonalShopIDX, InventoryCellNo)
    );
GO
-- Puts every waiting row of the two sessions back where it came from. The caller owns the transaction.
-- A row whose old cell now holds a different item goes to the lowest free cell of the same inventory; a row that
-- finds no free cell stays waiting and @Result becomes 1. Safe to call any number of times.
CREATE OR ALTER PROCEDURE dbo.RC627_TradeRestore @SessionA int, @SessionB int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    -- A waiting entry whose row is gone, or no longer waits under that session, has nothing left to restore.
    DELETE W FROM dbo.RC627_TradeWait AS W
     WHERE W.TradeSessionIDX IN (@SessionA, @SessionB)
       AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem AS I
                        WHERE I.InventoryItemIDX = W.InventoryItemIDX AND I.CarInventoryIDX = -W.TradeSessionIDX);

    DECLARE @Groups TABLE (G int IDENTITY(1,1) PRIMARY KEY, Owner int NOT NULL, FromCar bigint NOT NULL,
                           FromCell tinyint NOT NULL, ItemID int NOT NULL, Capacity int NOT NULL);
    INSERT @Groups (Owner, FromCar, FromCell, ItemID, Capacity)
    SELECT W.OwnerCharacterID, W.FromCarInventoryIDX, W.FromInventoryCellNo, MIN(I.ItemID), MIN(C.InventorySize)
      FROM dbo.RC627_TradeWait AS W
      JOIN dbo.RC_GetInventoryItem AS I ON I.InventoryItemIDX = W.InventoryItemIDX
      JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.OwnerCharacterID
     WHERE W.TradeSessionIDX IN (@SessionA, @SessionB)
     GROUP BY W.OwnerCharacterID, W.FromCarInventoryIDX, W.FromInventoryCellNo;

    DECLARE @G int = 0, @Owner int, @Car bigint, @Cell tinyint, @Item int, @Capacity int, @Dest tinyint;
    WHILE 1 = 1
    BEGIN
        SELECT TOP(1) @G = G, @Owner = Owner, @Car = FromCar, @Cell = FromCell, @Item = ItemID, @Capacity = Capacity
          FROM @Groups WHERE G > @G ORDER BY G;
        IF @@ROWCOUNT = 0 BREAK;
        SET @Dest = NULL;
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                        WHERE CharacterID = @Owner AND CarInventoryIDX = @Car AND InventoryCellNo = @Cell AND ItemID <> @Item)
            SET @Dest = @Cell;
        ELSE
            SELECT TOP(1) @Dest = N.n
              FROM (SELECT TOP(255) CONVERT(tinyint, ROW_NUMBER() OVER (ORDER BY object_id) - 1) AS n FROM sys.all_objects) AS N
             WHERE N.n < @Capacity
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem AS X
                                WHERE X.CharacterID = @Owner AND X.CarInventoryIDX = @Car AND X.InventoryCellNo = N.n)
             ORDER BY N.n;
        IF @Dest IS NULL
        BEGIN
            SET @Result = 1;
            CONTINUE;
        END;
        UPDATE I SET CharacterID = @Owner, CarInventoryIDX = @Car, InventoryCellNo = @Dest
          FROM dbo.RC_GetInventoryItem AS I
          JOIN dbo.RC627_TradeWait AS W ON W.InventoryItemIDX = I.InventoryItemIDX
         WHERE W.TradeSessionIDX IN (@SessionA, @SessionB) AND W.OwnerCharacterID = @Owner
           AND W.FromCarInventoryIDX = @Car AND W.FromInventoryCellNo = @Cell AND I.CarInventoryIDX = -W.TradeSessionIDX;
        DELETE W FROM dbo.RC627_TradeWait AS W
         WHERE W.TradeSessionIDX IN (@SessionA, @SessionB) AND W.OwnerCharacterID = @Owner
           AND W.FromCarInventoryIDX = @Car AND W.FromInventoryCellNo = @Cell;
    END;
END;
GO
CREATE PROCEDURE dbo.MoveTradeWaitInventory
    @TradeSessionIDX int, @CarInventoryItemIDX bigint, @FromCarInventoryIDX int, @FromInventoryCellNo tinyint,
    @FromItemID int, @TradeWaitCellNo tinyint, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- An accepted item leaves its inventory: the row is parked in container -TradeSessionIDX at the waiting cell, so
    -- GetInventoryItem and GetCarInventoryList no longer show it and the receiver's cell search can use its cell.
    SET @Result = 1;
    IF @TradeSessionIDX IS NULL OR @TradeSessionIDX <= 0 OR @CarInventoryItemIDX IS NULL OR @FromCarInventoryIDX IS NULL
       OR @FromInventoryCellNo IS NULL OR @FromItemID IS NULL OR @TradeWaitCellNo IS NULL OR @TradeWaitCellNo >= 9
        RETURN;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION MoveTradeWaitInventory;
    BEGIN TRY
        DECLARE @Owner int, @Garage bigint;
        SELECT @Owner = CharacterID FROM dbo.RC_Trade WITH (UPDLOCK, HOLDLOCK) WHERE TradeSessionIDX = @TradeSessionIDX;
        SELECT @Garage = GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = @Owner;

        IF @Owner IS NULL OR @Garage IS NULL OR @FromCarInventoryIDX <> @Garage
           -- one waiting cell holds the rows of one origin cell
           OR EXISTS (SELECT 1 FROM dbo.RC627_TradeWait WITH (UPDLOCK, HOLDLOCK)
                       WHERE TradeSessionIDX = @TradeSessionIDX AND TradeWaitCellNo = @TradeWaitCellNo
                         AND (OwnerCharacterID <> @Owner OR FromCarInventoryIDX <> @FromCarInventoryIDX
                              OR FromInventoryCellNo <> @FromInventoryCellNo))
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE InventoryItemIDX = @CarInventoryItemIDX AND CharacterID = @Owner
                             AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo
                             AND ItemID = @FromItemID AND Bonding = 0
                             AND (ExpireDate IS NULL OR ExpireDate > GETDATE()))
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN;
        END;

        INSERT dbo.RC627_TradeWait (InventoryItemIDX, TradeSessionIDX, OwnerCharacterID, FromCarInventoryIDX,
                                    FromInventoryCellNo, TradeWaitCellNo)
        VALUES (@CarInventoryItemIDX, @TradeSessionIDX, @Owner, @FromCarInventoryIDX, @FromInventoryCellNo, @TradeWaitCellNo);
        UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = -@TradeSessionIDX, InventoryCellNo = @TradeWaitCellNo
         WHERE InventoryItemIDX = @CarInventoryItemIDX;
        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION MoveTradeWaitInventory;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetTradeTargetInventory
    @TradeSessionIDX int, @tradeWaitCellNo tinyint, @TargetCarInventoryIDX int, @TargetInventoryCellNo tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- The server has no result argument here; it treats a failed execution as "no room" (1001) and cancels the trade.
    DECLARE @Receiver int, @Garage bigint, @Size int;
    SELECT @Receiver = TargetCharacterID FROM dbo.RC_Trade WHERE TradeSessionIDX = @TradeSessionIDX;
    IF @Receiver IS NULL THROW 50701, 'The trade session does not exist.', 1;
    SELECT @Garage = GarageIDX, @Size = InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID = @Receiver;
    IF @Garage IS NULL OR @TargetCarInventoryIDX IS NULL OR @TargetCarInventoryIDX <> @Garage
        THROW 50702, 'The target inventory is not the trade partner''s inventory.', 1;
    IF @TargetInventoryCellNo IS NULL OR @TargetInventoryCellNo >= @Size
        THROW 50703, 'The target cell is outside the trade partner''s inventory.', 1;
    UPDATE dbo.RC627_TradeWait SET TargetCarInventoryIDX = @TargetCarInventoryIDX, TargetInventoryCellNo = @TargetInventoryCellNo
     WHERE TradeSessionIDX = @TradeSessionIDX AND TradeWaitCellNo = @tradeWaitCellNo;
    IF @@ROWCOUNT = 0 THROW 50704, 'No item waits in that trade cell.', 1;
END;
GO
CREATE PROCEDURE dbo.TradeCancel
    @A_CharacterID int, @A_TradeSessionIDX int, @B_CharacterID int, @B_TradeSessionIDX int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    -- A session id of 0 means AddTradeSession never ran; a session that does not belong to the stated racer is ignored.
    DECLARE @SA int, @SB int;
    SELECT @SA = TradeSessionIDX FROM dbo.RC_Trade WHERE TradeSessionIDX = NULLIF(@A_TradeSessionIDX, 0) AND CharacterID = @A_CharacterID;
    SELECT @SB = TradeSessionIDX FROM dbo.RC_Trade WHERE TradeSessionIDX = NULLIF(@B_TradeSessionIDX, 0) AND CharacterID = @B_CharacterID;
    IF @SA IS NULL AND @SB IS NULL RETURN;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION TradeCancel;
    BEGIN TRY
        EXEC dbo.RC627_TradeRestore @SA, @SB, @Result OUTPUT;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION TradeCancel;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.TradeExchange
    @A_CharacterID int, @A_TradeSessionIDX int, @A_TradeMoney int,
    @B_CharacterID int, @B_TradeSessionIDX int, @B_TradeMoney int,
    @A_RetMoney int OUTPUT, @B_RetMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Items, money or both. Every refusal restores the waiting rows in the same transaction and answers 1, because the
    -- server does not call TradeCancel after a non-zero Result. An unexpected error is rethrown; the server then runs
    -- TradeCancel itself. No log database is written (GameLog00 does not exist here).
    SELECT @Result = 1, @A_RetMoney = 0, @B_RetMoney = 0;
    IF @A_CharacterID IS NULL OR @B_CharacterID IS NULL OR @A_TradeSessionIDX IS NULL OR @B_TradeSessionIDX IS NULL RETURN;
    SELECT @A_TradeMoney = ISNULL(@A_TradeMoney, 0), @B_TradeMoney = ISNULL(@B_TradeMoney, 0);

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION TradeExchange;
    BEGIN TRY
        DECLARE @Ok bit = 1, @MoneyA bigint, @MoneyB bigint, @SA int, @SB int, @Restore tinyint;
        SELECT @MoneyA = CharacterMoney FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @A_CharacterID;
        SELECT @MoneyB = CharacterMoney FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @B_CharacterID;
        SELECT @A_RetMoney = ISNULL(@MoneyA, 0), @B_RetMoney = ISNULL(@MoneyB, 0);
        -- Only sessions that belong to the two racers, in both directions, are ever touched.
        SELECT @SA = TradeSessionIDX FROM dbo.RC_Trade
         WHERE TradeSessionIDX = NULLIF(@A_TradeSessionIDX, 0) AND CharacterID = @A_CharacterID AND TargetCharacterID = @B_CharacterID;
        SELECT @SB = TradeSessionIDX FROM dbo.RC_Trade
         WHERE TradeSessionIDX = NULLIF(@B_TradeSessionIDX, 0) AND CharacterID = @B_CharacterID AND TargetCharacterID = @A_CharacterID;

        IF @A_CharacterID = @B_CharacterID OR @MoneyA IS NULL OR @MoneyB IS NULL OR @SA IS NULL OR @SB IS NULL OR @SA = @SB
           OR EXISTS (SELECT 1 FROM dbo.RC627_TradeDone WHERE TradeSessionIDX IN (@SA, @SB))
            SET @Ok = 0;
        -- Money: 0 <= offer <= holdings (no 100000 floor), result within int.
        IF @Ok = 1 AND (@A_TradeMoney < 0 OR @A_TradeMoney > @MoneyA OR @B_TradeMoney < 0 OR @B_TradeMoney > @MoneyB
                        OR @MoneyA - @A_TradeMoney + @B_TradeMoney > 2147483647
                        OR @MoneyB - @B_TradeMoney + @A_TradeMoney > 2147483647)
            SET @Ok = 0;

        DECLARE @Moves TABLE (InventoryItemIDX bigint NOT NULL PRIMARY KEY, NewOwner int NOT NULL, TargetCar bigint NULL,
                              TargetCell tinyint NULL, ItemID int NOT NULL);
        IF @Ok = 1
        BEGIN
            INSERT @Moves (InventoryItemIDX, NewOwner, TargetCar, TargetCell, ItemID)
            SELECT W.InventoryItemIDX, CASE WHEN W.TradeSessionIDX = @SA THEN @B_CharacterID ELSE @A_CharacterID END,
                   W.TargetCarInventoryIDX, W.TargetInventoryCellNo, I.ItemID
              FROM dbo.RC627_TradeWait AS W
              JOIN dbo.RC_GetInventoryItem AS I ON I.InventoryItemIDX = W.InventoryItemIDX AND I.CarInventoryIDX = -W.TradeSessionIDX
             WHERE W.TradeSessionIDX IN (@SA, @SB);
            -- a waiting entry whose item is gone, or an entry without a target cell, cancels the exchange
            IF (SELECT COUNT(*) FROM dbo.RC627_TradeWait WHERE TradeSessionIDX IN (@SA, @SB)) <> (SELECT COUNT(*) FROM @Moves)
               OR EXISTS (SELECT 1 FROM @Moves AS M
                           WHERE M.TargetCar IS NULL OR M.TargetCell IS NULL
                              OR NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo AS C
                                              WHERE C.CharacterID = M.NewOwner AND C.GarageIDX = M.TargetCar
                                                AND M.TargetCell < C.InventorySize))
               -- a target cell that already holds a different item
               OR EXISTS (SELECT 1 FROM @Moves AS M
                           WHERE EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem AS X
                                          WHERE X.CharacterID = M.NewOwner AND X.CarInventoryIDX = M.TargetCar
                                            AND X.InventoryCellNo = M.TargetCell AND X.ItemID <> M.ItemID))
               -- two different items aimed at one cell
               OR EXISTS (SELECT 1 FROM @Moves GROUP BY NewOwner, TargetCar, TargetCell HAVING COUNT(DISTINCT ItemID) > 1)
               -- a stack larger than the item allows
               OR EXISTS (SELECT 1
                            FROM (SELECT NewOwner, TargetCar, TargetCell, MIN(ItemID) AS ItemID, COUNT(*) AS Incoming
                                    FROM @Moves GROUP BY NewOwner, TargetCar, TargetCell) AS G
                           WHERE G.Incoming + (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS X
                                                WHERE X.CharacterID = G.NewOwner AND X.CarInventoryIDX = G.TargetCar
                                                  AND X.InventoryCellNo = G.TargetCell)
                                 > ISNULL((SELECT CASE WHEN D.MaxStackCnt < 1 THEN 1 ELSE D.MaxStackCnt END
                                             FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID), 1))
                SET @Ok = 0;
        END;

        IF @Ok = 1
        BEGIN
            UPDATE I SET CharacterID = M.NewOwner, CarInventoryIDX = M.TargetCar, InventoryCellNo = M.TargetCell
              FROM dbo.RC_GetInventoryItem AS I JOIN @Moves AS M ON M.InventoryItemIDX = I.InventoryItemIDX;
            DELETE FROM dbo.RC627_TradeWait WHERE TradeSessionIDX IN (@SA, @SB);
            SELECT @A_RetMoney = CONVERT(int, @MoneyA - @A_TradeMoney + @B_TradeMoney),
                   @B_RetMoney = CONVERT(int, @MoneyB - @B_TradeMoney + @A_TradeMoney);
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney = @A_RetMoney WHERE CharacterID = @A_CharacterID;
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney = @B_RetMoney WHERE CharacterID = @B_CharacterID;
            INSERT dbo.RC627_TradeDone (TradeSessionIDX) VALUES (@SA), (@SB);
            SET @Result = 0;
        END
        ELSE
            EXEC dbo.RC627_TradeRestore @SA, @SB, @Restore OUTPUT;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION TradeExchange;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetPersonalShopInventory
    @CharacterID int, @CarInventoryIDX int, @PersonalShopIDX int OUTPUT, @ShopTitle nvarchar(200) OUTPUT,
    @PersonalShopState tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- The shop container is a type 4 row of RC_CarInventoryList (CarIDX NULL), so its index never collides with a
    -- garage or car inventory. The shop is created on first load; the server reads RETURN 0 as success.
    SELECT @PersonalShopIDX = 0, @ShopTitle = N'', @PersonalShopState = 0;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION GetPersonalShopInventory;
    BEGIN TRY
        DECLARE @Shop int;
        SELECT @Shop = PersonalShopIDX, @ShopTitle = ShopTitle, @PersonalShopState = PersonalShopState
          FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        IF @Shop IS NULL AND EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID)
        BEGIN
            INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType) VALUES (@CharacterID, NULL, 4);
            SET @Shop = CONVERT(int, SCOPE_IDENTITY());
            INSERT dbo.RC627_PersonalShop (CharacterID, PersonalShopIDX) VALUES (@CharacterID, @Shop);
            SELECT @ShopTitle = N'', @PersonalShopState = 0;
        END;
        SET @PersonalShopIDX = ISNULL(@Shop, 0);
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION GetPersonalShopInventory;
        THROW;
    END CATCH;

    -- Column order is what the server reads: IDX, cell, price, ItemIDX, ItemID, MaxEndurance, CurEndurance, expiry, options.
    SELECT I.InventoryItemIDX, I.InventoryCellNo, ISNULL(P.SellPrice, 0) AS SellPrice, I.ItemIDX, I.ItemID,
           CONVERT(smallint, I.MaxEndurance) AS MaxEndurance, CONVERT(smallint, I.CurEndurance) AS CurEndurance,
           CONVERT(smalldatetime, I.ExpireDate) AS ExpireDate, I.ItemOption1, I.ItemOption2, I.ItemOption3
      FROM dbo.RC_GetInventoryItem AS I
      LEFT JOIN dbo.RC627_PersonalShopPrice AS P ON P.PersonalShopIDX = @PersonalShopIDX AND P.InventoryCellNo = I.InventoryCellNo
     WHERE @PersonalShopIDX <> 0 AND I.CarInventoryIDX = @PersonalShopIDX AND I.CharacterID = @CharacterID
     ORDER BY I.InventoryCellNo, I.InventoryItemIDX;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.SetPersonalShop @CharacterID int, @ShopTitle nvarchar(100), @PersonalShopState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- PersonalShop.ShopTitle is an int column, so title and state live in RC627_PersonalShop.
    IF @CharacterID IS NULL RETURN;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetPersonalShop;
    BEGIN TRY
        DECLARE @Shop int;
        SELECT @Shop = PersonalShopIDX FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        IF @Shop IS NULL AND EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID)
        BEGIN
            INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType) VALUES (@CharacterID, NULL, 4);
            SET @Shop = CONVERT(int, SCOPE_IDENTITY());
            INSERT dbo.RC627_PersonalShop (CharacterID, PersonalShopIDX) VALUES (@CharacterID, @Shop);
        END;
        IF @Shop IS NOT NULL
            UPDATE dbo.RC627_PersonalShop SET ShopTitle = ISNULL(@ShopTitle, N''), PersonalShopState = ISNULL(@PersonalShopState, 0)
             WHERE CharacterID = @CharacterID;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetPersonalShop;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.MoveCarInventoryToPersonalShopInventory
    @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @ToPersonalShopIDX int, @ToInventoryCellNo tinyint,
    @SellPrice int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- The whole stack of the source cell moves (the packet has no count). Refused: price outside 1..200,000,000, an
    -- empty source, bound or expired rows, an occupied shop cell, a shop cell beyond what the racer's personal-shop
    -- service item (types 310..315 = 5..30 cells) allows, or a source that is not the racer's own inventory.
    SET @Result = 1;
    IF @FromCarInventoryIDX IS NULL OR @FromInventoryCellNo IS NULL OR @ToPersonalShopIDX IS NULL
       OR @ToInventoryCellNo IS NULL OR @SellPrice IS NULL OR @SellPrice NOT BETWEEN 1 AND 200000000
        RETURN;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION MoveToShop;
    BEGIN TRY
        DECLARE @Owner int, @Garage bigint, @Cells int = 0;
        SELECT @Owner = CharacterID FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK) WHERE PersonalShopIDX = @ToPersonalShopIDX;
        SELECT @Garage = GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = @Owner;
        SELECT @Cells = ISNULL(MAX(5 * (D.type - 309)), 0)
          FROM GlobalAccount.dbo.RC_GetServiceItem AS S
          JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id = S.ItemID
         WHERE S.CharacterID = @Owner AND S.createDate IS NOT NULL AND D.type BETWEEN 310 AND 315
           AND (S.duration <= 0 OR DATEADD(day, S.duration, S.createDate) > GETDATE());

        IF @Owner IS NULL OR @Garage IS NULL OR @FromCarInventoryIDX <> @Garage OR @ToInventoryCellNo >= @Cells
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE CharacterID = @Owner AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo)
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                       WHERE CharacterID = @Owner AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo
                         AND (Bonding <> 0 OR ExpireDate <= GETDATE()))
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                       WHERE CarInventoryIDX = @ToPersonalShopIDX AND InventoryCellNo = @ToInventoryCellNo)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = @ToPersonalShopIDX, InventoryCellNo = @ToInventoryCellNo
         WHERE CharacterID = @Owner AND CarInventoryIDX = @FromCarInventoryIDX AND InventoryCellNo = @FromInventoryCellNo;
        DELETE FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX = @ToPersonalShopIDX AND InventoryCellNo = @ToInventoryCellNo;
        INSERT dbo.RC627_PersonalShopPrice (PersonalShopIDX, InventoryCellNo, SellPrice)
        VALUES (@ToPersonalShopIDX, @ToInventoryCellNo, @SellPrice);
        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION MoveToShop;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.MovePersonalShopInventoryToCarInventory
    @FromPersonalShopIDX int, @FromInventoryCellNo tinyint, @ToCarInventoryIDX int, @ToInventoryCellNo tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Takes the whole stack back into the owner's inventory. The target cell must exist and be empty.
    SET @Result = 1;
    IF @FromPersonalShopIDX IS NULL OR @FromInventoryCellNo IS NULL OR @ToCarInventoryIDX IS NULL OR @ToInventoryCellNo IS NULL
        RETURN;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION MoveFromShop;
    BEGIN TRY
        DECLARE @Owner int, @Garage bigint, @Size int;
        SELECT @Owner = CharacterID FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK) WHERE PersonalShopIDX = @FromPersonalShopIDX;
        SELECT @Garage = GarageIDX, @Size = InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID = @Owner;

        IF @Owner IS NULL OR @Garage IS NULL OR @ToCarInventoryIDX <> @Garage OR @ToInventoryCellNo >= @Size
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE CharacterID = @Owner AND CarInventoryIDX = @FromPersonalShopIDX AND InventoryCellNo = @FromInventoryCellNo)
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                       WHERE CharacterID = @Owner AND CarInventoryIDX = @ToCarInventoryIDX AND InventoryCellNo = @ToInventoryCellNo)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = @ToCarInventoryIDX, InventoryCellNo = @ToInventoryCellNo
         WHERE CharacterID = @Owner AND CarInventoryIDX = @FromPersonalShopIDX AND InventoryCellNo = @FromInventoryCellNo;
        DELETE FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX = @FromPersonalShopIDX AND InventoryCellNo = @FromInventoryCellNo;
        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION MoveFromShop;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.BuyPersonalShopItem
    @SellCharacterID int, @SellPersonalShopIDX int, @SellInventoryCellNo tinyint, @SellItemID int,
    @SellItemName nvarchar(160), @SellItemCount tinyint, @SellPrice int,
    @BuyCharacterID int, @BuyCarInventoryIDX int, @BuyInventoryCellNo tinyint,
    @BuyCharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Runs on the seller's connection. @SellPrice is the unit price; the total is price x count. The proceeds go to the
    -- seller as a mail with AttachMoney (the server does not refresh the seller's money in memory, like auctions).
    SELECT @BuyCharacterMoney = 0, @Result = 1;
    IF @SellCharacterID IS NULL OR @SellPersonalShopIDX IS NULL OR @SellInventoryCellNo IS NULL OR @SellItemID IS NULL
       OR @SellItemCount IS NULL OR @SellItemCount < 1 OR @SellPrice IS NULL OR @SellPrice < 1
       OR @BuyCharacterID IS NULL OR @BuyCarInventoryIDX IS NULL OR @BuyInventoryCellNo IS NULL OR @BuyCharacterID = @SellCharacterID
    BEGIN
        SELECT @BuyCharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @BuyCharacterID;
        RETURN;
    END;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyPersonalShopItem;
    BEGIN TRY
        DECLARE @Money bigint, @BuyerGarage bigint, @BuyerSize int, @BuyerName nvarchar(50), @State tinyint, @Stored int,
                @Total bigint = CONVERT(bigint, @SellPrice) * @SellItemCount;
        SELECT @State = PersonalShopState FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND CharacterID = @SellCharacterID;
        SELECT @Stored = SellPrice FROM dbo.RC627_PersonalShopPrice WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo;
        SELECT @Money = CharacterMoney, @BuyerGarage = GarageIDX, @BuyerSize = InventorySize, @BuyerName = CharacterName
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @BuyCharacterID;
        SET @BuyCharacterMoney = ISNULL(@Money, 0);

        IF ISNULL(@State, 0) = 0 OR @Stored IS NULL OR @Stored <> @SellPrice OR @Money IS NULL OR @Total > @Money
           OR @BuyCarInventoryIDX <> @BuyerGarage OR @BuyInventoryCellNo >= @BuyerSize
           -- the cell holds only the named item, at least the requested count, none of it bound or expired
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                             AND InventoryCellNo = @SellInventoryCellNo)
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                       WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                         AND InventoryCellNo = @SellInventoryCellNo
                         AND (ItemID <> @SellItemID OR Bonding <> 0 OR ExpireDate <= GETDATE()))
           OR (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
                WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                  AND InventoryCellNo = @SellInventoryCellNo) < @SellItemCount
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                       WHERE CharacterID = @BuyCharacterID AND CarInventoryIDX = @BuyCarInventoryIDX
                         AND InventoryCellNo = @BuyInventoryCellNo)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE I SET CharacterID = @BuyCharacterID, CarInventoryIDX = @BuyCarInventoryIDX, InventoryCellNo = @BuyInventoryCellNo
          FROM dbo.RC_GetInventoryItem AS I
         WHERE I.InventoryItemIDX IN (SELECT TOP(@SellItemCount) InventoryItemIDX FROM dbo.RC_GetInventoryItem
                                       WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                                         AND InventoryCellNo = @SellInventoryCellNo
                                       ORDER BY InventoryItemIDX);
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney = CONVERT(int, @Money - @Total) WHERE CharacterID = @BuyCharacterID;
        INSERT dbo.RC627_Mail (CharacterID, FromCharacterID, SenderName, RewardSource, MailType, Subject, Content, AttachMoney)
        VALUES (@SellCharacterID, @BuyCharacterID, ISNULL(@BuyerName, N''), 102, 15, N'개인상점 판매대금',
                ISNULL(@SellItemName, N''), CONVERT(int, @Total));
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                        WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                          AND InventoryCellNo = @SellInventoryCellNo)
            DELETE FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo;
        SELECT @BuyCharacterMoney = CONVERT(int, @Money - @Total), @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyPersonalShopItem;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetClearErrorInventory @CharacterID int, @CarInventoryIDX int, @PersonalShopIDX int
AS
BEGIN
    SET NOCOUNT ON;
    -- Every procedure of the trade and the personal shop is one transaction, so no inventory is left half moved. The only
    -- leftover that can exist is a price entry whose cell is empty; it is removed when the shop is named.
    IF ISNULL(@PersonalShopIDX, 0) <> 0
        DELETE P FROM dbo.RC627_PersonalShopPrice AS P
         WHERE P.PersonalShopIDX = @PersonalShopIDX
           AND EXISTS (SELECT 1 FROM dbo.RC627_PersonalShop AS S WHERE S.PersonalShopIDX = P.PersonalShopIDX AND S.CharacterID = @CharacterID)
           AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem AS I
                            WHERE I.CarInventoryIDX = P.PersonalShopIDX AND I.InventoryCellNo = P.InventoryCellNo);
END;
GO
CREATE PROCEDURE dbo.AddDealItem @CharacterID int, @ItemID int, @DealItemIDX int OUTPUT
AS
BEGIN
    -- Cheat-code path only (0x0058E2A0). The deal tables are not recovered, so nothing is stored.
    SET NOCOUNT ON;
    SET @DealItemIDX = 0;
END;
GO
CREATE PROCEDURE dbo.DelDealItem @CharacterID int, @ItemID int
AS
BEGIN
    SET NOCOUNT ON;
END;
GO
CREATE PROCEDURE dbo.AddDealClient @CharacterID int, @DealClientID int, @DealClientIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @DealClientIDX = 0;
END;
GO
CREATE PROCEDURE dbo.DelDealClient @CharacterID int, @DealClientID int
AS
BEGIN
    SET NOCOUNT ON;
END;
GO
CREATE PROCEDURE dbo.SetQuestReward_DealItem @CharacterID int, @ItemID int, @DealItemIDX int OUTPUT
AS
BEGIN
    -- Not recovered: the deal inventory has no stored form yet. Reports "no deal item".
    SET NOCOUNT ON;
    SET @DealItemIDX = 0;
END;
GO
CREATE PROCEDURE dbo.SetDealReward_Item
    @CharacterID int, @DealItemID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @MaxStackCnt tinyint,
    @ItemID int, @Bonding tinyint, @Endurance smallint, @Duration smallint,
    @ItemOption1 int, @ItemOption2 int, @ItemOption3 int, @Result tinyint OUTPUT
AS
BEGIN
    -- Not recovered: refuses and grants nothing.
    SET NOCOUNT ON;
    SET @Result = 1;
END;
GO
CREATE PROCEDURE dbo.BuyDealItem
    @CharacterID int, @BuyDealClientID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @Stacking tinyint,
    @Price int, @ItemID int, @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Not recovered: refuses, charges nothing, answers the current money.
    SET NOCOUNT ON;
    SELECT @CharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
    SELECT @CharacterMoney = ISNULL(@CharacterMoney, 0), @Result = 1;
END;
GO
CREATE PROCEDURE dbo.SellDealItem
    @CharacterID int, @SellDealClientID int, @DealInventoryItemIDX bigint, @CarInventoryIDX int,
    @InventoryCellNo tinyint, @Price int, @ItemID int,
    @BuyDealClientID int OUTPUT, @BuyPrice int OUTPUT, @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Not recovered: refuses, pays nothing, answers the current money.
    SET NOCOUNT ON;
    SELECT @CharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID;
    SELECT @BuyDealClientID = 0, @BuyPrice = 0, @CharacterMoney = ISNULL(@CharacterMoney, 0), @Result = 1;
END;
GO
CREATE PROCEDURE dbo.ReplaceDealInventoryItem
    @FromCarInventoryIDX int, @FromInventoryCellNo tinyint, @FromItemID int,
    @ToCarInventoryIDX int, @ToInventoryCellNo tinyint, @ToItemID int, @Bonding tinyint, @Result tinyint OUTPUT
AS
BEGIN
    -- Not recovered: refuses and moves nothing.
    SET NOCOUNT ON;
    SET @Result = 1;
END;
