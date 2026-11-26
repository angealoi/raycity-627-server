CREATE PROCEDURE dbo.AcceptItemCar
    @CharacterID int, @StockID int, @ItemID int, @ItemIDX bigint, @CarInventoryItemIDX bigint,
    @CarID smallint, @CarName nvarchar(50), @CarType tinyint, @CarLevel smallint, @CarExp int,
    @CarExpireDate smalldatetime,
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
    @CarIDX int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Car acquisition ticket (PqAcquireCar, 0x00608F30). The server reads no result set; it reads @Result
    -- (1 = failure, answered to the client as result 6) and @CarIDX. A thrown error would leave the client
    -- without any answer, so business failures and unexpected errors both return @Result=1 and @CarIDX=0.
    SET NOCOUNT ON;
    SET @Result=1;
    SET @CarIDX=0;
    -- A rental car (@CarType=3) needs a place for its expiry date, start date, rental experience and state.
    -- RC_CarInfo.RentCarExpireDate is time(7) and no other table holds them, so it is refused until that schema is
    -- approved. The server then answers "acquisition failed" and the ticket stays in the inventory.
    IF @CharacterID IS NULL OR @ItemID IS NULL OR @CarInventoryItemIDX IS NULL OR @CarID IS NULL OR @CarID<=0
       OR @CarType IS NULL OR @CarType<>2
       OR @CarLevel IS NULL OR @CarLevel NOT BETWEEN 0 AND 255
       OR @CarInventorySize IS NULL OR @CarFuelQuantity IS NULL OR @CarExp IS NULL
        RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AcceptItemCar;
    BEGIN TRY
        DECLARE @Found bit=0, @NewCar int, @Name nvarchar(50)=ISNULL(@CarName,N'');
        SELECT @Found=1 FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;

        -- The ticket is the acquisition item the racer owns. The server checks only the item row, its item id
        -- and the inventory slot (0x005FD180); @ItemIDX is not compared. Same name scope as ChkExistCarName.
        IF @Found=0
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK,HOLDLOCK)
                           WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID AND ItemID=@ItemID)
           OR (LEN(@Name)>0 AND EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID=@CharacterID AND NickName=@Name))
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;

        -- The server does not remove the ticket from its memory; it re-reads the inventory, so it must go here.
        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID AND ItemID=@ItemID;

        -- Same rows as BuyCar and AcceptGiftCashCar without any payment. StockID is kept for the rental extension check.
        INSERT dbo.RC_CarInfo (
            CharacterID,CarID,NickName,CarType,CarLevel,CarExp,CarMileage,FuelQuantity,CarInventorySize,
            LastEquipInventoryIDX,PaintID_0,PaintID_1,PaintID_2,StockID
        ) VALUES (
            @CharacterID,@CarID,@Name,@CarType,@CarLevel,@CarExp,0,@CarFuelQuantity,@CarInventorySize,
            0,@PaintID_0,@PaintID_1,@PaintID_2,@StockID
        );
        SET @NewCar=CONVERT(int,SCOPE_IDENTITY());
        INSERT dbo.RC_Enchant (CarIDX,EnchantLevel,RedRPM,MaxRPM,BtOverRPM,BtPower,TireMu,Special,StPower,Torque,CharacterID)
        VALUES (@NewCar,1,0,0,0,0,0,0,0,0,@CharacterID);

        DECLARE @EquipInventory bigint;
        INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) VALUES (@CharacterID,@NewCar,1);
        SET @EquipInventory=SCOPE_IDENTITY();
        UPDATE dbo.RC_CarInfo SET LastEquipInventoryIDX=@EquipInventory WHERE CarIDX=@NewCar;
        IF @CarInventorySize>0
            INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) VALUES (@CharacterID,@NewCar,2);

        DECLARE @InsertedItems TABLE (ID bigint PRIMARY KEY);
        INSERT dbo.RC_GetInventoryItem (
            CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
        )
        OUTPUT INSERTED.InventoryItemIDX INTO @InsertedItems (ID)
        SELECT @CharacterID,@EquipInventory,P.Slot,0,P.ItemID,ISNULL(P.Endurance,0),ISNULL(P.Endurance,0),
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

        SET @CarIDX=@NewCar;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @Result=1,@CarIDX=0;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AcceptItemCar;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetCarList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- Every owned car except rentals: purchased (1) and ticket-acquired (2) cars both belong in the garage.
    -- Rentals (3) are listed by GetRentCarList.
    SELECT CONVERT(int, CarIDX) AS CarIDX, CONVERT(smallint, CarID) AS CarID, NickName,
           CONVERT(tinyint, CarType) AS CarType, CONVERT(int, LastEquipInventoryIDX) AS LastEquipInventoryIDX,
           CONVERT(tinyint, CarLevel) AS CarLevel, CarExp, CarMileage, CONVERT(int, COALESCE(StockID, 0)) AS StockID,
           CONVERT(smalldatetime, '19000101', 112) AS LegacyDate
      FROM dbo.RC_CarInfo WHERE CharacterID = @CharacterID AND CarType <> 3
     ORDER BY CarIDX;
END;
GO
ALTER PROCEDURE dbo.GetRentCarList @CharacterID int, @CarState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- No table holds a rental's expiry date, start date, rental experience or state (RC_CarInfo.RentCarExpireDate is
    -- time(7)), and AcceptItemCar refuses to create rentals, so the list is always empty. The 14 columns keep the
    -- native row class order and types (0x00546740). Cars of other types never raise an error here.
    SELECT CAST(NULL AS int) AS CarIDX, CAST(NULL AS smallint) AS CarID, CAST(NULL AS nvarchar(50)) AS NickName,
           CAST(NULL AS tinyint) AS CarType, CAST(NULL AS int) AS Legacy04, CAST(NULL AS tinyint) AS CarLevel,
           CAST(NULL AS int) AS CarExp, CAST(NULL AS smalldatetime) AS Legacy07, CAST(NULL AS bigint) AS CarMileage,
           CAST(NULL AS int) AS Legacy09, CAST(NULL AS int) AS Legacy10, CAST(NULL AS int) AS Legacy11,
           CAST(NULL AS int) AS Legacy12, CAST(NULL AS smalldatetime) AS Legacy13
     WHERE 1 = 0;
END;
