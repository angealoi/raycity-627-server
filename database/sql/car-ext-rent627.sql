IF OBJECT_ID(N'dbo.RC627_CarExt',N'U') IS NULL
    CREATE TABLE dbo.RC627_CarExt (
        CarIDX bigint NOT NULL CONSTRAINT PK_RC627_CarExt PRIMARY KEY,           -- RC_CarInfo.CarIDX
        CharacterID int NOT NULL,
        CarExtState tinyint NOT NULL CONSTRAINT DF_RC627_CarExt_State DEFAULT 0,  -- bits 1/2/4 = exterior cells 36/37/38
        RentStartDate smalldatetime NULL,
        RentCarExpireDate smalldatetime NULL,
        RentCarExp int NOT NULL CONSTRAINT DF_RC627_CarExt_Exp DEFAULT 0,
        RentState tinyint NOT NULL CONSTRAINT DF_RC627_CarExt_RentState DEFAULT 0 -- 1 valid, 0 expired
    );
GO
ALTER PROCEDURE dbo.AcceptItemCar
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
    -- @CarType 2 is an ordinary acquired car; @CarType 3 is a rental whose expiry date (@CarExpireDate, computed by the
    -- server) is kept in RC627_CarExt together with the start date, the rental experience and the state.
    SET NOCOUNT ON;
    SET @Result=1;
    SET @CarIDX=0;
    IF @CharacterID IS NULL OR @ItemID IS NULL OR @CarInventoryItemIDX IS NULL OR @CarID IS NULL OR @CarID<=0
       OR @CarType IS NULL OR @CarType NOT IN (2,3)
       OR (@CarType=3 AND (@CarExpireDate IS NULL OR @CarExpireDate<=GETDATE()))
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
        IF @CarType=3
            INSERT dbo.RC627_CarExt (CarIDX,CharacterID,CarExtState,RentStartDate,RentCarExpireDate,RentCarExp,RentState)
            VALUES (@NewCar,@CharacterID,0,CONVERT(smalldatetime,GETDATE()),@CarExpireDate,0,1);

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
CREATE PROCEDURE dbo.SetCarExtState
    @CarIDX int, @CharacterID int, @CarInventoryItemIDX bigint, @ItemIDX bigint, @ItemID int,
    @CarOLDExtState tinyint, @CarExtState tinyint
AS
BEGIN
    -- PqOpenExteriorCell (GameServer 0x005AB7A0). The server sees only whether the call raised an error (it answers
    -- the client 4 on an error), so every refusal is a THROW. @CarExtState is the new bit (1/2/4 for cells 36/37/38)
    -- ORed with the state the server holds. The stored state is the source of truth and the bits are ORed into it,
    -- so a stale @CarOLDExtState does not fail the call. The cell item is consumed here: the server removes it only
    -- from its own memory.
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetCarExtState;
    BEGIN TRY
        IF @CarIDX IS NULL OR @CharacterID IS NULL OR @CarInventoryItemIDX IS NULL OR @ItemID IS NULL
           OR @CarExtState IS NULL OR (@CarExtState & ~7)<>0
            THROW 50810,'SetCarExtState: invalid arguments.',1;
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInfo WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID)
            THROW 50811,'SetCarExtState: the racer does not own the car.',1;
        DECLARE @Stored int;
        SELECT @Stored=CarExtState FROM dbo.RC627_CarExt WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX;
        SET @Stored=ISNULL(@Stored,0);
        IF (@CarExtState & ~@Stored)=0
            THROW 50812,'SetCarExtState: the cell is already open.',1;
        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID AND ItemID=@ItemID;
        IF @@ROWCOUNT<>1
            THROW 50813,'SetCarExtState: the cell item is not the racer''s.',1;
        UPDATE dbo.RC627_CarExt SET CarExtState=@Stored|@CarExtState WHERE CarIDX=@CarIDX;
        IF @@ROWCOUNT=0
            INSERT dbo.RC627_CarExt (CarIDX,CharacterID,CarExtState) VALUES (@CarIDX,@CharacterID,@CarExtState);
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetCarExtState;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetRentCarExpireDate
    @CharacterID int, @CarIDX int, @RentCarExpireDate smalldatetime, @ItemIDX bigint, @CarInventoryItemIDX bigint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Rental extension (PqAcquireCar, GameServer 0x00608F30). @RentCarExpireDate is the new absolute expiry computed
    -- by the server. The extension item is consumed here. @Result: 0 extended, 1 refused (not the racer's rental,
    -- item missing, no date) or failed; the server answers the client 6 for any non-zero value.
    SET NOCOUNT ON;
    SET @Result=1;
    IF @CharacterID IS NULL OR @CarIDX IS NULL OR @RentCarExpireDate IS NULL OR @CarInventoryItemIDX IS NULL RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetRentCarExpireDate;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM dbo.RC_CarInfo WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID AND CarType=3)
           AND EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK,HOLDLOCK)
                        WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID)
        BEGIN
            DELETE dbo.RC_GetInventoryItem WHERE InventoryItemIDX=@CarInventoryItemIDX AND CharacterID=@CharacterID;
            UPDATE dbo.RC627_CarExt SET RentCarExpireDate=@RentCarExpireDate, RentState=1 WHERE CarIDX=@CarIDX;
            IF @@ROWCOUNT=0
                INSERT dbo.RC627_CarExt (CarIDX,CharacterID,CarExtState,RentStartDate,RentCarExpireDate,RentCarExp,RentState)
                VALUES (@CarIDX,@CharacterID,0,CONVERT(smalldatetime,GETDATE()),@RentCarExpireDate,0,1);
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @Result=1;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetRentCarExpireDate;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetRentCarLevelInfo
    @CarIDX int, @CharacterID int, @RentCarLevel smallint, @RentCarExp int, @RetCarExp int OUTPUT
