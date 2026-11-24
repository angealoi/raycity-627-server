CREATE PROCEDURE dbo.ConvertRP2CharacterExp
    @CharacterID int,
    @UseRP int,
    @CharacterEXP int,
    @RetCharacterEXP int OUTPUT,
    @RetCurrentRP int OUTPUT,
    @RetAccumulatedRP int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @RetCharacterEXP=0;
    SET @RetCurrentRP=0;
    SET @RetAccumulatedRP=0;
    IF @UseRP<=0 OR @CharacterEXP<=0 RETURN;
    DECLARE @Updated TABLE (Experience int, CurrentRP int, AccumulatedRP int);
    UPDATE dbo.RC_CharacterInfo
    SET CurrentRP=CurrentRP-@UseRP, CharacterExp=CharacterExp+@CharacterEXP
    OUTPUT inserted.CharacterExp,inserted.CurrentRP,inserted.AccumulatedRP INTO @Updated
    WHERE CharacterID=@CharacterID AND CurrentRP>=@UseRP AND CharacterExp<=2147483647-@CharacterEXP;
    SELECT @RetCharacterEXP=Experience,@RetCurrentRP=CurrentRP,@RetAccumulatedRP=AccumulatedRP,@Result=0
    FROM @Updated;
END;
GO
CREATE PROCEDURE dbo.ConvertRP2CarExp
    @CharacterID int,
    @CarIDX int,
    @UseRP int,
    @CarEXP int,
    @RetCarEXP int OUTPUT,
    @RetCurrentRP int OUTPUT,
    @RetAccumulatedRP int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @RetCarEXP=0;
    SET @RetCurrentRP=0;
    SET @RetAccumulatedRP=0;
    IF @UseRP<=0 OR @CarEXP<=0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ConvertCarRP;
    BEGIN TRY
        DECLARE @RP int,@LifetimeRP int;
        SELECT @RP=CurrentRP,@LifetimeRP=AccumulatedRP
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @RP>=@UseRP
        BEGIN
            UPDATE dbo.RC_CarInfo SET @RetCarEXP=CarExp=CarExp+@CarEXP
            WHERE CarIDX=@CarIDX AND CharacterID=@CharacterID AND CarType<>3 AND CarExp<=2147483647-@CarEXP;
            IF @@ROWCOUNT=1
            BEGIN
                UPDATE dbo.RC_CharacterInfo SET CurrentRP=CurrentRP-@UseRP WHERE CharacterID=@CharacterID;
                SET @RetCurrentRP=@RP-@UseRP;
                SET @RetAccumulatedRP=@LifetimeRP;
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ConvertCarRP;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SellCarInventoryItem
    @CharacterID int,
    @CarInventoryItemIDX bigint,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @ItemID int,
    @Price int,
    @CharacterMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @CharacterMoney=0;
    IF @Price<0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SellInventoryItem;
    BEGIN TRY
        DECLARE @Balance int;
        SELECT @Balance=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID;
        IF @Balance<=2147483647-@Price
        BEGIN
            DELETE dbo.RC_GetInventoryItem
            WHERE CharacterID=@CharacterID AND InventoryItemIDX=@CarInventoryItemIDX AND
                  CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo AND ItemID=@ItemID;
            IF @@ROWCOUNT=1
            BEGIN
                SET @CharacterMoney=@Balance+@Price;
                UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@CharacterMoney WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SellInventoryItem;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetMaxInventorySize
    @CarInventoryIDX int,
    @UpdateType int,
    @InventorySize tinyint
AS
BEGIN
    SET NOCOUNT ON;
    IF @UpdateType<>1 THROW 50651, 'The inventory update type is not supported by this call.', 1;
    UPDATE dbo.RC_CharacterInfo
      SET InventorySize=CASE
        WHEN EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo>=@InventorySize)
          THEN InventorySize
        ELSE @InventorySize END
      WHERE GarageIDX=@CarInventoryIDX;
    IF @@ROWCOUNT<>1 THROW 50652, 'The garage inventory was not found.', 1;
END;
GO
CREATE PROCEDURE dbo.SetQuestReward_InventorySize
    @CarInventoryIDX int,
    @RewardInventorySize tinyint,
    @MaxInventorySize tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    UPDATE V SET CarInventorySize=CASE
        WHEN V.CarInventorySize>=@MaxInventorySize THEN V.CarInventorySize
        WHEN V.CarInventorySize+@RewardInventorySize>@MaxInventorySize THEN CONVERT(int,@MaxInventorySize)
        ELSE V.CarInventorySize+@RewardInventorySize END
    FROM dbo.RC_CarInfo AS V
    JOIN dbo.RC_CarInventoryList AS I ON I.CarIDX=V.CarIDX AND I.CharacterID=V.CharacterID
    WHERE I.InventoryItemIDX=@CarInventoryIDX AND I.InventoryType=2;
    IF @@ROWCOUNT=1 SET @Result=0;
END;
