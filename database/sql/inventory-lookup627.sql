CREATE PROCEDURE dbo.GetCarInventoryItemIDX2ItemInfo
    @CarInventoryItemIDX bigint,
    @ItemIDX bigint OUTPUT,
    @ItemID int OUTPUT,
    @Bonding tinyint OUTPUT,
    @MaxEndurance smallint OUTPUT,
    @CurEndurance smallint OUTPUT,
    @ExpireDate smalldatetime OUTPUT,
    @ItemOption1 int OUTPUT,
    @ItemOption2 int OUTPUT,
    @ItemOption3 int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @InventoryRow bigint,@Cell tinyint;
    EXEC dbo.GetCarInventoryItemIDX2CarInventoryItem
        @CarInventoryItemIDX=@CarInventoryItemIDX,
        @OutputCarInventoryItemIDX=@InventoryRow OUTPUT,
        @InventoryCellNo=@Cell OUTPUT,
        @ItemIDX=@ItemIDX OUTPUT, @ItemID=@ItemID OUTPUT,
        @MaxEndurance=@MaxEndurance OUTPUT, @CurEndurance=@CurEndurance OUTPUT,
        @ExpireDate=@ExpireDate OUTPUT,
        @ItemOption1=@ItemOption1 OUTPUT, @ItemOption2=@ItemOption2 OUTPUT, @ItemOption3=@ItemOption3 OUTPUT,
        @Bonding=@Bonding OUTPUT;
    SET @ExpireDate=COALESCE(@ExpireDate,CONVERT(smalldatetime,'19000101',112));
END;
GO
CREATE PROCEDURE dbo.SetItemBonding
    @CarInventoryItemIDX bigint,
    @ItemIDX bigint,
    @Bonding tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    UPDATE dbo.RC_GetInventoryItem
    SET Bonding=@Bonding
    WHERE InventoryItemIDX=@CarInventoryItemIDX AND ItemIDX=@ItemIDX;
    SET @Result=CASE @@ROWCOUNT WHEN 1 THEN 0 ELSE 1 END;
END;
