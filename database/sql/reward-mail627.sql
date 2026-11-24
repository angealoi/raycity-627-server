IF OBJECT_ID(N'dbo.RC627_Mail',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_Mail (
        MailIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        FromCharacterID int NOT NULL DEFAULT(0),
        SenderName nvarchar(50) NOT NULL DEFAULT(N''),
        RewardSource tinyint NOT NULL DEFAULT(0),
        MailType tinyint NOT NULL,
        Subject nvarchar(160) NOT NULL,
        Content nvarchar(2000) NOT NULL,
        ReceiveDate smalldatetime NOT NULL DEFAULT(GETDATE()),
        MailState tinyint NOT NULL DEFAULT(2),
        MoneyType tinyint NOT NULL DEFAULT(0),
        AttachMoney int NOT NULL DEFAULT(0),
        ItemID int NOT NULL DEFAULT(0),
        Bonding tinyint NOT NULL DEFAULT(0),
        MaxEndurance smallint NOT NULL DEFAULT(0),
        CurEndurance smallint NOT NULL DEFAULT(0),
        ExpireDate smalldatetime NOT NULL DEFAULT('20790606'),
        ItemOption1 int NOT NULL DEFAULT(0),
        ItemOption2 int NOT NULL DEFAULT(0),
        ItemOption3 int NOT NULL DEFAULT(0),
        ItemClaimed bit NOT NULL DEFAULT(0),
        MoneyClaimed bit NOT NULL DEFAULT(0)
    );
    CREATE INDEX IX_RC627_Mail_Recipient ON dbo.RC627_Mail(CharacterID,MailIDX DESC);
END;
GO
CREATE PROCEDURE dbo.GiftRewardMail
    @CharacterID int,
    @RewardSource tinyint,
    @MailType tinyint,
    @Subject nvarchar(160),
    @Content nvarchar(2000),
    @AttachMentType tinyint,
    @AttachMentMoney int,
    @ItemID int,
    @Bonding tinyint,
    @MaxEndurance smallint,
    @CurEndurance smallint,
    @Duration smallint,
    @ItemOption1 int,
    @ItemOption2 int,
    @ItemOption3 int
AS
BEGIN
    SET NOCOUNT ON;
    IF @AttachMentType>3 OR @AttachMentMoney<0 OR @MaxEndurance<0 OR @CurEndurance<0 OR
       @CurEndurance>@MaxEndurance
        THROW 50656, 'Invalid reward attachment.',1;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID)
        THROW 50657, 'The reward recipient does not exist.',1;
    INSERT dbo.RC627_Mail (
        CharacterID,RewardSource,MailType,Subject,Content,AttachMoney,ItemID,Bonding,
        MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3
    ) VALUES (
        @CharacterID,@RewardSource,@MailType,COALESCE(@Subject,N''),COALESCE(@Content,N''),
        CASE WHEN @AttachMentType IN(1,3) THEN @AttachMentMoney ELSE 0 END,
        CASE WHEN @AttachMentType IN(2,3) THEN @ItemID ELSE 0 END,
        @Bonding,@MaxEndurance,@CurEndurance,
        CASE WHEN @Duration>0 THEN CONVERT(smalldatetime,DATEADD(day,@Duration,GETDATE())) ELSE '20790606' END,
        @ItemOption1,@ItemOption2,@ItemOption3
    );
END;
GO
CREATE PROCEDURE dbo.GetMailList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT MailIDX,FromCharacterID,SenderName,Subject,Content,ReceiveDate,MailType,MailState,
           CONVERT(tinyint,CASE WHEN AttachMoney>0 AND MoneyClaimed=0 THEN 1 ELSE 0 END
                         +CASE WHEN ItemID>0 AND ItemClaimed=0 THEN 2 ELSE 0 END) AS AttachmentType,
           CASE WHEN MoneyClaimed=0 THEN AttachMoney ELSE 0 END AS AttachmentMoney,MoneyType
    FROM dbo.RC627_Mail WHERE CharacterID=@CharacterID AND MailState IN(1,2)
    ORDER BY MailIDX DESC;
END;
GO
CREATE PROCEDURE dbo.GetAttachmentItem
    @MailIDX int,
    @CarInventoryIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(bigint,M.MailIDX) AS AttachmentIDX,M.ItemID,M.MaxEndurance,M.CurEndurance,
           M.ExpireDate,M.ItemOption1,M.ItemOption2,M.ItemOption3
    FROM dbo.RC627_Mail AS M
    WHERE M.MailIDX=@MailIDX AND M.ItemID>0 AND M.ItemClaimed=0 AND M.MailState IN(1,2)
      AND (EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WHERE InventoryItemIDX=@CarInventoryIDX AND CharacterID=M.CharacterID)
           OR EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE GarageIDX=@CarInventoryIDX AND CharacterID=M.CharacterID)
           OR EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WHERE InventoryIDX=@CarInventoryIDX AND CharacterID=M.CharacterID));
