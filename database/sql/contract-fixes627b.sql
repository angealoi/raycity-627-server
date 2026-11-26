-- Contract corrections of installed procedures, second batch (written 2026-11-25, NOT INSTALLED).
-- Each section is installed by install-recovery-contract-fixes627b.py into the database named by its marker. Every
-- procedure already exists, so every definition is an ALTER and the script can be run again. No table or column is
-- touched. The argument order, types and lengths are the ones in analysis-v2\60-server627-spec\db-gap\contracts-*.csv.
-- Install order: this file first; guild-membership627.sql afterwards (it replaces EnterGame with the guild lookup).

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
ALTER PROCEDURE dbo.GetGuildIDX2GuildName @GuildIDX int,@GuildName nvarchar(20) OUTPUT
AS
BEGIN
    -- One body for GameServer (0x004DC750), RaceAgent (0x004E8830) and the dead MessengerAgent caller. All of them execute
    -- the call, read @RETURN_VALUE, and copy @GuildName only when it is 0; a non-zero value is the "no name" answer
    -- (GameServer returns false, RaceAgent treats it as no name, 90-audit\db\errata.md 3-1). An error would instead make
    -- both servers sleep one second and retry for ever, so a missing guild is RETURN 1 and never an error.
    -- The output is set to an empty string rather than NULL because nobody reads it on the non-zero path.
    SET NOCOUNT ON;
    SET @GuildName=N'';
    SELECT @GuildName=ISNULL(GuildName,N'') FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX=@GuildIDX;
    IF @@ROWCOUNT=0 RETURN 1;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.GetGuildOilSkill @GuildIDX int
AS
BEGIN
    -- The servers bind the date columns as small date times: a NULL or out of range value makes the row read fail with
    -- result 3 (R5). Every nullable column is therefore given a value; the dates default to 1900-01-01, the value
    -- AddGuildOilSkill stores for a guild that has no fuel skill yet. Column types are unchanged.
    SET NOCOUNT ON;
    SELECT ISNULL(Smallint1,0) AS OilPrice,ISNULL(Smallint2,0) AS OilSetPrice,ISNULL(int3,0) AS FuelTax,
           ISNULL(int4,0) AS RedRPM,ISNULL(int5,0) AS MaxRPM,ISNULL(int6,0) AS Torque,ISNULL(int7,0) AS Buo,
           ISNULL(int8,0) AS Buji,ISNULL(int9,0) AS ClearMind,ISNULL(int10,0) AS MissionEXP,ISNULL(int11,0) AS RP,
           ISNULL(int12,0) AS Jewelry,ISNULL(int13,0) AS GLPrayer,
           ISNULL(smalldatetime14,CONVERT(smalldatetime,'19000101',112)) AS ExpiresAt,ISNULL(Tinyint15,0) AS UpdateSource,
           ISNULL(smalldatetime16,ISNULL(smalldatetime17,CONVERT(smalldatetime,'19000101',112))) AS CreatedAt,
           ISNULL(smalldatetime17,ISNULL(smalldatetime16,CONVERT(smalldatetime,'19000101',112))) AS UpdatedAt
    FROM GameDB00.dbo.GuildOilSkill WHERE GuildIDX=@GuildIDX;
END;
GO
ALTER PROCEDURE dbo.SetClassRaceTournamentSchedule
    @CRTSIDX int,
    @LastRoundID int,
    @CRTSState tinyint
AS
BEGIN
    -- RaceAgent runs this through its retry helper (0x00491830): an error makes the thread sleep one second and call again
    -- for ever, and RETURN is not read. An unknown schedule is therefore answered with RETURN 1 (no error), success is 0.
    SET NOCOUNT ON;
    UPDATE dbo.RC627_TournamentSchedule
    SET LastRoundID=@LastRoundID, CRTSState=@CRTSState
    WHERE CRTSIDX=@CRTSIDX;
    IF @@ROWCOUNT=0 RETURN 1;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.SetClassRaceTournamentResult
    @CRTRIDX int,
    @TeamIDX1 int,
    @TeamIDX2 int,
    @TeamIDX3 int,
    @TeamIDX4 int,
    @ResultState tinyint
