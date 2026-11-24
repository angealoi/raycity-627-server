USE GameDB00;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50079, 'Expected the isolated local game database.', 1;
GO
ALTER PROCEDURE dbo.AS_BuyCashCar
    @CharacterID int, @CharacterLevel smallint, @StockID int, @Price int,
    @CarID smallint, @CarName nvarchar(50), @CarLevel smallint, @CarExp int,
    @FrontBumperID int, @RearBumperID int, @MainSpoilerID int, @LampID int, @SkirtID int, @RoofID int,
    @HeadLightID int, @GrillID int, @RearLightID int, @HoodID int, @DoorOpenID int, @EngineID int,
    @GearID int, @BoosterID int, @SteerID int, @TireID int, @BrakeID int, @PlateID int, @GlassID int,
    @WheelID int, @DecalID_0 int, @DecalID_1 int, @DecalID_2 int, @DecalID_3 int,
    @PaintID_0 int, @PaintID_1 int, @PaintID_2 int,
    @FrontBumperEndurance int, @RearBumperEndurance int, @MainSpoilerEndurance int, @LampEndurance int,
    @SkirtEndurance int, @RoofEndurance int, @HeadLightEndurance int, @GrillEndurance int,
    @RearLightEndurance int, @HoodEndurance int, @DoorOpenEndurance int, @EngineEndurance int,
    @GearEndurance int, @BoosterEndurance int, @SteerEndurance int, @TireEndurance int, @BrakeEndurance int,
    @PlateEndurance int, @GlassEndurance int, @WheelEndurance int, @DecalEndurance_0 int,
    @DecalEndurance_1 int, @DecalEndurance_2 int, @DecalEndurance_3 int,
    @PaintEndurance_0 int, @PaintEndurance_1 int, @PaintEndurance_2 int,
    @CarInventorySize tinyint, @CarFuelQuantity real,
    @Result tinyint OUTPUT, @ASCashBalance int OUTPUT, @CarIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result=1;
    SET @ASCashBalance=NULL;
    SET @CarIDX=0;
    IF @Price IS NULL OR @Price<0 OR @StockID IS NULL OR @StockID<=0
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        DECLARE @AccountID int, @RainBalance int;
        SELECT @AccountID=AccountID FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK)
         WHERE CharacterID=@CharacterID;
        SELECT @ASCashBalance=CashBalance FROM GlobalAccount.dbo.RC_Account WITH (UPDLOCK,HOLDLOCK)
         WHERE AccountID=@AccountID;
        IF @ASCashBalance IS NULL OR @ASCashBalance<@Price
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        EXEC dbo.BuyCar @CharacterID,0,@CarID,@CarName,@CarLevel,@CarExp,
             @FrontBumperID,@RearBumperID,@MainSpoilerID,@LampID,@SkirtID,@RoofID,@HeadLightID,
             @GrillID,@RearLightID,@HoodID,@DoorOpenID,@EngineID,@GearID,@BoosterID,@SteerID,@TireID,
             @BrakeID,@PlateID,@GlassID,@WheelID,@DecalID_0,@DecalID_1,@DecalID_2,@DecalID_3,
             @PaintID_0,@PaintID_1,@PaintID_2,
             @FrontBumperEndurance,@RearBumperEndurance,@MainSpoilerEndurance,@LampEndurance,
             @SkirtEndurance,@RoofEndurance,@HeadLightEndurance,@GrillEndurance,@RearLightEndurance,
             @HoodEndurance,@DoorOpenEndurance,@EngineEndurance,@GearEndurance,@BoosterEndurance,
             @SteerEndurance,@TireEndurance,@BrakeEndurance,@PlateEndurance,@GlassEndurance,@WheelEndurance,
             @DecalEndurance_0,@DecalEndurance_1,@DecalEndurance_2,@DecalEndurance_3,
             @PaintEndurance_0,@PaintEndurance_1,@PaintEndurance_2,@CarInventorySize,@CarFuelQuantity,
             @RainBalance OUTPUT,@CarIDX OUTPUT,@Result OUTPUT;
        IF @Result=0
        BEGIN
            UPDATE dbo.RC_CarInfo SET StockID=@StockID WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID;
            UPDATE GlobalAccount.dbo.RC_Account SET CashBalance=CashBalance-@Price WHERE AccountID=@AccountID;
            SET @ASCashBalance -= @Price;
        END;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
