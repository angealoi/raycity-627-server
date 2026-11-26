-- Round 28 (2026-11-26): content keys, car purchase date, cash-shop refusal code.  Installer: install-round28-fix627.py (dry run by default).
--
--  1. GameDefinition.dbo.GetContentRelease  (specs-20261125/content-keys-full.md 4.1 / 4.4): 20 keys + bundle A (29 keys).  The Race.* keys of
--     bundle B are inside the marked block comment (RACEKEYS) in the procedure: the installer uncomments them for --with-race-keys, or keeps them when the live
--     procedure already has them.  This file is the single source of the key list.
--  2. GameDB00.dbo.RC_CarInfo.PurchaseDate smalldatetime NOT NULL DEFAULT GETDATE() and GameDB00.dbo.GetCarList column 10 (LegacyDate) = that value
--     (it was the constant 1900-01-01, shown by the 627 car list as "1900-01-01").  Every INSERT into RC_CarInfo has a column list (checked in
--     all databases: BuyCar, AcceptItemCar, AcceptGiftCashCar, GlobalAccount.AddCharacter), so the new column gets the default.  Existing rows are
--     filled once by the installer (rule in install-round28-fix627.py: ARBITRARY).
--  3. GameDB00.dbo.NW_BuyCashItem: not enough cash -> @Result = 1 (was 3, which the 627 client shows as "3레벨 이하는 구매하실 수 없습니다.").
--     (specs-20261125/round27-cash-shop-balance.md 2.6 / 5.3).  NW_BuyCashCar, NW_BuyCashInventory, NW_BuyCashPersonalShop keep their codes: the GS
--     maps every non-zero @Result of those three to one code (PrBuyCar 4 for the car; "@Result != 0 -> 4" in contracts-part3.md 220 / 270), so 3 and
--     1 look the same to the client; NW_GiftCashItem has a real "@Result == 3" branch in the GS (contracts-part3.md 276) and is left alone.
-- Not repeated here: the data fill of PurchaseDate (python, runs only when the column was just created).
USE [GameDefinition]
GO
CREATE OR ALTER PROCEDURE dbo.GetContentRelease
    @CountryCode nvarchar(2)
AS
BEGIN
    SET NOCOUNT ON;

    -- Column 1 = client setting key, column 2 = value (the CS folds map[col1] = col2, column 3 is dropped; CS 0x00449AE0).
    -- The 627 client reads newUserLevelTable at 0x005B4A65 (true: character level cap 50, otherwise 45) and newCarLevelTable at
    -- 0x005B4AC0 (true: car level cap 200, otherwise 150); the GS caps are already 50 / 200 (GetCountryRelease).  2026-11-25.
    -- newCarSkill (701..708 legend skills and the car skill UI), newUserSkill (racer skills 201..207) and hasSkillCancel (the
    -- PqUnuseSkill button) were absent and therefore false (skill spec D1).  2026-11-25.
    -- Saver / EquipEmblem / TurboCharger create car-info performance-tab cells 41 / 43 / 46 (CL 0x007FA602); TPart, Exterior2Open,
    -- Exterior2Key, boosterPaint, coatingPaint and Underneon create the exterior / exterior2 / colour tab cells; VIPSystem lets the
    -- client send PqUseCharmItem for VIP cards 20071 / 20072 (CL 0x007F5525).  Absent = false / hidden.  2026-11-26.
    -- hasNewGuild2010 / hasNewGuild2011 turn on the 2010 / 2011 guild systems: guild NP (login bonus GP +20 / EXP +100 through ChkGuildDailyLog, hourly bonus),
    -- guild skills 801..824 (MA PqUseSkill), the guild fuel station list and PqChargeGuildFuel with additives 901..910 (GS), the client's guild windows.  Absent = false.
    -- exteriorJewel lets the item conversion window take two same exteriors, drills and jewels (CL 0x004DE596); absent = false.  2026-11-26.
    -- Round 28 (2026-11-26, specs-20261125/content-keys-full.md 4.1 bundle A, 29 keys, ord 20..48; all values 'true'):
    --   A1 DealPw, hasCashShop, hasAuction, hasDealSystem, hasUserShop, hasArenaTrack, hasBusanTrack, hasCarSkill, SellTaxinOpenMarket,
    --      transformWideWheel, zonetonerment: the client default is already 1 at every lookup, made explicit (no change in behaviour).
    --   A2 grade, lampEffect, tournamentPoint, InformYouNeedToTakeARest, seasonShop, NWPcBang, hasRentacarSystem, helpBeginnerSystem:
    --      true in the KR Raycity.0m (windows, buttons, labels).
    --   A3 QuestAutoComplete, newMatchReward, chkStoragePwd, reportRUNBug, BullsShop, metalicPaint, noPolish, auction2Menu,
    --      f1GuildTagEnable, showResidentalDistrict: the server side is ready, or display only.
    -- Race.* (ord 49..54) are bundle B (the race flow changes): they are NOT in this text.  install-round28-fix627.py --with-race-keys puts the
    -- commented block below back in; without the option the installer keeps whatever the live procedure has (so a reinstall never drops them).
    -- This text is the single source of the list; time-change627-content.sql and skill-fix627.sql carry the same 49 keys (without the Race block).
    -- The NP request only arrives with the MA / GS DLL items of specs-20261125/sql-guild-keys-refund.md.  2026-11-26.
    SELECT CAST(Entries.ContentName AS nvarchar(64)) AS ContentName,
           CAST(N'true' AS nvarchar(64)) AS ContentValue,
           CAST(N'' AS nvarchar(64)) AS Description
      FROM (VALUES (N'timeChange', 0), (N'hasLegendSystem', 1), (N'newUserLevelTable', 2), (N'newCarLevelTable', 3),
                   (N'newCarSkill', 4), (N'newUserSkill', 5), (N'hasSkillCancel', 6),
                   (N'Saver', 7), (N'EquipEmblem', 8), (N'TurboCharger', 9), (N'TPart', 10), (N'Exterior2Open', 11),
                   (N'Exterior2Key', 12), (N'boosterPaint', 13), (N'coatingPaint', 14), (N'Underneon', 15),
                   (N'VIPSystem', 16), (N'hasNewGuild2010', 17), (N'hasNewGuild2011', 18), (N'exteriorJewel', 19),
                   (N'DealPw', 20), (N'hasCashShop', 21), (N'hasAuction', 22), (N'hasDealSystem', 23), (N'hasUserShop', 24),
                   (N'hasArenaTrack', 25), (N'hasBusanTrack', 26), (N'hasCarSkill', 27), (N'SellTaxinOpenMarket', 28),
                   (N'transformWideWheel', 29), (N'zonetonerment', 30),
                   (N'grade', 31), (N'lampEffect', 32), (N'tournamentPoint', 33), (N'InformYouNeedToTakeARest', 34),
                   (N'seasonShop', 35), (N'NWPcBang', 36), (N'hasRentacarSystem', 37), (N'helpBeginnerSystem', 38),
                   (N'QuestAutoComplete', 39), (N'newMatchReward', 40), (N'chkStoragePwd', 41), (N'reportRUNBug', 42),
                   (N'BullsShop', 43), (N'metalicPaint', 44), (N'noPolish', 45), (N'auction2Menu', 46),
                   (N'f1GuildTagEnable', 47), (N'showResidentalDistrict', 48)
                   /*RACEKEYS
                   , (N'Race.NoLobby', 49), (N'Race.NewLobby', 50), (N'Race.NewLobby.RejoinButton', 51),
                   (N'Race.UI2', 52), (N'Race.Item', 53), (N'Race.ItemBeta', 54)
                   RACEKEYS*/
                   ) AS Entries(ContentName, Ord)
     ORDER BY Entries.Ord;
