ALTER PROCEDURE dbo.EnterGame
    @AccountID int, @CharacterID int, @CurConnServerID int,
    @ClientIPPrv nvarchar(50), @ClientIPPub nvarchar(50),
    @CharacterName nvarchar(50) OUTPUT, @GarageIDX int OUTPUT, @GuildIDX int OUTPUT,
    @LastUseCarIDX int OUTPUT, @RelaxTime int OUTPUT, @GameTipLevel tinyint OUTPUT,
    @LastTutorialID tinyint OUTPUT, @InventoryErrorState tinyint OUTPUT, @ConnLogKey bigint OUTPUT
AS
BEGIN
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
ALTER PROCEDURE dbo.GetCarList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(int, CarIDX) AS CarIDX, CONVERT(smallint, CarID) AS CarID, NickName,
           CONVERT(tinyint, CarType) AS CarType, CONVERT(int, LastEquipInventoryIDX) AS LastEquipInventoryIDX,
           CONVERT(tinyint, CarLevel) AS CarLevel, CarExp, CarMileage, CONVERT(int, COALESCE(StockID, 0)) AS StockID,
           CONVERT(smalldatetime, '19000101', 112) AS LegacyDate
      FROM dbo.RC_CarInfo WHERE CharacterID = @CharacterID AND CarType = 1
     ORDER BY CarIDX;
END;
GO
ALTER PROCEDURE dbo.GetRentCarList @CharacterID int, @CarState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    IF EXISTS (SELECT 1 FROM dbo.RC_CarInfo WHERE CharacterID = @CharacterID AND (CarType <> 1 OR RentCarExpireDate IS NOT NULL))
        THROW 50032, 'The restored database lacks a compatible dated rental record.', 1;

    -- The restored backup has no rental entries. Keep the result metadata for an empty list.
    SELECT CAST(NULL AS int) AS CarIDX, CAST(NULL AS smallint) AS CarID, CAST(NULL AS nvarchar(50)) AS NickName,
           CAST(NULL AS tinyint) AS CarType, CAST(NULL AS int) AS Legacy04, CAST(NULL AS tinyint) AS CarLevel,
           CAST(NULL AS int) AS CarExp, CAST(NULL AS smalldatetime) AS Legacy07, CAST(NULL AS bigint) AS CarMileage,
           CAST(NULL AS int) AS Legacy09, CAST(NULL AS int) AS Legacy10, CAST(NULL AS int) AS Legacy11,
           CAST(NULL AS int) AS Legacy12, CAST(NULL AS smalldatetime) AS Legacy13
     WHERE 1 = 0;
END;
GO
ALTER PROCEDURE dbo.GetCarInventoryList @CharacterID int, @CarIDX int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    WITH OwnedInventories AS (
        SELECT C.GarageIDX AS InventoryIDX, 2 AS InventoryType, C.InventorySize AS Capacity
          FROM dbo.RC_CharacterInfo AS C WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        SELECT W.InventoryIDX, 3, C.InventorySize
          FROM dbo.RC627_CharacterWarehouse AS W
          JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
         WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @CarIDX
        UNION ALL
        SELECT L.InventoryItemIDX, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 44 ELSE V.CarInventorySize END
          FROM dbo.RC_CarInventoryList AS L
          JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
         WHERE V.CharacterID = @CharacterID AND V.CarIDX = @CarIDX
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