END;
GO
CREATE PROCEDURE dbo.GetAttachmentItemID
    @MailIDX int,
    @CarInventoryIDX int,
    @ItemID int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @ItemID=0;
    SELECT @ItemID=M.ItemID FROM dbo.RC627_Mail AS M
    WHERE M.MailIDX=@MailIDX AND M.ItemID>0 AND M.ItemClaimed=0 AND M.MailState IN(1,2)
      AND (EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WHERE InventoryItemIDX=@CarInventoryIDX AND CharacterID=M.CharacterID)
           OR EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE GarageIDX=@CarInventoryIDX AND CharacterID=M.CharacterID)
           OR EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse WHERE InventoryIDX=@CarInventoryIDX AND CharacterID=M.CharacterID));
END;
GO
CREATE PROCEDURE dbo.MoveAttachMoney2CharacterMoney
    @CharacterID int,
    @MailIDX int,
    @RetMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @RetMoney=0;
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ClaimMailMoney;
    BEGIN TRY
        DECLARE @Amount int,@Balance int;
        SELECT @Balance=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        SELECT @Amount=AttachMoney FROM dbo.RC627_Mail WITH(UPDLOCK,HOLDLOCK)
        WHERE MailIDX=@MailIDX AND CharacterID=@CharacterID AND MoneyClaimed=0
              AND MoneyType=0 AND MailState IN(1,2);
        IF @Amount>0 AND @Balance<=2147483647-@Amount
        BEGIN
            SET @RetMoney=@Balance+@Amount;
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@RetMoney WHERE CharacterID=@CharacterID;
            UPDATE dbo.RC627_Mail SET MoneyClaimed=1 WHERE MailIDX=@MailIDX;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ClaimMailMoney;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.MoveAttachItem2CarInventory
    @CharacterID int,
    @MailIDX int,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @RetMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @RetMoney=0;
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ClaimMailItem;
    BEGIN TRY
        DECLARE @ItemID int,@MaxStackCnt tinyint,@Bonding tinyint,@MaxEndurance smallint,@CurEndurance smallint,
                @ExpireDate smalldatetime,@Option1 int,@Option2 int,@Option3 int;
        SELECT @RetMoney=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        SELECT @ItemID=ItemID,@Bonding=Bonding,@MaxEndurance=MaxEndurance,@CurEndurance=CurEndurance,
               @ExpireDate=ExpireDate,@Option1=ItemOption1,@Option2=ItemOption2,@Option3=ItemOption3
        FROM dbo.RC627_Mail WITH(UPDLOCK,HOLDLOCK)
        WHERE MailIDX=@MailIDX AND CharacterID=@CharacterID AND ItemClaimed=0 AND MailState IN(1,2) AND ItemID>0;
        SELECT @MaxStackCnt=CASE WHEN MaxStackCnt BETWEEN 0 AND 255 THEN CONVERT(tinyint,MaxStackCnt) END FROM GameDefinition.dbo.RC_GetItemList WHERE ID=@ItemID;
        IF @ItemID IS NOT NULL AND @MaxStackCnt IS NOT NULL AND @ExpireDate>=GETDATE()
        BEGIN
            DECLARE @Before bigint,@NewItem bigint;
            SELECT @Before=ISNULL(MAX(InventoryItemIDX),0)
            FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                  AND InventoryCellNo=@InventoryCellNo;
            EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,@ItemID,
               @Bonding,@MaxEndurance,0,@Option1,@Option2,@Option3,@RetMoney OUTPUT,@Result OUTPUT;
            IF @Result=0
            BEGIN
                SELECT @NewItem=MAX(InventoryItemIDX) FROM dbo.RC_GetInventoryItem
                WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo
                      AND ItemID=@ItemID AND InventoryItemIDX>@Before;
                IF @NewItem IS NULL THROW 50658,'The claimed attachment inventory row is missing.',1;
                UPDATE dbo.RC_GetInventoryItem SET CurEndurance=@CurEndurance,ExpireDate=@ExpireDate
                WHERE InventoryItemIDX=@NewItem;
                UPDATE dbo.RC627_Mail SET ItemClaimed=1 WHERE MailIDX=@MailIDX;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION ClaimMailItem;
        THROW;
    END CATCH;
END;
