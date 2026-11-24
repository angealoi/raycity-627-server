USE GameDB00;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50086, 'Expected the isolated local game database.', 1;
GO
CREATE OR ALTER PROCEDURE dbo.SetQuestReward_Item
    @CharacterID int, @QuestID int, @CarInventoryIDX int, @InventoryCellNo tinyint,
    @MaxStackCnt tinyint, @ItemID int, @Bonding tinyint, @Endurance smallint, @Duration smallint,
    @ItemOption1 int, @ItemOption2 int, @ItemOption3 int,
    @CarInventoryItemIDX bigint OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @CarInventoryItemIDX=0;
    SET @Result=1;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetQuestList WHERE Int1=@QuestID)
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=@ItemID)
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        DECLARE @Rain int;
        EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,@ItemID,
             @Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,@Rain OUTPUT,@Result OUTPUT;
        IF @Result=0
        BEGIN
            SELECT @CarInventoryItemIDX=MAX(InventoryItemIDX)
              FROM dbo.RC_GetInventoryItem
             WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
               AND InventoryCellNo=@InventoryCellNo AND ItemID=@ItemID;
            IF @CarInventoryItemIDX IS NULL
                THROW 50087, 'Quest reward inventory row is missing.', 1;
        END;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