END;

GO
USE [GameDB00]
GO
IF COL_LENGTH(N'dbo.RC_CarInfo', N'PurchaseDate') IS NULL
    ALTER TABLE dbo.RC_CarInfo ADD PurchaseDate smalldatetime NOT NULL CONSTRAINT DF_RC_CarInfo_PurchaseDate DEFAULT (GETDATE());
GO
CREATE OR ALTER PROCEDURE dbo.GetCarList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- Every owned car except rentals: purchased (1) and ticket-acquired (2) cars both belong in the garage.
    -- Rentals (3) are listed by GetRentCarList.
    -- Column 10 (smalldatetime, the GS copies it into the car entry the client prints as the purchase date) = RC_CarInfo.PurchaseDate (round 28;
    -- it was the constant 1900-01-01).  Columns, order and types are unchanged.
    SELECT CONVERT(int, CarIDX) AS CarIDX, CONVERT(smallint, CarID) AS CarID, NickName,
           CONVERT(tinyint, CarType) AS CarType, CONVERT(int, LastEquipInventoryIDX) AS LastEquipInventoryIDX,
           CONVERT(tinyint, CarLevel) AS CarLevel, CarExp, CarMileage, CONVERT(int, COALESCE(StockID, 0)) AS StockID,
           CONVERT(smalldatetime, COALESCE(PurchaseDate, CONVERT(smalldatetime, '19000101', 112))) AS LegacyDate
      FROM dbo.RC_CarInfo WHERE CharacterID = @CharacterID AND CarType <> 3
     ORDER BY CarIDX;
END;
GO
-- Cash item purchase of the 580 server (KR publisher). Up to five bundles; a bundle is @Amount rows of @ItemID in one
-- cell. @NWSaleID / @NWCashBalance are what the billing server would have sent: not used.
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashItem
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
            -- Round 28 (2026-11-26): 1, not 3.  The GS answers PrBuyStock 16 for 3, which the 627 client shows as "3레벨 이하는 구매하실 수
            -- 없습니다." (stCashFailedByLevel); any other non-zero gives 0x1C0001 = "구매가 실패하였습니다. (Subcode: 28)".  No cash-specific code exists in the client.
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
