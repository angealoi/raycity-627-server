-- Item fixes D3 and D2 (2026-11-25; spec specs-20261125/item-inventory-and-test-matrix.md section 9).  Installer: install-item-fix627.py.
-- Re-runnable: every procedure is CREATE OR ALTER.  Sections switch database with USE; the installer runs the whole file on one
-- connection in one transaction.  Values marked ARBITRARY have no original rule (the 590 bodies are lost).
--
--  D3  GameDefinition.GetSkillInstanceList: ORDER BY SkillID, level (unknow1).  Column list, types and filter unchanged.
--      The 580 GameServer loader (0x00704550) files each row into an array indexed by the level column (it grows the array to
--      the level with 0x007072C0, stores with 0x00707100, rejects a repeated level with an int 3 and, after the loop, requires
--      "number of levels == array length"), so the order should not matter; a sorted result also holds if it does.
--  D2  Item options at grant time.  The GameServer rolls the options of bought, rewarded and transformed items itself (0x006BFCB0,
--      callers 0x0059D1A0 ...) and hands them to the procedures as @ItemOption1..3, which store them as they are.  The only
--      procedure that creates an inventory row on its own is RC627_GrantInventoryReward (refund of a failed enchant / conversion);
--      it stored 0,0,0.  RC627_RollItemOptions repeats the server rule inside the database and the grant calls it:
--        equipment (types 101..130)  for slot 1..3: one candidate chosen uniformly from the item's candidates of that slot
--                                    (GetItemEquipOptionList: RC_GetItemEquipOptionList, or RC627_BindEquipOptionOrder when the
--                                    item has rows there), 0 when the slot has no candidate.  The value stored is the option group id.
--        rune (type 36)              min(grade, 3) different groups of the rune (RC627_RuneItemGroup), one option of each group
--                                    (RC627_RuneGroupOption); grade = RC_GetItemList.unknow6.
--        jewel (type 26, 14574..14589)  option 1 = 348 + 6 * (ItemID - 14574)  (table of 0x006BFBD0).
--        anything else                0,0,0.
--      Uniform choice = ORDER BY NEWID() (the server uses a session LCG; the distribution is the same, the sequence is not
--      reproducible: ARBITRARY detail).  Purchases, gifts, rewards, capsules, transforms and coupons keep storing the server's values.
--      BuyCar / AcceptItemCar / AcceptGiftCashCar put the default parts of a car in with 0,0,0 because the server sends no option
--      for them (the contract has no option argument): unchanged.
--  D6b Item 19534 (jewel charm, same name and icon as 11339) had SkillID 0 / CharmType 0, so using it did nothing.  Its SkillID and CharmType
--      are copied from 11339 (1001, 1), like the bound charms 14186 and 18548 that already carry them.  Bonding and the other columns of 19534
--      stay as they are.  Row change, repeatable (only updates when the values differ); the installer backs the row up first.
USE [GameDefinition]
GO
CREATE OR ALTER PROCEDURE dbo.GetSkillInstanceList @SkillID smallint AS
BEGIN
   -- Columns 1, 2 and 11 are the smallints the server binds (contracts-part4 412). Skill ids are at most 20010 and levels 99.
   -- Sorted by level since 2026-11-25 (item spec D3): the result used to come in heap order (1005 started with level 6).
   SET NOCOUNT ON;
   SELECT CONVERT(smallint, L.SkillID) AS SkillID, CONVERT(smallint, L.unknow1) AS unknow1, L.needSP, L.unknow3, L.unknow4,
          L.unknow5, L.unknow6, L.unknow7, L.unknow8,
          COALESCE(R.Description,K.Description,L.SkillListDescription) AS SkillListDescription,
          CONVERT(smallint, L.SkillLevel) AS SkillLevel,
          COALESCE(R.Prerequisite,K.Prerequisite,L.SkillListPreDesc) AS SkillListPreDesc,
          L.SkillPrice
     FROM dbo.RC_GetSkillInstanceList AS L
     LEFT JOIN dbo.RC627_SkillInstanceText AS K ON K.SkillID=L.SkillID AND K.SkillLevel=L.SkillLevel
     LEFT JOIN dbo.RC627_SkillRankText AS R ON R.SkillID=L.SkillID AND R.SkillRank=L.unknow1
                                          AND R.SkillLevel=L.SkillLevel
    WHERE L.SkillID=@SkillID
    ORDER BY L.SkillID, L.unknow1;