AS
BEGIN
    -- Same retry rule as SetClassRaceTournamentSchedule: no error for a missing round, RETURN 1 instead.
    SET NOCOUNT ON;
    UPDATE dbo.RC627_TournamentRoundResult
    SET TeamIDX1=@TeamIDX1, TeamIDX2=@TeamIDX2, TeamIDX3=@TeamIDX3, TeamIDX4=@TeamIDX4, ResultState=@ResultState
    WHERE CRTRIDX=@CRTRIDX;
    IF @@ROWCOUNT=0 RETURN 1;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.AddCharacter(

@PCBangID				nvarchar(16),

@AccountID				int,

@CharacterName			nvarchar(50),

@ResidentialDistrict	nvarchar(50),

@SelfIntroduce			nvarchar(50),

@PersonalHomeURL		nvarchar(50),

@CharacterMoney			int,

@CharacterType			tinyint,

@InventorySize			tinyint,

@CarId					smallint,

@CarName				nvarchar(50),

@FrontBumperID			int,

@RearBumperID			int,

@MainSpoilerID			int,

@LampID					int,

@SkirtID				int,

@RoofID					int,

@HeadLightID			int,

@GrillID				int,

@RearLightID			int,

@HoodID					int,

@DoorOpenID				int,

@EngineID				int,

@GearID					int,

@BoosterID				int,

@SteerID				int,

@TireID					int,

@BrakeID				int,

@PlateID				int,

@GlassID				int,

@WheelID				int,

@DecalID_0				int,

@DecalID_1				int,

@DecalID_2				int,

@DecalID_3				int,

@PaintID_0				int,

@PaintID_1				int,

@PaintID_2				int,

@FrontBumperEndurance	int,

@RearBumperEndurance	int,

@MainSpoilerEndurance	int,

@LampEndurance			int,

@SkirtEndurance			int,

@RoofEndurance			int,

@HeadLightEndurance		int,

@GrillEndurance			int,

@RearLightEndurance		int,

@HoodEndurance			int,

@DoorOpenEndurance		int,

@EngineEndurance		int,

@GearEndurance			int,

@BoosterEndurance		int,

@SteerEndurance			int,

@TireEndurance			int,

@BrakeEndurance			int,

@PlateEndurance			int,

@GlassEndurance			int,

@WheelEndurance			int,

@DecalEndurance_0		int,

@DecalEndurance_1		int,

@DecalEndurance_2		int,

@DecalEndurance_3		int,

@PaintEndurance_0		int,

@PaintEndurance_1		int,

@PaintEndurance_2		int,

@CarInventorySize		tinyint,

@CarFuelQuantity		real,

@StartPos_TownCode		smallint,

@StartPos_FieldCode		int,

@StartPos_X			real,

@StartPos_Y			real,

@StartPos_Z			real,

@CharacterID			int output,

@EquipInventoryIDX		int output

) AS
-- Parameter types are the ones the server binds (contracts-part2 125); the body is the installed one.
SET NOCOUNT ON;
SET XACT_ABORT ON;
SET @CharacterID = 0;
SET @EquipInventoryIDX = 0;
SET @CharacterName = dbo.RC627_TrimWireName(@CharacterName);
SET @CarName = dbo.RC627_TrimWireName(@CarName);

DECLARE @NewCharacterID int, @CarIDX int, @InventoryIDX int, @GarageIDX int, @WarehouseIDX int;

BEGIN TRY
    BEGIN TRANSACTION;

    IF NOT EXISTS (SELECT 1 FROM dbo.RC_Account WHERE AccountID = @AccountID)
        THROW 50011, 'Character account was not found in the restored database.', 1;

    IF EXISTS (
        SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK)
        WHERE dbo.RC627_TrimWireName(CharacterName) = @CharacterName
    )
        THROW 50012, 'The character name is already in use.', 1;

    EXEC @GarageIDX = dbo.SEQ_NEXTVAL @SEQ_NAME = N'SEQ_INVENTORY_ID';
    EXEC @WarehouseIDX = dbo.SEQ_NEXTVAL @SEQ_NAME = N'SEQ_INVENTORY_ID';
    IF @GarageIDX IS NULL OR @GarageIDX <= 0 OR @WarehouseIDX IS NULL OR @WarehouseIDX <= 0 OR @WarehouseIDX = @GarageIDX
        THROW 50013, 'The database did not allocate distinct inventory IDs.', 1;

    INSERT INTO GameDB00.dbo.RC_CharacterInfo (
        AccountID, PCBangID, CharacterName, ResidentialDistrict, SelfIntroduce, PersonalHomeURL,
        CharacterMoney, CharacterType, InventorySize, CharacterLevel, CharacterExp, CharacterMileage,
        MaxSP, MaxCombo, CurrentRP, AccumulatedRP, StartPos_TownCode, StartPos_FieldCode,
        StartPos_X, StartPos_Y, StartPos_Z, GarageIDX
    ) VALUES (
        @AccountID, @PCBangID, @CharacterName, @ResidentialDistrict, @SelfIntroduce, @PersonalHomeURL,
        @CharacterMoney, @CharacterType, @InventorySize, 1, 0, 0,
        50, 0, 0, 0, @StartPos_TownCode, @StartPos_FieldCode,
        @StartPos_X, @StartPos_Y, @StartPos_Z, @GarageIDX
    );
    SET @NewCharacterID = CONVERT(int, SCOPE_IDENTITY());

    INSERT INTO GameDB00.dbo.RC_CharacterState (CharacterID) VALUES (@NewCharacterID);
    INSERT INTO GameDB00.dbo.RC627_CharacterWarehouse (CharacterID, InventoryIDX)
        VALUES (@NewCharacterID, @WarehouseIDX);

    INSERT INTO GameDB00.dbo.RC_CarInfo (
        CarID, NickName, CarType, CarLevel, CarExp, CarMileage, FuelQuantity, CarInventorySize,
        LastEquipInventoryIDX, CharacterID, PaintID_0, PaintID_1, PaintID_2
    ) VALUES (
        @CarId, @CarName, 1, 1, 0, 0, @CarFuelQuantity, @CarInventorySize,
        0, @NewCharacterID, @PaintID_0, @PaintID_1, @PaintID_2
    );
    SET @CarIDX = CONVERT(int, SCOPE_IDENTITY());

    INSERT INTO GameDB00.dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
        VALUES (@NewCharacterID, @CarIDX, 1);
    SET @InventoryIDX = CONVERT(int, SCOPE_IDENTITY());

    INSERT INTO GameDB00.dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
        VALUES (@NewCharacterID, @CarIDX, 2);

    UPDATE GameDB00.dbo.RC_CarInfo SET LastEquipInventoryIDX = @InventoryIDX WHERE CarIDX = @CarIDX;
    UPDATE GameDB00.dbo.RC_CharacterInfo SET LastUseCarIDX = @CarIDX WHERE CharacterID = @NewCharacterID;
    EXEC GameDB00.dbo.RC627_InitializeEquippedPaint
        @NewCharacterID, @CarIDX, @PaintEndurance_0, @PaintEndurance_1, @PaintEndurance_2;

    COMMIT TRANSACTION;
    SET @CharacterID = @NewCharacterID;
    SET @EquipInventoryIDX = @InventoryIDX;
