-- Item enchant, enchant recovery and item conversion procedures of the 580 GameServer (GameDB00).
-- Contract sources (static analysis in specs-20261124/enchant-conversion.md):
--   SetEnchantItem       0x005CF110 wrapper, 0x005806E0 caller   (no result set; @Result must be 0 on every normal path)
--   SetRecoveryItem      0x005DDFE0 wrapper, 0x005AC8B0 caller
--   AddRecoveryFailLog   0x005DDC60 wrapper, 0x005AC660 caller   (asynchronous, the result is never read)
--   SetItemConversion    0x005FE220 wrapper, 0x005EF650 / 0x005EFE80 / 0x005F0D30 callers
-- @IsSuccess is 0 when the action succeeded and 1 when it failed (0x005818CC: the server passes the negated flag).
-- A destroyed enchant target is kept as a pending row with CarInventoryIDX = 0: every inventory procedure filters by a
-- real inventory id, so the row is invisible to the client until SetRecoveryItem moves it back or a declined recovery
-- (AddRecoveryFailLog with @IsRecovery = 1) removes it.

-- RC627_RollItemOptions and RC627_GrantInventoryReward below are the same text as item-fix627.sql (synced 2026-11-25 so that installing this file does not
-- undo the option roll or the 48-cell car inventory).  Change them there first.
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
CREATE PROCEDURE dbo.SetEnchantItem
    @CharacterID int, @SourceCarInventoryItemIDX bigint, @SourceItemID int, @EnchantCarInventoryItemIDX bigint,
    @EnchantItemID int, @SourceItemIDX bigint, @OptionSeq tinyint, @OriginalOptionID int, @EnchantOptionID int,
    @FailRewardItemID int, @FailRewardItemAmount int, @FailRewardInventoryIDX int, @FailRewardInventoryCellNo int,
    @IsSuccess tinyint, @Result tinyint OUTPUT, @ItemEnchantLogIDX bigint OUTPUT
AS
BEGIN
    -- The server decides success, the new option and the reward; this procedure only applies the decision.
    -- Both outcomes consume one scroll row (@SourceCarInventoryItemIDX). Success: the target's option column
    -- @OptionSeq becomes @EnchantOptionID. Failure: the target is parked (CarInventoryIDX = 0, everything else kept)
    -- and the failure reward is granted into @FailRewardInventoryIDX, preferring the target's old cell.
    -- @ItemEnchantLogIDX returns the target's InventoryItemIDX, which is how the parked row is found again.
    -- @SourceItemIDX is the packet's value and is not compared (stacked rows can carry ItemIDX 0); the cell number the
    -- client sent (@FailRewardInventoryCellNo) is informational only.
    -- @Result: 0 applied, 1 a row, an option or an argument did not match (nothing is written).
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    SET @ItemEnchantLogIDX = 0;
    IF @CharacterID IS NULL OR @SourceCarInventoryItemIDX IS NULL OR @EnchantCarInventoryItemIDX IS NULL
       OR @SourceCarInventoryItemIDX = @EnchantCarInventoryItemIDX OR ISNULL(@OptionSeq, 0) NOT BETWEEN 1 AND 3
       OR ISNULL(@IsSuccess, 2) NOT IN (0, 1) OR @OriginalOptionID IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetEnchantItem;
    BEGIN TRY
        DECLARE @Inventory bigint, @Cell tinyint, @Current int, @Granted int, @Preferred int;
        SELECT @Inventory = CarInventoryIDX, @Cell = InventoryCellNo,
               @Current = CASE @OptionSeq WHEN 1 THEN ItemOption1 WHEN 2 THEN ItemOption2 ELSE ItemOption3 END
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
         WHERE InventoryItemIDX = @EnchantCarInventoryItemIDX AND ItemID = @EnchantItemID
           AND CharacterID = @CharacterID AND CarInventoryIDX <> 0;
        IF @@ROWCOUNT <> 1 OR @Current <> @OriginalOptionID
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE InventoryItemIDX = @SourceCarInventoryItemIDX AND ItemID = @SourceItemID
                             AND CharacterID = @CharacterID AND CarInventoryIDX <> 0)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 0;
        END;

        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX = @SourceCarInventoryItemIDX AND ItemID = @SourceItemID
           AND CharacterID = @CharacterID AND CarInventoryIDX <> 0;
        IF @@ROWCOUNT <> 1 THROW 50720, 'The enchant scroll row changed while it was being consumed.', 1;

        IF @IsSuccess = 0
            UPDATE dbo.RC_GetInventoryItem
               SET ItemOption1 = CASE WHEN @OptionSeq = 1 THEN @EnchantOptionID ELSE ItemOption1 END,
                   ItemOption2 = CASE WHEN @OptionSeq = 2 THEN @EnchantOptionID ELSE ItemOption2 END,
                   ItemOption3 = CASE WHEN @OptionSeq = 3 THEN @EnchantOptionID ELSE ItemOption3 END
             WHERE InventoryItemIDX = @EnchantCarInventoryItemIDX;
        ELSE
        BEGIN
            UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = 0 WHERE InventoryItemIDX = @EnchantCarInventoryItemIDX;
            IF ISNULL(@FailRewardItemID, 0) > 0 AND ISNULL(@FailRewardItemAmount, 0) > 0
            BEGIN
                SET @Preferred = CASE WHEN @Inventory = @FailRewardInventoryIDX THEN @Cell END;
                EXEC dbo.RC627_GrantInventoryReward @CharacterID, @FailRewardInventoryIDX, @FailRewardItemID,
                     @FailRewardItemAmount, @Preferred, @Granted OUTPUT;
            END;
        END;

        SET @ItemEnchantLogIDX = @EnchantCarInventoryItemIDX;
        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetEnchantItem;
        SET @Result = 1;
        SET @ItemEnchantLogIDX = 0;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.AddRecoveryFailLog
    @CharacterID int, @ItemID int, @ItemIDX bigint, @ItemOption1 int, @ItemOption2 int, @ItemOption3 int,
    @IsRecovery tinyint, @ItemEnchantLogIDX bigint
