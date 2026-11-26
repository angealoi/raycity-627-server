-- KR cash shop without a billing server (feature 26, patch list I13 / I14, decision D15) and the item grant of the
-- PlayAlone reward (feature 01). Written 2026-11-25, NOT installed by writing it.
-- Spec: analysis-v2\60-server627-spec\features\26-kr-cash-shop.md, schema-additions.md S4 / S5 (approved by the user
--       2026-11-25), features\arbitrary-rules.csv (26-cash-shop), specs-20261125\native-stage4-cash-playalone-upgrade.md.
--
-- Who calls what:
--   rc627gs.dll, own ODBC connection (native627\src\gs\db.cpp), {? = call dbo.RAY_X(?, ...)} with int parameters:
--       RAY_GetCashBalance, RAY_AddCash, RAY_GiveItem
--   the 580 GameServer.exe, its own DbSp classes (game DB of the racer, positional binding, RETURN must be 0):
--       NW_BuyCashItem  (constructor 0x61CA40, executed by 0x613DD0 = publisher slot 18)
--       NW_BuyCashCar   (constructor 0x61F4F0, executed by 0x6150B0 = publisher slot 21)
--     Both were missing in the working database (the KR billing server never completed a purchase). They take the
--     price from the cash balance below and then grant through the recovered game-money procedures BuyItem / BuyCar
--     with a price of 0, in one transaction: either the cash is taken and everything is granted, or nothing changes.
--   RAY_SpendCash is called by the two NW_ procedures only.
--
-- Database: the game DB (GameDB00), NOT globalDb as schema-additions.md S4 / S5 say. Reason: the two NW_ procedures run
--   in the game DB and must take the cash in the same transaction as the grant, and the DLL's own connection is a game
--   DB connection. The balance is per ACCOUNT; with more than one game DB an account would have one balance per game
--   DB, so this design assumes the single game DB the project runs with (MASTER-SPEC R9).
-- Cash is earned in the game (ARBITRARY rules, arbitrary-rules.csv): 500 on the first balance read of a day, level x 100
--   at every level-up (the DLL calls RAY_AddCash). Result of an NW_ procedure: 0 = done, 3 = not enough cash, 1 = any
--   other refusal (the server answers PrBuyStock 16 for 3 and 0x1C0001 for other values; PrBuyCar 4 for any non-zero).
--   Round 28: NW_BuyCashItem now answers 1 for 'not enough cash' too (16 is shown as a level message by the 627 client); NW_BuyCashCar still 3.
-- RAY_CashLog.Amount: negative = spent (NWTID = the purchase id the DLL made, RAY + 12 digits), positive = granted
--   (NWTID = GRANT:<reason>: 1 daily, 2 level-up, 3 operator).
-- Rules kept from the 580 contracts: SET NOCOUNT ON, every OUTPUT always SET to a non-NULL value, RETURN 0 on every path.
-- @Price of NW_BuyCashCar: the 580 server passes the price field of the client's PqBuyCar (0x61555C); rc627gs.dll
--   patches that read to the product definition's price (h_cash.cpp, 2026-11-25). NW_BuyCashItem always got the
--   definition's price (0x613DD0). The procedures take @Price as it comes.
-- Install: install-ray-cash627.py (dry run by default; --apply --servers-stopped). Needs dbo.BuyItem and dbo.BuyCar.

-- @@DATABASE GameDB00
USE [GameDB00]
GO
-- S4: cash balance per account. LastDailyKey = yyyymmdd of the last day the daily cash was granted.
IF OBJECT_ID(N'dbo.RAY_CashBalance', N'U') IS NULL
    CREATE TABLE dbo.RAY_CashBalance (
        AccountID int NOT NULL CONSTRAINT PK_RAY_CashBalance PRIMARY KEY,
        Balance int NOT NULL,
        LastDailyKey int NOT NULL
    )
GO
-- S5: every change of a balance.
IF OBJECT_ID(N'dbo.RAY_CashLog', N'U') IS NULL
    CREATE TABLE dbo.RAY_CashLog (
        LogIDX bigint IDENTITY(1,1) NOT NULL CONSTRAINT PK_RAY_CashLog PRIMARY KEY,
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        Amount int NOT NULL,
        NWTID nvarchar(32) NOT NULL,
        StockID int NOT NULL,
        LoggedAt smalldatetime NOT NULL
    )
