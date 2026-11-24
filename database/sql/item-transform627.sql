USE GameDB00;
GO
IF CONVERT(int, SERVERPROPERTY('IsLocalDB')) <> 1
    THROW 50100, 'Expected the isolated local game database.', 1;
IF TYPE_ID(N'dbo.RC627_TransformMaterials') IS NULL
    EXEC(N'CREATE TYPE dbo.RC627_TransformMaterials AS TABLE (
        Ordinal tinyint NOT NULL PRIMARY KEY, ItemID int NOT NULL, CellNo tinyint NOT NULL,
        InventoryItemIDX bigint NOT NULL, ItemIDX bigint NULL
    );');
IF TYPE_ID(N'dbo.RC627_TransformProducts') IS NULL
    EXEC(N'CREATE TYPE dbo.RC627_TransformProducts AS TABLE (
        Ordinal tinyint NOT NULL PRIMARY KEY, CellNo tinyint NOT NULL, Quantity tinyint NOT NULL,
        ItemID int NOT NULL, Bonding tinyint NOT NULL, Endurance smallint NOT NULL,
        Duration smallint NOT NULL, Option1 int NOT NULL, Option2 int NOT NULL, Option3 int NOT NULL
    );');
GO
CREATE OR ALTER PROCEDURE dbo.ApplyItemTransform627
    @CharacterID int, @MoneyDelta int, @Source int, @Destination int,
    @Materials dbo.RC627_TransformMaterials READONLY,
    @Products dbo.RC627_TransformProducts READONLY,
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    SET @CharacterMoney = 0;
    SET @Result = 1;

    IF @MoneyDelta IS NULL
       OR NOT EXISTS (SELECT 1 FROM @Materials WHERE Ordinal=0)
       OR EXISTS (SELECT 1 FROM @Materials WHERE InventoryItemIDX<=0 OR ItemID<=0)
       OR EXISTS (SELECT InventoryItemIDX FROM @Materials GROUP BY InventoryItemIDX HAVING COUNT(*)>1)
       OR EXISTS (SELECT 1 FROM @Products WHERE Quantity=0 OR ItemID<=0 OR Endurance<0)
        RETURN;

    -- The lottery handler uses product ID 0 for a Rain-only outcome.
    IF @MoneyDelta>0 AND (
        (SELECT COUNT(*) FROM @Materials)<>1 OR EXISTS (SELECT 1 FROM @Products)
        OR NOT EXISTS (
            SELECT 1 FROM @Materials AS M
            JOIN GameDefinition.dbo.RC627_TransformSteps AS I
              ON I.ItemID=M.ItemID AND I.ProcessKind=1 AND I.Ordinal=0 AND I.Quantity=1
            JOIN GameDefinition.dbo.RC_ItemTransform AS H ON H.ItemId=I.RecipeID AND H.Unknow1=3
            JOIN GameDefinition.dbo.RC627_TransformSteps AS R
              ON R.RecipeID=I.RecipeID AND R.ProcessKind=3 AND R.Ordinal=1
             AND R.ItemID=0 AND R.Quantity=@MoneyDelta AND R.Weight>0
            WHERE H.Unknow2=0 AND NOT EXISTS (
                SELECT 1 FROM GameDefinition.dbo.RC627_TransformSteps AS E
                 WHERE E.RecipeID=I.RecipeID AND E.Ordinal>1
            )
        )
    )
        RETURN;

    BEGIN TRANSACTION;
    BEGIN TRY
        DECLARE @Balance int, @Garage bigint, @Warehouse bigint, @GarageSize int,
                @SourceSize int, @DestinationSize int, @Now datetime=GETDATE();
        -- Lock the character before validating or changing money and inventory.
        SELECT @Balance=CharacterMoney, @Garage=GarageIDX, @GarageSize=InventorySize
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        IF @Balance IS NULL OR CONVERT(bigint,@Balance)+@MoneyDelta NOT BETWEEN 0 AND 2147483647
        BEGIN
            SET @CharacterMoney=COALESCE(@Balance,0);
            COMMIT TRANSACTION;
            RETURN;
        END;
        SET @CharacterMoney=@Balance;

        SELECT @Warehouse=InventoryIDX FROM dbo.RC627_CharacterWarehouse WHERE CharacterID=@CharacterID;
        SELECT @SourceSize=CASE WHEN @Source IN (@Garage,@Warehouse) THEN @GarageSize END,
               @DestinationSize=CASE WHEN @Destination IN (@Garage,@Warehouse) THEN @GarageSize END;
        SELECT @SourceSize=V.CarInventorySize
          FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
            ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
         WHERE L.InventoryItemIDX=@Source AND L.CharacterID=@CharacterID AND L.InventoryType=2;
        SELECT @DestinationSize=V.CarInventorySize
          FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V
            ON V.CarIDX=L.CarIDX AND V.CharacterID=L.CharacterID
         WHERE L.InventoryItemIDX=@Destination AND L.CharacterID=@CharacterID AND L.InventoryType=2;

        IF @SourceSize IS NULL OR @DestinationSize IS NULL OR EXISTS (
            SELECT 1 FROM @Materials AS M
            LEFT JOIN dbo.RC_GetInventoryItem AS I WITH (UPDLOCK,HOLDLOCK)
              ON I.InventoryItemIDX=M.InventoryItemIDX AND I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Source
             AND I.InventoryCellNo=M.CellNo AND I.ItemID=M.ItemID AND (M.ItemIDX IS NULL OR I.ItemIDX=M.ItemIDX)
            WHERE M.CellNo>=@SourceSize OR I.InventoryItemIDX IS NULL OR I.ExpireDate<=@Now
        ) OR EXISTS (
            SELECT 1 FROM @Products AS P
            LEFT JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=P.ItemID
            WHERE P.CellNo>=@DestinationSize OR D.id IS NULL
        ) OR EXISTS (
            SELECT CellNo FROM @Products GROUP BY CellNo HAVING MIN(ItemID)<>MAX(ItemID)
        )
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        DECLARE @Slots TABLE (CellNo tinyint PRIMARY KEY, ItemID int NOT NULL, Quantity int NOT NULL);
        INSERT @Slots SELECT CellNo,MIN(ItemID),SUM(CONVERT(int,Quantity)) FROM @Products GROUP BY CellNo;
        -- A destination in the source inventory can reuse a cell emptied by the recipe.
        IF EXISTS (
            SELECT 1 FROM @Slots AS S
            JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=S.ItemID
            OUTER APPLY (
                SELECT COUNT(*) AS Remaining, MIN(I.ItemID) AS FirstItem, MAX(I.ItemID) AS LastItem
                  FROM dbo.RC_GetInventoryItem AS I WITH (UPDLOCK,HOLDLOCK)
                 WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Destination AND I.InventoryCellNo=S.CellNo
                   AND NOT EXISTS (SELECT 1 FROM @Materials AS M WHERE M.InventoryItemIDX=I.InventoryItemIDX)
            ) AS Occupied
            WHERE S.Quantity + Occupied.Remaining > CASE WHEN D.MaxStackCnt>1 THEN D.MaxStackCnt ELSE 1 END
               OR (Occupied.Remaining>0 AND (Occupied.FirstItem<>S.ItemID OR Occupied.LastItem<>S.ItemID))
        )
        BEGIN
            COMMIT TRANSACTION;
            RETURN;
        END;

        DELETE I FROM dbo.RC_GetInventoryItem AS I
        JOIN @Materials AS M ON M.InventoryItemIDX=I.InventoryItemIDX
        WHERE I.CharacterID=@CharacterID AND I.CarInventoryIDX=@Source;
        IF @@ROWCOUNT<>(SELECT COUNT(*) FROM @Materials)
            THROW 50101, 'The selected material rows changed during the transformation.', 1;

        DECLARE @Created TABLE (InventoryItemIDX bigint NOT NULL PRIMARY KEY);
        WITH Units AS (
            SELECT Ordinal, 1 AS UnitNo FROM @Products
            UNION ALL
            SELECT U.Ordinal, U.UnitNo+1 FROM Units AS U JOIN @Products AS P ON P.Ordinal=U.Ordinal
            WHERE U.UnitNo<P.Quantity
        )
        INSERT dbo.RC_GetInventoryItem (
            CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding
        )
        OUTPUT inserted.InventoryItemIDX INTO @Created
        SELECT @CharacterID,@Destination,P.CellNo,0,P.ItemID,P.Endurance,P.Endurance,
               CASE WHEN P.Duration>0 THEN DATEADD(day,P.Duration,@Now) ELSE CONVERT(datetime,'20790606',112) END,
               P.Option1,P.Option2,P.Option3,P.Bonding
          FROM Units AS U JOIN @Products AS P ON P.Ordinal=U.Ordinal
        OPTION (MAXRECURSION 255);

        UPDATE I SET ItemIDX=I.InventoryItemIDX
          FROM dbo.RC_GetInventoryItem AS I JOIN @Created AS C ON C.InventoryItemIDX=I.InventoryItemIDX;
        IF @MoneyDelta<>0
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@Balance+@MoneyDelta WHERE CharacterID=@CharacterID;
        SET @CharacterMoney=@Balance+@MoneyDelta;
        SET @Result=0;
        COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF XACT_STATE()<>0 ROLLBACK TRANSACTION;
        THROW;
    END CATCH;