END TRY
BEGIN CATCH
    IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
    THROW;
END CATCH;
GO
ALTER PROCEDURE dbo.InitFromGS (

	@GSUserID nvarchar(32),

	@GSPassword nvarchar(32),

	@AccountID int OUTPUT,

	@AccountState smallint OUTPUT,

	@LastTutorialID tinyint OUTPUT,

	@AccountCreateDate smalldatetime OUTPUT,

	@GSGender tinyint OUTPUT,

	@GSBirthYear smallint OUTPUT,

	@GSAntiAddict tinyint OUTPUT,

	@TodayPlayTime int OUTPUT,

	@TodayOfflineTime int OUTPUT,

	@LastLogOutTime smalldatetime OUTPUT,

	@GSCashBalance int OUTPUT,

	@IsFirst Tinyint OUTPUT,

	@GsEmail nvarchar(40) OUTPUT,

	@Result tinyint OUTPUT

	) AS

BEGIN







IF EXISTS (select AccountID from RC_Account where EmailID = @GSUserID AND (
            (EmailID NOT IN (N'testuser',N'testuserkr') AND Password = @GSPassword)
            OR (EmailID IN (N'testuser',N'testuserkr') AND Ban=0 AND EXISTS (
                SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID=RC_Account.AccountID
                  AND c.GsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.GsSalt)+CONVERT(varbinary(max),@GSPassword))
            ))
        ))

	BEGIN

			SELECT

			@AccountID = AccountID,

			@AccountState = AccountState,

			@LastTutorialID = 0,

			@AccountCreateDate = CreateDate,

			@GSGender = Gender,

			@GSBirthYear = BirthYear,

			@GSAntiAddict = 0,

			@TodayPlayTime = 0,

			@TodayOfflineTime = 0,

			@LastLogOutTime = 0,

			@GSCashBalance = CashBalance,

			@IsFirst = 0,

			@GsEmail =  'admin@local.com'

		FROM

		RC_Account

		WHERE

		EmailID = @GSUserID AND (
            (EmailID NOT IN (N'testuser',N'testuserkr') AND Password = @GSPassword)
            OR (EmailID IN (N'testuser',N'testuserkr') AND Ban=0 AND EXISTS (
                SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID=RC_Account.AccountID
                  AND c.GsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.GsSalt)+CONVERT(varbinary(max),@GSPassword))
            ))
        )

		SET @Result = 0;

	END

ELSE



	BEGIN

		SET @Result = 1;

	END

	

