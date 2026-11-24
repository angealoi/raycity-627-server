USE GameDB00;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50078, 'Expected the isolated local game database.', 1;
GO
ALTER PROCEDURE dbo.BuyItem
    @CharacterID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @MaxStackCnt tinyint,
    @Price int, @ItemID int, @Bonding tinyint, @Endurance smallint, @Duration smallint,
    @ItemOption1 int, @ItemOption2 int, @ItemOption3 int,
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    SET @CharacterMoney = NULL;
    IF @Price IS NULL OR @Price < 0 OR @ItemID IS NULL OR @ItemID <= 0
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        DECLARE @Capacity int, @CellCount int, @ItemIndex bigint;
        SELECT @CharacterMoney=CharacterMoney
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK)
         WHERE CharacterID=@CharacterID;
        IF @CharacterMoney IS NULL OR @CharacterMoney < @Price
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        SELECT @Capacity=C.InventorySize
          FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W
            ON W.CharacterID=C.CharacterID
         WHERE C.CharacterID=@CharacterID AND @CarInventoryIDX IN (C.GarageIDX,W.InventoryIDX);
        IF @Capacity IS NULL
            SELECT @Capacity=CASE L.InventoryType WHEN 1 THEN 44 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
                ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
             WHERE L.CharacterID=@CharacterID AND L.InventoryItemIDX=@CarInventoryIDX;
        IF @Capacity IS NULL OR @InventoryCellNo IS NULL OR @InventoryCellNo >= @Capacity
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        SELECT @CellCount=COUNT(*) FROM dbo.RC_GetInventoryItem WITH (UPDLOCK,HOLDLOCK)
         WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo;
        IF @CellCount >= CASE WHEN @MaxStackCnt > 1 THEN @MaxStackCnt ELSE 1 END OR EXISTS (
            SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID
              AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo AND ItemID<>@ItemID
        )
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney-@Price WHERE CharacterID=@CharacterID;
        SET @CharacterMoney -= @Price;

        DECLARE @Now datetime=GETDATE();
        INSERT dbo.RC_GetInventoryItem (
            CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
        ) VALUES (
            @CharacterID,@CarInventoryIDX,@InventoryCellNo,0,@ItemID,@Endurance,@Endurance,
            -- The native packed expiry uses day 65535 for a permanent item.
            CASE WHEN @Duration>0 THEN DATEADD(day,@Duration,@Now) ELSE CONVERT(datetime,'20790606',112) END,
            @ItemOption1,@ItemOption2,@ItemOption3,@Bonding
        );
        SET @ItemIndex=SCOPE_IDENTITY();
        UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@ItemIndex WHERE InventoryItemIDX=@ItemIndex;
        SET @Result=0;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.BuyCar
    @CharacterID int, @Price int, @CarID smallint, @CarName nvarchar(50), @CarLevel smallint, @CarExp int,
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
    @CharacterMoney int OUTPUT, @CarIDX int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result=1;
    SET @CarIDX=0;
    SET @CharacterMoney=NULL;
    IF @Price IS NULL OR @Price<0 OR @CarID IS NULL OR @CarID<=0
       OR @CarLevel IS NULL OR @CarLevel NOT BETWEEN 0 AND 255
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        SELECT @CharacterMoney=CharacterMoney FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK)
         WHERE CharacterID=@CharacterID;
        IF @CharacterMoney IS NULL OR @CharacterMoney<@Price
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney-@Price WHERE CharacterID=@CharacterID;
        SET @CharacterMoney -= @Price;
        INSERT dbo.RC_CarInfo (
            CharacterID,CarID,NickName,CarType,CarLevel,CarExp,CarMileage,FuelQuantity,CarInventorySize,
            LastEquipInventoryIDX,PaintID_0,PaintID_1,PaintID_2
        ) VALUES (
            @CharacterID,@CarID,@CarName,1,@CarLevel,@CarExp,0,@CarFuelQuantity,@CarInventorySize,
            0,@PaintID_0,@PaintID_1,@PaintID_2
        );
        SET @CarIDX=CONVERT(int,SCOPE_IDENTITY());
        INSERT dbo.RC_Enchant (CarIDX,EnchantLevel,RedRPM,MaxRPM,BtOverRPM,BtPower,TireMu,Special,StPower,Torque,CharacterID)
        VALUES (@CarIDX,1,0,0,0,0,0,0,0,0,@CharacterID);

        DECLARE @EquipInventory bigint;
        INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) VALUES (@CharacterID,@CarIDX,1);
        SET @EquipInventory=SCOPE_IDENTITY();
        UPDATE dbo.RC_CarInfo SET LastEquipInventoryIDX=@EquipInventory WHERE CarIDX=@CarIDX;
        IF @CarInventorySize>0
            INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) VALUES (@CharacterID,@CarIDX,2);

        DECLARE @InsertedItems TABLE (ID bigint PRIMARY KEY);
        INSERT dbo.RC_GetInventoryItem (
            CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
        )
        OUTPUT INSERTED.InventoryItemIDX INTO @InsertedItems (ID)
        SELECT @CharacterID,@EquipInventory,P.Slot,0,P.ItemID,P.Endurance,P.Endurance,
               CONVERT(datetime,'20790606',112),0,0,0,0
          FROM (VALUES
            (0,@FrontBumperID,@FrontBumperEndurance), (1,@RearBumperID,@RearBumperEndurance),
            (2,@MainSpoilerID,@MainSpoilerEndurance), (3,@LampID,@LampEndurance),
            (4,@SkirtID,@SkirtEndurance), (5,@RoofID,@RoofEndurance),
            (6,@HeadLightID,@HeadLightEndurance), (7,@GrillID,@GrillEndurance),
            (8,@RearLightID,@RearLightEndurance), (9,@HoodID,@HoodEndurance),
            (10,@DoorOpenID,@DoorOpenEndurance), (11,@EngineID,@EngineEndurance),
            (12,@GearID,@GearEndurance), (13,@BoosterID,@BoosterEndurance),
            (14,@SteerID,@SteerEndurance), (15,@TireID,@TireEndurance),
            (16,@BrakeID,@BrakeEndurance), (17,@PlateID,@PlateEndurance),
            (18,@GlassID,@GlassEndurance), (19,@WheelID,@WheelEndurance),
            (20,@DecalID_0,@DecalEndurance_0), (21,@DecalID_1,@DecalEndurance_1),
            (22,@DecalID_2,@DecalEndurance_2), (23,@DecalID_3,@DecalEndurance_3),
            (24,@PaintID_0,@PaintEndurance_0), (25,@PaintID_1,@PaintEndurance_1),
            (26,@PaintID_2,@PaintEndurance_2)
          ) AS P(Slot,ItemID,Endurance) WHERE P.ItemID>0;
        UPDATE I SET ItemIDX=I.InventoryItemIDX
          FROM dbo.RC_GetInventoryItem AS I JOIN @InsertedItems AS S ON S.ID=I.InventoryItemIDX;
        SET @Result=0;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
