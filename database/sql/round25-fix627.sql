-- Round 25 defences (2026-11-26; spec specs-20261125/round25-defects.md sections 1, 2 and 4).  Installer: install-round25-fix627.py.
-- Re-runnable: the function and every procedure are CREATE OR ALTER; every data batch only touches rows that still need it.  The installer backs up first
-- (old definitions, every row it changes, undo.sql), runs everything in ONE transaction, self-tests inside a rolled-back savepoint, then commits.
--
--   1  GetInventoryItem         rows whose ItemID has no RC_GetItemList definition are neither counted nor sent (the 580 GS drops the whole inventory and
--                               logs the racer out, 1836).  Same text as the one now in inventory-range-fix627.sql (that file was synced).
--   2  RC627_DefinedPaintID     helper: the paint id when it is a defined type 101 item, else 0
--      AddCharacter (GlobalAccount), BuyCar (and so GS_/ME_/NW_/NY_/AS_BuyCashCar), AcceptItemCar, AcceptGiftCashCar:
--                               trunk size 0/NULL/>3 -> 3, fuel <= 0/NULL -> 100, undefined paint -> 0, parts without a definition are not inserted,
--                               the trunk (type 2) row is always made.
--   3  GetCarInventoryList      lazily makes the type 2 (trunk) row of a car that has none (13,871 migrated cars), so BuyDealItem finds a trunk.
--   4  data (after the @@DATA marker): undefined item rows in equipped cells 24..26 deleted (12 rows); undefined PaintID_x -> 0; trunk size 0 -> 3 and the
--      garbage 7 of car 36410 -> 3; fuel <= 0 -> 100; LastEquipInventoryIDX = 0 backfilled with the car's equipped inventory (made when missing).
--   5  VIP cards: cash shop category 412 gets two products (27701 gold card 20071, 27702 premium card 20072).  ARBITRARY: price 3000 / 6000 cash, 30 days.
-- This file supersedes the BuyCar / AcceptItemCar / AcceptGiftCashCar / AddCharacter texts of purchase627-rain.sql, car-acquire627.sql, car-ext-rent627.sql,
-- gift-accept627.sql, contract-fixes627b.sql, live-fixes627d.sql and the GetCarInventoryList text of warehouse-fix627.sql (it keeps everything that one does):
-- do not re-run those after it.  Needs RC627_InventoryCapacity (inventory-range-fix627.sql) installed first.

-- @@DATABASE GameDB00
USE [GameDB00]
GO

CREATE OR ALTER FUNCTION dbo.RC627_DefinedPaintID (@ItemID bigint)
RETURNS int
AS
BEGIN
    RETURN CASE WHEN @ItemID IS NOT NULL AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID AND type = 101)
                THEN CONVERT(int, @ItemID) ELSE 0 END;
END;
GO

CREATE OR ALTER PROCEDURE dbo.GetInventoryItem
    @CharacterID int, @CarInventoryIDX int, @InventoryType tinyint OUTPUT,
    @MaxInventorySize tinyint OUTPUT, @CurrentInventorySize tinyint OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Type int, @Cap int, @Count int;
    SELECT @Type = InventoryType, @Cap = Capacity FROM dbo.RC627_InventoryCapacity(@CharacterID, @CarInventoryIDX);
    IF @Type IS NULL
        THROW 50033, 'The inventory does not belong to the selected character.', 1;
    SET @InventoryType = @Type;
    SET @MaxInventorySize = @Cap;
    SET @Result = 0;
    -- CELL RANGE: rows in a cell >= @MaxInventorySize stay in the table but are neither counted nor sent (same as GetTrunkItem).
    -- UNDEFINED ITEM (round 25, round25-defects.md 1.4 SQL B): the 580 GameServer looks up the definition of every row it loads (GS 0x00530F80, call 0x005314D9)
    -- and, when one is missing, discards the WHOLE inventory and logs the racer out (ClientTcpCommunicator.cpp 1836).  A row whose ItemID is not in
    -- GameDefinition.dbo.RC_GetItemList (the table the GameServer reads at start) stays in the table but is neither counted nor sent.
    SELECT @Count = COUNT(*) FROM dbo.RC_GetInventoryItem AS G
     WHERE G.CharacterID = @CharacterID AND G.CarInventoryIDX = @CarInventoryIDX AND G.InventoryCellNo < @Cap
       AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID);
    SET @CurrentInventorySize = CASE WHEN @Count > 255 THEN 255 ELSE @Count END;
    SELECT G.InventoryItemIDX, G.InventoryCellNo, G.ItemIDX, G.ItemID,
           CONVERT(smallint, G.MaxEndurance) AS MaxEndurance, CONVERT(smallint, G.CurEndurance) AS CurEndurance,
           CONVERT(smalldatetime, G.ExpireDate) AS ExpireDate, G.ItemOption1, G.ItemOption2, G.ItemOption3, G.Bonding
      FROM dbo.RC_GetInventoryItem AS G
     WHERE G.CharacterID = @CharacterID AND G.CarInventoryIDX = @CarInventoryIDX AND G.InventoryCellNo < @Cap
       AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID)
     ORDER BY G.InventoryCellNo;