END;
GO
-- @@DATABASE GameDB00
USE [GameDB00]
GO
ALTER PROCEDURE dbo.SetItemTransform
    @CharacterID int, @ReqMoney int, @SrcCarInventoryIDX int, @RwdCarInventoryIDX int,
    @_MA_SrcItemID int, @_0x_SrcItemID int, @_1x_SrcItemID int,
    @_MA_SrcInventoryCellNo tinyint, @_0x_SrcInventoryCellNo tinyint, @_1x_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint,
    @_00_SrcCarInventoryItemIDX bigint, @_01_SrcCarInventoryItemIDX bigint, @_02_SrcCarInventoryItemIDX bigint,
    @_03_SrcCarInventoryItemIDX bigint, @_04_SrcCarInventoryItemIDX bigint, @_05_SrcCarInventoryItemIDX bigint,
    @_06_SrcCarInventoryItemIDX bigint, @_07_SrcCarInventoryItemIDX bigint, @_08_SrcCarInventoryItemIDX bigint,
    @_09_SrcCarInventoryItemIDX bigint, @_10_SrcCarInventoryItemIDX bigint, @_11_SrcCarInventoryItemIDX bigint,
    @_12_SrcCarInventoryItemIDX bigint, @_13_SrcCarInventoryItemIDX bigint, @_14_SrcCarInventoryItemIDX bigint,
    @_15_SrcCarInventoryItemIDX bigint, @_16_SrcCarInventoryItemIDX bigint, @_17_SrcCarInventoryItemIDX bigint,
    @_18_SrcCarInventoryItemIDX bigint, @_19_SrcCarInventoryItemIDX bigint,
    @_00_RwdInventoryCellNo tinyint, @_00_RewAmount tinyint, @_00_RwdItemID int,
    @_00_RwdBonding tinyint, @_00_RwdEndurance smallint, @_00_RwdDuration smallint,
    @_00_RwdItemOption1 int, @_00_RwdItemOption2 int, @_00_RwdItemOption3 int,
    @_01_RwdInventoryCellNo tinyint, @_01_RewAmount tinyint, @_01_RwdItemID int,
    @_01_RwdBonding tinyint, @_01_RwdEndurance smallint, @_01_RwdDuration smallint,
    @_01_RwdItemOption1 int, @_01_RwdItemOption2 int, @_01_RwdItemOption3 int,
    @_02_RwdInventoryCellNo tinyint, @_02_RewAmount tinyint, @_02_RwdItemID int,
    @_02_RwdBonding tinyint, @_02_RwdEndurance smallint, @_02_RwdDuration smallint,
    @_02_RwdItemOption1 int, @_02_RwdItemOption2 int, @_02_RwdItemOption3 int,
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- The two OUTPUT arguments are the last two, as the server binds them (contracts-part3 258); the body is unchanged.
    -- The server does not read @Result: it takes exec success and RETURN 0 as success (PqCookItem, PqBindItem), so
    -- RETURN @Result at the end is what reports a refused transformation.
    SET NOCOUNT ON;
    DECLARE @Materials dbo.RC627_TransformMaterials, @Products dbo.RC627_TransformProducts;
    INSERT @Materials VALUES (0,@_MA_SrcItemID,@_MA_SrcInventoryCellNo,@_MA_SrcCarInventoryItemIDX,NULL);
    INSERT @Materials
    SELECT Ordinal,ItemID,CellNo,InventoryItemIDX,NULL
    FROM (VALUES
        (1,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_00_SrcCarInventoryItemIDX),
        (2,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_01_SrcCarInventoryItemIDX),
        (3,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_02_SrcCarInventoryItemIDX),
        (4,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_03_SrcCarInventoryItemIDX),
        (5,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_04_SrcCarInventoryItemIDX),
        (6,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_05_SrcCarInventoryItemIDX),
        (7,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_06_SrcCarInventoryItemIDX),
        (8,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_07_SrcCarInventoryItemIDX),
        (9,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_08_SrcCarInventoryItemIDX),
        (10,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_09_SrcCarInventoryItemIDX),
        (11,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_10_SrcCarInventoryItemIDX),
        (12,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_11_SrcCarInventoryItemIDX),
        (13,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_12_SrcCarInventoryItemIDX),
        (14,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_13_SrcCarInventoryItemIDX),
        (15,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_14_SrcCarInventoryItemIDX),
        (16,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_15_SrcCarInventoryItemIDX),
        (17,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_16_SrcCarInventoryItemIDX),
        (18,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_17_SrcCarInventoryItemIDX),
        (19,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_18_SrcCarInventoryItemIDX),
        (20,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_19_SrcCarInventoryItemIDX)
    ) AS M(Ordinal,ItemID,CellNo,InventoryItemIDX)
    WHERE InventoryItemIDX<>0;
    INSERT @Products
    SELECT Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3
    FROM (VALUES
        (0,@_00_RwdInventoryCellNo,@_00_RewAmount,@_00_RwdItemID,@_00_RwdBonding,@_00_RwdEndurance,@_00_RwdDuration,@_00_RwdItemOption1,@_00_RwdItemOption2,@_00_RwdItemOption3),
        (1,@_01_RwdInventoryCellNo,@_01_RewAmount,@_01_RwdItemID,@_01_RwdBonding,@_01_RwdEndurance,@_01_RwdDuration,@_01_RwdItemOption1,@_01_RwdItemOption2,@_01_RwdItemOption3),
        (2,@_02_RwdInventoryCellNo,@_02_RewAmount,@_02_RwdItemID,@_02_RwdBonding,@_02_RwdEndurance,@_02_RwdDuration,@_02_RwdItemOption1,@_02_RwdItemOption2,@_02_RwdItemOption3)
    ) AS P(Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
    WHERE Quantity<>0 OR ItemID<>0;
    EXEC dbo.ApplyItemTransform627 @CharacterID,@ReqMoney,@SrcCarInventoryIDX,@RwdCarInventoryIDX,
         @Materials,@Products,@CharacterMoney OUTPUT,@Result OUTPUT;
    -- PqBindItem and PqCookItem gate their success path on the SQL return value.
    RETURN @Result;
END;
GO
ALTER PROCEDURE dbo.SetSingleItemTransform
    @CharacterID int, @ReqMoney int, @SrcCarInventoryIDX int, @RwdCarInventoryIDX int,
    @_MA_SrcItemID int, @_MA_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint, @_MA_SrcItemIDX bigint,
    @_00_RwdInventoryCellNo tinyint, @_00_RewAmount tinyint, @_00_RwdItemID int,
    @_00_RwdBonding tinyint, @_00_RwdEndurance smallint, @_00_RwdDuration smallint,
    @_00_RwdItemOption1 int, @_00_RwdItemOption2 int, @_00_RwdItemOption3 int,
    @_01_RwdInventoryCellNo tinyint, @_01_RewAmount tinyint, @_01_RwdItemID int,
    @_01_RwdBonding tinyint, @_01_RwdEndurance smallint, @_01_RwdDuration smallint,
    @_01_RwdItemOption1 int, @_01_RwdItemOption2 int, @_01_RwdItemOption3 int,
    @_02_RwdInventoryCellNo tinyint, @_02_RewAmount tinyint, @_02_RwdItemID int,
    @_02_RwdBonding tinyint, @_02_RwdEndurance smallint, @_02_RwdDuration smallint,
    @_02_RwdItemOption1 int, @_02_RwdItemOption2 int, @_02_RwdItemOption3 int,
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- The two OUTPUT arguments are the last two, as the server binds them (contracts-part3 254). The server never reads
    -- @Result (PqLotteryItem takes exec success and RETURN 0 as success), so a refused transformation must be
    -- reported through RETURN, as SetItemTransform does; before this it returned 0 and the client was told it won.
    SET NOCOUNT ON;
    DECLARE @Materials dbo.RC627_TransformMaterials, @Products dbo.RC627_TransformProducts;
    INSERT @Materials VALUES (0,@_MA_SrcItemID,@_MA_SrcInventoryCellNo,@_MA_SrcCarInventoryItemIDX,@_MA_SrcItemIDX);
    INSERT @Products
    SELECT Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3
    FROM (VALUES
        (0,@_00_RwdInventoryCellNo,@_00_RewAmount,@_00_RwdItemID,@_00_RwdBonding,@_00_RwdEndurance,@_00_RwdDuration,@_00_RwdItemOption1,@_00_RwdItemOption2,@_00_RwdItemOption3),
        (1,@_01_RwdInventoryCellNo,@_01_RewAmount,@_01_RwdItemID,@_01_RwdBonding,@_01_RwdEndurance,@_01_RwdDuration,@_01_RwdItemOption1,@_01_RwdItemOption2,@_01_RwdItemOption3),
        (2,@_02_RwdInventoryCellNo,@_02_RewAmount,@_02_RwdItemID,@_02_RwdBonding,@_02_RwdEndurance,@_02_RwdDuration,@_02_RwdItemOption1,@_02_RwdItemOption2,@_02_RwdItemOption3)
    ) AS P(Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
    WHERE Quantity<>0 OR ItemID<>0;
    EXEC dbo.ApplyItemTransform627 @CharacterID,@ReqMoney,@SrcCarInventoryIDX,@RwdCarInventoryIDX,
         @Materials,@Products,@CharacterMoney OUTPUT,@Result OUTPUT;
    RETURN @Result;
END;
GO
ALTER PROCEDURE dbo.BuyEventItem @AccountID int,@CharacterID int,@CarInventoryIDX int,
    @InventoryCellNo tinyint,@MaxStackCnt tinyint,@EventID int,
    @ApplyStartTime smalldatetime,@ApplyEndTime smalldatetime,@Price int,@ItemID int,
    @Bonding tinyint,@Endurance smallint,@Duration smallint,
    @ItemOption1 int,@ItemOption2 int,@ItemOption3 int,@CharacterMoney int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    -- Argument order is the server's bind order (contracts-part3 272): the inventory cell arguments come before @EventID.
    SET NOCOUNT ON;
    SELECT @Result=1,@CharacterMoney=0;
    IF @EventID<=0 OR ISNULL(@Price,-1)<0 OR @ItemID<=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyEventStockItem;
    BEGIN TRY
        DECLARE @Now datetime=GETDATE(),@Claim bigint;
        -- Take the range lock before testing the window so simultaneous purchases cannot both clear the check.
        SELECT @Claim=ApplicationIDX
        FROM GameEvent.dbo.RC627_EventApplication WITH(UPDLOCK,HOLDLOCK)
        WHERE EventID=@EventID AND EventApplyType=2 AND CharacterID=@CharacterID
          AND AppliedAt>=@ApplyStartTime AND AppliedAt<DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime));
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND AccountID=@AccountID)
            SET @Result=5;
        ELSE IF @ApplyStartTime IS NULL OR @ApplyEndTime IS NULL
               OR @Now<@ApplyStartTime OR @Now>=DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime))
            SET @Result=6;
        ELSE IF @Claim IS NOT NULL
            SET @Result=4;
        ELSE
        BEGIN
            EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,@Price,
                @ItemID,@Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,
                @CharacterMoney OUTPUT,@Result OUTPUT;
            IF @Result=0
                INSERT GameEvent.dbo.RC627_EventApplication
                    (EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price)
                VALUES(@EventID,@AccountID,@CharacterID,2,@Now,@ItemID,@Price);
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyEventStockItem;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.EnterGame
    @AccountID int, @CharacterID int, @CurConnServerID int,
    @ClientIPPrv nvarchar(50), @ClientIPPub nvarchar(50),
    @CharacterName nvarchar(40) OUTPUT, @GarageIDX int OUTPUT, @GuildIDX int OUTPUT,
    @LastUseCarIDX int OUTPUT, @RelaxTime int OUTPUT, @GameTipLevel tinyint OUTPUT,
    @LastTutorialID tinyint OUTPUT, @InventoryErrorState tinyint OUTPUT, @ConnLogKey bigint OUTPUT