GO
-- Balance of an account. @DayKey = yyyymmdd of the server's local day (0 = do not grant): the first read of a day adds
-- the daily cash (500) and reports it in @Granted. A missing row is created with balance 0.
CREATE PROCEDURE dbo.RAY_GetCashBalance
    @AccountID int,
    @DayKey int,
    @Balance int OUTPUT,
    @Granted int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Balance = 0;
    SET @Granted = 0;
    IF @AccountID IS NULL RETURN 0;
    DECLARE @Last int, @Have int;
    BEGIN TRANSACTION;
    SELECT @Have = Balance, @Last = LastDailyKey FROM dbo.RAY_CashBalance WITH (UPDLOCK, HOLDLOCK)
     WHERE AccountID = @AccountID;
    IF @Have IS NULL
    BEGIN
        INSERT dbo.RAY_CashBalance (AccountID, Balance, LastDailyKey) VALUES (@AccountID, 0, 0);
        SELECT @Have = 0, @Last = 0;
    END;
    IF ISNULL(@DayKey, 0) > @Last
    BEGIN
        SET @Granted = CASE WHEN @Have > 2000000000 - 500 THEN 2000000000 - @Have ELSE 500 END;
        IF @Granted < 0 SET @Granted = 0;
        SET @Have += @Granted;
        UPDATE dbo.RAY_CashBalance SET Balance = @Have, LastDailyKey = @DayKey WHERE AccountID = @AccountID;
        IF @Granted > 0
            INSERT dbo.RAY_CashLog (AccountID, CharacterID, Amount, NWTID, StockID, LoggedAt)
            VALUES (@AccountID, 0, @Granted, N'GRANT:1', 0, GETDATE());
    END;
    COMMIT TRANSACTION;
    SET @Balance = @Have;
    RETURN 0;
END;
GO
-- Adds cash (@Amount > 0; anything else changes nothing). @Reason: 2 level-up, 3 operator. The balance stops at
-- 2,000,000,000.
CREATE PROCEDURE dbo.RAY_AddCash
    @AccountID int,
    @Amount int,
    @Reason tinyint,
    @CharacterID int,
    @Balance int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Balance = 0;
    IF @AccountID IS NULL RETURN 0;
    DECLARE @Have int, @Add int = CASE WHEN @Amount > 0 THEN @Amount ELSE 0 END;
    BEGIN TRANSACTION;
    SELECT @Have = Balance FROM dbo.RAY_CashBalance WITH (UPDLOCK, HOLDLOCK) WHERE AccountID = @AccountID;
    IF @Have IS NULL
    BEGIN
        INSERT dbo.RAY_CashBalance (AccountID, Balance, LastDailyKey) VALUES (@AccountID, 0, 0);
        SET @Have = 0;
    END;
    IF @Add > 2000000000 - @Have SET @Add = 2000000000 - @Have;
    IF @Add > 0
    BEGIN
        SET @Have += @Add;
        UPDATE dbo.RAY_CashBalance SET Balance = @Have WHERE AccountID = @AccountID;
        INSERT dbo.RAY_CashLog (AccountID, CharacterID, Amount, NWTID, StockID, LoggedAt)
        VALUES (@AccountID, ISNULL(@CharacterID, 0), @Add, N'GRANT:' + CONVERT(nvarchar(3), ISNULL(@Reason, 0)), 0, GETDATE());
    END;
    COMMIT TRANSACTION;
    SET @Balance = @Have;
    RETURN 0;
END;
GO
-- Takes @Amount from the balance of the racer's account. @Result: 0 = taken, 1 = not enough cash / unknown racer /
-- invalid amount (nothing changes). Called inside the transaction of NW_BuyCashItem / NW_BuyCashCar.
CREATE PROCEDURE dbo.RAY_SpendCash
    @CharacterID int,
    @Amount int,
    @NWTID nvarchar(32),
    @StockID int,
    @Balance int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 1;
    SET @Balance = 0;
    DECLARE @AccountID int = (SELECT AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID);
    IF @AccountID IS NULL OR @Amount IS NULL OR @Amount < 0 RETURN 0;
    DECLARE @Left int;
    UPDATE dbo.RAY_CashBalance SET @Left = Balance = Balance - @Amount WHERE AccountID = @AccountID AND Balance >= @Amount;
    IF @@ROWCOUNT = 0
    BEGIN
        SET @Balance = ISNULL((SELECT Balance FROM dbo.RAY_CashBalance WHERE AccountID = @AccountID), 0);
        RETURN 0;
    END;
    INSERT dbo.RAY_CashLog (AccountID, CharacterID, Amount, NWTID, StockID, LoggedAt)
    -- the 580 server binds its nvarchar arguments with the terminating NUL (seen live 2026-11-25: NWTID and CarName
    -- end in NCHAR(0)); it is taken out of the log (binary collation: REPLACE ignores NCHAR(0) under the others)
    VALUES (@AccountID, @CharacterID, -@Amount,
            REPLACE(ISNULL(@NWTID, N'') COLLATE Latin1_General_BIN2, NCHAR(0), N''), ISNULL(@StockID, 0), GETDATE());
    SET @Balance = @Left;
    SET @Result = 0;
    RETURN 0;
