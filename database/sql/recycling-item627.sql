CREATE PROCEDURE dbo.RecyclingItem
    @CarInventoryIDX int,@TargetCarInventoryItemIDX bigint,@TargetItemIDX bigint,@TargetItemID int,
    /* RAW_PARAMETERS */
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    DECLARE @Materials TABLE (InventoryItemIDX bigint,ItemIDX bigint,ItemID int);
    INSERT @Materials VALUES /* RAW_ROWS */;
    DELETE @Materials WHERE InventoryItemIDX=0 AND ItemIDX=0 AND ItemID=0;
    DECLARE @Count int=(SELECT COUNT(*) FROM @Materials);
    IF EXISTS (SELECT 1 FROM @Materials WHERE InventoryItemIDX<=0 OR ItemIDX<=0 OR ItemID<=0
                OR InventoryItemIDX=@TargetCarInventoryItemIDX)
       OR @Count<>(SELECT COUNT(DISTINCT InventoryItemIDX) FROM @Materials) RETURN;

    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION RecycleInventoryItem;
    BEGIN TRY
        DECLARE @CharacterID int,@Required int,@MaterialID int,@Init int,@Max int,@Current int,@Type int;
        SELECT @CharacterID=CharacterID FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
        WHERE GarageIDX=@CarInventoryIDX;
        IF @@ROWCOUNT<>1
        BEGIN
            IF @Own=1 COMMIT TRANSACTION;
            RETURN;
        END;
        SELECT @Required=MaterialCount,@MaterialID=MaterialItemID
        FROM GameDefinition.dbo.RC627_RepairRecipe WHERE TargetItemID=@TargetItemID;
        SELECT @Type=Type FROM GameDefinition.dbo.RC_GetItemList WHERE id=@MaterialID;
        SELECT @Init=EnduranceMax FROM GameDefinition.dbo.RC_GetItemList WHERE id=@TargetItemID;
        SELECT @Max=I.MaxEndurance,@Current=I.CurEndurance
        FROM dbo.RC_GetInventoryItem AS I WITH(UPDLOCK,HOLDLOCK)
        WHERE I.InventoryItemIDX=@TargetCarInventoryItemIDX AND I.ItemIDX=@TargetItemIDX AND I.ItemID=@TargetItemID
          AND I.CharacterID=@CharacterID AND (I.ExpireDate IS NULL OR I.ExpireDate>GETDATE())
          AND (I.CarInventoryIDX=@CarInventoryIDX OR EXISTS(
             SELECT 1 FROM dbo.RC_CarInventoryList AS E
             WHERE E.InventoryItemIDX=I.CarInventoryIDX AND E.CharacterID=@CharacterID AND E.InventoryType=1));
        IF @Count=@Required AND @Init>0 AND @Max IS NOT NULL AND (@Max<@Init OR @Current<@Init)
           AND NOT EXISTS (
              SELECT 1 FROM @Materials AS M
              WHERE M.ItemID<>@MaterialID AND (ISNULL(@Type,0)<>12 OR NOT EXISTS (
                  SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=M.ItemID AND Type=12))
           )
        BEGIN
            DELETE I
            FROM dbo.RC_GetInventoryItem AS I
            JOIN @Materials AS M ON M.InventoryItemIDX=I.InventoryItemIDX AND M.ItemIDX=I.ItemIDX AND M.ItemID=I.ItemID
            WHERE I.CharacterID=@CharacterID AND (I.ExpireDate IS NULL OR I.ExpireDate>GETDATE())
              AND (I.CarInventoryIDX=@CarInventoryIDX OR EXISTS(
                 SELECT 1 FROM dbo.RC_CarInventoryList AS E
                 WHERE E.InventoryItemIDX=I.CarInventoryIDX AND E.CharacterID=@CharacterID AND E.InventoryType=1));
            IF @@ROWCOUNT<>@Required
            BEGIN
                IF @Own=1 ROLLBACK TRANSACTION;
                ELSE ROLLBACK TRANSACTION RecycleInventoryItem;
                RETURN;
            END;
            UPDATE dbo.RC_GetInventoryItem
            SET MaxEndurance=@Init,CurEndurance=@Init
            WHERE InventoryItemIDX=@TargetCarInventoryItemIDX AND CharacterID=@CharacterID;
            IF @@ROWCOUNT<>1 THROW 50670, 'The target item moved during regeneration.',1;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION RecycleInventoryItem;
        THROW;
    END CATCH;
END;
