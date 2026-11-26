IF OBJECT_ID(N'dbo.RC627_Auction',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_Auction (
        AuctionIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        SellerID int NOT NULL,
        SellerName nvarchar(50) NOT NULL,
        ItemID int NOT NULL,
        ItemAmount tinyint NOT NULL,
        SellPrice int NOT NULL,
        RegistrationTax int NOT NULL,
        EndsAt smalldatetime NOT NULL,
        State tinyint NOT NULL DEFAULT(1),
        BuyerID int NULL,
        SellerMailIDX int NULL,
        ClosedAt smalldatetime NULL
    );
    CREATE TABLE dbo.RC627_AuctionEscrow (
        AuctionIDX int NOT NULL REFERENCES dbo.RC627_Auction(AuctionIDX),
        SourceInventoryItemIDX bigint NOT NULL,
        ItemIDX bigint NOT NULL,
        MaxEndurance smallint NOT NULL,
        CurEndurance smallint NOT NULL,
        ItemOption1 int NOT NULL,
        ItemOption2 int NOT NULL,
        ItemOption3 int NOT NULL,
        ExpireDate smalldatetime NOT NULL,
        Bonding tinyint NOT NULL,
        CONSTRAINT PK_RC627_AuctionEscrow PRIMARY KEY(AuctionIDX,SourceInventoryItemIDX)
    );
END;
GO
CREATE PROCEDURE dbo.SetAuctionItem @CharacterID int,@CharacterName nvarchar(50),@CarInventoryIDX int,
    @InventoryCellNo tinyint,@ItemID int,@ItemAmount tinyint,@SellPrice int,@Duration int,@Tax int,
    @AuctionIDX int OUTPUT,@RetMoney int OUTPUT,@Result int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @AuctionIDX=0,@RetMoney=0,@Result=1;
    IF @Duration NOT IN(12,24,48) OR @SellPrice<=0 OR @ItemAmount NOT BETWEEN 1 AND 10 RETURN;
    -- The 580 client charges max(price*f/100,300*f) (f=1,2,4 for 12/24/48h); the 627 KR client charges
    -- max(price/100,300) whatever the duration. Either amount is accepted and @Tax is what is debited.
    DECLARE @Factor int=@Duration/12,@Found int;
    DECLARE @Legacy bigint=CONVERT(bigint,@SellPrice)*@Factor/100,@Domestic bigint=CONVERT(bigint,@SellPrice)/100;
    SELECT @Legacy=CASE WHEN @Legacy<300*@Factor THEN 300*@Factor ELSE @Legacy END,
           @Domestic=CASE WHEN @Domestic<300 THEN 300 ELSE @Domestic END;
    IF @Tax<>@Legacy AND @Tax<>@Domestic RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AuctionRegistration;
    BEGIN TRY
        SELECT @RetMoney=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@CharacterID AND CharacterName=@CharacterName AND GarageIDX=@CarInventoryIDX;
        SET @Found=@@ROWCOUNT;
        IF @Found=1 AND @RetMoney<@Tax
            SET @Result=2;
        ELSE IF @Found=1
        BEGIN
            DECLARE @Rows TABLE(InventoryItemIDX bigint PRIMARY KEY);
            DECLARE @End smalldatetime=DATEADD(hour,@Duration,GETDATE());
            INSERT @Rows
            SELECT TOP(@ItemAmount) InventoryItemIDX FROM dbo.RC_GetInventoryItem WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo
              AND ItemID=@ItemID AND Bonding=0 AND (ExpireDate IS NULL OR ExpireDate>@End)
              AND MaxEndurance BETWEEN 0 AND 32767 AND CurEndurance BETWEEN 0 AND MaxEndurance
            ORDER BY InventoryItemIDX;
            IF @@ROWCOUNT=@ItemAmount
            BEGIN
                INSERT dbo.RC627_Auction(SellerID,SellerName,ItemID,ItemAmount,SellPrice,RegistrationTax,EndsAt)
                VALUES(@CharacterID,@CharacterName,@ItemID,@ItemAmount,@SellPrice,@Tax,@End);
                SET @AuctionIDX=CONVERT(int,SCOPE_IDENTITY());
                INSERT dbo.RC627_AuctionEscrow(
                    AuctionIDX,SourceInventoryItemIDX,ItemIDX,MaxEndurance,CurEndurance,ItemOption1,
                    ItemOption2,ItemOption3,ExpireDate,Bonding
                )
                SELECT @AuctionIDX,I.InventoryItemIDX,I.ItemIDX,I.MaxEndurance,I.CurEndurance,
                       I.ItemOption1,I.ItemOption2,I.ItemOption3,ISNULL(I.ExpireDate,'20790606'),I.Bonding
                FROM dbo.RC_GetInventoryItem AS I JOIN @Rows AS R ON R.InventoryItemIDX=I.InventoryItemIDX;
                DELETE I FROM dbo.RC_GetInventoryItem AS I JOIN @Rows AS R ON R.InventoryItemIDX=I.InventoryItemIDX;
                IF @@ROWCOUNT<>@ItemAmount THROW 50679,'Auction escrow inventory changed.',1;
                SET @RetMoney-=@Tax;
                UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@RetMoney WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionRegistration;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetFirstAuctionIDX @FirstAuctionIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @FirstAuctionIDX=ISNULL(MIN(AuctionIDX),0) FROM dbo.RC627_Auction
    WHERE State=1 AND EndsAt>GETDATE();
END;
GO
ALTER PROCEDURE dbo.GetAuctionList @FirstAuctionIDX int,@RowCount int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT TOP(CASE WHEN ISNULL(@RowCount,0)<=0 THEN 2147483647 ELSE @RowCount END)
           A.AuctionIDX,A.SellerID,A.SellerName,A.ItemID,A.ItemAmount,A.SellPrice,A.EndsAt,E.CurEndurance
    FROM dbo.RC627_Auction AS A
    CROSS APPLY (SELECT TOP(1) CurEndurance FROM dbo.RC627_AuctionEscrow
                 WHERE AuctionIDX=A.AuctionIDX ORDER BY SourceInventoryItemIDX) AS E
    WHERE A.State=1 AND A.EndsAt>GETDATE() AND A.AuctionIDX>=@FirstAuctionIDX
    ORDER BY A.AuctionIDX;
END;
GO
CREATE PROCEDURE dbo.GetAuctionIDX2Auction @AuctionIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT A.SellerID,A.SellerName,A.ItemID,A.ItemAmount,A.SellPrice,A.EndsAt,E.CurEndurance
    FROM dbo.RC627_Auction AS A
    CROSS APPLY (SELECT TOP(1) CurEndurance FROM dbo.RC627_AuctionEscrow
                 WHERE AuctionIDX=A.AuctionIDX ORDER BY SourceInventoryItemIDX) AS E
    WHERE A.State=1 AND A.EndsAt>GETDATE() AND A.AuctionIDX=@AuctionIDX;
END;
GO
CREATE PROCEDURE dbo.GetAuctionItemList @AuctionIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT E.ItemIDX,E.MaxEndurance,E.CurEndurance,E.ItemOption1,E.ItemOption2,E.ItemOption3
    FROM dbo.RC627_AuctionEscrow AS E JOIN dbo.RC627_Auction AS A ON A.AuctionIDX=E.AuctionIDX
    WHERE A.AuctionIDX=@AuctionIDX AND A.State=1 AND A.EndsAt>GETDATE()
    ORDER BY E.SourceInventoryItemIDX;
END;
GO
CREATE PROCEDURE dbo.GetAuctionState @AuctionIDX int,@AuctionState tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @AuctionState=CASE WHEN EXISTS(
        SELECT 1 FROM dbo.RC627_Auction WHERE AuctionIDX=@AuctionIDX AND State=1 AND EndsAt>GETDATE()
    ) THEN 1 ELSE 0 END;
END;
GO
CREATE PROCEDURE dbo.BuyAuctionItem @SellCharacterID int,@AuctionIDX int,@BuyCharacterID int,
    @BuyCarInventoryIDX int,@BuyInventoryCellNo tinyint,@SellItemName nvarchar(160),@SellItemCount tinyint,
    @RetMoney int OUTPUT,@Result int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RetMoney=0,@Result=1;
    IF @BuyCharacterID=@SellCharacterID OR @SellItemCount NOT BETWEEN 1 AND 10 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyEscrowAuction;
    BEGIN TRY
        DECLARE @ItemID int,@Price int,@StackSize tinyint,@BuyerName nvarchar(50),@Money int;
        SELECT @ItemID=ItemID,@Price=SellPrice FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
        WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID AND State=1
          AND ItemAmount=@SellItemCount AND EndsAt>GETDATE();
        SELECT @BuyerName=CharacterName,@Money=CharacterMoney
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@BuyCharacterID;
        SET @RetMoney=ISNULL(@Money,0);
        SELECT @StackSize=CONVERT(tinyint,CASE WHEN MaxStackCnt>255 THEN 255 WHEN MaxStackCnt<1 THEN 1 ELSE MaxStackCnt END)
        FROM GameDefinition.dbo.RC_GetItemList WHERE id=@ItemID;
        IF @BuyerName IS NOT NULL AND @Price<=@Money AND @StackSize>=@SellItemCount
        BEGIN
            DECLARE @ItemIDX bigint,@Max smallint,@Current smallint,@Option1 int,@Option2 int,
                    @Option3 int,@Expiry smalldatetime,@Bonding tinyint,@BuyResult tinyint=1,
                    @Bought int=0,@After bigint=0,@Source bigint,@Cost int=@Price;
            WHILE @Bought<@SellItemCount
            BEGIN
                SET @Source=NULL;
                SELECT TOP(1) @Source=SourceInventoryItemIDX,@ItemIDX=ItemIDX,@Max=MaxEndurance,
                       @Current=CurEndurance,@Option1=ItemOption1,@Option2=ItemOption2,@Option3=ItemOption3,
                       @Expiry=ExpireDate,@Bonding=Bonding
                FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=@AuctionIDX AND SourceInventoryItemIDX>@After
                ORDER BY SourceInventoryItemIDX;
                IF @Source IS NULL OR @Expiry<=GETDATE() BREAK;
                EXEC dbo.BuyItem @BuyCharacterID,@BuyCarInventoryIDX,@BuyInventoryCellNo,@StackSize,@Cost,@ItemID,
                     @Bonding,@Max,0,@Option1,@Option2,@Option3,@Money OUTPUT,@BuyResult OUTPUT;
                IF @BuyResult<>0 BREAK;
                UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@ItemIDX,CurEndurance=@Current,ExpireDate=@Expiry
                WHERE InventoryItemIDX=(
                    SELECT MAX(InventoryItemIDX) FROM dbo.RC_GetInventoryItem
                    WHERE CharacterID=@BuyCharacterID AND CarInventoryIDX=@BuyCarInventoryIDX
                        AND InventoryCellNo=@BuyInventoryCellNo AND ItemID=@ItemID
                );
                IF @@ROWCOUNT<>1 THROW 50680,'Purchased escrow item did not reach the destination.',1;
                SELECT @After=@Source,@Bought=@Bought+1,@Cost=0;
            END;
            IF @Bought=@SellItemCount
            BEGIN
                INSERT dbo.RC627_Mail(CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,AttachMoney)
                VALUES(@SellCharacterID,@BuyCharacterID,@BuyerName,102,15,N'경매 판매대금',ISNULL(@SellItemName,N''),@Price);
                UPDATE dbo.RC627_Auction SET State=2,BuyerID=@BuyCharacterID,SellerMailIDX=CONVERT(int,SCOPE_IDENTITY()),
                       ClosedAt=GETDATE() WHERE AuctionIDX=@AuctionIDX;
                SELECT @RetMoney=@Money,@Result=0;
            END
            ELSE
            BEGIN
                IF @Own=1 ROLLBACK TRANSACTION;
                ELSE ROLLBACK TRANSACTION BuyEscrowAuction;
                RETURN;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyEscrowAuction;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.CancelAuctionItem @CharacterID int,@AuctionIDX int,@Expired tinyint,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION CancelAuctionEscrow;
    BEGIN TRY
        DECLARE @ItemID int;
        SELECT @ItemID=ItemID FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
        WHERE AuctionIDX=@AuctionIDX AND SellerID=@CharacterID AND State=1 AND (@Expired=0 OR EndsAt<=GETDATE());
        IF @ItemID IS NOT NULL
        BEGIN
            INSERT dbo.RC627_Mail(CharacterID,RewardSource,MailType,Subject,Content,ItemID,
                Bonding,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3)
            SELECT @CharacterID,102,15,N'경매 물품 반환',N'경매 출품 물품을 반환했습니다.',@ItemID,
                   Bonding,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3
            FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=@AuctionIDX;
            UPDATE dbo.RC627_Auction SET State=3,ClosedAt=GETDATE() WHERE AuctionIDX=@AuctionIDX;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CancelAuctionEscrow;
        THROW;
    END CATCH;
END;