AS
BEGIN
    -- Only @CharacterName shrinks (the server's output slot holds 40 characters, contracts-part2 131). The body is the
    -- installed one with @GuildIDX = 0; guild-membership627.sql, installed later, replaces it with the guild lookup.
    SET NOCOUNT ON;
    SELECT @CharacterName = C.CharacterName, @GarageIDX = C.GarageIDX, @LastUseCarIDX = V.CarIDX,
           @LastTutorialID = COALESCE(A.LastTutorial, 0),
           @GuildIDX = 0, @RelaxTime = 0, @GameTipLevel = 0, @InventoryErrorState = 0, @ConnLogKey = 0
      FROM dbo.RC_CharacterInfo AS C
      JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID = C.AccountID
      JOIN dbo.RC_CarInfo AS V ON V.CharacterID = C.CharacterID AND V.CarIDX = C.LastUseCarIDX
     WHERE C.CharacterID = @CharacterID AND C.AccountID = @AccountID;
    IF @@ROWCOUNT <> 1
        THROW 50031, 'The account does not own the selected character and its last vehicle.', 1;
END;
GO
ALTER PROCEDURE dbo.GetCharacterPassword
(
    @CharacterID int,
    @Password nvarchar(40) output,
    @ErrorCount tinyint output,
    @LockState tinyint output,
    @LastModifyPwDate smalldatetime output,
    @LastUpdateDate smalldatetime output,
    @Result tinyint output
)
AS
BEGIN
    -- Types and the 40 character password slot are the server's (contracts-part3 238). A racer without a stored password
    -- gets the values the previous stub returned (@Result = 1 means "no password"); with a row the stored values are
    -- returned and @Result is 0. The date arguments are small date times, so a stored date outside that range falls back to
    -- the stub date instead of failing the call. The server does not read a result set; RETURN is always 0.
    SET NOCOUNT ON;
    SET @Password = '';
    SET @ErrorCount = 0;
    SET @LockState = 0;
    SET @LastModifyPwDate = '2020-02-02 22:26';
    SET @LastUpdateDate = '2020-02-02 22:26';
    SET @Result = 1;

    SELECT TOP (1)
           @Password = Password,
           @ErrorCount = CONVERT(tinyint, CASE WHEN ErrorCount < 0 THEN 0 WHEN ErrorCount > 255 THEN 255 ELSE ErrorCount END),
           @LockState = CONVERT(tinyint, CASE WHEN LockState < 0 THEN 0 WHEN LockState > 255 THEN 255 ELSE LockState END),
           @LastModifyPwDate = CASE WHEN LastModifyPwDate >= '19000101' AND LastModifyPwDate < '20790606'
                                    THEN CONVERT(smalldatetime, LastModifyPwDate) ELSE CONVERT(smalldatetime, '2020-02-02 22:26') END,
           @LastUpdateDate = CASE WHEN LastUpdateDate >= '19000101' AND LastUpdateDate < '20790606'
                                  THEN CONVERT(smalldatetime, LastUpdateDate) ELSE CONVERT(smalldatetime, '2020-02-02 22:26') END,
           @Result = 0
      FROM dbo.RC_CharacterPassword
     WHERE CharacterID = @CharacterID
     ORDER BY LastUpdateDate DESC;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.SetCharacterPassword @CharacterID int, @Password nvarchar(200), @Result tinyint OUTPUT
AS
BEGIN
    -- Stores the trade password exactly as the client sends it (32 lowercase hex characters). The server reads the
    -- RETURN value: 0 is success. RC_CharacterPassword has no key, so the row is locked and updated, then inserted.
    -- The password is limited to 40 characters because the server reads it back through a 40 character OUT slot.
    -- A refused call (empty or longer than 40, unknown racer) is RETURN 0 with @Result = 1: the server treats a non-zero
    -- RETURN as a failed exec (contracts-part3 239). Only an unexpected error is raised.
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR @Password IS NULL OR LEN(@Password) = 0 OR LEN(@Password) > 40 RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetCharacterPassword;
    BEGIN TRY
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK)
                        WHERE CharacterID = @CharacterID AND AccountID > 0)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 0;
        END;

        -- Whole seconds only: the server binds the date columns as small date times.
        DECLARE @Now datetime = DATEADD(millisecond, -DATEPART(millisecond, GETDATE()), GETDATE());
        UPDATE dbo.RC_CharacterPassword WITH (UPDLOCK, HOLDLOCK)
           SET Password = @Password, ErrorCount = 0, LockState = 0, LastModifyPwDate = @Now, LastUpdateDate = @Now
         WHERE CharacterID = @CharacterID;
        IF @@ROWCOUNT = 0
            INSERT dbo.RC_CharacterPassword (CharacterID, Password, ErrorCount, LockState, LastModifyPwDate, LastUpdateDate)
            VALUES (@CharacterID, @Password, 0, 0, @Now, @Now);

        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetCharacterPassword;
        SET @Result = 1;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
