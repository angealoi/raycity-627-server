-- Live-run fixes 4 (written 2026-11-25), from verify-20261125\native-stage6-live.md (F1, F2, F3). Installed by
-- install-live-fixes627d.py, checks in wave3_verify_live_fixes627d.py. Details: specs-20261125\sql-live-fixes-d.md.
--
--  F1  Every racer was logged out at the first level-up (ForcedLogOut UserInfo.cpp 937). The server keeps the IDX of the
--      racer's type 10 inventory in UserInfo+24 (GetCarInventoryList(garage) result, 0x00532240 switch case 10..15 ->
--      slot type-4) and on every level change calls SetMaxInventorySize(UserInfo+24, 1, min(level,30)) (0x00534400).
--      No racer had a type 10 row, so +24 stayed 0 and the procedures refused IDX 0. Here:
--      - AddCharacter inserts the type 10 row (CarIDX = GarageIDX, like the expansion inventories);
--      - one batch at the end adds the missing row to every existing racer that has a garage;
--      - GetCarInventoryList also adds it for a racer that lacks it when the garage is listed, and reports the type 10
--        capacity as min(level,30);
--      - GetInventoryItem reports the same capacity; SetMaxInventorySize accepts the type 10..15 IDX the server sends.
--      The capacity is derived from CharacterLevel (no new column): the server sends the number it computed from the level
--      it has just stored, so the derived value and the sent value agree.
--  F2  GiftItem, SetSystemGiftItem, SetLoginEventGift (GameDB00) and GetCashItemAmount (GlobalAccount) looked products up in
--      the 580 table RC_GetStockList; 4,885 of the 7,242 KR products are not there. They now use the KR source of
--      GetStockList: GameDefinition.dbo.RC627_StockPurchasable (GetCashItemAmount: RC627_StockStageProduct, names only).
--  F3  No change: PrBuyStock 0x160001 is BuyRpItem answering @Result 1 (not enough RP); see the specification.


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

CREATE OR ALTER PROCEDURE dbo.GetCashItemAmount
    @RqDate nvarchar(20)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Day date=CASE WHEN ISDATE(@RqDate)=1 THEN CONVERT(date,@RqDate) ELSE CONVERT(date,GETDATE()) END;
    SELECT L.StockID,
           CONVERT(nvarchar(100),ISNULL((SELECT TOP(1) S.StockName FROM GameDefinition.dbo.RC627_StockStageProduct AS S WHERE S.StockID=L.StockID),N'')),
           COUNT(*), SUM(L.Price), MAX(L.Price), CONVERT(smalldatetime,@Day)
      FROM dbo.RC627_CashLog AS L WHERE CONVERT(date,L.LoggedAt)=@Day AND L.Price>0
     GROUP BY L.StockID ORDER BY L.StockID;
    RETURN 0;
END;
GO


-- @@DATABASE GameDB00
USE [GameDB00]
GO

-- GetCarInventoryList below = warehouse-fix627.sql (2026-11-25: also makes the warehouse row); keep the two texts identical.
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

CREATE OR ALTER PROCEDURE dbo.GetInventoryItem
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
        -- Type 10 (racer-level inventory) holds min(level, 30) cells; 11..15 (expansion) hold 30.
        SELECT @InventoryType = L.InventoryType,
               @MaxInventorySize = CASE WHEN L.InventoryType = 10 THEN CASE WHEN C.CharacterLevel > 30 THEN 30 WHEN C.CharacterLevel < 1 THEN 1 ELSE C.CharacterLevel END ELSE 30 END
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID
         WHERE L.InventoryItemIDX = @CarInventoryIDX AND L.CharacterID = @CharacterID AND L.InventoryType BETWEEN 10 AND 15;
    IF @InventoryType IS NULL
        SELECT @InventoryType = L.InventoryType,
               @MaxInventorySize = CASE WHEN L.InventoryType = 1 THEN 48 ELSE V.CarInventorySize END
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
GO

CREATE OR ALTER PROCEDURE dbo.SetMaxInventorySize
    @CarInventoryIDX int,
    @UpdateType int,
    @InventorySize tinyint
AS
BEGIN
    SET NOCOUNT ON;
    IF @UpdateType<>1 THROW 50651, 'The inventory update type is not supported by this call.', 1;
    -- The server (0x00534400) sends the IDX of the racer's type 10 inventory (UserInfo+24) and min(level, 30) after every
    -- level change, when the size it holds differs. The capacity of types 10..15 is not stored: GetCarInventoryList and
    -- GetInventoryItem derive it from the racer level (10) or fix it (11..15), so this call only has to find the row.
    IF EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WHERE InventoryItemIDX=@CarInventoryIDX AND InventoryType BETWEEN 10 AND 15)
        RETURN 0;
    -- Older callers passed the garage: its size is stored.
    UPDATE dbo.RC_CharacterInfo
      SET InventorySize=CASE
        WHEN EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo>=@InventorySize)
          THEN InventorySize
        ELSE @InventorySize END
      WHERE GarageIDX=@CarInventoryIDX;
    IF @@ROWCOUNT<>1 THROW 50652, 'The inventory was not found.', 1;
    RETURN 0;