END;
GO
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.RC627_RollItemOptions
    @ItemID int, @Option1 int OUTPUT, @Option2 int OUTPUT, @Option3 int OUTPUT
AS
BEGIN
    -- Rolls ItemOption1..3 of a new item the way GameServer 0x006BFCB0 does (see the header of item-fix627.sql).  No result set,
    -- never throws for a business reason; an unknown item or one without candidates gives 0,0,0.
    SET NOCOUNT ON;
    SELECT @Option1 = 0, @Option2 = 0, @Option3 = 0;
    DECLARE @Type int, @Grade int;
    SELECT @Type = CONVERT(int, type), @Grade = CONVERT(int, unknow6) FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID;
    IF @Type IS NULL RETURN;

    IF @Type BETWEEN 101 AND 130
    BEGIN
        DECLARE @Cand TABLE (Slot int NOT NULL, OptionID int NOT NULL);
        INSERT @Cand (Slot, OptionID)
        SELECT CONVERT(int, O.[option]), CONVERT(int, O.optionIDX)
          FROM GameDefinition.dbo.RC_GetItemEquipOptionList AS O
         WHERE O.ItemID = @ItemID
           AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_BindEquipOptionOrder AS K WHERE K.ItemID = O.ItemID)
        UNION ALL
        SELECT CONVERT(int, K.OptionSlot), CONVERT(int, K.OptionID)
          FROM GameDefinition.dbo.RC627_BindEquipOptionOrder AS K WHERE K.ItemID = @ItemID;
        SELECT @Option1 = ISNULL((SELECT TOP (1) OptionID FROM @Cand WHERE Slot = 1 ORDER BY NEWID()), 0),
               @Option2 = ISNULL((SELECT TOP (1) OptionID FROM @Cand WHERE Slot = 2 ORDER BY NEWID()), 0),
               @Option3 = ISNULL((SELECT TOP (1) OptionID FROM @Cand WHERE Slot = 3 ORDER BY NEWID()), 0);
    END
    ELSE IF @Type = 36
    BEGIN
        DECLARE @Groups TABLE (N int IDENTITY(1, 1) PRIMARY KEY, GroupID int NOT NULL);
        INSERT @Groups (GroupID)
        SELECT CONVERT(int, GroupID) FROM GameDefinition.dbo.RC627_RuneItemGroup WHERE ItemID = @ItemID ORDER BY NEWID();
        DECLARE @Count int = CASE WHEN ISNULL(@Grade, 0) > 3 THEN 3 ELSE ISNULL(@Grade, 0) END, @M int = 1, @Group int, @Pick int;
        WHILE @M <= @Count
        BEGIN
            SET @Group = NULL;
            SELECT @Group = GroupID FROM @Groups WHERE N = @M;
            IF @Group IS NULL BREAK;
            SET @Pick = ISNULL((SELECT TOP (1) CONVERT(int, OptionID) FROM GameDefinition.dbo.RC627_RuneGroupOption
                                 WHERE GroupID = @Group ORDER BY NEWID()), 0);
            SELECT @Option1 = CASE WHEN @M = 1 THEN @Pick ELSE @Option1 END,
                   @Option2 = CASE WHEN @M = 2 THEN @Pick ELSE @Option2 END,
                   @Option3 = CASE WHEN @M = 3 THEN @Pick ELSE @Option3 END;
            SET @M += 1;
        END;
    END
    ELSE IF @Type = 26 AND @ItemID BETWEEN 14574 AND 14589
        SET @Option1 = 348 + 6 * (@ItemID - 14574);
    RETURN 0;
END;
GO
CREATE OR ALTER PROCEDURE dbo.RC627_GrantInventoryReward
    @CharacterID int, @InventoryIDX bigint, @ItemID int, @Amount int, @PreferredCell int, @Granted int OUTPUT
