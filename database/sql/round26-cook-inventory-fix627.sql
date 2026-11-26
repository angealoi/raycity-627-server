-- Round 26 N4: the item conversion / cooking window always opens as "finished / take" (specs-20261125/round26-item-cook-window.md).  Installer: install-round26-cook-inventory-fix627.py
-- Cause: inventory type 3 is the RESULT container of conversion and cooking (the client binds it to GeItemCookDlg, which shows state 2 whenever it holds any item),
-- but the work DB used it as a 30-cell warehouse and two test racers (12585, 12579) have 81 rows in it.
--   S1  dbo.RC627_InventoryCapacity   type 3 -> 3 cells (ARBITRARY: the client has 3 result cells, cooking rewards go to cells 0..2, conversion failure rewards to cell 0)
--   S2  dbo.GetCarInventoryList       type 3 row, Capacity column -> 3 (the server discards that column; result sets unchanged)
--   S3  data (once)                   rows in type 3 containers -> the same racer's warehouse (types 10..15, then the garage), see the last batch
--   S4  dbo.ApplyItemTransform627     @SourceSize / @DestinationSize of the type 3 container -> 3
-- Not changed (they still treat the type 3 container as a 30-cell inventory; the client never sends it as a target): BuyItem, AcceptGiftItem, BuyGuildItem,
-- BuyPersonalShopItem, SetRecoveryItem.  Needs RC627_InventoryCapacity (inventory-range-fix627.sql) already installed.
USE [GameDB00]
GO
CREATE OR ALTER FUNCTION dbo.RC627_InventoryCapacity (@CharacterID int, @InventoryIDX bigint)
RETURNS TABLE
AS
RETURN
    SELECT TOP (1) X.InventoryType, X.Capacity
      FROM (
            SELECT 1 AS Pri, CONVERT(int, 2) AS InventoryType, CONVERT(int, CASE WHEN C.InventorySize > 255 THEN 255 ELSE C.InventorySize END) AS Capacity
              FROM dbo.RC_CharacterInfo AS C WHERE C.CharacterID = @CharacterID AND C.GarageIDX = @InventoryIDX
            UNION ALL
            -- ROUND 26 (round26-item-cook-window.md 4.2): type 3 is the conversion / cooking RESULT container; the client has 3 result cells.  ARBITRARY value (3).
            SELECT 2, 3, 3
              FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID
             WHERE W.CharacterID = @CharacterID AND W.InventoryIDX = @InventoryIDX
            UNION ALL
            -- Type 10 (racer-level inventory) holds min(level, 30) cells; 11..15 (expansion) hold 30.  The rows carry CarIDX = GarageIDX.
            SELECT 3, L.InventoryType, CASE WHEN L.InventoryType = 10 THEN CASE WHEN C.CharacterLevel > 30 THEN 30 WHEN C.CharacterLevel < 1 THEN 1 ELSE C.CharacterLevel END ELSE 30 END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID
             WHERE L.InventoryItemIDX = @InventoryIDX AND L.CharacterID = @CharacterID AND L.InventoryType BETWEEN 10 AND 15
            UNION ALL
            -- Equipped (1) = 48 cells; every other vehicle inventory (the trunk, 2) = the vehicle's CarInventorySize.
            SELECT 4, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 48 WHEN V.CarInventorySize > 255 THEN 255 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
             WHERE L.InventoryItemIDX = @InventoryIDX AND L.CharacterID = @CharacterID
           ) AS X
     ORDER BY X.Pri;