AS
BEGIN
    -- Rental experience (GameServer 0x00534E20). @RentCarExp is the experience gained now (an increment); the
    -- accumulated rental experience is returned in @RetCarExp. A rental never levels up, so RC_CarInfo.CarLevel and
    -- CarExp are left alone and @RentCarLevel is not used. The server only learns of a problem through an error.
    SET NOCOUNT ON;
    SET @RetCarExp=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetRentCarLevelInfo;
    BEGIN TRY
        IF @CarIDX IS NULL OR @CharacterID IS NULL
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_CarInfo WITH (UPDLOCK,HOLDLOCK)
                           WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID AND CarType=3)
            THROW 50820,'SetRentCarLevelInfo: the racer does not own that rental car.',1;
        DECLARE @Total bigint;
        SELECT @Total=RentCarExp FROM dbo.RC627_CarExt WITH (UPDLOCK,HOLDLOCK) WHERE CarIDX=@CarIDX;
        IF @Total IS NULL
            INSERT dbo.RC627_CarExt (CarIDX,CharacterID,RentCarExp,RentState) VALUES (@CarIDX,@CharacterID,0,0);
        SET @Total=ISNULL(@Total,0)+ISNULL(@RentCarExp,0);
        SET @Total=CASE WHEN @Total<0 THEN 0 WHEN @Total>2147483647 THEN 2147483647 ELSE @Total END;
        UPDATE dbo.RC627_CarExt SET RentCarExp=CONVERT(int,@Total) WHERE CarIDX=@CarIDX;
        SET @RetCarExp=CONVERT(int,@Total);
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SET @RetCarExp=0;
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetRentCarLevelInfo;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetCarExtState @CarIDX int, @CarExtState tinyint OUTPUT
AS
BEGIN
    -- The stored exterior cell state (0 for a car that never opened a cell). The server re-reads it after every
    -- SetCarExtState and overwrites its own value with it.
    SET NOCOUNT ON;
    SET @CarExtState=0;
    SELECT @CarExtState=CarExtState FROM dbo.RC627_CarExt WHERE CarIDX=@CarIDX;
