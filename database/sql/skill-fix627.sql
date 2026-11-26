-- Skill fixes D1..D6 (2026-11-25; spec specs-20261125/skill-inventory-and-test-matrix.md section 10).  Installer: install-skill-fix627.py.
-- Re-runnable: procedures are CREATE OR ALTER, data statements are guarded.  Sections switch database with USE; the installer runs the
-- whole file on one connection in one transaction.  Values marked ARBITRARY have no original rule (the 590 bodies are lost).
--
--  D1  GameDefinition.GetContentRelease also sends newCarSkill, newUserSkill, hasSkillCancel (kept identical to time-change627-content.sql;
--      the installer refuses to run when the two texts differ).  hasCarSkill is not added (the client defaults it to true).
--  D2  Skills 10, 13, 14, 22 (SkillType 0, no acquisition route) go into the all-racer table GameDB00.RC_GetSkillListOwnerallUSER.
--      154..160 (money skills) are bought through BuyMoneySkill, 603..605 (PC bang / VIP buffs) are synthesised by the server: not added.
--  D3  All-racer table levels 0 -> 1 (server rule at GS 0x006529F0: owned && level+1 != target -> result 3, so level 0 only allowed target 1).
--  D4  BuyMoneySkill   contract: (@CharacterID int, @Price int, @SkillID smallint, @SkillType tinyint, @SkillLevel smallint,
--                                 @CharacterMoney int OUT, @Result tinyint OUT), RETURN 0 required, no result set.
--  D5  BuyAPSkill      contract: (@CharacterID int, @SkillID smallint, @SkillType tinyint, @SkillLevel smallint, @AcquirePoint smallint,
--                                 @Result tinyint OUT, @RetAcquirePoint smallint OUT), no result set.
--      BuyLegendAPSkill contract: (@CharacterID int, @SkillID smallint, @SkillType tinyint, @SkillLevel smallint, @LegendAcquirePoint smallint,
--                                 @Result tinyint OUT, @RetLegendAcquirePoint smallint OUT), no result set.
--  D6  SetSkillImprove contract: (@CharacterID int, @SkillID smallint, @ImproveType tinyint, @ImproveLevel smallint, @ImprovePoint smallint,
--                                 @Result tinyint OUT, @RetImprovePoint smallint OUT, @RetImproveLevel smallint OUT), no result set.
--  D7  (2026-11-26, skill-refund-fix627.sql) the three procedures below also write the point ledger GameDB00.dbo.RC627_SkillPointSpend
--      (what a racer really paid), which RC627_RefundSkill pays back.  BuyAPSkill now charges @AcquirePoint (the cost the client displays and
--      GS 0x00652C80 computed as 2^(n-1); 0 = free), not the former ARBITRARY 1 point.  install-skill-refund-fix627.py installs the same texts.
-- The Buy* / improve procedures never THROW for a refusal: the server reads only @Result (non-zero = refused) and, for BuyMoneySkill,
-- @RETURN_VALUE = 0.  They change nothing when they refuse.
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
    -- Bundle B (Race.*, ord 49..54) is added only by install-round28-fix627.py --with-race-keys; that installer keeps them on a reinstall,
    -- and install-kr-time-change.py / install-skill-fix627.py / install-content-release627.py leave a procedure that already has them alone.
    -- The list is kept in round28-fix627.sql (the same 49 keys).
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
                   ) AS Entries(ContentName, Ord)
     ORDER BY Entries.Ord;
END;
GO
USE [GameDB00]
GO
-- D7 ledger of the points a racer really spent on car skills (spec round20 section 4, R1).  Same guarded statement as skill-refund-fix627.sql.
-- ImproveType 255 = acquisition (Stage 1); 0..6 = improvement slot (Stage = the stage reached).  PointKind 0 AP, 1 legend AP, 2 improve points.
IF OBJECT_ID(N'dbo.RC627_SkillPointSpend', N'U') IS NULL
    CREATE TABLE dbo.RC627_SkillPointSpend(
        SpendIDX bigint IDENTITY(1,1) NOT NULL CONSTRAINT PK_RC627_SkillPointSpend PRIMARY KEY,
        CharacterID int NOT NULL,
        SkillID smallint NOT NULL,
        ImproveType tinyint NOT NULL,
        Stage smallint NOT NULL,
        PointKind tinyint NOT NULL,
        Amount int NOT NULL,
        SpentAt datetime2(0) NOT NULL CONSTRAINT DF_RC627_SkillPointSpend_SpentAt DEFAULT SYSDATETIME()
    );
