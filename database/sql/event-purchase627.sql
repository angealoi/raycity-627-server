CREATE PROCEDURE dbo.BuyFreeItem @CharacterID int,@StockID int,@CarInventoryIDX int,
    @InventoryCellNo tinyint,@MaxStackCnt tinyint,@Amount tinyint,@ItemID int,
    @Bonding tinyint,@Endurance smallint,@Duration smallint,
    @ItemOption1 int,@ItemOption2 int,@ItemOption3 int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    IF @StockID<=0 OR ISNULL(@Amount,0)=0 OR @ItemID<=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyFreeStockItem;
    BEGIN TRY
        DECLARE @Day date=CONVERT(date,GETDATE()),@Claim int,@Balance int,@Purchased int=0;
        SELECT @Claim=FreeItemLogIDX
        FROM GlobalAccount.dbo.RC627_FreeItemLog WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID AND StockID=@StockID AND ClaimedOn=@Day;
        IF @Claim IS NOT NULL
            SET @Result=2;
        ELSE
        BEGIN
            WHILE @Purchased<@Amount
            BEGIN
                EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,
                     @ItemID,@Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,
                     @Balance OUTPUT,@Result OUTPUT;
                IF @Result<>0 BREAK;
                SET @Purchased+=1;
            END;
            IF @Purchased=@Amount
                EXEC GlobalAccount.dbo.AddFreeItemLog @CharacterID,@StockID,@Claim OUTPUT;
            ELSE IF @Own=1
            BEGIN
                ROLLBACK TRANSACTION;
                RETURN;
            END
            ELSE ROLLBACK TRANSACTION BuyFreeStockItem;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyFreeStockItem;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.BuyEventItem @AccountID int,@CharacterID int,@EventID int,
    @ApplyStartTime smalldatetime,@ApplyEndTime smalldatetime,
    @CarInventoryIDX int,@InventoryCellNo tinyint,@MaxStackCnt tinyint,@Price int,@ItemID int,
    @Bonding tinyint,@Endurance smallint,@Duration smallint,
    @ItemOption1 int,@ItemOption2 int,@ItemOption3 int,@CharacterMoney int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @Result=1,@CharacterMoney=0;
    IF @EventID<=0 OR ISNULL(@Price,-1)<0 OR @ItemID<=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyEventStockItem;
    BEGIN TRY
        DECLARE @Now datetime=GETDATE(),@Claim bigint;
        -- Take the range lock before testing the window so simultaneous purchases cannot both clear the check.
        SELECT @Claim=ApplicationIDX
        FROM GameEvent.dbo.RC627_EventApplication WITH(UPDLOCK,HOLDLOCK)
        WHERE EventID=@EventID AND EventApplyType=2 AND CharacterID=@CharacterID
          AND AppliedAt>=@ApplyStartTime AND AppliedAt<DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime));
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND AccountID=@AccountID)
            SET @Result=5;
        ELSE IF @ApplyStartTime IS NULL OR @ApplyEndTime IS NULL
               OR @Now<@ApplyStartTime OR @Now>=DATEADD(minute,1,CONVERT(datetime,@ApplyEndTime))
            SET @Result=6;
        ELSE IF @Claim IS NOT NULL
            SET @Result=4;
        ELSE
        BEGIN
            EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,@Price,
                @ItemID,@Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,
                @CharacterMoney OUTPUT,@Result OUTPUT;
            IF @Result=0
                INSERT GameEvent.dbo.RC627_EventApplication
                    (EventID,AccountID,CharacterID,EventApplyType,AppliedAt,ItemID,Price)
                VALUES(@EventID,@AccountID,@CharacterID,2,@Now,@ItemID,@Price);
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyEventStockItem;
        THROW;
    END CATCH;
END;