AS
BEGIN
    -- The server queues this call asynchronously before every answer to the recovery dialog and never reads the result.
    -- There is no log table. @IsRecovery = 1 means the player declined the recovery, which makes the destruction final:
    -- the parked row (CarInventoryIDX = 0) of that enchant is removed. @IsRecovery = 0 writes nothing. Never throws.
    SET NOCOUNT ON;
    BEGIN TRY
        IF @IsRecovery = 1 AND ISNULL(@ItemIDX, 0) <> 0 AND ISNULL(@ItemEnchantLogIDX, 0) <> 0
            DELETE dbo.RC_GetInventoryItem
             WHERE InventoryItemIDX = @ItemEnchantLogIDX AND ItemIDX = @ItemIDX AND ItemID = @ItemID
               AND CharacterID = @CharacterID AND CarInventoryIDX = 0;
    END TRY
    BEGIN CATCH
        DECLARE @Ignored int = ERROR_NUMBER();
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetRecoveryItem
    @CharacterID int, @SourceCarInventoryItemIDX int, @SourceItemIDX bigint, @SourceItemID int,
    @RecoveryCarInventoryItemIDX int, @RecoveryItemIDX bigint, @RecoveryInventoryCellNo tinyint, @RecoveryType tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Spends the recovery item and brings the parked enchant target back into the same inventory, at the cell the server
    -- picked. The two int identifiers are the low 32 bits of InventoryItemIDX. @Result 0 restored, 1 anything did not match.
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR @RecoveryType IS NULL OR @RecoveryType <> 1 OR @RecoveryInventoryCellNo IS NULL
       OR @SourceCarInventoryItemIDX IS NULL OR @RecoveryCarInventoryItemIDX IS NULL OR @RecoveryItemIDX IS NULL RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetRecoveryItem;
    BEGIN TRY
        DECLARE @Destination bigint, @TargetItemID int, @Capacity int, @MaxStack int, @InCell int, @OtherInCell int;
        SELECT @Destination = CarInventoryIDX
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
         WHERE InventoryItemIDX = CONVERT(bigint, @SourceCarInventoryItemIDX) AND ItemID = @SourceItemID
           AND CharacterID = @CharacterID AND CarInventoryIDX <> 0;
        IF @@ROWCOUNT <> 1 GOTO Refused;

        SELECT @TargetItemID = ItemID
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
         WHERE InventoryItemIDX = CONVERT(bigint, @RecoveryCarInventoryItemIDX) AND ItemIDX = @RecoveryItemIDX
           AND CharacterID = @CharacterID AND CarInventoryIDX = 0;
        IF @@ROWCOUNT <> 1 GOTO Refused;

        SELECT @Capacity = C.InventorySize
          FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID
         WHERE C.CharacterID = @CharacterID AND @Destination IN (C.GarageIDX, W.InventoryIDX);
        IF @Capacity IS NULL
            SELECT @Capacity = CASE L.InventoryType WHEN 1 THEN 44 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
             WHERE L.CharacterID = @CharacterID AND L.InventoryItemIDX = @Destination;
        SELECT @MaxStack = CASE WHEN MaxStackCnt > 0 THEN MaxStackCnt ELSE 1 END
          FROM GameDefinition.dbo.RC_GetItemList WHERE id = @TargetItemID;
        IF @Capacity IS NULL OR @RecoveryInventoryCellNo >= @Capacity GOTO Refused;

        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX = CONVERT(bigint, @SourceCarInventoryItemIDX) AND ItemID = @SourceItemID
           AND CharacterID = @CharacterID AND CarInventoryIDX <> 0;
        IF @@ROWCOUNT <> 1 THROW 50721, 'The recovery item row changed while it was being consumed.', 1;

        -- After the recovery item is gone the cell must be empty, or hold the same item with room left in the stack.
        SELECT @InCell = COUNT(*), @OtherInCell = ISNULL(SUM(CASE WHEN ItemID <> @TargetItemID THEN 1 ELSE 0 END), 0)
          FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
         WHERE CharacterID = @CharacterID AND CarInventoryIDX = @Destination AND InventoryCellNo = @RecoveryInventoryCellNo;
        IF @OtherInCell > 0 OR @InCell >= ISNULL(@MaxStack, 1) GOTO Refused;

        UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = @Destination, InventoryCellNo = @RecoveryInventoryCellNo
         WHERE InventoryItemIDX = CONVERT(bigint, @RecoveryCarInventoryItemIDX) AND ItemIDX = @RecoveryItemIDX
           AND CharacterID = @CharacterID AND CarInventoryIDX = 0;
        IF @@ROWCOUNT <> 1 THROW 50722, 'The parked item row changed while it was being restored.', 1;

        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
        RETURN 0;

        Refused:
        IF @Own = 1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION SetRecoveryItem;
        RETURN 0;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetRecoveryItem;
        SET @Result = 1;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