GO
IF NOT EXISTS (SELECT 1 FROM sys.indexes WHERE object_id = OBJECT_ID(N'dbo.RC627_SkillPointSpend') AND name = N'IX_RC627_SkillPointSpend_Char')
    CREATE INDEX IX_RC627_SkillPointSpend_Char ON dbo.RC627_SkillPointSpend(CharacterID, SkillID, PointKind);
GO
-- D2 + D3 data.  Both statements only touch rows that need it (a second run changes 0 rows).
INSERT dbo.RC_GetSkillListOwnerallUSER(SkillID, unknow1)
SELECT V.SkillID, 1 FROM (VALUES (10), (13), (14), (22)) AS V(SkillID)
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwnerallUSER AS A WHERE A.SkillID = V.SkillID);
UPDATE dbo.RC_GetSkillListOwnerallUSER SET unknow1 = 1 WHERE unknow1 < 1;
GO
CREATE OR ALTER PROCEDURE dbo.BuyMoneySkill
    @CharacterID int,
    @Price int,
    @SkillID smallint,
    @SkillType tinyint,
    @SkillLevel smallint,
    @CharacterMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Server (GS 0x006529F0 -> 0x00652340) has already checked: skill defined, owned level + 1 = target, required character level,
    -- price <= money.  This procedure repeats the checks that decide the data (it never trusts the packet alone) and does the change.
    -- Result 0 = bought (@CharacterMoney = new balance), 1 = refused (nothing changed; @CharacterMoney = balance, 0 when no such racer).
    -- Refusals: unknown racer, @Price not equal to the definition price of the target level (GameDefinition SkillPrice, column 13),
    -- target level not defined, target <> owned level + 1 (owned level = max of the all-racer and the personal table, 0 = not owned), money short.
    SELECT @Result = 1, @CharacterMoney = 0;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION BuyMoneySkill;
    BEGIN TRY
        DECLARE @Money int, @Current int, @DefPrice int, @Defined int;
        SELECT @Money = CharacterMoney FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        SET @CharacterMoney = ISNULL(@Money, 0);
        SELECT @Defined = COUNT(*), @DefPrice = MAX(SkillPrice)
          FROM GameDefinition.dbo.RC_GetSkillInstanceList WHERE SkillID = @SkillID AND unknow1 = @SkillLevel;
        SELECT @Current = ISNULL(MAX(Owned.Level), 0)
          FROM (SELECT unknow1 AS Level FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID = @SkillID
                UNION ALL
                SELECT unknow1 FROM dbo.RC_GetSkillListOwner WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID AND SkillID = @SkillID) AS Owned;
        IF @Money IS NOT NULL AND @SkillID > 0 AND @SkillLevel > 0 AND @Defined = 1 AND @DefPrice >= 0 AND @Price = @DefPrice
           AND @SkillLevel = @Current + 1 AND @Money >= @Price
        BEGIN
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney = CharacterMoney - @Price WHERE CharacterID = @CharacterID;
            UPDATE dbo.RC_GetSkillListOwner SET unknow1 = @SkillLevel WHERE CharacterID = @CharacterID AND SkillID = @SkillID;
            IF @@ROWCOUNT = 0
                INSERT dbo.RC_GetSkillListOwner(SkillID, unknow1, CharacterID) VALUES (@SkillID, @SkillLevel, @CharacterID);
            -- Racer (SkillType 1/8) skills have no improvement slots; the 2021 placeholder inserted five rows per purchase, that is dropped.
            SELECT @CharacterMoney = @Money - @Price, @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyMoneySkill;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.BuyAPSkill
    @CharacterID int,
    @SkillID smallint,
    @SkillType tinyint,
    @SkillLevel smallint,
    @AcquirePoint smallint,
    @Result tinyint OUTPUT,
    @RetAcquirePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Car skill (SkillType 2, not 700..799) learned with acquire points.  @AcquirePoint is the cost: GS 0x00652C80 computes 2^(n-1) from the
    -- skills the racer owns (n = 0 -> 0), the client shows the same number and GS has refused a different client value (ForcedLogOut 210), so
    -- it is charged as it comes (2026-11-26; before that ARBITRARY 1 point).  The balance is RC_CharacterState.AcquirePoint.
    -- Result 0 = learned, 1 = no such racer / points short / cost < 0, 2 = already owned, 3 = not a defined car skill.  @RetAcquirePoint = points
    -- left (the current balance when refused).  Learned = personal owner row (level 1) + improvement rows 0..6 at stage 1 (same as AddSkill)
    -- + one ledger row (RC627_SkillPointSpend, PointKind 0) of what was paid.
    SELECT @Result = 1, @RetAcquirePoint = 0;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION BuyAPSkill;
    BEGIN TRY
        DECLARE @Points int, @Cost int = @AcquirePoint;
        SELECT @Points = AcquirePoint FROM dbo.RC_CharacterState WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        SET @RetAcquirePoint = CASE WHEN @Points IS NULL OR @Points < 0 THEN 0 WHEN @Points > 32767 THEN 32767 ELSE @Points END;
        IF @Points IS NULL OR @Cost < 0 OR @Points < @Cost
            SET @Result = 1;
        ELSE IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillID = @SkillID AND SkillType = 2)
                OR @SkillID <= 0 OR @SkillID BETWEEN 700 AND 799
            SET @Result = 3;
        ELSE IF EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID = @SkillID)
                OR EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwner WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID AND SkillID = @SkillID)
            SET @Result = 2;
        ELSE
        BEGIN
            INSERT dbo.RC_GetSkillListOwner(SkillID, unknow1, CharacterID) VALUES (@SkillID, 1, @CharacterID);
            INSERT dbo.GetSkillImprove(CharacterID, SkillID, SkillType, SkillLeve)
            SELECT @CharacterID, @SkillID, V.ImproveType, 1 FROM (VALUES (0), (1), (2), (3), (4), (5), (6)) AS V(ImproveType)
             WHERE NOT EXISTS (SELECT 1 FROM dbo.GetSkillImprove WHERE CharacterID = @CharacterID AND SkillID = @SkillID AND SkillType = V.ImproveType);
            UPDATE dbo.RC_CharacterState SET AcquirePoint = AcquirePoint - @Cost WHERE CharacterID = @CharacterID;
            IF @Cost > 0
                INSERT dbo.RC627_SkillPointSpend(CharacterID, SkillID, ImproveType, Stage, PointKind, Amount) VALUES (@CharacterID, @SkillID, 255, 1, 0, @Cost);
            SELECT @RetAcquirePoint = CASE WHEN @Points - @Cost > 32767 THEN 32767 ELSE @Points - @Cost END, @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyAPSkill;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.BuyLegendAPSkill
    @CharacterID int,
    @SkillID smallint,
    @SkillType tinyint,
    @SkillLevel smallint,
    @LegendAcquirePoint smallint,
    @Result tinyint OUTPUT,
    @RetLegendAcquirePoint smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Legend skill (SkillID 700..799, SkillType 2) learned with legend acquire points.  The server passes @LegendAcquirePoint = 1 (constant,
    -- GS 0x00652C80) and does not compare it with anything: it is the cost.  Result 0 = learned, 1 = no such racer / points short / cost < 1,
    -- 2 = already owned, 3 = not a defined legend skill.  Same rows as BuyAPSkill (the ledger row has PointKind 1).
    SELECT @Result = 1, @RetLegendAcquirePoint = 0;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION BuyLegendAPSkill;
    BEGIN TRY
        DECLARE @Points int, @Cost int = @LegendAcquirePoint;
        SELECT @Points = LegendAcquirePoint FROM dbo.RC_CharacterState WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        SET @RetLegendAcquirePoint = CASE WHEN @Points IS NULL OR @Points < 0 THEN 0 WHEN @Points > 32767 THEN 32767 ELSE @Points END;
        IF @Points IS NULL OR @Cost < 1 OR @Points < @Cost
            SET @Result = 1;
        ELSE IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillID = @SkillID AND SkillType = 2)
                OR @SkillID NOT BETWEEN 700 AND 799
            SET @Result = 3;
        ELSE IF EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID = @SkillID)
                OR EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwner WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID AND SkillID = @SkillID)
            SET @Result = 2;
        ELSE
        BEGIN
            INSERT dbo.RC_GetSkillListOwner(SkillID, unknow1, CharacterID) VALUES (@SkillID, 1, @CharacterID);
            INSERT dbo.GetSkillImprove(CharacterID, SkillID, SkillType, SkillLeve)
            SELECT @CharacterID, @SkillID, V.ImproveType, 1 FROM (VALUES (0), (1), (2), (3), (4), (5), (6)) AS V(ImproveType)
             WHERE NOT EXISTS (SELECT 1 FROM dbo.GetSkillImprove WHERE CharacterID = @CharacterID AND SkillID = @SkillID AND SkillType = V.ImproveType);
            UPDATE dbo.RC_CharacterState SET LegendAcquirePoint = LegendAcquirePoint - @Cost WHERE CharacterID = @CharacterID;
            INSERT dbo.RC627_SkillPointSpend(CharacterID, SkillID, ImproveType, Stage, PointKind, Amount) VALUES (@CharacterID, @SkillID, 255, 1, 1, @Cost);
            SELECT @RetLegendAcquirePoint = CASE WHEN @Points - @Cost > 32767 THEN 32767 ELSE @Points - @Cost END, @Result = 0;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyLegendAPSkill;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetSkillImprove
    @CharacterID int,
    @SkillID smallint,
    @ImproveType tinyint,
    @ImproveLevel smallint,
    @ImprovePoint smallint,
    @Result tinyint OUTPUT,
    @RetImprovePoint smallint OUTPUT,
    @RetImproveLevel smallint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- One improvement step of one slot (0..6) of one car skill.  The server sends @ImproveLevel = 1 (the step, GS 0x006533D0) and
    -- @ImprovePoint = 2^(current stage - 1), and takes @RetImprovePoint as the racer's new improve points.  The current stage is the
    -- slot's GetSkillImprove.SkillLeve (no row = 1, GS 0x00436660).  Refused when: no such racer, slot not 0..6, skill not an owned car
    -- skill (SkillType 2), more than one row for the slot (corrupt data: left alone), step < 1, new stage above the number of levels the
    -- definition has for the skill (ARBITRARY cap), @ImprovePoint <> 2^(stage - 1) or points short.
    -- Result 0 = done (@RetImproveLevel = new stage, @RetImprovePoint = points left); 1 = refused (nothing changed; the outputs show the
    -- current points and stage).  No result set.  A done step also writes a ledger row (PointKind 2, Stage = the stage reached).
    SELECT @Result = 1, @RetImprovePoint = 0, @RetImproveLevel = 1;
    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetSkillImprove;
    BEGIN TRY
        DECLARE @Points int, @Rows int, @Stage int, @Top int, @New int;
        SELECT @Points = ImprovePoint FROM dbo.RC_CharacterState WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID;
        SELECT @Rows = COUNT(*), @Stage = MAX(SkillLeve)
          FROM dbo.GetSkillImprove WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID AND SkillID = @SkillID AND SkillType = @ImproveType;
        IF @Rows = 0 SET @Stage = 1;
        SET @RetImprovePoint = CASE WHEN @Points IS NULL OR @Points < 0 THEN 0 WHEN @Points > 32767 THEN 32767 ELSE @Points END;
        SET @RetImproveLevel = CASE WHEN @Stage > 32767 THEN 32767 ELSE @Stage END;
        SELECT @Top = MAX(unknow1) FROM GameDefinition.dbo.RC_GetSkillInstanceList WHERE SkillID = @SkillID;
        SET @New = @Stage + @ImproveLevel;
        IF @Points IS NOT NULL AND @ImproveType BETWEEN 0 AND 6 AND @ImproveLevel >= 1 AND @Rows <= 1 AND @Stage BETWEEN 1 AND 40
           AND @Top IS NOT NULL AND @New <= @Top AND @ImprovePoint >= 1
           AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillID = @SkillID AND SkillType = 2)
           AND (EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwnerallUSER WHERE SkillID = @SkillID)
                OR EXISTS (SELECT 1 FROM dbo.RC_GetSkillListOwner WHERE CharacterID = @CharacterID AND SkillID = @SkillID))
        BEGIN
            IF @ImprovePoint = POWER(CAST(2 AS bigint), @Stage - 1) AND @Points >= @ImprovePoint
            BEGIN
                IF @Rows = 1
                    UPDATE dbo.GetSkillImprove SET SkillLeve = @New
                     WHERE CharacterID = @CharacterID AND SkillID = @SkillID AND SkillType = @ImproveType;
                ELSE
                    INSERT dbo.GetSkillImprove(CharacterID, SkillID, SkillType, SkillLeve) VALUES (@CharacterID, @SkillID, @ImproveType, @New);
                UPDATE dbo.RC_CharacterState SET ImprovePoint = ImprovePoint - @ImprovePoint WHERE CharacterID = @CharacterID;
                INSERT dbo.RC627_SkillPointSpend(CharacterID, SkillID, ImproveType, Stage, PointKind, Amount) VALUES (@CharacterID, @SkillID, @ImproveType, @New, 2, @ImprovePoint);
                SELECT @RetImprovePoint = CASE WHEN @Points - @ImprovePoint > 32767 THEN 32767 ELSE @Points - @ImprovePoint END,
                       @RetImproveLevel = @New, @Result = 0;
            END;
        END;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetSkillImprove;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
