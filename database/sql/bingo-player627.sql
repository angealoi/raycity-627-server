IF OBJECT_ID(N'dbo.RC627_PlayerBingoCard', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_PlayerBingoCard (
        BingoCardIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        BingoCardID int NOT NULL,
        RewardType tinyint NOT NULL,
        RewardValue int NOT NULL,
        RewardAmount tinyint NOT NULL,
        CardState tinyint NOT NULL DEFAULT (1)
    );
END;
IF OBJECT_ID(N'dbo.RC627_PlayerBingoCell', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_PlayerBingoCell (
        BingoCellIDX bigint IDENTITY(1,1) NOT NULL PRIMARY KEY,
        BingoCardIDX int NOT NULL REFERENCES dbo.RC627_PlayerBingoCard (BingoCardIDX),
        CellNo tinyint NOT NULL,
        BingoCellID int NOT NULL,
        RequiredCount tinyint NOT NULL,
        StampCount tinyint NOT NULL DEFAULT(0),
        CellState tinyint NOT NULL,
        UNIQUE (BingoCardIDX,CellNo)
    );
END;
GO
CREATE PROCEDURE dbo.GetBingoCellList
    @BingoCardIDX int,
    @BingoRewardType tinyint OUTPUT,
    @BingoRewardValue int OUTPUT,
    @BingoRewardAmount tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @BingoRewardType=RewardType,@BingoRewardValue=RewardValue,@BingoRewardAmount=RewardAmount
    FROM dbo.RC627_PlayerBingoCard WHERE BingoCardIDX=@BingoCardIDX;

    SELECT C.BingoCellIDX,C.CellNo,C.BingoCellID,C.RequiredCount,C.StampCount,C.CellState
    FROM dbo.RC627_PlayerBingoCell AS C
    JOIN dbo.RC627_PlayerBingoCard AS P ON P.BingoCardIDX=C.BingoCardIDX
    WHERE P.BingoCardIDX=@BingoCardIDX AND P.CardState=1
    ORDER BY C.CellNo;
END;
GO
CREATE PROCEDURE dbo.SetBingoCardState
    @BingoCardIDX int,
    @BingoCardState tinyint
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ChangeBingoState;
    BEGIN TRY
        UPDATE dbo.RC627_PlayerBingoCard SET CardState=@BingoCardState
        WHERE BingoCardIDX=@BingoCardIDX AND (CardState=1 OR CardState=@BingoCardState);
        IF @@ROWCOUNT=0
            THROW 50621, 'Invalid bingo card state transition.', 1;
        IF @BingoCardState IN (0,2)
            DELETE FROM dbo.BingoCardList WHERE BingoCardIDX=@BingoCardIDX;
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ChangeBingoState;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetStampBingoCell
    @BingoCellIDX bigint,
    @CarInventoryItemIDX bigint,
    @ItemID int
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION StampBingo;
    BEGIN TRY
        DECLARE @CharacterID int;
        SELECT @CharacterID=P.CharacterID
        FROM dbo.RC627_PlayerBingoCell AS C WITH(UPDLOCK,HOLDLOCK)
        JOIN dbo.RC627_PlayerBingoCard AS P WITH(UPDLOCK,HOLDLOCK) ON P.BingoCardIDX=C.BingoCardIDX
        JOIN GameDefinition.dbo.RC627_BingoItem AS D ON D.CardID=P.BingoCardID AND D.Code=C.BingoCellID
        WHERE C.BingoCellIDX=@BingoCellIDX AND P.CardState=1 AND C.StampCount<C.RequiredCount
          AND D.ItemID=@ItemID;
        IF @CharacterID IS NULL
            THROW 50622, 'This bingo cell does not accept another stamp of the supplied item.', 1;
        DELETE FROM dbo.RC_GetInventoryItem
        WHERE CharacterID=@CharacterID AND InventoryItemIDX=@CarInventoryItemIDX AND ItemID=@ItemID;
        IF @@ROWCOUNT<>1
            THROW 50623, 'The bingo stamp item does not exist in this character inventory.', 1;
        UPDATE dbo.RC627_PlayerBingoCell SET StampCount=StampCount+1 WHERE BingoCellIDX=@BingoCellIDX;
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION StampBingo;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.SetBingoReward_Item
    @CharacterID int,
    @BingoCardIDX int,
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
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    DECLARE @OwnTransaction bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @OwnTransaction=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BingoItemReward;
    BEGIN TRY
        DECLARE @Amount int, @Money int, @ItemResult tinyint;
        SELECT @Amount=P.RewardAmount
        FROM dbo.RC627_PlayerBingoCard AS P WITH(UPDLOCK,HOLDLOCK)
        WHERE P.BingoCardIDX=@BingoCardIDX AND P.CharacterID=@CharacterID
          AND P.CardState=1 AND P.RewardType=1 AND P.RewardValue=@ItemID;
        IF @Amount IS NULL OR @Amount<1
        BEGIN
            IF @OwnTransaction=1 COMMIT TRANSACTION;
            RETURN;
        END;
        -- The native GameServer checks required cells and complete lines before requesting the stored reward.
        WHILE @Amount>0
        BEGIN
            EXEC dbo.BuyItem
                @CharacterID=@CharacterID,@CarInventoryIDX=@CarInventoryIDX,@InventoryCellNo=@InventoryCellNo,
                @MaxStackCnt=@MaxStackCnt,@Price=0,@ItemID=@ItemID,@Bonding=@Bonding,
                @Endurance=@Endurance,@Duration=@Duration,@ItemOption1=@ItemOption1,@ItemOption2=@ItemOption2,
                @ItemOption3=@ItemOption3,@CharacterMoney=@Money OUTPUT,@Result=@ItemResult OUTPUT;
            IF @ItemResult<>0
            BEGIN
                IF @OwnTransaction=1 ROLLBACK TRANSACTION;
                ELSE ROLLBACK TRANSACTION BingoItemReward;
                RETURN;
            END;
            SET @Amount-=1;
        END;
        EXEC dbo.SetBingoCardState @BingoCardIDX,2;
        SET @Result=0;
        IF @OwnTransaction=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @OwnTransaction=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BingoItemReward;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetBingoCardList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- a card deleted (state 0) or rewarded (state 2) never shows up, even if a BingoCardList row of it is left over
    SELECT L.BingoCardIDX,L.BingoCardID FROM dbo.BingoCardList AS L
    LEFT JOIN dbo.RC627_PlayerBingoCard AS P ON P.BingoCardIDX=L.BingoCardIDX
    WHERE L.CharacterID=@CharacterID AND ISNULL(P.CardState,1)=1 ORDER BY L.BingoCardIDX;
END;