ALTER PROCEDURE dbo.GetCharacterInfo
(
@CharacterID			int,
@AccountID				int output,
@CharacterName			nvarchar(40) output,
@LastUseCarIDX			int output,
@GarageIDX				int output,
@WarehousePassword		nvarchar(40) output,
@ResidentialDistrict	nvarchar(20) output,
@SelfIntroduce			nvarchar(500) output,
@PersonalHomeURL		nvarchar(100) output,
@CharacterLevel			smallint output,
@CharacterExp			int output,
@CharacterMoney			int output,
@CharacterMileage		bigint output,
@MaxSP					smallint output,
@MaxCombo				smallint output,
@CurrentRP				int output,
@AccumulatedRP			int output,
@RelaxGauge				int output,
@StartPos_TownCode		smallint output,
@StartPos_FieldCode		int output,
@StartPos_X				real output,
@StartPos_Y				real output,
@StartPos_Z				real output,
@AcquirePoint			smallint output,
@ImprovePoint			smallint output,
@LegendAcquirePoint		smallint output,
@FieldSoloRaceWin		int output,
@FieldSoloRaceLose		int output,
@FieldSoloRaceRetire	int output,
@FieldTeamRaceWin		int output,
@FieldTeamRaceLose		int output,
@SoloRaceWin			int output,
@SoloRaceLose			int output,
@SoloRaceRetire			int output,
@TeamRaceWin			int output,
@TeamRaceLose			int output,
@ItemSoloRaceWin		int output,
@ItemSoloRaceLose		int output,
@ItemSoloRaceRetire		int output,
@ItemTeamRaceWin		int output,
@ItemTeamRaceLose		int output,
@Result					tinyint output
)
AS
begin
	-- Declaration order, types and lengths are the server's (contracts-part1 58): AcquirePoint, ImprovePoint and
	-- LegendAcquirePoint come before the field race counters. The values assigned are the installed ones; the columns that
	-- now feed a smallint are clamped to its range so that a large value cannot fail the whole call. @Result stays 1
	-- when the racer does not exist (the server loads no character for a non-zero value; before it stayed NULL).
	set nocount on;
	set @Result = 1;
	select @AccountID = t.AccountID,
		   @CharacterName = t.CharacterName,
		   @LastUseCarIDX = t.LastUseCarIDX,
		   @GarageIDX = t.GarageIDX,
		   @WarehousePassword = '',
		   @ResidentialDistrict = t.ResidentialDistrict,
		   @SelfIntroduce = t.SelfIntroduce,
		   @PersonalHomeURL = t.PersonalHomeURL,
		   @CharacterLevel = CONVERT(smallint, CASE WHEN t.CharacterLevel > 32767 THEN 32767 WHEN t.CharacterLevel < -32768 THEN -32768 ELSE t.CharacterLevel END),
		   @CharacterExp = t.CharacterExp,
		   @CharacterMoney = t.CharacterMoney,
		   @CharacterMileage = t.CharacterMileage,
		   @MaxSP = CONVERT(smallint, CASE WHEN t.MaxSP > 32767 THEN 32767 WHEN t.MaxSP < -32768 THEN -32768 ELSE t.MaxSP END),
		   @MaxCombo = CONVERT(smallint, CASE WHEN t.MaxCombo > 32767 THEN 32767 WHEN t.MaxCombo < -32768 THEN -32768 ELSE t.MaxCombo END),
		   @CurrentRP = t.CurrentRP,
		   @AccumulatedRP = t.AccumulatedRP,
		   @RelaxGauge = COALESCE((SELECT G.RelaxGauge FROM dbo.RC627_CharacterRelax AS G WHERE G.CharacterID=t.CharacterID),0),
		   @StartPos_TownCode = CONVERT(smallint, CASE WHEN t.StartPos_TownCode > 32767 THEN 32767 WHEN t.StartPos_TownCode < -32768 THEN -32768 ELSE t.StartPos_TownCode END),
		   @StartPos_FieldCode = t.StartPos_FieldCode,
		   @StartPos_X = t.StartPos_X,
		   @StartPos_Y = t.StartPos_Y,
		   @StartPos_Z = t.StartPos_Z,
		   @Result = 0
      from dbo.RC_CharacterInfo as t
     where t.CharacterID = @CharacterID;

	select
		   @FieldSoloRaceWin = t.FieldSoloRaceWin,
		   @FieldSoloRaceLose = t.FieldSoloRaceLose,
		   @FieldSoloRaceRetire = t.FieldSoloRaceRetire,
		   @FieldTeamRaceWin = t.FieldTeamRaceWin,
		   @FieldTeamRaceLose = t.FieldTeamRaceLose,
		   @AcquirePoint = CONVERT(smallint, CASE WHEN t.AcquirePoint > 32767 THEN 32767 WHEN t.AcquirePoint < -32768 THEN -32768 ELSE t.AcquirePoint END),
		   @ImprovePoint = CONVERT(smallint, CASE WHEN t.ImprovePoint > 32767 THEN 32767 WHEN t.ImprovePoint < -32768 THEN -32768 ELSE t.ImprovePoint END),
		   @LegendAcquirePoint = CONVERT(smallint, CASE WHEN t.LegendAcquirePoint > 32767 THEN 32767 WHEN t.LegendAcquirePoint < -32768 THEN -32768 ELSE t.LegendAcquirePoint END),
		   @SoloRaceWin = t.SoloRaceWin,
		   @SoloRaceLose = t.SoloRaceLose,
		   @SoloRaceRetire = t.SoloRaceRetire,
		   @TeamRaceWin = t.TeamRaceWin,
		   @TeamRaceLose = t.TeamRaceLose,
		   @ItemSoloRaceWin = t.ItemSoloRaceWin,
		   @ItemSoloRaceLose = t.ItemSoloRaceLose,
		   @ItemSoloRaceRetire = t.ItemSoloRaceRetire,
		   @ItemTeamRaceWin = t.ItemTeamRaceWin,
		   @ItemTeamRaceLose = t.ItemTeamRaceLose
			from dbo.RC_CharacterState as t
     where t.CharacterID = @CharacterID;
	return 0;
