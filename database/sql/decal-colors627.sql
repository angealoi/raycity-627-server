CREATE PROCEDURE dbo.SetDecalColor @ItemIDX bigint,@DecalColor1 int,@DecalColor2 int,@DecalColor3 int,
    @CarInventoryItemIDX1 bigint,@CarInventoryItemIDX2 bigint,@CarInventoryItemIDX3 bigint
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION DyeEquipmentDecal;
    BEGIN TRY
        DECLARE @CharacterID bigint,@Target bigint,@Old1 int,@Old2 int,@Old3 int;
        SELECT @CharacterID=E.CharacterID,@Target=E.InventoryItemIDX,
               @Old1=E.ItemOption1,@Old2=E.ItemOption2,@Old3=E.ItemOption3
        FROM dbo.RC_GetInventoryItem AS E WITH(UPDLOCK,HOLDLOCK)
        JOIN dbo.RC_CarInventoryList AS I
          ON I.InventoryItemIDX=E.CarInventoryIDX AND I.CharacterID=E.CharacterID
        WHERE E.ItemIDX=@ItemIDX AND I.InventoryType=1 AND E.InventoryCellNo IN(18,20,21,22,23);
        IF @@ROWCOUNT<>1 THROW 50665, 'The equipped decal was not uniquely found.',1;

        DECLARE @Changes TABLE(DyeIDX bigint NOT NULL,ColorID int NOT NULL,OldColorID int NOT NULL);
        INSERT @Changes(DyeIDX,ColorID,OldColorID)
        VALUES(@CarInventoryItemIDX1,@DecalColor1,@Old1),
              (@CarInventoryItemIDX2,@DecalColor2,@Old2),
              (@CarInventoryItemIDX3,@DecalColor3,@Old3);
        DECLARE @Expected int=(SELECT COUNT(*) FROM @Changes WHERE DyeIDX<>0);
        IF @Expected<>(SELECT COUNT(DISTINCT DyeIDX) FROM @Changes WHERE DyeIDX<>0)
           OR EXISTS(SELECT 1 FROM @Changes WHERE DyeIDX=@Target OR DyeIDX<0)
            THROW 50666, 'A dye may only be consumed once.',1;
        IF (@Expected<>0 OR @DecalColor1<>0 OR @DecalColor2<>0 OR @DecalColor3<>0)
           AND EXISTS(SELECT 1 FROM @Changes WHERE DyeIDX=0 AND ColorID<>OldColorID)
            THROW 50667, 'A matching dye is required for a changed color.',1;

        DELETE P
        FROM dbo.RC_GetInventoryItem AS P
        JOIN @Changes AS C ON C.DyeIDX=P.InventoryItemIDX AND C.ColorID=P.ItemID
        JOIN dbo.RC_CharacterInfo AS Racer ON Racer.CharacterID=P.CharacterID AND Racer.GarageIDX=P.CarInventoryIDX
        WHERE C.DyeIDX<>0 AND P.CharacterID=@CharacterID
          AND (P.ExpireDate IS NULL OR P.ExpireDate>GETDATE())
          AND EXISTS(SELECT 1 FROM GameDefinition.dbo.RC_GetItemList WHERE id=P.ItemID AND Type=101);
        IF @@ROWCOUNT<>@Expected THROW 50668, 'An owned color item was missing or incompatible.',1;
        UPDATE dbo.RC_GetInventoryItem
        SET ItemOption1=@DecalColor1,ItemOption2=@DecalColor2,ItemOption3=@DecalColor3
        WHERE InventoryItemIDX=@Target AND CharacterID=@CharacterID;
        IF @@ROWCOUNT<>1 THROW 50669, 'The equipped decal changed during the operation.',1;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION DyeEquipmentDecal;
        THROW;
    END CATCH;
END;