END;
GO
-- Native parameter order follows DbSpItemTransform's output parameters.
CREATE OR ALTER PROCEDURE dbo.SetSingleItemTransform
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT,
    @CharacterID int, @ReqMoney int, @SrcCarInventoryIDX int, @RwdCarInventoryIDX int,
    @_MA_SrcItemID int, @_MA_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint, @_MA_SrcItemIDX bigint,
    @_00_RwdInventoryCellNo tinyint, @_00_RewAmount tinyint, @_00_RwdItemID int,
    @_00_RwdBonding tinyint, @_00_RwdEndurance smallint, @_00_RwdDuration smallint,
    @_00_RwdItemOption1 int, @_00_RwdItemOption2 int, @_00_RwdItemOption3 int,
    @_01_RwdInventoryCellNo tinyint, @_01_RewAmount tinyint, @_01_RwdItemID int,
    @_01_RwdBonding tinyint, @_01_RwdEndurance smallint, @_01_RwdDuration smallint,
    @_01_RwdItemOption1 int, @_01_RwdItemOption2 int, @_01_RwdItemOption3 int,
    @_02_RwdInventoryCellNo tinyint, @_02_RewAmount tinyint, @_02_RwdItemID int,
    @_02_RwdBonding tinyint, @_02_RwdEndurance smallint, @_02_RwdDuration smallint,
    @_02_RwdItemOption1 int, @_02_RwdItemOption2 int, @_02_RwdItemOption3 int
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Materials dbo.RC627_TransformMaterials, @Products dbo.RC627_TransformProducts;
    INSERT @Materials VALUES (0,@_MA_SrcItemID,@_MA_SrcInventoryCellNo,@_MA_SrcCarInventoryItemIDX,@_MA_SrcItemIDX);
    INSERT @Products
    SELECT Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3
    FROM (VALUES
        (0,@_00_RwdInventoryCellNo,@_00_RewAmount,@_00_RwdItemID,@_00_RwdBonding,@_00_RwdEndurance,@_00_RwdDuration,@_00_RwdItemOption1,@_00_RwdItemOption2,@_00_RwdItemOption3),
        (1,@_01_RwdInventoryCellNo,@_01_RewAmount,@_01_RwdItemID,@_01_RwdBonding,@_01_RwdEndurance,@_01_RwdDuration,@_01_RwdItemOption1,@_01_RwdItemOption2,@_01_RwdItemOption3),
        (2,@_02_RwdInventoryCellNo,@_02_RewAmount,@_02_RwdItemID,@_02_RwdBonding,@_02_RwdEndurance,@_02_RwdDuration,@_02_RwdItemOption1,@_02_RwdItemOption2,@_02_RwdItemOption3)
    ) AS P(Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
    WHERE Quantity<>0 OR ItemID<>0;
    EXEC dbo.ApplyItemTransform627 @CharacterID,@ReqMoney,@SrcCarInventoryIDX,@RwdCarInventoryIDX,
         @Materials,@Products,@CharacterMoney OUTPUT,@Result OUTPUT;
END;
GO
CREATE OR ALTER PROCEDURE dbo.SetItemTransform
    @CharacterMoney int OUTPUT, @Result tinyint OUTPUT,
    @CharacterID int, @ReqMoney int, @SrcCarInventoryIDX int, @RwdCarInventoryIDX int,
    @_MA_SrcItemID int, @_0x_SrcItemID int, @_1x_SrcItemID int,
    @_MA_SrcInventoryCellNo tinyint, @_0x_SrcInventoryCellNo tinyint, @_1x_SrcInventoryCellNo tinyint,
    @_MA_SrcCarInventoryItemIDX bigint,
    @_00_SrcCarInventoryItemIDX bigint, @_01_SrcCarInventoryItemIDX bigint, @_02_SrcCarInventoryItemIDX bigint,
    @_03_SrcCarInventoryItemIDX bigint, @_04_SrcCarInventoryItemIDX bigint, @_05_SrcCarInventoryItemIDX bigint,
    @_06_SrcCarInventoryItemIDX bigint, @_07_SrcCarInventoryItemIDX bigint, @_08_SrcCarInventoryItemIDX bigint,
    @_09_SrcCarInventoryItemIDX bigint, @_10_SrcCarInventoryItemIDX bigint, @_11_SrcCarInventoryItemIDX bigint,
    @_12_SrcCarInventoryItemIDX bigint, @_13_SrcCarInventoryItemIDX bigint, @_14_SrcCarInventoryItemIDX bigint,
    @_15_SrcCarInventoryItemIDX bigint, @_16_SrcCarInventoryItemIDX bigint, @_17_SrcCarInventoryItemIDX bigint,
    @_18_SrcCarInventoryItemIDX bigint, @_19_SrcCarInventoryItemIDX bigint,
    @_00_RwdInventoryCellNo tinyint, @_00_RewAmount tinyint, @_00_RwdItemID int,
    @_00_RwdBonding tinyint, @_00_RwdEndurance smallint, @_00_RwdDuration smallint,
    @_00_RwdItemOption1 int, @_00_RwdItemOption2 int, @_00_RwdItemOption3 int,
    @_01_RwdInventoryCellNo tinyint, @_01_RewAmount tinyint, @_01_RwdItemID int,
    @_01_RwdBonding tinyint, @_01_RwdEndurance smallint, @_01_RwdDuration smallint,
    @_01_RwdItemOption1 int, @_01_RwdItemOption2 int, @_01_RwdItemOption3 int,
    @_02_RwdInventoryCellNo tinyint, @_02_RewAmount tinyint, @_02_RwdItemID int,
    @_02_RwdBonding tinyint, @_02_RwdEndurance smallint, @_02_RwdDuration smallint,
    @_02_RwdItemOption1 int, @_02_RwdItemOption2 int, @_02_RwdItemOption3 int
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @Materials dbo.RC627_TransformMaterials, @Products dbo.RC627_TransformProducts;
    INSERT @Materials VALUES (0,@_MA_SrcItemID,@_MA_SrcInventoryCellNo,@_MA_SrcCarInventoryItemIDX,NULL);
    INSERT @Materials
    SELECT Ordinal,ItemID,CellNo,InventoryItemIDX,NULL
    FROM (VALUES
        (1,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_00_SrcCarInventoryItemIDX),
        (2,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_01_SrcCarInventoryItemIDX),
        (3,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_02_SrcCarInventoryItemIDX),
        (4,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_03_SrcCarInventoryItemIDX),
        (5,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_04_SrcCarInventoryItemIDX),
        (6,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_05_SrcCarInventoryItemIDX),
        (7,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_06_SrcCarInventoryItemIDX),
        (8,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_07_SrcCarInventoryItemIDX),
        (9,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_08_SrcCarInventoryItemIDX),
        (10,@_0x_SrcItemID,@_0x_SrcInventoryCellNo,@_09_SrcCarInventoryItemIDX),
        (11,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_10_SrcCarInventoryItemIDX),
        (12,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_11_SrcCarInventoryItemIDX),
        (13,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_12_SrcCarInventoryItemIDX),
        (14,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_13_SrcCarInventoryItemIDX),
        (15,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_14_SrcCarInventoryItemIDX),
        (16,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_15_SrcCarInventoryItemIDX),
        (17,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_16_SrcCarInventoryItemIDX),
        (18,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_17_SrcCarInventoryItemIDX),
        (19,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_18_SrcCarInventoryItemIDX),
        (20,@_1x_SrcItemID,@_1x_SrcInventoryCellNo,@_19_SrcCarInventoryItemIDX)
    ) AS M(Ordinal,ItemID,CellNo,InventoryItemIDX)
    WHERE InventoryItemIDX<>0;
    INSERT @Products
    SELECT Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3
    FROM (VALUES
        (0,@_00_RwdInventoryCellNo,@_00_RewAmount,@_00_RwdItemID,@_00_RwdBonding,@_00_RwdEndurance,@_00_RwdDuration,@_00_RwdItemOption1,@_00_RwdItemOption2,@_00_RwdItemOption3),
        (1,@_01_RwdInventoryCellNo,@_01_RewAmount,@_01_RwdItemID,@_01_RwdBonding,@_01_RwdEndurance,@_01_RwdDuration,@_01_RwdItemOption1,@_01_RwdItemOption2,@_01_RwdItemOption3),
        (2,@_02_RwdInventoryCellNo,@_02_RewAmount,@_02_RwdItemID,@_02_RwdBonding,@_02_RwdEndurance,@_02_RwdDuration,@_02_RwdItemOption1,@_02_RwdItemOption2,@_02_RwdItemOption3)
    ) AS P(Ordinal,CellNo,Quantity,ItemID,Bonding,Endurance,Duration,Option1,Option2,Option3)
    WHERE Quantity<>0 OR ItemID<>0;
    EXEC dbo.ApplyItemTransform627 @CharacterID,@ReqMoney,@SrcCarInventoryIDX,@RwdCarInventoryIDX,
         @Materials,@Products,@CharacterMoney OUTPUT,@Result OUTPUT;
    -- PqBindItem and PqCookItem gate their success path on the SQL return value.
    RETURN @Result;
END;
