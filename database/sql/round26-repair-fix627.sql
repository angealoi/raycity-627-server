-- Round 26 repair fix (2026-11-26; specs-20261125/round26-ui-paths.md section 4).  Installer: install-round26-repair-fix627.py
--
-- 1. dbo.RC627_RepairInventoryItem (behind RepairItem and RepairItemRP) charged the whole @Price (= rate * BuyPrice / 100, the price of a
--    completely worn item) whatever the wear.  The client (GeRepairDlg, CL 0x009386EE) shows the price of the worn part only:
--        cost = (max/100 - cur/100) * rate * BuyPrice / (EnduranceMax/100) / 100          (integer divisions, type 124 reduces to the same)
--    The server hands over @Price = rate * BuyPrice / 100, @ConvDivider = 100, @InitEndurance = EnduranceMax, so
--        charge = (StoredMax/@ConvDivider - StoredCurrent/@ConvDivider) * @Price / (@InitEndurance/@ConvDivider)
--    (@InitEndurance/@ConvDivider = 0 -> the charge is @Price).  Example: rate 20, 8602 (BuyPrice 190300, max 1000), cur 300 -> 7*38060/10 = 26642.
--    "Repair all" is the same packet (PqRepairEndurance carries a list); the server calls RepairItem/RepairItemRP once per item, so it is this procedure.
--    Return contract unchanged: no result set, RETURN 0, OUT values -1 when nothing was repaired (item missing, already full, not enough Rain/RP).
--    Unchanged rules of the old body: stored max 0 falls back to @InitEndurance, @MaxEndurance/@CurEndurance <> 0 override, item must not be expired.
-- 2. GameDefinition: NPC 1001 (590 leftover row of "Ubu") repair rate 0 -> 20, the rate of Korean NPC 5 (same name, same town).
--    The GameServer reads the NPC service list at start: restart it after the install for the rate to show.
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.RC627_RepairInventoryItem @CharacterID int,@ItemIDX bigint,@ItemID int,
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
        DECLARE @InventoryItemIDX bigint,@StoredMaximum int,@StoredCurrent int,@NewMaximum int,@NewCurrent int,@Charge int;
        SELECT @InventoryItemIDX=InventoryItemIDX,@StoredMaximum=MaxEndurance,@StoredCurrent=CurEndurance
        FROM dbo.RC_GetInventoryItem WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID AND ItemIDX=@ItemIDX AND ItemID=@ItemID
          AND (ExpireDate IS NULL OR ExpireDate>GETDATE());
        IF @@ROWCOUNT=1 AND @ExistingMoney IS NOT NULL
        BEGIN
            SET @NewMaximum=CASE WHEN @MaxEndurance>0 THEN @MaxEndurance
                                 WHEN @StoredMaximum>0 THEN @StoredMaximum ELSE @InitEndurance END;
            SET @NewCurrent=CASE WHEN @CurEndurance>0 THEN @CurEndurance ELSE @NewMaximum END;
            IF @NewMaximum>0 AND @NewCurrent<=@NewMaximum AND @NewCurrent>@StoredCurrent
               AND (@InitEndurance=0 OR @NewMaximum<=@InitEndurance)
            BEGIN
                -- the client's formula, in the client's integer order (hundreds of durability worn, share of the full price)
                SET @Charge=CASE WHEN @InitEndurance/@ConvDivider=0 THEN @Price
                    ELSE CONVERT(int,CASE WHEN @NewMaximum/@ConvDivider-@StoredCurrent/@ConvDivider>0
                                          THEN CONVERT(bigint,@NewMaximum/@ConvDivider-@StoredCurrent/@ConvDivider)*@Price/(@InitEndurance/@ConvDivider)
                                          ELSE 0 END) END;
                IF CASE WHEN @PayRP=1 THEN @ExistingRP ELSE @ExistingMoney END>=@Charge
                BEGIN
                    UPDATE dbo.RC_GetInventoryItem SET MaxEndurance=@NewMaximum,CurEndurance=@NewCurrent
                    WHERE InventoryItemIDX=@InventoryItemIDX AND CharacterID=@CharacterID;
                    IF @@ROWCOUNT<>1 THROW 50664, 'The repaired item identifier is ambiguous.',1;
                    SELECT @RetMoney=@ExistingMoney-CASE WHEN @PayRP=0 THEN @Charge ELSE 0 END,
                           @RetRP=@ExistingRP-CASE WHEN @PayRP=1 THEN @Charge ELSE 0 END,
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
GO
-- @@DATA
USE [GameDefinition]
GO
UPDATE dbo.RC_QuestNPCJobList SET Param1 = 20 WHERE QuestNpcId = 1001 AND JobId = 3 AND Param1 = 0;
GO