END;
GO

CREATE OR ALTER PROCEDURE dbo.GetCarInventoryList @CharacterID int, @CarIDX int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    -- The server calls this with the racer's GarageIDX (0x00532240) to find the garage (type 2), the warehouse (3) and
    -- the level / expansion inventories (10..15), and with a car index (0x00534590) to find that car's inventories (1, 2).
    -- UserInfo+24 takes the IDX of the type 10 row; without it the level-up calls SetMaxInventorySize(0, ...) and the
    -- server logs the racer out (UserInfo.cpp 937). A racer that has no type 10 row yet (created by another path) gets
    -- it here, the first time the garage is listed.
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WHERE CharacterID = @CharacterID AND InventoryType = 10)
       AND EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID AND GarageIDX = @CarIDX AND GarageIDX > 0)
        INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
        SELECT @CharacterID, @CarIDX, 10
         WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK, HOLDLOCK)
                            WHERE CharacterID = @CharacterID AND InventoryType = 10);

    -- The warehouse (type 3) is a row of RC627_CharacterWarehouse.  The server refuses the racer (ForcedLogOut
    -- ClientTcpCommunicator.cpp 2660) when the list has no type 3 row, so a racer created by another path gets the row here,
    -- the first time the garage is listed, with a number from the sequence that AddCharacter uses.  Only for the racer's own
    -- garage; the PRIMARY KEY (CharacterID) and UNIQUE (InventoryIDX) of the table back the NOT EXISTS under UPDLOCK, HOLDLOCK.
    -- A number the race loses is simply not used.
    IF EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID = @CharacterID AND GarageIDX = @CarIDX AND GarageIDX > 0)
       AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WHERE CharacterID = @CharacterID)
    BEGIN
        DECLARE @WarehouseIDX int;
        EXEC @WarehouseIDX = GlobalAccount.dbo.SEQ_NEXTVAL @SEQ_NAME = N'SEQ_INVENTORY_ID';
        INSERT dbo.RC627_CharacterWarehouse (CharacterID, InventoryIDX)
        SELECT @CharacterID, @WarehouseIDX
         WHERE @WarehouseIDX > 0 AND @WarehouseIDX <> @CarIDX
           AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @CharacterID);
    END;

    -- ROUND 25 (round25-defects.md 2.3).  The trunk (type 2) of a car.  13,871 of the 13,889 cars (every migrated one) have no type 2 row; the
    -- GameServer takes the trunk inventory number from this list (GS 0x00534590, session slot 18, 0 when missing), and BuyDealItem needs the number of the
    -- car's type 2 inventory, so every trade-goods purchase was refused.  Same pattern as the type 10 and warehouse rows above: the first time the car is
    -- listed (called with a car index, never with the garage number) the row is made.  ARBITRARY: a car with trunk size 0 gets 3 first.
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WHERE CharacterID = @CharacterID AND CarIDX = @CarIDX AND InventoryType = 2)
       AND EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID = @CharacterID AND CarIDX = @CarIDX)
    BEGIN
        UPDATE dbo.RC_CarInfo SET CarInventorySize = 3 WHERE CharacterID = @CharacterID AND CarIDX = @CarIDX AND CarInventorySize <= 0;
        INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
        SELECT @CharacterID, @CarIDX, 2
         WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK, HOLDLOCK)
                            WHERE CharacterID = @CharacterID AND CarIDX = @CarIDX AND InventoryType = 2);
    END;

    WITH OwnedInventories AS (
        SELECT C.GarageIDX AS InventoryIDX, 2 AS InventoryType, C.InventorySize AS Capacity
          FROM dbo.RC_CharacterInfo AS C WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        SELECT W.InventoryIDX, 3, C.InventorySize
          FROM dbo.RC627_CharacterWarehouse AS W
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
         WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        -- Type 10 holds min(racer level, 30) cells (the server computes that number and sends it to SetMaxInventorySize,
        -- 0x00534400); the expansion inventories 11..15 (item names 10945..10947, 12023) hold 30.
        SELECT L.InventoryItemIDX, L.InventoryType,
               CASE WHEN L.InventoryType = 10 THEN CASE WHEN C.CharacterLevel > 30 THEN 30 WHEN C.CharacterLevel < 1 THEN 1 ELSE C.CharacterLevel END ELSE 30 END
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID
         WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX AND L.InventoryType BETWEEN 10 AND 15
        UNION ALL
        SELECT L.InventoryItemIDX, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 48 ELSE V.CarInventorySize END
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

CREATE OR ALTER PROCEDURE dbo.BuyCar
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
    -- ROUND 25 (round25-defects.md 1.4 and 2.3).  The 627 UI sends trunk 3 / fuel 100 / paint 3610, but a damaged or injected request may not.
    -- ARBITRARY rules: trunk size 0, NULL or above 3 -> 3 (the KR default is 3 for every car; only the quest reward grows it, later);
    -- fuel <= 0 or NULL -> 100; a paint id that is not a defined paint item (RC_GetItemList type 101) -> 0, i.e. no paint row.
    IF ISNULL(@CarInventorySize, 0) = 0 OR @CarInventorySize > 3 SET @CarInventorySize = 3;
    IF @CarFuelQuantity IS NULL OR @CarFuelQuantity <= 0 SET @CarFuelQuantity = 100;
    SELECT @PaintID_0 = dbo.RC627_DefinedPaintID(@PaintID_0), @PaintID_1 = dbo.RC627_DefinedPaintID(@PaintID_1), @PaintID_2 = dbo.RC627_DefinedPaintID(@PaintID_2);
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
        -- ROUND 25: always a trunk (type 2); the size is never 0 here.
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
          ) AS P(Slot,ItemID,Endurance) WHERE P.ItemID>0 AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id=P.ItemID);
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
GO