GO
CREATE OR ALTER PROCEDURE dbo.GetCarInventoryList @CharacterID int, @CarIDX int, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result = 0;
    -- The server calls this with the racer's GarageIDX (0x00532240) to find the garage (type 2), the conversion / cooking result container (3) and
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

    -- The conversion / cooking result container (type 3; ROUND 26: it was called the warehouse before, the warehouses are types 10..15) is a row of
    -- RC627_CharacterWarehouse (the table keeps its name).  The server refuses the racer (ForcedLogOut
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
        -- ROUND 26: 3 cells (the client's result cells 0..2), not the racer's inventory size.  ARBITRARY value, same as RC627_InventoryCapacity.
        SELECT W.InventoryIDX, 3, 3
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
CREATE OR ALTER PROCEDURE dbo.ApplyItemTransform627
    @CharacterID int, @MoneyDelta int, @Source int, @Destination int,
    @Materials dbo.RC627_TransformMaterials READONLY,
    @Products dbo.RC627_TransformProducts READONLY,
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @CharacterMoney = 0;
    SET @Result = 1;

    IF @MoneyDelta IS NULL
       OR NOT EXISTS (SELECT 1 FROM @Materials WHERE Ordinal=0)
       OR EXISTS (SELECT 1 FROM @Materials WHERE InventoryItemIDX<=0 OR ItemID<=0)
       OR EXISTS (SELECT InventoryItemIDX FROM @Materials GROUP BY InventoryItemIDX HAVING COUNT(*)>1)
       OR EXISTS (SELECT 1 FROM @Products WHERE Quantity=0 OR ItemID<=0 OR Endurance<0)
        RETURN;

    -- The lottery handler uses product ID 0 for a Rain-only outcome.
    IF @MoneyDelta>0 AND (
        (SELECT COUNT(*) FROM @Materials)<>1 OR EXISTS (SELECT 1 FROM @Products)
        OR NOT EXISTS (
            SELECT 1 FROM @Materials AS M
            JOIN GameDefinition.dbo.RC627_TransformSteps AS I
              ON I.ItemID=M.ItemID AND I.ProcessKind=1 AND I.Ordinal=0 AND I.Quantity=1
            JOIN GameDefinition.dbo.RC_ItemTransform AS H ON H.ItemId=I.RecipeID AND H.Unknow1=3
            JOIN GameDefinition.dbo.RC627_TransformSteps AS R
              ON R.RecipeID=I.RecipeID AND R.ProcessKind=3 AND R.Ordinal=1
             AND R.ItemID=0 AND R.Quantity=@MoneyDelta AND R.Weight>0
            WHERE H.Unknow2=0 AND NOT EXISTS (
                SELECT 1 FROM GameDefinition.dbo.RC627_TransformSteps AS E
                 WHERE E.RecipeID=I.RecipeID AND E.Ordinal>1
            )
        )
    )
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        DECLARE @Balance int, @Garage bigint, @Warehouse bigint, @GarageSize int,
                @SourceSize int, @DestinationSize int, @Now datetime=GETDATE();
        -- Lock the character before validating or changing money and inventory.
        SELECT @Balance=CharacterMoney, @Garage=GarageIDX, @GarageSize=InventorySize
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Balance IS NULL OR CONVERT(bigint,@Balance)+@MoneyDelta NOT BETWEEN 0 AND 2147483647
        BEGIN
            SET @CharacterMoney=COALESCE(@Balance,0);
            COMMIT TRANSACTION;
            RETURN;
        END;
        SET @CharacterMoney=@Balance;

        SELECT @Warehouse=InventoryIDX FROM dbo.RC627_CharacterWarehouse WHERE CharacterID=@CharacterID;
        -- ROUND 26: the type 3 container (@Warehouse = RC627_CharacterWarehouse) is the result container with 3 cells (see RC627_InventoryCapacity).
        SELECT @SourceSize=CASE WHEN @Source=@Garage THEN @GarageSize WHEN @Source=@Warehouse THEN 3 END,
               @DestinationSize=CASE WHEN @Destination=@Garage THEN @GarageSize WHEN @Destination=@Warehouse THEN 3 END;
        SELECT @SourceSize=V.CarInventorySize
          FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
            ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
         WHERE L.InventoryItemIDX=@Source AND L.CharacterID=@CharacterID AND L.InventoryType=2;
        SELECT @DestinationSize=V.CarInventorySize
          FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
            ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
         WHERE L.InventoryItemIDX=@Destination AND L.CharacterID=@CharacterID AND L.InventoryType=2;

        IF @SourceSize IS NULL OR @DestinationSize IS NULL OR EXISTS (
            SELECT 1 FROM @Materials AS M
            LEFT JOIN dbo.RC_GetInventoryItem AS I WITH (UPDLOCK,HOLDLOCK)
              ON I.InventoryItemIDX=M.InventoryItemIDX AND I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Source
             AND I.InventoryCellNo=M.CellNo AND I.ItemID=M.ItemID AND (M.ItemIDX IS NULL OR I.ItemIDX=M.ItemIDX)
            WHERE M.CellNo>=@SourceSize OR I.InventoryItemIDX IS NULL OR I.ExpireDate<=@Now
        ) OR EXISTS (
            SELECT 1 FROM @Products AS P
            LEFT JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=P.ItemID
            WHERE P.CellNo>=@DestinationSize OR D.id IS NULL
        ) OR EXISTS (
            SELECT CellNo FROM @Products GROUP BY CellNo HAVING MIN(ItemID)<>MAX(ItemID)
        )
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        DECLARE @Slots TABLE (CellNo tinyint PRIMARY KEY, ItemID int NOT NULL, Quantity int NOT NULL);
        INSERT @Slots SELECT CellNo,MIN(ItemID),SUM(CONVERT(int,Quantity)) FROM @Products GROUP BY CellNo;
        -- A destination in the source inventory can reuse a cell emptied by the recipe.
        IF EXISTS (
            SELECT 1 FROM @Slots AS S
            JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=S.ItemID
            OUTER APPLY (
                SELECT COUNT(*) AS Remaining, MIN(I.ItemID) AS FirstItem, MAX(I.ItemID) AS LastItem
                  FROM dbo.RC_GetInventoryItem AS I WITH (UPDLOCK,HOLDLOCK)
                 WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Destination AND I.InventoryCellNo=S.CellNo
                   AND NOT EXISTS (SELECT 1 FROM @Materials AS M WHERE M.InventoryItemIDX=I.InventoryItemIDX)
            ) AS Occupied
            WHERE S.Quantity + Occupied.Remaining > CASE WHEN D.MaxStackCnt>1 THEN D.MaxStackCnt ELSE 1 END
               OR (Occupied.Remaining>0 AND (Occupied.FirstItem<>S.ItemID OR Occupied.LastItem<>S.ItemID))
        )
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        DELETE I FROM dbo.RC_GetInventoryItem AS I
        JOIN @Materials AS M ON M.InventoryItemIDX=I.InventoryItemIDX
        WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Source;
        IF @@ROWCOUNT<>(SELECT COUNT(*) FROM @Materials)
            THROW 50101, 'The selected material rows changed during the transformation.', 1;

        DECLARE @Created TABLE (InventoryItemIDX bigint NOT NULL PRIMARY KEY);
        WITH Units AS (
            SELECT Ordinal, 1 AS UnitNo FROM @Products
            UNION ALL
            SELECT U.Ordinal, U.UnitNo+1 FROM Units AS U JOIN @Products AS P ON P.Ordinal=U.Ordinal
            WHERE U.UnitNo<P.Quantity
        )
        INSERT dbo.RC_GetInventoryItem (
            CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
        )
        OUTPUT inserted.InventoryItemIDX INTO @Created
        SELECT @CharacterID,@Destination,P.CellNo,0,P.ItemID,P.Endurance,P.Endurance,
               CASE WHEN P.Duration>0 THEN DATEADD(day,P.Duration,@Now) ELSE CONVERT(datetime,'20790606',112) END,
               P.Option1,P.Option2,P.Option3,P.Bonding
          FROM Units AS U JOIN @Products AS P ON P.Ordinal=U.Ordinal
        OPTION (MAXRECURSION 255);

        UPDATE I SET ItemIDX=I.InventoryItemIDX
          FROM dbo.RC_GetInventoryItem AS I JOIN @Created AS C ON C.InventoryItemIDX=I.InventoryItemIDX;
        IF @MoneyDelta<>0
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@Balance+@MoneyDelta WHERE CharacterID=@CharacterID;
        SET @CharacterMoney=@Balance+@MoneyDelta;
        SET @Result=0;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE()<>0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
GO

-- @@DATA  (rows are changed below)
USE [GameDB00]
GO
-- Moves every item row that sits in a type 3 container (RC627_CharacterWarehouse.InventoryIDX) into the same racer's warehouse, cell by cell:
-- source cells in ascending order; destinations in the order type 10, 11, 12, 13, 14, 15, then the garage (type 2); in each, the lowest EMPTY cells within
-- RC627_InventoryCapacity.  A source cell moves as a unit (stacked rows stay together); only CarInventoryIDX and InventoryCellNo change.
-- What finds no empty destination cell stays where it is (nothing is deleted); the final SELECT reports it.  A no-op the second time.
SET NOCOUNT ON;
DECLARE @Map TABLE (CharacterID int NOT NULL, SrcIDX bigint NOT NULL, SrcCell tinyint NOT NULL, DstIDX bigint NOT NULL, DstType int NOT NULL, DstCell tinyint NOT NULL,
                    PRIMARY KEY (SrcIDX, SrcCell));
WITH Numbers AS (
    SELECT TOP (256) CONVERT(int, ROW_NUMBER() OVER (ORDER BY object_id, column_id) - 1) AS Cell FROM sys.all_columns
), Src AS (
    SELECT CONVERT(int, W.CharacterID) AS CharacterID, W.InventoryIDX AS SrcIDX, I.InventoryCellNo AS SrcCell,
           ROW_NUMBER() OVER (PARTITION BY W.CharacterID ORDER BY I.InventoryCellNo) AS Rn
      FROM dbo.RC627_CharacterWarehouse AS W
      JOIN dbo.RC_GetInventoryItem AS I ON I.CarInventoryIDX = W.InventoryIDX AND I.CharacterID = W.CharacterID
     GROUP BY W.CharacterID, W.InventoryIDX, I.InventoryCellNo
), Containers AS (
    SELECT CONVERT(int, L.CharacterID) AS CharacterID, L.InventoryItemIDX AS DstIDX, L.InventoryType AS DstType, L.InventoryType AS Ord
      FROM dbo.RC_CarInventoryList AS L
     WHERE L.InventoryType BETWEEN 10 AND 15 AND L.CharacterID IN (SELECT CharacterID FROM Src)
    UNION ALL
    SELECT CONVERT(int, C.CharacterID), C.GarageIDX, 2, 99
      FROM dbo.RC_CharacterInfo AS C
     WHERE C.GarageIDX IS NOT NULL AND C.CharacterID IN (SELECT CharacterID FROM Src)
), Dst AS (
    SELECT D.CharacterID, D.DstIDX, D.DstType, N.Cell AS DstCell,
           ROW_NUMBER() OVER (PARTITION BY D.CharacterID ORDER BY D.Ord, D.DstIDX, N.Cell) AS Rn
      FROM Containers AS D
     CROSS APPLY dbo.RC627_InventoryCapacity(D.CharacterID, D.DstIDX) AS K
      JOIN Numbers AS N ON N.Cell < K.Capacity
     WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem AS X WHERE X.CarInventoryIDX = D.DstIDX AND X.InventoryCellNo = N.Cell)
)
INSERT @Map (CharacterID, SrcIDX, SrcCell, DstIDX, DstType, DstCell)
SELECT S.CharacterID, S.SrcIDX, S.SrcCell, D.DstIDX, D.DstType, D.DstCell
  FROM Src AS S JOIN Dst AS D ON D.CharacterID = S.CharacterID AND D.Rn = S.Rn;
-- @@PLAN-END  (the installer's dry run stops here and lists @Map)
UPDATE I
   SET CarInventoryIDX = M.DstIDX, InventoryCellNo = CONVERT(tinyint, M.DstCell)
  FROM dbo.RC_GetInventoryItem AS I
  JOIN @Map AS M ON I.CarInventoryIDX = M.SrcIDX AND I.InventoryCellNo = M.SrcCell AND I.CharacterID = M.CharacterID;
DECLARE @MovedRows int = @@ROWCOUNT;
SELECT @MovedRows AS MovedRows, (SELECT COUNT(*) FROM @Map) AS MovedCells,
       (SELECT COUNT(*) FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_GetInventoryItem AS I ON I.CarInventoryIDX = W.InventoryIDX AND I.CharacterID = W.CharacterID) AS LeftRows;
GO