CREATE PROCEDURE dbo.SetItemConversion
    @CharacterID int, @IsSuccess tinyint, @ConversionType tinyint, @ConversionOption tinyint,
    @_MA_SrcCarInventoryIDX int, @_MA_SrcItemID int, @_MA_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint, @_MA_SrcItemIDX bigint,
    @_MA_SrcItemOption1 int, @_MA_SrcItemOption2 int, @_MA_SrcItemOption3 int,
    @_MA_SrcMaxEndurance smallint, @_MA_SrcCurEndurance smallint,
    @_MA_RewItemOption1 int, @_MA_RewItemOption2 int, @_MA_RewItemOption3 int,
    @_0x_SrcCarInventoryIDX int, @_0x_SrcItemID int, @_0x_SrcCarInventoryItemIDX bigint, @_0x_SrcItemIDX bigint,
    @_0x_SrcItemOption1 int, @_0x_SrcItemOption2 int, @_0x_SrcItemOption3 int,
    @FailRewardItemID int, @FailRewardItemAmount tinyint, @FailRewardInventoryIDX int, @FailRewardInventoryCellNo tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- MA is the item the conversion keeps, 0x the material that is always consumed. The server computed the new options
    -- (@_MA_Rew*) and the outcome. @IsSuccess = 0: MA takes the new options and endurance. @IsSuccess = 1: 0x is
    -- consumed and the failure reward is granted into @FailRewardInventoryIDX (which is not the racer's inventory when the
    -- server sends 0; then nothing is granted). Whether a failed conversion with @ConversionOption = 1 also destroys MA is
    -- a guess that the source does not settle, so it is off: set the constant below to 1 to destroy MA in that case.
    -- @Result: 0 applied, 1 a row or an argument did not match (nothing is written).
    DECLARE @DestroyKeepItemOnFail bit = 0;
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @Result = 1;
    IF @CharacterID IS NULL OR ISNULL(@IsSuccess, 2) NOT IN (0, 1) OR @_MA_SrcCarInventoryItemIDX IS NULL
       OR @_0x_SrcCarInventoryItemIDX IS NULL OR @_MA_SrcCarInventoryItemIDX = @_0x_SrcCarInventoryItemIDX
       OR ISNULL(@_MA_SrcCarInventoryIDX, 0) <= 0 OR ISNULL(@_0x_SrcCarInventoryIDX, 0) <= 0 RETURN 0;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION SetItemConversion;
    BEGIN TRY
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                        WHERE InventoryItemIDX = @_MA_SrcCarInventoryItemIDX AND ItemIDX = @_MA_SrcItemIDX
                          AND ItemID = @_MA_SrcItemID AND CarInventoryIDX = @_MA_SrcCarInventoryIDX
                          AND CharacterID = @CharacterID AND ItemOption1 = @_MA_SrcItemOption1
                          AND ItemOption2 = @_MA_SrcItemOption2 AND ItemOption3 = @_MA_SrcItemOption3)
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE InventoryItemIDX = @_0x_SrcCarInventoryItemIDX AND ItemIDX = @_0x_SrcItemIDX
                             AND ItemID = @_0x_SrcItemID AND CarInventoryIDX = @_0x_SrcCarInventoryIDX
                             AND CharacterID = @CharacterID AND ItemOption1 = @_0x_SrcItemOption1
                             AND ItemOption2 = @_0x_SrcItemOption2 AND ItemOption3 = @_0x_SrcItemOption3)
        BEGIN
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN 0;
        END;

        DELETE dbo.RC_GetInventoryItem
         WHERE InventoryItemIDX = @_0x_SrcCarInventoryItemIDX AND CharacterID = @CharacterID;
        IF @@ROWCOUNT <> 1 THROW 50730, 'The conversion material row changed while it was being consumed.', 1;

        IF @IsSuccess = 0
        BEGIN
            UPDATE dbo.RC_GetInventoryItem
               SET ItemOption1 = @_MA_RewItemOption1, ItemOption2 = @_MA_RewItemOption2, ItemOption3 = @_MA_RewItemOption3,
                   MaxEndurance = @_MA_SrcMaxEndurance, CurEndurance = @_MA_SrcCurEndurance
             WHERE InventoryItemIDX = @_MA_SrcCarInventoryItemIDX AND CharacterID = @CharacterID;
            IF @@ROWCOUNT <> 1 THROW 50731, 'The converted item row changed.', 1;
        END
        ELSE
        BEGIN
            IF @DestroyKeepItemOnFail = 1 AND @ConversionOption = 1
                DELETE dbo.RC_GetInventoryItem
                 WHERE InventoryItemIDX = @_MA_SrcCarInventoryItemIDX AND CharacterID = @CharacterID;
            IF ISNULL(@FailRewardItemID, 0) > 0 AND ISNULL(@FailRewardItemAmount, 0) > 0 AND ISNULL(@FailRewardInventoryIDX, 0) > 0
            BEGIN
                DECLARE @Granted int;
                EXEC dbo.RC627_GrantInventoryReward @CharacterID, @FailRewardInventoryIDX, @FailRewardItemID,
                     @FailRewardItemAmount, NULL, @Granted OUTPUT;
            END;
        END;

        SET @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION SetItemConversion;
        SET @Result = 1;
        THROW;
    END CATCH;
    RETURN 0;
END;
GO