CREATE OR ALTER PROCEDURE dbo.AcceptItemCar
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
    -- ROUND 25 (round25-defects.md 1.4 and 2.3).  The 627 UI sends trunk 3 / fuel 100 / paint 3610, but a damaged or injected request may not.
    -- ARBITRARY rules: trunk size 0, NULL or above 3 -> 3 (the KR default is 3 for every car; only the quest reward grows it, later);
    -- fuel <= 0 or NULL -> 100; a paint id that is not a defined paint item (RC_GetItemList type 101) -> 0, i.e. no paint row.
    IF ISNULL(@CarInventorySize, 0) = 0 OR @CarInventorySize > 3 SET @CarInventorySize = 3;
    IF @CarFuelQuantity IS NULL OR @CarFuelQuantity <= 0 SET @CarFuelQuantity = 100;
    SELECT @PaintID_0 = dbo.RC627_DefinedPaintID(@PaintID_0), @PaintID_1 = dbo.RC627_DefinedPaintID(@PaintID_1), @PaintID_2 = dbo.RC627_DefinedPaintID(@PaintID_2);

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
        -- ROUND 25: always a trunk (type 2); the size is never 0 here.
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
          ) AS P(Slot,ItemID,Endurance) WHERE P.ItemID>0 AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id=P.ItemID);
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

