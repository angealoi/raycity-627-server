-- Live-run fixes 3 (written 2026-11-25, NOT INSTALLED), from verify-20261125\native-stage3-live.md:
--  1) PqGiftCar answered 2: the server called GlobalAccount.dbo.NW_GetCharacterName2CharacterInfo (KR publisher path,
--     GS#136) and the procedure does not exist. Written here together with every other NW_ procedure of the contract that
--     the working database lacks: NW_AddCashItemErrorLog, NW_SetFriendCharacterName (GlobalAccount), NW_BuyCashCharacterName
--     (GlobalAccount), NW_BuyCashInventory, NW_BuyCashPersonalShop, NW_GiftCashItem (GameDB00), NW_BuyRandomCapsule
--     (GameEvent). NW_BuyCashItem and NW_BuyCashCar are in ray-cash627.sql (not repeated). NW_GetPCInventory (GS#231) too: the
--     same-named TABLE of GameDB00 is renamed to RC627_NW_GetPCInventory_Table first.
--  2) PqBuyPersonalShopItem answered 99 (DBERROR sp result = 1): BuyPersonalShopItem refused every server call although the
--     same arguments with the buyer's GarageIDX succeed. Cause found by comparing the declaration with the contract
--     (contracts-part4.md 410, row 10): @BuyCarInventoryIDX is "the buyer's car inventory", i.e. the inventory the client
--     had open (the same value BuyItem receives; BuyItem accepts the garage, the warehouse or any car inventory of the
--     racer). The installed text demanded @BuyCarInventoryIDX = GarageIDX, so a car inventory or an expansion inventory
--     was always refused (Result 1), whatever the cell. (`추론`: the arguments the server really sent could not be captured,
--     the extended event cut the statement at the item name; the garage-only check is the one condition that matches
--     "cell does not matter" and "same state succeeds by hand with the garage id".) Fix: the capacity of the target is
--     found the way BuyItem finds it. Every refusal now also writes a row to GameDB00.RC627_PersonalShopRefusal (all
--     arguments and the reason code), so a further refusal can be read from the table instead of guessed.
--
-- Cash: the NW_ purchase procedures take the price with GameDB00.dbo.RAY_SpendCash (ray-cash627.sql: RAY_CashBalance,
-- per account) and return 0 = done, 3 = not enough cash, 1 = any other refusal, like NW_BuyCashItem there. Rename:
-- 1 name taken, 2 not enough cash, 3 invalid name or unknown racer (the server maps 1->11, 2->12, 3->13).
-- ray-cash627.sql must be installed first (installer check). Arbitrary rules: names 1..40 characters; NWUserSerial of a
-- racer = its AccountID (the KR publisher has no separate user serial); inventory expansion and personal shop products are
-- one per racer; capsule machine 1 content as in worklist-new627-a.sql (the same CREATE TABLE text).
-- Installed by install-recovery-wave3.py (--file live-fixes627c), checks in wave3_verify_live_fixes627c.py.

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
IF OBJECT_ID(N'dbo.RC627_CashErrorLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_CashErrorLog (
        ErrorLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL, NWTID nvarchar(32) NOT NULL, NWSaleID int NOT NULL, NWCashBalance int NOT NULL,
        StockID int NOT NULL, Price int NOT NULL, Phase tinyint NOT NULL, ErrorCode tinyint NOT NULL,
        LoggedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
CREATE OR ALTER PROCEDURE dbo.NW_GetCharacterName2CharacterInfo
    @CharacterName nvarchar(50),
    @NWUserSerial int OUTPUT,
    @CharacterID int OUTPUT,
    @CharacterLevel smallint OUTPUT
AS
BEGIN
    -- Racer by name for the gift paths (PqGiftCar, PqGiftStock) and the login job: the "user serial" of the KR publisher is
    -- the AccountID. Unknown name: all three outputs 0 (the server then answers the gift with a refusal).
    SET NOCOUNT ON;
    SELECT @NWUserSerial=0, @CharacterID=0, @CharacterLevel=0;
    SELECT @NWUserSerial=AccountID, @CharacterID=CONVERT(int,CharacterID),
           @CharacterLevel=CONVERT(smallint,CASE WHEN CharacterLevel BETWEEN 0 AND 32767 THEN CharacterLevel ELSE 0 END)
      FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterName=@CharacterName;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.NW_AddCashItemErrorLog
    @CharacterID int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @Phase tinyint,
    @ErrorCode tinyint
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_CashErrorLog(CharacterID,NWTID,NWSaleID,NWCashBalance,StockID,Price,Phase,ErrorCode)
    VALUES(@CharacterID,LEFT(ISNULL(@NWTID,N''),32),@NWSaleID,@NWCashBalance,@StockID,@Price,@Phase,@ErrorCode);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.NW_SetFriendCharacterName
    @FriendCharacterID int,
    @FriendCharacterName nvarchar(50),
    @Result tinyint OUTPUT
AS
BEGIN
    -- Refreshes the cached name of a friend in every friend list that holds that racer. Result 0 (also when none does).
    SET NOCOUNT ON;
    SET @Result=0;
    UPDATE dbo.RC_GetFriendList SET nameunknow=LEFT(@FriendCharacterName,255) WHERE CharacterFriendID=@FriendCharacterID;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=3;
    IF NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0
       OR NOT EXISTS(SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID)
        RETURN 0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@Spent tinyint;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NwRename;
    BEGIN TRY
        IF EXISTS(SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
            EXEC GameDB00.dbo.RAY_SpendCash @CharacterID,@Price,@NWTID,@StockID,@Bal OUTPUT,@Spent OUTPUT;
            IF ISNULL(@Spent,1)<>0 SET @Result=2;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NwRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NwRename;
        SET @Result=3;
    END CATCH;
    RETURN 0;
END;
GO

-- @@DATABASE GameDB00
USE [GameDB00]
GO
IF OBJECT_ID(N'dbo.RC627_PersonalShopRefusal',N'U') IS NULL
    CREATE TABLE dbo.RC627_PersonalShopRefusal (
        RefusalIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        RecordedAt datetime NOT NULL DEFAULT(GETDATE()),
        SellCharacterID int NULL, SellPersonalShopIDX int NULL, SellInventoryCellNo int NULL, SellItemID int NULL,
        SellItemCount int NULL, SellPrice int NULL, BuyCharacterID int NULL, BuyCarInventoryIDX int NULL, BuyInventoryCellNo int NULL,
        Reason nvarchar(60) NOT NULL
    );
GO
CREATE OR ALTER PROCEDURE dbo.BuyPersonalShopItem
    @SellCharacterID int, @SellPersonalShopIDX int, @SellInventoryCellNo tinyint, @SellItemID int,
    @SellItemName nvarchar(160), @SellItemCount tinyint, @SellPrice int,
    @BuyCharacterID int, @BuyCarInventoryIDX int, @BuyInventoryCellNo tinyint,
    @BuyCharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Runs on the seller's connection. @SellPrice is the unit price; the total is price x count. The proceeds go to the
    -- seller as a mail with AttachMoney (the server does not refresh the seller's money in memory, like auctions).
    -- 2026-11-25 (live run): the target inventory may be any inventory of the buyer (see live-fixes627c.sql); refusals are logged.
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
        DECLARE @Cap int, @Why nvarchar(60), @Money bigint, @BuyerGarage bigint, @BuyerSize int, @BuyerName nvarchar(50), @State tinyint, @Stored int,
                @Total bigint = CONVERT(bigint, @SellPrice) * @SellItemCount;
        SELECT @State = PersonalShopState FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND CharacterID = @SellCharacterID;
        SELECT @Stored = SellPrice FROM dbo.RC627_PersonalShopPrice WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo;
        SELECT @Money = CharacterMoney, @BuyerGarage = GarageIDX, @BuyerSize = InventorySize, @BuyerName = CharacterName
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @BuyCharacterID;
        SET @BuyCharacterMoney = ISNULL(@Money, 0);
        -- Capacity of the target inventory, found as BuyItem does: the garage or the warehouse (racer inventory size), 44 for
        -- an expansion inventory (InventoryType 1), the car's own size for a car inventory of this racer.
        SELECT @Cap = C.InventorySize
          FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID
         WHERE C.CharacterID = @BuyCharacterID AND @BuyCarInventoryIDX IN (C.GarageIDX, W.InventoryIDX);
        IF @Cap IS NULL
            SELECT @Cap = CASE L.InventoryType WHEN 1 THEN 44 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
             WHERE L.CharacterID = @BuyCharacterID AND L.InventoryItemIDX = @BuyCarInventoryIDX;

        IF ISNULL(@State, 0) = 0 OR @Stored IS NULL OR @Stored <> @SellPrice OR @Money IS NULL OR @Total > @Money
           OR @Cap IS NULL OR @BuyInventoryCellNo >= @Cap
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
            SET @Why = CASE
                WHEN ISNULL(@State, 0) = 0 THEN N'shop not open'
                WHEN @Stored IS NULL OR @Stored <> @SellPrice THEN N'price differs from the shop price list'
                WHEN @Money IS NULL THEN N'unknown buyer'
                WHEN @Total > @Money THEN N'not enough money'
                WHEN @Cap IS NULL THEN N'target inventory is not an inventory of the buyer'
                WHEN @BuyInventoryCellNo >= @Cap THEN N'target cell outside the inventory'
                WHEN NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                                  AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo)
                     THEN N'shop cell is empty'
                WHEN EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                              AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo
                              AND (ItemID <> @SellItemID OR Bonding <> 0 OR ExpireDate <= GETDATE()))
                     THEN N'item differs, is bound or expired'
                WHEN (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                       AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo) < @SellItemCount
                     THEN N'fewer pieces than requested'
                ELSE N'target cell is taken' END;
            INSERT dbo.RC627_PersonalShopRefusal (SellCharacterID, SellPersonalShopIDX, SellInventoryCellNo, SellItemID, SellItemCount,
                SellPrice, BuyCharacterID, BuyCarInventoryIDX, BuyInventoryCellNo, Reason)
            VALUES (@SellCharacterID, @SellPersonalShopIDX, @SellInventoryCellNo, @SellItemID, @SellItemCount, @SellPrice,
                @BuyCharacterID, @BuyCarInventoryIDX, @BuyInventoryCellNo, @Why);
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
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashPersonalShop
    @CharacterID int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Personal shop service product (a service item for the racer). Result 0 ok, 3 not enough cash, 1 other refusal.
    SET NOCOUNT ON;
    SELECT @Result=1;
    IF ISNULL(@ItemID,0)<=0 OR ISNULL(@Price,-1)<0 RETURN 0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@Spent tinyint;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NwShop;
    BEGIN TRY
        EXEC dbo.RAY_SpendCash @CharacterID,@Price,@NWTID,@StockID,@Bal OUTPUT,@Spent OUTPUT;
        IF ISNULL(@Spent,1)<>0
            SET @Result=CASE WHEN EXISTS(SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID) THEN 3 ELSE 1 END;
        ELSE IF EXISTS(SELECT 1 FROM GlobalAccount.dbo.RC_GetServiceItem WHERE CharacterID=@CharacterID AND ItemID=@ItemID)
            SET @Result=1;
        ELSE
        BEGIN
            DECLARE @Next int;
            SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH(UPDLOCK,HOLDLOCK);
            INSERT GlobalAccount.dbo.RC_GetServiceItem(test1,ItemID,duration,createDate,CharacterID)
            VALUES(@Next,@ItemID,ISNULL(@Duration,0),GETDATE(),@CharacterID);
            SET @Result=0;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NwShop; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NwShop;
        SET @Result=1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Inventory expansion product: one to four expansion inventories (InventoryType 11..14) for the racer, stored like
    -- AcceptGiftInventory does (CarIDX = GarageIDX). Result 0 ok, 3 not enough cash, 1 other refusal (incl. already owned).
    SET NOCOUNT ON;
    SELECT @Result=1;
    IF ISNULL(@Price,-1)<0 RETURN 0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@Spent tinyint,@Garage bigint;
    DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
    INSERT @Types(InventoryType)
    SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T) WHERE V.T BETWEEN 11 AND 14;
    SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @Garage IS NULL OR NOT EXISTS(SELECT 1 FROM @Types) RETURN 0;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NwInv;
    BEGIN TRY
        IF EXISTS(SELECT 1 FROM dbo.RC_CarInventoryList WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            SET @Result=1;
        ELSE
        BEGIN
            EXEC dbo.RAY_SpendCash @CharacterID,@Price,@NWTID,@StockID,@Bal OUTPUT,@Spent OUTPUT;
            IF ISNULL(@Spent,1)<>0 SET @Result=3;
            ELSE
            BEGIN
                INSERT dbo.RC_CarInventoryList(CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NwInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NwInv;
        SET @Result=1;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.NW_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays with RAY_SpendCash, the recipient (@CharacterID) gets the
    -- gift row through the installed GiftItem at price 0 (claimed later with AcceptGift*). Result 0 ok, 3 not enough cash,
    -- 1 other refusal; both steps are one transaction.
    SET NOCOUNT ON;
    SELECT @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@Spent tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NwGift;
    BEGIN TRY
        EXEC dbo.RAY_SpendCash @BuyCharacterID,@Price,@NWTID,@StockID,@Bal OUTPUT,@Spent OUTPUT;
        IF ISNULL(@Spent,1)<>0
            SET @Result=CASE WHEN EXISTS(SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@BuyCharacterID) AND ISNULL(@Price,-1)>=0 THEN 3 ELSE 1 END;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            SET @Result=CASE WHEN ISNULL(@G,1)=0 THEN 0 ELSE 1 END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NwGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NwGift;
        SET @Result=1;
    END CATCH;
    RETURN 0;
END;
GO

-- NW_GetPCInventory (GS#231, gameDb = GameDB00): the database held a 1-row heap TABLE of this name (one int column, value
-- 11249, no index, no constraint, nothing referencing it: an accidental SELECT INTO). The procedure cannot exist next to it,
-- so the table is renamed (backup: verify-20261125\pre-wave3-edits\GameDB00.NW_GetPCInventory.table-backup.sql).
IF OBJECT_ID(N'dbo.NW_GetPCInventory',N'U') IS NOT NULL AND OBJECT_ID(N'dbo.RC627_NW_GetPCInventory_Table',N'U') IS NULL
    EXEC sp_rename N'dbo.NW_GetPCInventory', N'RC627_NW_GetPCInventory_Table', N'OBJECT';
GO
CREATE OR ALTER PROCEDURE dbo.NW_GetPCInventory @CarIDX int, @InventoryType tinyint, @MaxInventorySize tinyint,
    @CurrentInventorySize tinyint, @CarInventoryIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Contract GS#231 (GS 0x005DCDD0): no result set; the server reads only the exec success and @CarInventoryIDX (then
    -- reloads the inventories, GS 0x00532240). Arbitrary: the PC room inventory of a car is the row of RC_CarInventoryList
    -- with this CarIDX and InventoryType; it is created when missing and the car (or the garage id) has an owner. The
    -- capacity arguments are not stored (the capacity follows the inventory type, as in GetCarInventoryList). Garage (2)
    -- and warehouse (3) are not list rows. No owner or no such car: @CarInventoryIDX = 0, still RETURN 0.
    SET @CarInventoryIDX = 0;
    IF @CarIDX <= 0 OR @InventoryType IN (0, 2, 3) RETURN 0;
    SELECT TOP (1) @CarInventoryIDX = CONVERT(int, InventoryItemIDX) FROM dbo.RC_CarInventoryList
     WHERE CarIDX = @CarIDX AND InventoryType = @InventoryType ORDER BY InventoryItemIDX;
    IF @CarInventoryIDX <> 0 RETURN 0;
    DECLARE @Owner int;
    SELECT @Owner = CharacterID FROM dbo.RC_CarInfo WHERE CarIDX = @CarIDX;
    IF @Owner IS NULL SELECT @Owner = CharacterID FROM dbo.RC_CharacterInfo WHERE GarageIDX = @CarIDX;
    IF @Owner IS NULL RETURN 0;
    INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType) VALUES (@Owner, @CarIDX, @InventoryType);
    SET @CarInventoryIDX = CONVERT(int, SCOPE_IDENTITY());
    RETURN 0;
END;
GO
-- @@DATABASE GameEvent
USE [GameEvent]
GO
IF OBJECT_ID(N'dbo.RC627_CapsuleMachine',N'U') IS NULL
    CREATE TABLE dbo.RC627_CapsuleMachine (
        RCSIDX int NOT NULL,                -- machine id
        EntryNo tinyint NOT NULL,
        RandomType tinyint NOT NULL,        -- 1 item, 2 rain (game money)
        ItemID int NOT NULL,                -- RandomType 1
        Amount tinyint NOT NULL,
        Param1 int NOT NULL,                -- RandomType 2: the rain amount
        Weight int NOT NULL,
        CONSTRAINT PK_RC627_CapsuleMachine PRIMARY KEY (RCSIDX,EntryNo)
    );
GO
IF OBJECT_ID(N'dbo.RC627_CapsuleReward',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CapsuleReward (
        RCRIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        RCSIDX int NOT NULL,
        StockID int NOT NULL,
        SourceItemID int NOT NULL,
        RandomType tinyint NOT NULL,        -- 1 item, 2 rain
        ItemID int NOT NULL,
        Amount tinyint NOT NULL,
        Param1 int NOT NULL,
        State tinyint NOT NULL DEFAULT(0),  -- 0 waiting to be claimed, 1 claimed
        CreatedAt datetime NOT NULL DEFAULT(GETDATE())
    );
    CREATE INDEX IX_RC627_CapsuleReward_Character ON dbo.RC627_CapsuleReward(CharacterID,State);
END;
GO
IF NOT EXISTS (SELECT 1 FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=1)
    INSERT dbo.RC627_CapsuleMachine(RCSIDX,EntryNo,RandomType,ItemID,Amount,Param1,Weight) VALUES
        (1,1,2,0,1,1000,40),(1,2,2,0,1,10000,30),(1,3,1,11948,1,0,20),(1,4,1,11949,1,0,10);
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @CharacterID int,
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored in RC627_CapsuleReward (State 0); the
    -- server reads them with GetRandomCapsuleRewardList and grants them with SetCapsuleReward_Item. The price is taken
    -- with GameDB00.dbo.RAY_SpendCash. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9).
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Spent tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int;
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0 RETURN 0;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NwCapsule;
    BEGIN TRY
        EXEC GameDB00.dbo.RAY_SpendCash @CharacterID,@Price,@NWTID,@StockID,@Bal OUTPUT,@Spent OUTPUT;
        IF ISNULL(@Spent,1)<>0
            SET @Fail=CASE WHEN EXISTS(SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID) THEN 1 ELSE 2 END;
        WHILE @Fail=0 AND @i<@BuyAmount
        BEGIN
            SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
            SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
              FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
             WHERE Cum>@Pick ORDER BY EntryNo;
            INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
            VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
            SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
            SET @i+=1;
        END;
        IF @Fail=0 SELECT @Result=0,@LotteryState=1;
        IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NwCapsule; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION NwCapsule;
        SET @Fail=2;
    END CATCH;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    RETURN 0;
END;
GO