END;
GO
-- One item into an empty cell of an inventory of the racer, through the recovered BuyItem with a price of 0 (the
-- PlayAlone reward; the DLL then lets the server reload and send that inventory). @Result: 0 = given, 2 = refused
-- (cell taken, no such inventory, unknown racer).
CREATE PROCEDURE dbo.RAY_GiveItem
    @CharacterID int,
    @CarInventoryIDX int,
    @InventoryCellNo int,
    @ItemID int,
    @Result int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 2;
    IF @ItemID IS NULL OR @ItemID <= 0 OR @InventoryCellNo IS NULL OR @InventoryCellNo NOT BETWEEN 0 AND 255 RETURN 0;
    DECLARE @Cell tinyint = CONVERT(tinyint, @InventoryCellNo), @Money int, @Given tinyint = 1;
    BEGIN TRY
        EXEC dbo.BuyItem @CharacterID, @CarInventoryIDX, @Cell, 1, 0, @ItemID, 0, 0, 0, 0, 0, 0, @Money OUTPUT, @Given OUTPUT;
    END TRY
    BEGIN CATCH
        IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        SET @Given = 1;
    END CATCH;
    IF ISNULL(@Given, 1) = 0 SET @Result = 0;
    RETURN 0;
END;
GO
-- Cash item purchase of the 580 server (KR publisher). Up to five bundles; a bundle is @Amount rows of @ItemID in one
-- cell. @NWSaleID / @NWCashBalance are what the billing server would have sent: not used.
CREATE PROCEDURE dbo.NW_BuyCashItem
    @CharacterID int, @CharacterLevel smallint, @NWTID nvarchar(32), @NWSaleID int, @NWCashBalance int,
    @StockID int, @Price int, @_01_CarInventoryIDX int, @_01_InventoryCellNo tinyint, @_01_MaxStackCnt tinyint,
    @_01_Amount tinyint, @_01_ItemID int, @_01_Bonding tinyint, @_01_Endurance smallint, @_01_Duration smallint,
    @_01_ItemOption1 int, @_01_ItemOption2 int, @_01_ItemOption3 int, @_02_CarInventoryIDX int,
    @_02_InventoryCellNo tinyint, @_02_MaxStackCnt tinyint, @_02_Amount tinyint, @_02_ItemID int,
    @_02_Bonding tinyint, @_02_Endurance smallint, @_02_Duration smallint, @_02_ItemOption1 int,
    @_02_ItemOption2 int, @_02_ItemOption3 int, @_03_CarInventoryIDX int, @_03_InventoryCellNo tinyint,
    @_03_MaxStackCnt tinyint, @_03_Amount tinyint, @_03_ItemID int, @_03_Bonding tinyint, @_03_Endurance smallint,
    @_03_Duration smallint, @_03_ItemOption1 int, @_03_ItemOption2 int, @_03_ItemOption3 int,
    @_04_CarInventoryIDX int, @_04_InventoryCellNo tinyint, @_04_MaxStackCnt tinyint, @_04_Amount tinyint,
    @_04_ItemID int, @_04_Bonding tinyint, @_04_Endurance smallint, @_04_Duration smallint, @_04_ItemOption1 int,
    @_04_ItemOption2 int, @_04_ItemOption3 int, @_05_CarInventoryIDX int, @_05_InventoryCellNo tinyint,
    @_05_MaxStackCnt tinyint, @_05_Amount tinyint, @_05_ItemID int, @_05_Bonding tinyint, @_05_Endurance smallint,
    @_05_Duration smallint, @_05_ItemOption1 int, @_05_ItemOption2 int, @_05_ItemOption3 int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    DECLARE @Balance int, @Spent tinyint, @Money int, @Given tinyint, @Unit int, @Units int = 0;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NW_BuyCashItemSp;
    BEGIN TRY
        EXEC dbo.RAY_SpendCash @CharacterID, @Price, @NWTID, @StockID, @Balance OUTPUT, @Spent OUTPUT;
        IF ISNULL(@Spent, 1) <> 0
        BEGIN
            IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
            -- Round 28 (2026-11-26): 1, not 3 (PrBuyStock 16 shows "3레벨 이하는 구매하실 수 없습니다." in the 627 client); install-round28-fix627.py
            SET @Result = 1;
            RETURN 0;
        END;
        SET @Unit = 0;
        WHILE @_01_ItemID > 0 AND @Unit < ISNULL(@_01_Amount, 0)
        BEGIN
            SET @Given = 1;
            EXEC dbo.BuyItem @CharacterID, @_01_CarInventoryIDX, @_01_InventoryCellNo, @_01_MaxStackCnt, 0, @_01_ItemID,
                 @_01_Bonding, @_01_Endurance, @_01_Duration, @_01_ItemOption1, @_01_ItemOption2, @_01_ItemOption3,
                 @Money OUTPUT, @Given OUTPUT;
            IF ISNULL(@Given, 1) <> 0
            BEGIN
                IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
                SET @Result = 1;
                RETURN 0;
            END;
            SET @Unit += 1;
            SET @Units += 1;
        END;
        SET @Unit = 0;
        WHILE @_02_ItemID > 0 AND @Unit < ISNULL(@_02_Amount, 0)
        BEGIN
            SET @Given = 1;
            EXEC dbo.BuyItem @CharacterID, @_02_CarInventoryIDX, @_02_InventoryCellNo, @_02_MaxStackCnt, 0, @_02_ItemID,
                 @_02_Bonding, @_02_Endurance, @_02_Duration, @_02_ItemOption1, @_02_ItemOption2, @_02_ItemOption3,
                 @Money OUTPUT, @Given OUTPUT;
            IF ISNULL(@Given, 1) <> 0
            BEGIN
                IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
                SET @Result = 1;
                RETURN 0;
            END;
            SET @Unit += 1;
            SET @Units += 1;
        END;
        SET @Unit = 0;
        WHILE @_03_ItemID > 0 AND @Unit < ISNULL(@_03_Amount, 0)
        BEGIN
            SET @Given = 1;
            EXEC dbo.BuyItem @CharacterID, @_03_CarInventoryIDX, @_03_InventoryCellNo, @_03_MaxStackCnt, 0, @_03_ItemID,
                 @_03_Bonding, @_03_Endurance, @_03_Duration, @_03_ItemOption1, @_03_ItemOption2, @_03_ItemOption3,
                 @Money OUTPUT, @Given OUTPUT;
            IF ISNULL(@Given, 1) <> 0
            BEGIN
                IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
                SET @Result = 1;
                RETURN 0;
            END;
            SET @Unit += 1;
            SET @Units += 1;
        END;
        SET @Unit = 0;
        WHILE @_04_ItemID > 0 AND @Unit < ISNULL(@_04_Amount, 0)
        BEGIN
            SET @Given = 1;
            EXEC dbo.BuyItem @CharacterID, @_04_CarInventoryIDX, @_04_InventoryCellNo, @_04_MaxStackCnt, 0, @_04_ItemID,
                 @_04_Bonding, @_04_Endurance, @_04_Duration, @_04_ItemOption1, @_04_ItemOption2, @_04_ItemOption3,
                 @Money OUTPUT, @Given OUTPUT;
            IF ISNULL(@Given, 1) <> 0
            BEGIN
                IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
                SET @Result = 1;
                RETURN 0;
            END;
            SET @Unit += 1;
            SET @Units += 1;
        END;
        SET @Unit = 0;
        WHILE @_05_ItemID > 0 AND @Unit < ISNULL(@_05_Amount, 0)
        BEGIN
            SET @Given = 1;
            EXEC dbo.BuyItem @CharacterID, @_05_CarInventoryIDX, @_05_InventoryCellNo, @_05_MaxStackCnt, 0, @_05_ItemID,
                 @_05_Bonding, @_05_Endurance, @_05_Duration, @_05_ItemOption1, @_05_ItemOption2, @_05_ItemOption3,
                 @Money OUTPUT, @Given OUTPUT;
            IF ISNULL(@Given, 1) <> 0
            BEGIN
                IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
                SET @Result = 1;
                RETURN 0;
            END;
            SET @Unit += 1;
            SET @Units += 1;
        END;
        IF @Units = 0
        BEGIN
            IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashItemSp;
            SET @Result = 1;
            RETURN 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
        SET @Result = 0;
    END TRY
    BEGIN CATCH
        IF @Own = 1 BEGIN IF XACT_STATE() <> 0 ROLLBACK TRANSACTION; END ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION NW_BuyCashItemSp;
        SET @Result = 1;
    END CATCH;
    RETURN 0;