CREATE OR ALTER PROCEDURE dbo.AcceptGiftCashCar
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
    -- ROUND 25 (round25-defects.md 1.4 and 2.3).  The 627 UI sends trunk 3 / fuel 100 / paint 3610, but a damaged or injected request may not.
    -- ARBITRARY rules: trunk size 0, NULL or above 3 -> 3 (the KR default is 3 for every car; only the quest reward grows it, later);
    -- fuel <= 0 or NULL -> 100; a paint id that is not a defined paint item (RC_GetItemList type 101) -> 0, i.e. no paint row.
    IF ISNULL(@CarInventorySize, 0) = 0 OR @CarInventorySize > 3 SET @CarInventorySize = 3;
    IF @CarFuelQuantity IS NULL OR @CarFuelQuantity <= 0 SET @CarFuelQuantity = 100;
    SELECT @PaintID_0 = dbo.RC627_DefinedPaintID(@PaintID_0), @PaintID_1 = dbo.RC627_DefinedPaintID(@PaintID_1), @PaintID_2 = dbo.RC627_DefinedPaintID(@PaintID_2);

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
        -- ROUND 25: always a trunk (type 2); the size is never 0 here.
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
          ) AS P(Slot,ItemID,Endurance) WHERE P.ItemID>0 AND EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id=P.ItemID);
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

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO

CREATE OR ALTER PROCEDURE dbo.AddCharacter(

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
    -- ROUND 25 (round25-defects.md 1.4 and 2.3).  The 627 UI sends trunk 3 / fuel 100 / paint 3610, but a damaged or injected request may not.
    -- ARBITRARY rules: trunk size 0, NULL or above 3 -> 3 (the KR default is 3 for every car; only the quest reward grows it, later);
    -- fuel <= 0 or NULL -> 100; a paint id that is not a defined paint item (RC_GetItemList type 101) -> 0, i.e. no paint row.
    IF ISNULL(@CarInventorySize, 0) = 0 OR @CarInventorySize > 3 SET @CarInventorySize = 3;
    IF @CarFuelQuantity IS NULL OR @CarFuelQuantity <= 0 SET @CarFuelQuantity = 100;
    SELECT @PaintID_0 = GameDB00.dbo.RC627_DefinedPaintID(@PaintID_0), @PaintID_1 = GameDB00.dbo.RC627_DefinedPaintID(@PaintID_1), @PaintID_2 = GameDB00.dbo.RC627_DefinedPaintID(@PaintID_2);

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

    -- Type 10 is the racer-level inventory (capacity min(level,30)); the server keeps its IDX in UserInfo+24 and calls
    -- SetMaxInventorySize / GetInventoryItem with it on every level-up. Like the expansion inventories it hangs off the garage.
    INSERT INTO GameDB00.dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
        VALUES (@NewCharacterID, @GarageIDX, 10);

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

-- @@DATA  (everything below changes rows; each batch is a no-op the second time)
USE [GameDB00]
GO
-- D1  rows of an equipped inventory (type 1), cells 24..26 (paint), whose ItemID has no definition: 12 rows on 2026-11-26 (cars 36407, 36409, 36410, 36416).
DELETE G
  FROM dbo.RC_GetInventoryItem AS G
 WHERE G.InventoryCellNo BETWEEN 24 AND 26
   AND EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 1)
   AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList AS D WHERE D.id = G.ItemID);
GO
-- D2  a car's PaintID_x that is not a defined paint item -> 0 (NULL stays NULL): 12 cars (the four above and 36487..36494).
UPDATE C
   SET PaintID_0 = CASE WHEN C.PaintID_0 IS NULL THEN NULL ELSE dbo.RC627_DefinedPaintID(C.PaintID_0) END,
       PaintID_1 = CASE WHEN C.PaintID_1 IS NULL THEN NULL ELSE dbo.RC627_DefinedPaintID(C.PaintID_1) END,
       PaintID_2 = CASE WHEN C.PaintID_2 IS NULL THEN NULL ELSE dbo.RC627_DefinedPaintID(C.PaintID_2) END
  FROM dbo.RC_CarInfo AS C
 WHERE (C.PaintID_0 <> 0 AND dbo.RC627_DefinedPaintID(C.PaintID_0) = 0)
    OR (C.PaintID_1 <> 0 AND dbo.RC627_DefinedPaintID(C.PaintID_1) = 0)
    OR (C.PaintID_2 <> 0 AND dbo.RC627_DefinedPaintID(C.PaintID_2) = 0);
