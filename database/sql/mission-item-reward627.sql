CREATE PROCEDURE dbo.SetMissionReward_Item
    @CharacterID int,
    @MissionID int,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @MaxStackCnt tinyint,
    @ItemID int,
    @Bonding tinyint,
    @Endurance smallint,
    @Duration smallint,
    @ItemOption1 int,
    @ItemOption2 int,
    @ItemOption3 int,
    @CarInventoryItemIDX bigint OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @CarInventoryItemIDX=0;
    SET @Result=1;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.MissionList WHERE MissionID=@MissionID)
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=@ItemID)
       RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION MissionItemReward;
    BEGIN TRY
        DECLARE @Money int;
        EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,@ItemID,
            @Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,@Money OUTPUT,@Result OUTPUT;
        IF @Result=0
        BEGIN
            SELECT @CarInventoryItemIDX=MAX(InventoryItemIDX)
            FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                AND InventoryCellNo=@InventoryCellNo AND ItemID=@ItemID;
            IF @CarInventoryItemIDX IS NULL THROW 50653, 'The mission reward inventory row is missing.', 1;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION MissionItemReward;
        THROW;
    END CATCH;
END;