END;
GO
ALTER PROCEDURE dbo.GetRentCarInfo
    @CarIDX int, @CarID smallint OUTPUT, @CarName nvarchar(40) OUTPUT, @CarType tinyint OUTPUT,
    @LastEquipInventoryIDX int OUTPUT, @CarLevel smallint OUTPUT, @RentCarExp int OUTPUT,
    @RentCarExpireDate smalldatetime OUTPUT, @CarMileage bigint OUTPUT, @FuelQuantity real OUTPUT,
    @PaintID_0 int OUTPUT, @PaintID_1 int OUTPUT, @PaintID_2 int OUTPUT, @StockID int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Vehicle object of a rental (GameServer 0x0052FBF0). The server reads the outputs of an executed call and
    -- ignores @Result, so an unknown car raises an error instead. A rental without a stored expiry reads as expired
    -- (1900-01-01).
    SET NOCOUNT ON;
    SELECT @CarID=0,@CarName=N'',@CarType=0,@LastEquipInventoryIDX=0,@CarLevel=0,@RentCarExp=0,
           @RentCarExpireDate=CONVERT(smalldatetime,'19000101',112),@CarMileage=0,@FuelQuantity=0,
           @PaintID_0=0,@PaintID_1=0,@PaintID_2=0,@StockID=0,@Result=1;
    SELECT @CarID=CONVERT(smallint,V.CarID), @CarName=V.NickName, @CarType=CONVERT(tinyint,V.CarType),
           @LastEquipInventoryIDX=CONVERT(int,V.LastEquipInventoryIDX), @CarLevel=CONVERT(smallint,V.CarLevel),
           @RentCarExp=ISNULL(R.RentCarExp,0),
           @RentCarExpireDate=ISNULL(R.RentCarExpireDate,CONVERT(smalldatetime,'19000101',112)),
           @CarMileage=V.CarMileage, @FuelQuantity=CONVERT(real,V.FuelQuantity),
           @PaintID_0=CONVERT(int,ISNULL(V.PaintID_0,0)), @PaintID_1=CONVERT(int,ISNULL(V.PaintID_1,0)),
           @PaintID_2=CONVERT(int,ISNULL(V.PaintID_2,0)), @StockID=CONVERT(int,ISNULL(V.StockID,0))
      FROM dbo.RC_CarInfo AS V LEFT JOIN dbo.RC627_CarExt AS R ON R.CarIDX=V.CarIDX
     WHERE V.CarIDX=@CarIDX;
    IF @@ROWCOUNT=0
        THROW 50830,'GetRentCarInfo: the car does not exist.',1;
    SET @Result=0;
END;
GO
ALTER PROCEDURE dbo.GetRentCarList @CharacterID int, @CarState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    -- Rentals of the racer. @CarState=1 lists the valid ones (state 1 and not yet expired), 0 the others. The 14
    -- columns keep the native row class order and types (0x00546740); the server reads column 7 as the expiry
    -- date and column 13 as the start date. A car of another type, or a rental without a stored expiry, is never listed.
    SELECT CONVERT(int,V.CarIDX) AS CarIDX, CONVERT(smallint,V.CarID) AS CarID, V.NickName AS NickName,
           CONVERT(tinyint,V.CarType) AS CarType, CONVERT(int,V.LastEquipInventoryIDX) AS LastEquipInventoryIDX,
           CONVERT(tinyint,CASE WHEN V.CarLevel BETWEEN 0 AND 255 THEN V.CarLevel ELSE 0 END) AS CarLevel,
           CONVERT(int,R.RentCarExp) AS RentCarExp, CONVERT(smalldatetime,R.RentCarExpireDate) AS RentCarExpireDate,
           CONVERT(bigint,V.CarMileage) AS CarMileage, CONVERT(int,ISNULL(V.PaintID_0,0)) AS PaintID_0,
           CONVERT(int,ISNULL(V.PaintID_1,0)) AS PaintID_1, CONVERT(int,ISNULL(V.PaintID_2,0)) AS PaintID_2,
           CONVERT(int,ISNULL(V.StockID,0)) AS StockID,
           CONVERT(smalldatetime,ISNULL(R.RentStartDate,CONVERT(smalldatetime,'19000101',112))) AS RentStartDate
      FROM dbo.RC_CarInfo AS V
      JOIN dbo.RC627_CarExt AS R ON R.CarIDX=V.CarIDX
     WHERE V.CharacterID=@CharacterID AND V.CarType=3 AND R.RentCarExpireDate IS NOT NULL
       AND (CASE WHEN R.RentState=1 AND R.RentCarExpireDate>GETDATE() THEN 1 ELSE 0 END)=(CASE WHEN @CarState=1 THEN 1 ELSE 0 END)
     ORDER BY V.CarIDX;
END;
