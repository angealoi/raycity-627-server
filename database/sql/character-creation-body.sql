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