GO
-- D3  trunk size 0 -> 3 (cars 36417, 36420) and the garbage 7 of car 36410 (a test PqBuyCar with a short body) -> 3; fuel <= 0 -> 100 (car 36417).
UPDATE dbo.RC_CarInfo SET CarInventorySize = 3 WHERE CarInventorySize <= 0 OR (CarIDX = 36410 AND CarInventorySize = 7);
GO
UPDATE dbo.RC_CarInfo SET FuelQuantity = 100 WHERE FuelQuantity <= 0;
GO
-- D4  LastEquipInventoryIDX = 0 (10 migrated cars): the car's equipped inventory (type 1) is made when missing, then entered (the way s16legfix.sql did it).
INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
SELECT C.CharacterID, C.CarIDX, 1
  FROM dbo.RC_CarInfo AS C
 WHERE C.LastEquipInventoryIDX = 0 AND C.CharacterID IS NOT NULL
   AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WITH (UPDLOCK, HOLDLOCK) WHERE L.CarIDX = C.CarIDX AND L.InventoryType = 1);
GO
UPDATE C
   SET LastEquipInventoryIDX = (SELECT MIN(L.InventoryItemIDX) FROM dbo.RC_CarInventoryList AS L
                                 WHERE L.CarIDX = C.CarIDX AND L.CharacterID = C.CharacterID AND L.InventoryType = 1)
  FROM dbo.RC_CarInfo AS C
 WHERE C.LastEquipInventoryIDX = 0
   AND EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CarIDX = C.CarIDX AND L.CharacterID = C.CharacterID AND L.InventoryType = 1);
GO
-- D5  VIP card products.  ARBITRARY (the KR data has none): category 412, cash (MoneyType 2), 3000 / 6000, one card each for 30 days, always on sale.
USE [GameDefinition]
GO
INSERT dbo.RC627_StockStageProduct
    (StockID, StockType, StockName, Description, ReleaseType, ReleaseBegin, ReleaseEnd, MoneyType, BasePrice, DiscountPrice,
     ResolvedStockParam, ShopCode, ReleaseFlag, StockParam, QuestID, Label1, Label2, Label3)
SELECT V.StockID, 412, V.StockName, V.Description, 0, '19000101', '20790606 23:59', 2, V.BasePrice, 0, V.Param, 0, 1, V.Param, 0, N'', N'', N''
  FROM (VALUES
        (27701, N'[VIP]골드카드(30일)', N'VIP 골드카드입니다. 사용하면 VIP 혜택을 받을 수 있습니다.', 3000, 627701),
        (27702, N'[VIP]프리미엄카드(30일)', N'VIP 프리미엄카드입니다. 사용하면 VIP 혜택을 받을 수 있습니다.', 6000, 627702)
       ) AS V(StockID, StockName, Description, BasePrice, Param)
 WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_StockStageProduct AS P WHERE P.StockID = V.StockID);
GO
INSERT dbo.RC627_StockStageItem (StockID, Position, ItemID, Quantity, Duration, HasDefinition)
SELECT V.StockID, 0, V.ItemID, 1, 30, 1
  FROM (VALUES (27701, 20071), (27702, 20072)) AS V(StockID, ItemID)
 WHERE EXISTS (SELECT 1 FROM dbo.RC627_StockStageProduct AS P WHERE P.StockID = V.StockID)
   AND NOT EXISTS (SELECT 1 FROM dbo.RC627_StockStageItem AS I WHERE I.StockID = V.StockID AND I.Position = 0);
GO
