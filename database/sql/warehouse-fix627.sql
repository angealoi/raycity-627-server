-- Warehouse fix (2026-11-25; spec specs-20261125/char610-forced-logout.md section 4).  Installer: install-warehouse-fix627.py.
-- Re-runnable: the procedure is CREATE OR ALTER and every data batch only touches rows that still need it.  The installer runs the
-- whole file on one connection in one transaction (backup first, self-test in a rolled-back savepoint, second pass must change nothing).
--
-- Cause: the 580 GameServer loads a racer through GetCarInventoryList(garage).  Type 2 -> holder[1], type 3 -> holder[5].  Without a
-- type 3 row holder[5] stays 0, GetInventoryItem(cid, 0) throws 50033 and PrSelectCharacter assembly logs the racer out
-- (ClientTcpCommunicator.cpp 2660).  The type 3 row comes from RC627_CharacterWarehouse, which only the 627 character creation path
-- (AddCharacter) filled: 2,563 of 2,568 racers had no row.
--
--  W1  GetCarInventoryList: called with the racer's own GarageIDX (> 0) and no warehouse row yet, it creates the warehouse here
--      (number from the same sequence AddCharacter uses, GlobalAccount.dbo.SEQ_NEXTVAL N'SEQ_INVENTORY_ID') and lists it as type 3.
--      Same pattern as the type 10 row.  Result set columns, order and rows are unchanged.  Called with a car index (0x00534590), with
--      another racer's garage, or with GarageIDX 0, it creates nothing.
--  W2  One-time fill: a warehouse row for every racer that has a garage and no warehouse (2,550 racers).  One block of numbers is
--      reserved in the sequence (UPDATE ... current_val + n) and handed out in CharacterID order.
--  W3  One-time fix of the racers with GarageIDX 0 (13 racers of the 590 import): a new garage number from the sequence.  No item row
--      is moved: none has CarInventoryIDX 0 for these racers (checked by the installer; a row with CarInventoryIDX 0 is an enchant
--      recovery pending row anyway, see enchant-conversion627.sql, and must not be moved into a garage).  Then the type 10 row like
--      live-fixes627d.sql does for everybody else, and the warehouse (W2 runs after W3).
-- ARBITRARY: the number order (CharacterID ascending) and that a number lost by the lazy path (race) is not reused.


-- @@DATABASE GameDB00
USE [GameDB00]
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

-- W3: racers without a garage get one (one block of sequence numbers, CharacterID order).
DECLARE @N int = (SELECT COUNT(*) FROM dbo.RC_CharacterInfo WHERE ISNULL(GarageIDX, 0) = 0);
IF @N > 0
BEGIN
    DECLARE @First int, @Step int;
    SELECT @Step = increment_val FROM GlobalAccount.dbo.Sequence WITH (UPDLOCK, HOLDLOCK) WHERE seq_name = 'SEQ_INVENTORY_ID';
    IF @Step IS NULL OR @Step <> 1 THROW 50801, 'SEQ_INVENTORY_ID is missing or its increment is not 1.', 1;
    UPDATE GlobalAccount.dbo.Sequence SET @First = current_val + 1, current_val = current_val + @N WHERE seq_name = 'SEQ_INVENTORY_ID';
    WITH Targets AS (
        SELECT CharacterID, ROW_NUMBER() OVER (ORDER BY CharacterID) AS Rn
          FROM dbo.RC_CharacterInfo WHERE ISNULL(GarageIDX, 0) = 0
    )
    UPDATE C SET GarageIDX = @First + T.Rn - 1
      FROM dbo.RC_CharacterInfo AS C JOIN Targets AS T ON T.CharacterID = C.CharacterID;
END;
GO

-- W3 (continued): the type 10 row for a racer that has a garage and none (same statement as live-fixes627d.sql).
INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType)
SELECT C.CharacterID, C.GarageIDX, 10
  FROM dbo.RC_CharacterInfo AS C
 WHERE C.GarageIDX > 0
   AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CharacterID = C.CharacterID AND L.InventoryType = 10)
 ORDER BY C.CharacterID;
GO

-- W2: a warehouse for every racer that has a garage and none.
DECLARE @N int = (SELECT COUNT(*) FROM dbo.RC_CharacterInfo AS C
                   WHERE C.GarageIDX > 0 AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse AS W WHERE W.CharacterID = C.CharacterID));
IF @N > 0
BEGIN
    DECLARE @First int, @Step int;
    SELECT @Step = increment_val FROM GlobalAccount.dbo.Sequence WITH (UPDLOCK, HOLDLOCK) WHERE seq_name = 'SEQ_INVENTORY_ID';
    IF @Step IS NULL OR @Step <> 1 THROW 50801, 'SEQ_INVENTORY_ID is missing or its increment is not 1.', 1;
    UPDATE GlobalAccount.dbo.Sequence SET @First = current_val + 1, current_val = current_val + @N WHERE seq_name = 'SEQ_INVENTORY_ID';
    INSERT dbo.RC627_CharacterWarehouse (CharacterID, InventoryIDX)
    SELECT T.CharacterID, @First + T.Rn - 1
      FROM (SELECT C.CharacterID, ROW_NUMBER() OVER (ORDER BY C.CharacterID) AS Rn
              FROM dbo.RC_CharacterInfo AS C
             WHERE C.GarageIDX > 0
               AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse AS W WHERE W.CharacterID = C.CharacterID)) AS T;
    IF @@ROWCOUNT <> @N THROW 50802, 'The warehouse fill did not insert the counted number of rows.', 1;
END;
GO