end;
GO
ALTER PROCEDURE dbo.SetReward_Item

@CharacterID int,

@RewardSource int,

@RewardValue int,

@CarInventoryIDX int,

@InventoryCellNo tinyint,

@MaxStackCnt tinyint,

@ItemID int,

@Bonding tinyint,

@Endurance  Smallint,

@Duration Smallint,

@ItemOption1 int,

@ItemOption2 int,

@ItemOption3 int,

@CarInventoryItemIDX bigint OUTPUT,

@Result	tinyint OUTPUT

AS
	-- @Result is the tinyint the server binds (contracts-part3 233); the body is the installed one.
	SET @Result = 0;





--update RC_CharacterInfo set CharacterMoney = CharacterMoney-@Price where CharacterID = @CharacterID



declare @EXpDate datetime

declare @CurDate datetime = GETDATE ()



		IF (@Duration > 0)

		BEGIN

				set @EXpDate = DATEADD(day, @Duration, @CurDate)

		END

		ELSE

		BEGIN

				set @EXpDate = DATEADD(year, 10, @CurDate)

		END



		INSERT INTO GameDB00.dbo.RC_GetInventoryItem ( 

			CharacterID,

			CarInventoryIDX,

			InventoryCellNo,

			ItemIDX,

			ItemID,

			MaxEndurance,

			CurEndurance,

			ExpireDate,

			ItemOption1,

			ItemOption2,

			ItemOption3,

			Bonding

		) VALUES (

			@CharacterID,

			@CarInventoryIDX,

			@InventoryCellNo,

			0,

			@ItemID,

			10000,

			10000,

			@EXpDate,

			@ItemOption1,

			@ItemOption2,

			@ItemOption3,

			@Bonding

		)



		declare @InventoryIDX_ int = SCOPE_IDENTITY()
		SET @CarInventoryItemIDX = @InventoryIDX_;



		update  GameDB00.dbo.RC_GetInventoryItem set ItemIDX = @InventoryIDX_ where InventoryItemIDX=@InventoryIDX_
