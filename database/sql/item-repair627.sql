IF OBJECT_ID(N'dbo.RC627_RepairInventoryItem',N'P') IS NULL
EXEC(N'
CREATE PROCEDURE dbo.RC627_RepairInventoryItem @CharacterID int,@ItemIDX bigint,@ItemID int,
    @Price int,@MaxEndurance smallint,@CurEndurance smallint,@ConvDivider smallint,
    @InitEndurance smallint,@PayRP bit,@RetMoney int OUTPUT,@RetAccumulatedRP int OUTPUT,@RetRP int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RetMoney=-1,@RetAccumulatedRP=-1,@RetRP=-1;
    IF @Price<0 OR @MaxEndurance<0 OR @CurEndurance<0 OR @ConvDivider<=0 OR @InitEndurance<0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION RepairInventoryItem;
    BEGIN TRY
        DECLARE @ExistingMoney int,@ExistingRP int,@ExistingTotal int;
        SELECT @ExistingMoney=CharacterMoney,@ExistingRP=CurrentRP,@ExistingTotal=AccumulatedRP
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF CASE WHEN @PayRP=1 THEN @ExistingRP ELSE @ExistingMoney END>=@Price
        BEGIN
            DECLARE @InventoryItemIDX bigint,@StoredMaximum int,@StoredCurrent int,@NewMaximum int,@NewCurrent int;
            SELECT @InventoryItemIDX=InventoryItemIDX,@StoredMaximum=MaxEndurance,@StoredCurrent=CurEndurance
            FROM dbo.RC_GetInventoryItem WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@CharacterID AND ItemIDX=@ItemIDX AND ItemID=@ItemID
              AND (ExpireDate IS NULL OR ExpireDate>GETDATE());
            IF @@ROWCOUNT=1
            BEGIN
                SET @NewMaximum=CASE WHEN @MaxEndurance>0 THEN @MaxEndurance
                                     WHEN @StoredMaximum>0 THEN @StoredMaximum ELSE @InitEndurance END;
                SET @NewCurrent=CASE WHEN @CurEndurance>0 THEN @CurEndurance ELSE @NewMaximum END;
                IF @NewMaximum>0 AND @NewCurrent<=@NewMaximum AND @NewCurrent>@StoredCurrent
                   AND (@InitEndurance=0 OR @NewMaximum<=@InitEndurance)
                BEGIN
                    UPDATE dbo.RC_GetInventoryItem SET MaxEndurance=@NewMaximum,CurEndurance=@NewCurrent
                    WHERE InventoryItemIDX=@InventoryItemIDX AND CharacterID=@CharacterID;
                    IF @@ROWCOUNT<>1 THROW 50664, ''The repaired item identifier is ambiguous.'',1;
                    SELECT @RetMoney=@ExistingMoney-CASE WHEN @PayRP=0 THEN @Price ELSE 0 END,
                           @RetRP=@ExistingRP-CASE WHEN @PayRP=1 THEN @Price ELSE 0 END,
                           @RetAccumulatedRP=@ExistingTotal;
                    UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@RetMoney,CurrentRP=@RetRP
                    WHERE CharacterID=@CharacterID;
                END;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RepairInventoryItem;
        THROW;
    END CATCH;
END;
');
GO
ALTER PROCEDURE dbo.RepairItem @CharacterID int,@ItemIDX bigint,@ItemID int,@Price int,
    @MaxEndurance smallint,@CurEndurance smallint,@ConvDivider smallint,@InitEndurance smallint,@RetMoney int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @AccumulatedRP int,@RP int;
    EXEC dbo.RC627_RepairInventoryItem @CharacterID,@ItemIDX,@ItemID,@Price,
        @MaxEndurance,@CurEndurance,@ConvDivider,@InitEndurance,0,@RetMoney OUTPUT,@AccumulatedRP OUTPUT,@RP OUTPUT;
END;
GO
CREATE PROCEDURE dbo.RepairItemRP @CharacterID int,@ItemIDX bigint,@ItemID int,@Price int,
    @MaxEndurance smallint,@CurEndurance smallint,@ConvDivider smallint,@InitEndurance smallint,
    @RetMoney int OUTPUT,@RetAccumulatedRP int OUTPUT,@RetRP int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    EXEC dbo.RC627_RepairInventoryItem @CharacterID,@ItemIDX,@ItemID,@Price,@MaxEndurance,@CurEndurance,
        @ConvDivider,@InitEndurance,1,@RetMoney OUTPUT,@RetAccumulatedRP OUTPUT,@RetRP OUTPUT;
END;