END;
GO
-- Cash car purchase of the 580 server (KR publisher): BuyCar with a price of 0 after the cash was taken.
CREATE PROCEDURE dbo.NW_BuyCashCar
    @CharacterID int, @CharacterLevel smallint, @NWTID nvarchar(32), @NWSaleID int, @NWCashBalance int,
    @StockID int, @Price int, @CarID smallint, @CarName nvarchar(50), @CarLevel smallint, @CarExp int,
    @FrontBumperID int, @RearBumperID int, @MainSpoilerID int, @LampID int, @SkirtID int, @RoofID int,
    @HeadLightID int, @GrillID int, @RearLightID int, @HoodID int, @DoorOpenID int, @EngineID int, @GearID int,
    @BoosterID int, @SteerID int, @TireID int, @BrakeID int, @PlateID int, @GlassID int, @WheelID int,
    @DecalID_0 int, @DecalID_1 int, @DecalID_2 int, @DecalID_3 int, @PaintID_0 int, @PaintID_1 int, @PaintID_2 int,
    @FrontBumperEndurance int, @RearBumperEndurance int, @MainSpoilerEndurance int, @LampEndurance int,
    @SkirtEndurance int, @RoofEndurance int, @HeadLightEndurance int, @GrillEndurance int, @RearLightEndurance int,
    @HoodEndurance int, @DoorOpenEndurance int, @EngineEndurance int, @GearEndurance int, @BoosterEndurance int,
    @SteerEndurance int, @TireEndurance int, @BrakeEndurance int, @PlateEndurance int, @GlassEndurance int,
    @WheelEndurance int, @DecalEndurance_0 int, @DecalEndurance_1 int, @DecalEndurance_2 int,
    @DecalEndurance_3 int, @PaintEndurance_0 int, @PaintEndurance_1 int, @PaintEndurance_2 int,
    @CarInventorySize tinyint, @CarFuelQuantity real, @CharacterMoney int OUTPUT, @CarIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    SET @CarIDX = 0;
    SET @CharacterMoney = ISNULL((SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID), 0);
    DECLARE @Balance int, @Spent tinyint, @Bought tinyint = 1;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION NW_BuyCashCarSp;
    BEGIN TRY
        EXEC dbo.RAY_SpendCash @CharacterID, @Price, @NWTID, @StockID, @Balance OUTPUT, @Spent OUTPUT;
        IF ISNULL(@Spent, 1) <> 0
        BEGIN
            IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashCarSp;
            SET @Result = 3;
            RETURN 0;
        END;
        EXEC dbo.BuyCar
             @CharacterID, 0, @CarID, @CarName, @CarLevel, @CarExp, @FrontBumperID, @RearBumperID, @MainSpoilerID,
             @LampID, @SkirtID, @RoofID, @HeadLightID, @GrillID, @RearLightID, @HoodID, @DoorOpenID, @EngineID,
             @GearID, @BoosterID, @SteerID, @TireID, @BrakeID, @PlateID, @GlassID, @WheelID, @DecalID_0,
             @DecalID_1, @DecalID_2, @DecalID_3, @PaintID_0, @PaintID_1, @PaintID_2, @FrontBumperEndurance,
             @RearBumperEndurance, @MainSpoilerEndurance, @LampEndurance, @SkirtEndurance, @RoofEndurance,
             @HeadLightEndurance, @GrillEndurance, @RearLightEndurance, @HoodEndurance, @DoorOpenEndurance,
             @EngineEndurance, @GearEndurance, @BoosterEndurance, @SteerEndurance, @TireEndurance, @BrakeEndurance,
             @PlateEndurance, @GlassEndurance, @WheelEndurance, @DecalEndurance_0, @DecalEndurance_1,
             @DecalEndurance_2, @DecalEndurance_3, @PaintEndurance_0, @PaintEndurance_1, @PaintEndurance_2,
             @CarInventorySize, @CarFuelQuantity, @CharacterMoney OUTPUT, @CarIDX OUTPUT, @Bought OUTPUT;
        IF ISNULL(@Bought, 1) <> 0
        BEGIN
            IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION NW_BuyCashCarSp;
            SET @CarIDX = 0;
            SET @Result = 1;
        END
        ELSE
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            SET @Result = 0;
        END;
    END TRY
    BEGIN CATCH
        IF @Own = 1 BEGIN IF XACT_STATE() <> 0 ROLLBACK TRANSACTION; END ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION NW_BuyCashCarSp;
        SET @CarIDX = 0;
        SET @Result = 1;
    END CATCH;
    SET @CharacterMoney = ISNULL(@CharacterMoney, 0);
    SET @CarIDX = ISNULL(@CarIDX, 0);
    RETURN 0;
END;
GO