AS
BEGIN
    -- Puts @Amount single-unit rows of @ItemID into the racer's own inventory, as the other recovered grants do
    -- (BuyItem, AcceptGiftItem): one row per unit, ItemIDX = InventoryItemIDX, permanent expiry 2079-06-06.
    -- Cell order: @PreferredCell, then a cell that already holds the item and is not full, then the lowest empty cell.
    -- What does not fit is dropped. Call it inside the caller's transaction; it never throws for a business reason.
    -- Since 2026-11-25 (item spec D2) every unit gets its own ItemOption1..3 from RC627_RollItemOptions instead of 0,0,0.
    SET NOCOUNT ON;
    SET @Granted = 0;
    IF @Amount IS NULL OR @Amount <= 0 OR @ItemID IS NULL OR @ItemID <= 0 OR @InventoryIDX IS NULL OR @InventoryIDX <= 0 RETURN;

    DECLARE @MaxStack int, @Endurance int, @Bonding int, @Capacity int;
    SELECT @MaxStack = CASE WHEN MaxStackCnt > 0 THEN MaxStackCnt ELSE 1 END, @Endurance = ISNULL(EnduranceMax, 0),
           @Bonding = ISNULL(Bonding, 0)
      FROM GameDefinition.dbo.RC_GetItemList WHERE id = @ItemID;
    IF @MaxStack IS NULL RETURN;

    -- Same ownership and capacity rule as BuyItem: the garage, the warehouse or one of the racer's car inventories.
    SELECT @Capacity = C.InventorySize
      FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID
     WHERE C.CharacterID = @CharacterID AND @InventoryIDX IN (C.GarageIDX, W.InventoryIDX);
    IF @Capacity IS NULL
        SELECT @Capacity = CASE L.InventoryType WHEN 1 THEN 48 ELSE V.CarInventorySize END
          FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
         WHERE L.CharacterID = @CharacterID AND L.InventoryItemIDX = @InventoryIDX;
    IF @Capacity IS NULL OR @Capacity <= 0 RETURN;
    IF @Capacity > 256 SET @Capacity = 256;

    DECLARE @Left int = CASE WHEN @Amount > 255 THEN 255 ELSE @Amount END, @Cell int, @ID bigint,
            @Expire datetime = CONVERT(datetime, '20790606', 112), @O1 int, @O2 int, @O3 int;
    WHILE @Left > 0
    BEGIN
        SET @Cell = NULL;
        WITH Cells AS (
            SELECT Cell FROM (SELECT CONVERT(int, ROW_NUMBER() OVER (ORDER BY object_id, column_id) - 1) AS Cell
                                FROM sys.all_columns) AS Numbers
             WHERE Cell < @Capacity
        ), Used AS (
            SELECT InventoryCellNo AS Cell, COUNT(*) AS N, MIN(ItemID) AS Lo, MAX(ItemID) AS Hi
              FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
             WHERE CharacterID = @CharacterID AND CarInventoryIDX = @InventoryIDX GROUP BY InventoryCellNo
        )
        SELECT TOP (1) @Cell = C.Cell
          FROM Cells AS C LEFT JOIN Used AS U ON U.Cell = C.Cell
         WHERE U.Cell IS NULL OR (U.Lo = @ItemID AND U.Hi = @ItemID AND U.N < @MaxStack)
         ORDER BY CASE WHEN C.Cell = @PreferredCell THEN 0 WHEN U.Cell IS NOT NULL THEN 1 ELSE 2 END, C.Cell;
        IF @Cell IS NULL BREAK;

        EXEC dbo.RC627_RollItemOptions @ItemID, @O1 OUTPUT, @O2 OUTPUT, @O3 OUTPUT;
        INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, MaxEndurance,
                                        CurEndurance, ExpireDate, ItemOption1, ItemOption2, ItemOption3, Bonding)
        VALUES (@CharacterID, @InventoryIDX, CONVERT(tinyint, @Cell), 0, @ItemID, @Endurance, @Endurance, @Expire, @O1, @O2, @O3,
                CONVERT(tinyint, @Bonding));
        SET @ID = SCOPE_IDENTITY();
        UPDATE dbo.RC_GetInventoryItem SET ItemIDX = @ID WHERE InventoryItemIDX = @ID;
        SET @Left -= 1;
        SET @Granted += 1;
    END;
END;
GO
USE [GameDefinition]
GO
UPDATE T SET T.SkillID = S.SkillID, T.CharmType = S.CharmType
  FROM dbo.RC_GetItemList AS T JOIN dbo.RC_GetItemList AS S ON S.id = 11339
 WHERE T.id = 19534 AND (ISNULL(T.SkillID, -1) <> ISNULL(S.SkillID, -1) OR ISNULL(T.CharmType, -1) <> ISNULL(S.CharmType, -1));
GO
