IF OBJECT_ID(N'dbo.RC627_ItemUse',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_ItemUse (
        InventoryItemIDX bigint NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        ItemIDX bigint NOT NULL,
        ItemID int NOT NULL,
        UsingSource tinyint NOT NULL,
        UsedAt datetime2(0) NOT NULL DEFAULT(SYSDATETIME())
    );
END;
GO
CREATE PROCEDURE dbo.SetItemUsing
    @CharacterID int,
    @CarInventoryItemIDX bigint,
    @ItemIDX bigint,
    @ItemID int,
    @UsingSource tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DELETE FROM dbo.RC_GetInventoryItem
    OUTPUT deleted.InventoryItemIDX,CONVERT(int,deleted.CharacterID),deleted.ItemIDX,deleted.ItemID,@UsingSource
    INTO dbo.RC627_ItemUse(InventoryItemIDX,CharacterID,ItemIDX,ItemID,UsingSource)
    WHERE CharacterID=@CharacterID AND InventoryItemIDX=@CarInventoryItemIDX AND ItemIDX=@ItemIDX AND ItemID=@ItemID;
    SET @Result=CASE WHEN @@ROWCOUNT=1 THEN 0 ELSE 1 END;
END;
GO
CREATE PROCEDURE dbo.BuyRpItem
    @CharacterID int,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @MaxStackCnt tinyint,
    @UseRp int,
    @ItemID int,
    @Bonding tinyint,
    @Endurance smallint,
    @Duration smallint,
    @ItemOption1 int,
    @ItemOption2 int,
    @ItemOption3 int,
    @RetCurrentRP int OUTPUT,
    @RetAccumulatedRP int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    SET @RetCurrentRP=0;
    SET @RetAccumulatedRP=0;
    IF @UseRp<0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyWithRP;
    BEGIN TRY
        SELECT @RetCurrentRP=CurrentRP,@RetAccumulatedRP=AccumulatedRP
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @RetCurrentRP>=@UseRp
        BEGIN
            DECLARE @Money int;
            EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,@ItemID,
                @Bonding,@Endurance,@Duration,@ItemOption1,@ItemOption2,@ItemOption3,@Money OUTPUT,@Result OUTPUT;
            IF @Result=0
            BEGIN
                SET @RetCurrentRP-=@UseRp;
                UPDATE dbo.RC_CharacterInfo SET CurrentRP=@RetCurrentRP WHERE CharacterID=@CharacterID;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyWithRP;
        THROW;
    END CATCH;
END;