END;
GO

CREATE OR ALTER PROCEDURE dbo.GiftItem @CharacterID int,@BuyCharacterID int,@GiftMessage nvarchar(255),
    @GiftValue int,@StockID int,@Price int,@CreateDate smalldatetime,@CharacterMoney int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @CharacterMoney=0,@Result=1;
    IF @CharacterID=@BuyCharacterID OR ISNULL(@Price,-1)<0 OR ISNULL(@GiftValue,0)=0 OR @CreateDate IS NULL
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockPurchasable WHERE StockID=@StockID)
       OR NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyStockGift;
    BEGIN TRY
        DECLARE @Sender nvarchar(50);
        SELECT @Sender=CharacterName,@CharacterMoney=CharacterMoney
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@BuyCharacterID;
        IF @Sender IS NOT NULL AND @CharacterMoney>=@Price
        BEGIN
            INSERT dbo.RC627_StockGift
                (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
            VALUES(@CharacterID,@BuyCharacterID,@Sender,@StockID,ISNULL(@GiftMessage,N''),@GiftValue,0,@CreateDate);
            SET @CharacterMoney-=@Price;
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@CharacterMoney WHERE CharacterID=@BuyCharacterID;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyStockGift;
        THROW;
    END CATCH;
END;
GO

CREATE OR ALTER PROCEDURE dbo.SetLoginEventGift @StockID int,@AccountID int,@CharacterID int,@EventMessage nvarchar(255)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @EventIDX int,@Now datetime=GETDATE();
    SELECT TOP(1) @EventIDX=E.LoginEventIDX
    FROM GameEvent.dbo.RC627_LoginEvent AS E
    JOIN GameEvent.dbo.RC627_LoginEventStock AS S ON S.LoginEventIDX=E.LoginEventIDX
    WHERE S.StockID=@StockID AND E.EventMessage=@EventMessage
      AND E.StartsAt<=@Now AND @Now<DATEADD(minute,1,CONVERT(datetime,E.EndsAt))
    ORDER BY E.StartsAt DESC,E.LoginEventIDX DESC;
    IF @EventIDX IS NULL OR NOT EXISTS (
        SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND AccountID=@AccountID
    ) OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockPurchasable WHERE StockID=@StockID)
        THROW 50663, 'The login gift is missing an active event, compatible stock or owning account.',1;

    -- The native list reader accepts a system gift marker for the login path, which has no gift value input.
    INSERT dbo.RC627_StockGift
        (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate,LoginEventIDX,AccountID)
    SELECT @CharacterID,0,N'',@StockID,@EventMessage,1245791051,4,@Now,@EventIDX,@AccountID
    WHERE NOT EXISTS (
        SELECT 1 FROM dbo.RC627_StockGift WITH(UPDLOCK,HOLDLOCK)
        WHERE LoginEventIDX=@EventIDX AND AccountID=@AccountID AND StockID=@StockID
    );
END;
GO

CREATE OR ALTER PROCEDURE dbo.SetSystemGiftItem @CharacterID int,@GiftMessage nvarchar(255),@StockID int,
    @GiftValue int,@GiftType tinyint,@CreateDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID)
        THROW 50660, 'The stock gift recipient does not exist.',1;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_StockPurchasable WHERE StockID=@StockID)
        THROW 50661, 'The stock gift product does not exist.',1;
    IF @CreateDate IS NULL OR ISNULL(@GiftValue,0)=0
        THROW 50662, 'The native stock gift signature and date are required.',1;
    INSERT dbo.RC627_StockGift
        (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
    VALUES(@CharacterID,0,N'',@StockID,ISNULL(@GiftMessage,N''),@GiftValue,@GiftType,@CreateDate);
END;
GO

-- One-time repair: the type 10 row of every racer that has a garage and no such row (the installer saves the target
-- list and the table before this runs). Racers with GarageIDX 0 (13 racers of the 590 import) cannot log in at all and are left.
INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
SELECT C.CharacterID, C.GarageIDX, 10
  FROM dbo.RC_CharacterInfo AS C
 WHERE C.GarageIDX > 0
   AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CharacterID = C.CharacterID AND L.InventoryType = 10)
 ORDER BY C.CharacterID;
GO