GO
-- @@DATABASE GameDefinition
USE [GameDefinition]
GO
ALTER PROCEDURE dbo.GetStockList AS
BEGIN
    -- Column 3 is the int the server binds (contracts-part4 389); it was a smallint, so the row reader took two bytes of
    -- the next column with it. The other columns are the installed ones.
    SET NOCOUNT ON;
    SELECT StockID, ShopCode, CONVERT(int, StockType) AS StockType, CONVERT(nvarchar(255), StockName) AS StockName,
           MoneyType, 0 AS unknow3, 0 AS unknow4,
           CONVERT(nvarchar(1000), Description) AS Description, QuestID AS unknow5
      FROM dbo.RC627_StockPurchasable ORDER BY StockID;
END;
GO
ALTER PROCEDURE dbo.GetCarDisplayName AS
BEGIN
    -- Column 1 is the smallint the server binds (contracts-part4 388). Car ids are at most 2503 in the definition tables.
    SET NOCOUNT ON;
    SELECT CONVERT(smallint, CarID) AS CarID, CarName COLLATE DATABASE_DEFAULT AS CarName,
           CarDisplayName COLLATE DATABASE_DEFAULT AS CarDisplayName
      FROM dbo.RC627_CarDisplayName
    UNION ALL
    SELECT CONVERT(smallint, L.CarID), L.CarName, L.CarDisplayName
      FROM dbo.RC_GetCarList AS L
     WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_CarDisplayName AS K WHERE K.CarID=L.CarID);
END;
GO
ALTER PROCEDURE dbo.GetItemList AS
BEGIN
    -- Column types are the ones the server binds (contracts-part1 15). The widest values in RC_GetItemList when this was
    -- written: id 627043, type 321, MaxStackCnt 10, ReqCarLevel 200, EnduranceMax 15000, CarID 2009, EquipID 1078,
    -- SkillID 20010, CharmType 19; a value outside the target type raises an overflow error instead of being cut.
    SET NOCOUNT ON;
    SELECT CONVERT(int, S.[id]) AS [id], COALESCE(K.KoreanName, S.[name]) AS [name], CONVERT(smallint, S.[type]) AS [type],
           S.[BuyPrice], S.[SellPrice], CONVERT(tinyint, S.[MaxStackCnt]) AS [MaxStackCnt], CONVERT(tinyint, S.[Bonding]) AS [Bonding],
           COALESCE(K.KoreanDescription, S.[Descc]) AS [Descc], S.[unknow6], S.[IconID], CONVERT(tinyint, S.[ItemGrade]) AS [ItemGrade],
           S.[IconName], CONVERT(tinyint, S.[ReqUserLevel]) AS [ReqUserLevel], CONVERT(tinyint, S.[ReqCarLevel]) AS [ReqCarLevel],
           CONVERT(tinyint, S.[ReqCarClass]) AS [ReqCarClass], CONVERT(smallint, S.[CanUse2]) AS [CanUse2],
           CONVERT(smallint, S.[EnduranceMax]) AS [EnduranceMax], CONVERT(smallint, S.[EnduranceDecRate]) AS [EnduranceDecRate],
           CONVERT(tinyint, S.[IsRepairable]) AS [IsRepairable], CONVERT(smallint, S.[CarID]) AS [CarID],
           CONVERT(smallint, S.[EquipID]) AS [EquipID], S.[BingoID], S.[QuestID], CONVERT(smallint, S.[SkillID]) AS [SkillID],
           CONVERT(smallint, S.[CharmType]) AS [CharmType]
      FROM dbo.RC_GetItemList AS S
      LEFT JOIN dbo.RC627_KoreanItemText AS K ON K.SourceID=S.[id] AND K.SourceType=S.[type];
END;
GO
ALTER PROCEDURE dbo.GetSkillInstanceList @SkillID smallint AS
BEGIN
   -- Columns 1, 2 and 11 are the smallints the server binds (contracts-part4 412). Skill ids are at most 20010 and levels 99.
   SET NOCOUNT ON;
   SELECT CONVERT(smallint, L.SkillID) AS SkillID, CONVERT(smallint, L.unknow1) AS unknow1, L.needSP, L.unknow3, L.unknow4,
          L.unknow5, L.unknow6, L.unknow7, L.unknow8,
          COALESCE(R.Description,K.Description,L.SkillListDescription) AS SkillListDescription,
          CONVERT(smallint, L.SkillLevel) AS SkillLevel,
          COALESCE(R.Prerequisite,K.Prerequisite,L.SkillListPreDesc) AS SkillListPreDesc,
          L.SkillPrice
     FROM dbo.RC_GetSkillInstanceList AS L
     LEFT JOIN dbo.RC627_SkillInstanceText AS K ON K.SkillID=L.SkillID AND K.SkillLevel=L.SkillLevel
     LEFT JOIN dbo.RC627_SkillRankText AS R ON R.SkillID=L.SkillID AND R.SkillRank=L.unknow1
                                          AND R.SkillLevel=L.SkillLevel
    WHERE L.SkillID=@SkillID;
END;
GO
