CREATE PROCEDURE dbo.AcceptGiftItem
    @CharacterID int, @GiftIDX int,
    @_01_CarInventoryIDX int, @_01_InventoryCellNo tinyint, @_01_MaxStackCnt tinyint, @_01_Amount tinyint,
    @_01_ItemID int, @_01_Bonding tinyint, @_01_Endurance smallint, @_01_Duration smallint,
    @_01_ItemOption1 int, @_01_ItemOption2 int, @_01_ItemOption3 int,
    @_02_CarInventoryIDX int, @_02_InventoryCellNo tinyint, @_02_MaxStackCnt tinyint, @_02_Amount tinyint,
    @_02_ItemID int, @_02_Bonding tinyint, @_02_Endurance smallint, @_02_Duration smallint,
    @_02_ItemOption1 int, @_02_ItemOption2 int, @_02_ItemOption3 int,
    @_03_CarInventoryIDX int, @_03_InventoryCellNo tinyint, @_03_MaxStackCnt tinyint, @_03_Amount tinyint,
    @_03_ItemID int, @_03_Bonding tinyint, @_03_Endurance smallint, @_03_Duration smallint,
    @_03_ItemOption1 int, @_03_ItemOption2 int, @_03_ItemOption3 int,
    @_04_CarInventoryIDX int, @_04_InventoryCellNo tinyint, @_04_MaxStackCnt tinyint, @_04_Amount tinyint,
    @_04_ItemID int, @_04_Bonding tinyint, @_04_Endurance smallint, @_04_Duration smallint,
    @_04_ItemOption1 int, @_04_ItemOption2 int, @_04_ItemOption3 int,
    @_05_CarInventoryIDX int, @_05_InventoryCellNo tinyint, @_05_MaxStackCnt tinyint, @_05_Amount tinyint,
    @_05_ItemID int, @_05_Bonding tinyint, @_05_Endurance smallint, @_05_Duration smallint,
    @_05_ItemOption1 int, @_05_ItemOption2 int, @_05_ItemOption3 int,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- The native server never inspects the gift in memory, so owner, state and contents are decided here.
    -- Business failures return @Result=1 and write nothing; only unexpected errors are rethrown.
    SET @Result=1;
    IF @CharacterID IS NULL OR @GiftIDX IS NULL RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AcceptGiftItem;
    BEGIN TRY
        DECLARE @StockID int;
        SELECT @StockID=StockID FROM dbo.RC627_StockGift WITH (UPDLOCK,HOLDLOCK)
         WHERE GiftIDX=@GiftIDX AND CharacterID=@CharacterID AND GiftState IN(2,3);

        DECLARE @Slots TABLE (
            N tinyint NOT NULL PRIMARY KEY, InventoryIDX int NULL, CellNo tinyint NULL, MaxStack tinyint NULL,
            Amount tinyint NOT NULL, ItemID int NULL, Bonding tinyint NULL, Endurance smallint NULL,
            Duration smallint NULL, Option1 int NULL, Option2 int NULL, Option3 int NULL
        );
        INSERT @Slots (N,InventoryIDX,CellNo,MaxStack,Amount,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
        SELECT V.N,V.InventoryIDX,V.CellNo,V.MaxStack,V.Amount,V.ItemID,V.Bonding,V.Endurance,V.Duration,
               V.Option1,V.Option2,V.Option3
          FROM (VALUES
            (1,@_01_CarInventoryIDX,@_01_InventoryCellNo,@_01_MaxStackCnt,@_01_Amount,@_01_ItemID,@_01_Bonding,
                @_01_Endurance,@_01_Duration,@_01_ItemOption1,@_01_ItemOption2,@_01_ItemOption3),
            (2,@_02_CarInventoryIDX,@_02_InventoryCellNo,@_02_MaxStackCnt,@_02_Amount,@_02_ItemID,@_02_Bonding,
                @_02_Endurance,@_02_Duration,@_02_ItemOption1,@_02_ItemOption2,@_02_ItemOption3),
            (3,@_03_CarInventoryIDX,@_03_InventoryCellNo,@_03_MaxStackCnt,@_03_Amount,@_03_ItemID,@_03_Bonding,
                @_03_Endurance,@_03_Duration,@_03_ItemOption1,@_03_ItemOption2,@_03_ItemOption3),
            (4,@_04_CarInventoryIDX,@_04_InventoryCellNo,@_04_MaxStackCnt,@_04_Amount,@_04_ItemID,@_04_Bonding,
                @_04_Endurance,@_04_Duration,@_04_ItemOption1,@_04_ItemOption2,@_04_ItemOption3),
            (5,@_05_CarInventoryIDX,@_05_InventoryCellNo,@_05_MaxStackCnt,@_05_Amount,@_05_ItemID,@_05_Bonding,
                @_05_Endurance,@_05_Duration,@_05_ItemOption1,@_05_ItemOption2,@_05_ItemOption3)
          ) AS V(N,InventoryIDX,CellNo,MaxStack,Amount,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
         WHERE ISNULL(V.Amount,0)>0;

        -- The granted slots must be exactly the gift product's items (same ItemID and quantity, both directions).
        IF @StockID IS NULL
           OR NOT EXISTS (SELECT 1 FROM @Slots)
           OR EXISTS (SELECT 1 FROM @Slots WHERE ItemID IS NULL OR ItemID<=0 OR InventoryIDX IS NULL OR CellNo IS NULL)
           OR (SELECT COUNT(*) FROM @Slots)<>
              (SELECT COUNT(*) FROM GameDefinition.dbo.RC627_StockStageItem WHERE StockID=@StockID)
           OR EXISTS (SELECT 1 FROM @Slots AS S WHERE NOT EXISTS (
                  SELECT 1 FROM GameDefinition.dbo.RC627_StockStageItem AS I
                   WHERE I.StockID=@StockID AND I.ItemID=S.ItemID AND I.Quantity=S.Amount))
           OR EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockStageItem AS I
                       WHERE I.StockID=@StockID AND NOT EXISTS (
                  SELECT 1 FROM @Slots AS S WHERE S.ItemID=I.ItemID AND S.Amount=I.Quantity))
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;

        DECLARE @N tinyint=0, @Inventory int, @Cell tinyint, @MaxStack tinyint, @Amount tinyint, @ItemID int,
                @Bonding tinyint, @Endurance smallint, @Duration smallint, @Option1 int, @Option2 int, @Option3 int,
                @Capacity int, @CellCount int, @Now datetime=GETDATE(), @Expire datetime;
        DECLARE @Inserted TABLE (ID bigint PRIMARY KEY);
        WHILE 1=1
        BEGIN
            SELECT TOP(1) @N=N,@Inventory=InventoryIDX,@Cell=CellNo,@MaxStack=MaxStack,@Amount=Amount,@ItemID=ItemID,
                   @Bonding=Bonding,@Endurance=Endurance,@Duration=Duration,
                   @Option1=Option1,@Option2=Option2,@Option3=Option3
              FROM @Slots WHERE N>@N ORDER BY N;
            IF @@ROWCOUNT=0 BREAK;

            -- Same ownership and capacity rule as BuyItem: the garage, the warehouse or one of the racer's car inventories.
            SET @Capacity=NULL;
            SELECT @Capacity=C.InventorySize
              FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W
                ON W.CharacterID=C.CharacterID
             WHERE C.CharacterID=@CharacterID AND @Inventory IN (C.GarageIDX,W.InventoryIDX);
            IF @Capacity IS NULL
                SELECT @Capacity=CASE L.InventoryType WHEN 1 THEN 44 ELSE V.CarInventorySize END
                  FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
                    ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
                 WHERE L.CharacterID=@CharacterID AND L.InventoryItemIDX=@Inventory;

            SELECT @CellCount=COUNT(*) FROM dbo.RC_GetInventoryItem WITH (UPDLOCK,HOLDLOCK)
             WHERE CharacterID=@CharacterID AND CarInventoryIDX=@Inventory AND InventoryCellNo=@Cell;
            IF @Capacity IS NULL OR @Cell>=@Capacity
               OR @CellCount+@Amount>CASE WHEN @MaxStack>1 THEN @MaxStack ELSE 1 END
               OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID
                             AND CarInventoryIDX=@Inventory AND InventoryCellNo=@Cell AND ItemID<>@ItemID)
            BEGIN
                IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION AcceptGiftItem;
                RETURN;
            END;

            -- The native packed expiry uses day 65535 for a permanent item.
            SET @Expire=CASE WHEN @Duration>0 THEN DATEADD(day,@Duration,@Now) ELSE CONVERT(datetime,'20790606',112) END;
            SET @Endurance=ISNULL(@Endurance,0);
            -- One inventory row per unit of the stack, as BuyItem and AS_BuyCashItem store it.
            INSERT dbo.RC_GetInventoryItem (
                CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
            )
            OUTPUT INSERTED.InventoryItemIDX INTO @Inserted (ID)
            SELECT TOP(@Amount) @CharacterID,@Inventory,@Cell,0,@ItemID,@Endurance,@Endurance,
                   @Expire,ISNULL(@Option1,0),ISNULL(@Option2,0),ISNULL(@Option3,0),ISNULL(@Bonding,0)
              FROM sys.all_objects;
        END;
        UPDATE I SET ItemIDX=I.InventoryItemIDX
          FROM dbo.RC_GetInventoryItem AS I JOIN @Inserted AS S ON S.ID=I.InventoryItemIDX;

        UPDATE dbo.RC627_StockGift SET GiftState=1 WHERE GiftIDX=@GiftIDX AND GiftState IN(2,3);
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result=1;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AcceptGiftItem;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.AcceptGiftInventory
    @CharacterID int, @GiftIDX int, @ItemID int, @Duration smallint,
    @InventoryType tinyint, @InventoryType2 tinyint, @InventoryType3 tinyint, @InventoryType4 tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Expansion inventories (types 10..15; items 10945..10947 and 12023 are "warehouse 2..5, 30 cells") belong to the
    -- racer, not to a car. The server (0x00532240, called from the gift handler 0x00589F00) reloads them with
    -- GetCarInventoryList(@CharacterID, @CarIDX = the racer's GarageIDX), reads the type byte of every row and keeps
    -- the index of types 11..14 in this[703..706]; GetInventoryItem is then called with those indexes. An expansion
    -- attached to a car is never listed, the stored index stays 0 and GetInventoryItem(char,0) throws 50033.
    -- The rows are stored with CarIDX = GarageIDX and are found by character, whatever CarIDX holds.
    SET @Result=1;
    IF @CharacterID IS NULL OR @GiftIDX IS NULL OR @ItemID IS NULL RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AcceptGiftInventory;
    BEGIN TRY
        DECLARE @StockID int, @Garage bigint;
        SELECT @StockID=StockID FROM dbo.RC627_StockGift WITH (UPDLOCK,HOLDLOCK)
         WHERE GiftIDX=@GiftIDX AND CharacterID=@CharacterID AND GiftState IN(2,3);

        -- Only inventory types 11..14 are expansion inventories; anything else the server may leave unset is ignored.
        DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
        INSERT @Types (InventoryType)
        SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
         WHERE V.T BETWEEN 11 AND 14;

        -- The container key is the garage, the value the server passes as @CarIDX when it reloads the list.
        SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;

        IF @StockID IS NULL OR @Garage IS NULL OR NOT EXISTS (SELECT 1 FROM @Types)
           OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockPurchasable
                           WHERE StockID=@StockID AND StockType=301)
           OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockStageItem
                           WHERE StockID=@StockID AND ItemID=@ItemID)
           OR EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WITH (UPDLOCK,HOLDLOCK)
                       WHERE L.CharacterID=@CharacterID AND L.InventoryType IN (SELECT InventoryType FROM @Types))
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;

        -- RC_CarInventoryList has no expiry column, so @Duration cannot be kept; the expansion is stored permanently.
        INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType)
        SELECT @CharacterID,@Garage,InventoryType FROM @Types;

        UPDATE dbo.RC627_StockGift SET GiftState=1 WHERE GiftIDX=@GiftIDX AND GiftState IN(2,3);
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result=1;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AcceptGiftInventory;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.AcceptGiftPersonalShop
    @CharacterID int, @GiftIDX int, @ItemID int, @Duration smallint, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @CharacterID IS NULL OR @GiftIDX IS NULL OR @ItemID IS NULL RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AcceptGiftPersonalShop;
    BEGIN TRY
        DECLARE @StockID int, @Next int, @StageDuration smallint;
        SELECT @StockID=StockID FROM dbo.RC627_StockGift WITH (UPDLOCK,HOLDLOCK)
         WHERE GiftIDX=@GiftIDX AND CharacterID=@CharacterID AND GiftState IN(2,3);

        IF @StockID IS NOT NULL
            SELECT TOP(1) @StageDuration=I.Duration
              FROM GameDefinition.dbo.RC627_StockPurchasable AS P
              JOIN GameDefinition.dbo.RC627_StockStageItem AS I ON I.StockID=P.StockID
             WHERE P.StockID=@StockID AND P.StockType=302 AND I.ItemID=@ItemID
             ORDER BY I.Position;
        -- RC627_StockStageItem.Duration is NOT NULL, so a NULL here means the product did not match.
        IF @StockID IS NULL OR @StageDuration IS NULL
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;

        -- The server deletes the personal-shop service items it listed before this call, so the old rows stay.
        -- test1 is the service item index and is neither identity nor nullable.
        SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH (UPDLOCK,HOLDLOCK);
        INSERT GlobalAccount.dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
        VALUES (@Next,@ItemID,ISNULL(@Duration,@StageDuration),GETDATE(),@CharacterID);

        UPDATE dbo.RC627_StockGift SET GiftState=1 WHERE GiftIDX=@GiftIDX AND GiftState IN(2,3);
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result=1;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AcceptGiftPersonalShop;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.AcceptGiftCashCar
    @CharacterID int, @GiftIDX int, @CarId smallint, @CarName nvarchar(50), @CarLevel smallint, @CarExp int,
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
    SET @Result=1;
    SET @CarIDX=0;
    SET @CharacterMoney=NULL;
    IF @CharacterID IS NULL OR @GiftIDX IS NULL OR @CarId IS NULL OR @CarId<=0
       OR @CarLevel IS NULL OR @CarLevel NOT BETWEEN 0 AND 255
       OR @CarInventorySize IS NULL OR @CarFuelQuantity IS NULL OR @CarExp IS NULL
        RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AcceptGiftCashCar;
    BEGIN TRY
        DECLARE @StockID int, @Money int, @NewCar int, @Found bit=0;
        SELECT @StockID=StockID FROM dbo.RC627_StockGift WITH (UPDLOCK,HOLDLOCK)
         WHERE GiftIDX=@GiftIDX AND CharacterID=@CharacterID AND GiftState IN(2,3);
        SELECT @Money=ISNULL(CharacterMoney,0),@Found=1 FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK)
         WHERE CharacterID=@CharacterID;

        IF @StockID IS NULL OR @Found=0
           OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockStageCar WHERE StockID=@StockID AND CarID=@CarId)
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;

        -- Same rows as BuyCar without the payment: the gift was paid for by the sender.
        INSERT dbo.RC_CarInfo (
            CharacterID,CarID,NickName,CarType,CarLevel,CarExp,CarMileage,FuelQuantity,CarInventorySize,
            LastEquipInventoryIDX,PaintID_0,PaintID_1,PaintID_2
        ) VALUES (
            @CharacterID,@CarId,ISNULL(@CarName,N''),1,@CarLevel,@CarExp,0,@CarFuelQuantity,@CarInventorySize,
            0,@PaintID_0,@PaintID_1,@PaintID_2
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

        UPDATE dbo.RC627_StockGift SET GiftState=1 WHERE GiftIDX=@GiftIDX AND GiftState IN(2,3);
        SET @CharacterMoney=@Money;
        SET @CarIDX=@NewCar;
        SET @Result=0;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @Result=1,@CarIDX=0,@CharacterMoney=NULL;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AcceptGiftCashCar;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetCarInventoryList @CharacterID int, @CarIDX int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    -- The server calls this with the racer's GarageIDX (0x00532240) to find the garage (type 2), the warehouse (3) and
    -- the expansion inventories (10..15), and with a car index (0x00534590) to find that car's inventories (1, 2).
    WITH OwnedInventories AS (
        SELECT C.GarageIDX AS InventoryIDX, 2 AS InventoryType, C.InventorySize AS Capacity
          FROM dbo.RC_CharacterInfo AS C WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        SELECT W.InventoryIDX, 3, C.InventorySize
          FROM dbo.RC627_CharacterWarehouse AS W
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
         WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        -- Expansion inventories hold 30 cells (item names 10945..10947, 12023).
        SELECT L.InventoryItemIDX, L.InventoryType, 30
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID
         WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX AND L.InventoryType BETWEEN 10 AND 15
        UNION ALL
        SELECT L.InventoryItemIDX, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 44 ELSE V.CarInventorySize END
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
         WHERE V.CharacterID = @CharacterID AND V.CarIDX = @CarIDX AND L.InventoryType NOT BETWEEN 10 AND 15
    )
    SELECT CONVERT(int, O.InventoryIDX) AS InventoryIDX, CONVERT(tinyint, O.InventoryType) AS InventoryType,
           CONVERT(tinyint, O.Capacity) AS Capacity,
           CONVERT(tinyint, (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS I
                              WHERE I.CharacterID = @CharacterID AND I.CarInventoryIDX = O.InventoryIDX)) AS UsedCells
      FROM OwnedInventories AS O ORDER BY O.InventoryType, O.InventoryIDX;
END;
GO
ALTER PROCEDURE dbo.GetInventoryItem
    @CharacterID int, @CarInventoryIDX int, @InventoryType tinyint OUTPUT,
    @MaxInventorySize tinyint OUTPUT, @CurrentInventorySize tinyint OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @InventoryType = NULL;
    SELECT @InventoryType = 2, @MaxInventorySize = InventorySize
      FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID AND GarageIDX = @CarInventoryIDX;
    IF @InventoryType IS NULL
        SELECT @InventoryType = 3, @MaxInventorySize = C.InventorySize
          FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
         WHERE W.CharacterID = @CharacterID AND W.InventoryIDX = @CarInventoryIDX;
    IF @InventoryType IS NULL
        SELECT @InventoryType = L.InventoryType, @MaxInventorySize = 30
          FROM dbo.RC_CarInventoryList AS L
         WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.CharacterID = @CharacterID AND L.InventoryType BETWEEN 10 AND 15;
    IF @InventoryType IS NULL
        SELECT @InventoryType = L.InventoryType,
               @MaxInventorySize = CASE WHEN L.InventoryType = 1 THEN 44 ELSE V.CarInventorySize END
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
         WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.CharacterID = @CharacterID;
    IF @InventoryType IS NULL
        THROW 50033, 'The inventory does not belong to the selected character.', 1;

    SET @Result = 0;
    SELECT @CurrentInventorySize = COUNT(*) FROM dbo.RC_GetInventoryItem
     WHERE CharacterID = @CharacterID AND CarInventoryIDX = @CarInventoryIDX;
    SELECT InventoryItemIDX, InventoryCellNo, ItemIDX, ItemID,
           CONVERT(smallint, MaxEndurance) AS MaxEndurance, CONVERT(smallint, CurEndurance) AS CurEndurance,
           CONVERT(smalldatetime, ExpireDate) AS ExpireDate, ItemOption1, ItemOption2, ItemOption3, Bonding
      FROM dbo.RC_GetInventoryItem WHERE CharacterID = @CharacterID AND CarInventoryIDX = @CarInventoryIDX
     ORDER BY InventoryCellNo;
END;
