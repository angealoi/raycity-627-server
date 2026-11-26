CREATE PROCEDURE dbo.AuctionSellItem @SellCharacterID int,@AuctionIDX int,@SellItemName nvarchar(160),@SellPrice int,
    @SellItemCount tinyint,@BuyCharacterID int,@BuyCharacterName nvarchar(50),@BuyCharacterDBID tinyint,
    @MailIDX int OUTPUT,@MailSubject nvarchar(255) OUTPUT,@ReceiveDate smalldatetime OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Step 1 of the legacy three step purchase. State 1 (listed) becomes 4 (reserved for the buyer) and a hidden
    -- proceeds mail (MailState 3) is created. Result: 0 ok, 1 unavailable or fields differ, 2 buyer is the seller,
    -- 3 sold already or reserved by another buyer. The same call again by the same buyer repeats the answer.
    SELECT @MailIDX=0,@MailSubject=N'경매 판매대금',@ReceiveDate=CONVERT(smalldatetime,GETDATE()),@Result=1;
    IF @BuyCharacterID=@SellCharacterID
        SET @Result=2;
    ELSE IF @SellItemCount BETWEEN 1 AND 10 AND @SellPrice>0
    BEGIN
        DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
        IF @Own=1 BEGIN TRANSACTION;
        ELSE SAVE TRANSACTION AuctionSellStep;
        BEGIN TRY
            DECLARE @State tinyint,@Price int,@Amount tinyint,@ItemID int,@Ends smalldatetime,@Buyer int,
                    @Pending int,@BuyerName nvarchar(50),@Held smalldatetime,@StackSize tinyint,@Reserve bit=0;
            SELECT @State=State,@Price=SellPrice,@Amount=ItemAmount,@ItemID=ItemID,@Ends=EndsAt,
                   @Buyer=BuyerID,@Pending=SellerMailIDX
            FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
            WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID;
            SELECT @BuyerName=CharacterName FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@BuyCharacterID;
            IF @State IS NOT NULL AND @BuyerName IS NOT NULL AND @Amount=@SellItemCount AND @Price=@SellPrice
            BEGIN
                IF @State=1
                    SET @Reserve=1;
                ELSE IF @State IN(2,5)
                    SET @Result=3;
                ELSE IF @State=4
                BEGIN
                    SELECT @Held=ReceiveDate FROM dbo.RC627_Mail WITH(UPDLOCK,HOLDLOCK)
                    WHERE MailIDX=@Pending AND CharacterID=@SellCharacterID AND MailState=3;
                    IF @Held IS NOT NULL AND @Buyer=@BuyCharacterID
                        SELECT @MailIDX=@Pending,@ReceiveDate=@Held,@Result=0;
                    ELSE IF @Held IS NOT NULL AND @Held>DATEADD(minute,-10,GETDATE())
                        SET @Result=3;
                    ELSE
                    BEGIN
                        -- A reservation nobody finished within ten minutes is released for the new buyer.
                        UPDATE dbo.RC627_Mail SET MailState=0 WHERE MailIDX=@Pending AND MailState=3;
                        UPDATE dbo.RC627_Auction SET State=1,BuyerID=NULL,SellerMailIDX=NULL
                        WHERE AuctionIDX=@AuctionIDX;
                        SET @Reserve=1;
                    END;
                END;
            END;
            IF @Reserve=1 AND @Ends>GETDATE()
            BEGIN
                SELECT @StackSize=CONVERT(tinyint,CASE WHEN MaxStackCnt>255 THEN 255 WHEN MaxStackCnt<1 THEN 1 ELSE MaxStackCnt END)
                FROM GameDefinition.dbo.RC_GetItemList WHERE id=@ItemID;
                IF @StackSize>=@SellItemCount
                   AND (SELECT COUNT(*) FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=@AuctionIDX)=@SellItemCount
                   AND NOT EXISTS(SELECT 1 FROM dbo.RC627_AuctionEscrow
                                  WHERE AuctionIDX=@AuctionIDX AND ExpireDate<=GETDATE())
                BEGIN
                    INSERT dbo.RC627_Mail(CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,
                                          Content,AttachMoney,MailState)
                    VALUES(@SellCharacterID,@BuyCharacterID,@BuyerName,102,15,@MailSubject,
                           ISNULL(@SellItemName,N''),@Price,3);
                    SET @MailIDX=CONVERT(int,SCOPE_IDENTITY());
                    SELECT @ReceiveDate=ReceiveDate FROM dbo.RC627_Mail WHERE MailIDX=@MailIDX;
                    UPDATE dbo.RC627_Auction SET State=4,BuyerID=@BuyCharacterID,SellerMailIDX=@MailIDX,ClosedAt=NULL
                    WHERE AuctionIDX=@AuctionIDX;
                    SET @Result=0;
                END;
            END;
            IF @Own=1 COMMIT TRANSACTION;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionSellStep;
            THROW;
        END CATCH;
    END;
    SELECT E.ItemIDX,A.ItemID,E.MaxEndurance,E.CurEndurance,E.ItemOption1,E.ItemOption2,E.ItemOption3,E.ExpireDate
    FROM dbo.RC627_AuctionEscrow AS E JOIN dbo.RC627_Auction AS A ON A.AuctionIDX=E.AuctionIDX
    WHERE E.AuctionIDX=@AuctionIDX AND @Result=0
    ORDER BY E.SourceInventoryItemIDX;
END;
GO
CREATE PROCEDURE dbo.AuctionBuyItem @BuyCharacterID int,@BuyCarInventoryIDX int,@BuyInventoryCellNo tinyint,
    @AuctionIDX int,@SellCharacterID int,@SellCharacterName nvarchar(50),@SellCharacterDBID tinyint,
    @SellPrice int,@SellItemName nvarchar(160),@SellItemCount tinyint,@MailIDX int,@MailSubject nvarchar(255),
    @ItemIDX1 bigint,@Createdate1 smalldatetime,@ItemIDX2 bigint,@Createdate2 smalldatetime,
    @ItemIDX3 bigint,@Createdate3 smalldatetime,@ItemIDX4 bigint,@Createdate4 smalldatetime,
    @ItemIDX5 bigint,@Createdate5 smalldatetime,@ItemIDX6 bigint,@Createdate6 smalldatetime,
    @ItemIDX7 bigint,@Createdate7 smalldatetime,@ItemIDX8 bigint,@Createdate8 smalldatetime,
    @ItemIDX9 bigint,@Createdate9 smalldatetime,@ItemIDX10 bigint,@Createdate10 smalldatetime,
    @ItemID int,@MaxEndurance smallint,@CurEndurance smallint,@ItemOption1 int,@ItemOption2 int,@ItemOption3 int,
    @RetMoney int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Step 2. Moves the escrowed items to the buyer's cell and takes the price, State 4 -> 5. The item rows come
    -- from the escrow table, as in BuyAuctionItem; the per item and attribute arguments are not used. Result:
    -- 0 ok (also when this reservation was already delivered), 1 refused, 3 not enough money.
    SELECT @RetMoney=ISNULL((SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=@BuyCharacterID),0),
           @Result=1;
    IF @BuyCharacterID=@SellCharacterID OR @SellItemCount NOT BETWEEN 1 AND 10 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AuctionBuyStep;
    BEGIN TRY
        DECLARE @State tinyint,@Price int,@Amount tinyint,@AuctionItemID int,@Buyer int,@Pending int,
                @Money int,@StackSize tinyint;
        SELECT @State=State,@Price=SellPrice,@Amount=ItemAmount,@AuctionItemID=ItemID,@Buyer=BuyerID,
               @Pending=SellerMailIDX
        FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
        WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID;
        SELECT @Money=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
        WHERE CharacterID=@BuyCharacterID;
        IF @State IN(4,5) AND @Buyer=@BuyCharacterID AND @Pending=@MailIDX AND @Amount=@SellItemCount
           AND @Price=@SellPrice AND @Money IS NOT NULL
        BEGIN
            SET @RetMoney=@Money;
            IF @State=5
                SET @Result=0;
            ELSE IF @Price>@Money
                SET @Result=3;
            ELSE
            BEGIN
                SELECT @StackSize=CONVERT(tinyint,CASE WHEN MaxStackCnt>255 THEN 255 WHEN MaxStackCnt<1 THEN 1 ELSE MaxStackCnt END)
                FROM GameDefinition.dbo.RC_GetItemList WHERE id=@AuctionItemID;
                IF @StackSize>=@SellItemCount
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
                        EXEC dbo.BuyItem @BuyCharacterID,@BuyCarInventoryIDX,@BuyInventoryCellNo,@StackSize,@Cost,
                             @AuctionItemID,@Bonding,@Max,0,@Option1,@Option2,@Option3,@Money OUTPUT,@BuyResult OUTPUT;
                        IF @BuyResult<>0 BREAK;
                        UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@ItemIDX,CurEndurance=@Current,ExpireDate=@Expiry
                        WHERE InventoryItemIDX=(
                            SELECT MAX(InventoryItemIDX) FROM dbo.RC_GetInventoryItem
                            WHERE CharacterID=@BuyCharacterID AND CarInventoryIDX=@BuyCarInventoryIDX
                                AND InventoryCellNo=@BuyInventoryCellNo AND ItemID=@AuctionItemID
                        );
                        IF @@ROWCOUNT<>1 THROW 50681,'Purchased escrow item did not reach the destination.',1;
                        SELECT @After=@Source,@Bought=@Bought+1,@Cost=0;
                    END;
                    IF @Bought=@SellItemCount
                    BEGIN
                        UPDATE dbo.RC627_Auction SET State=5 WHERE AuctionIDX=@AuctionIDX;
                        SELECT @RetMoney=@Money,@Result=0;
                    END
                    ELSE
                    BEGIN
                        IF @Own=1 ROLLBACK TRANSACTION;
                        ELSE ROLLBACK TRANSACTION AuctionBuyStep;
                        RETURN;
                    END;
                END;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionBuyStep;
        THROW;
    END CATCH;
END;
GO
CREATE PROCEDURE dbo.AuctionComplete @SellCharacterID int,@AuctionIDX int,@BuyCharacterID int,
    @BuycharacterDBID tinyint,@MailIDX int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Step 3. State 5 -> 2 and the proceeds mail becomes visible (MailState 3 -> 2). Result: 0 ok (also when it was
    -- completed already), 1 no delivered reservation matches these arguments.
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AuctionCompleteStep;
    BEGIN TRY
        DECLARE @State tinyint;
        SELECT @State=State FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
        WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID AND BuyerID=@BuyCharacterID
              AND SellerMailIDX=@MailIDX;
        IF @State=2
            SET @Result=0;
        ELSE IF @State=5
        BEGIN
            UPDATE dbo.RC627_Mail SET MailState=2
            WHERE MailIDX=@MailIDX AND CharacterID=@SellCharacterID AND MailState IN(2,3);
            IF @@ROWCOUNT=1
            BEGIN
                UPDATE dbo.RC627_Auction SET State=2,ClosedAt=GETDATE() WHERE AuctionIDX=@AuctionIDX;
                SET @Result=0;
            END;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionCompleteStep;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.AuctionCancelSellStep @SellCharacterID int,@AuctionIDX int,@SellItemCount tinyint,
    @BuyCharacterID int,@MailIDX int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Undoes step 1 (and only step 1): State 4 -> 1, buyer cleared, the hidden proceeds mail retired (MailState 0).
    -- Result: 0 when nothing of this buyer's reservation is left (also when already undone or taken over),
    -- 1 when the auction is unknown or the items were delivered already (State 2 or 5).
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION AuctionCancelStep;
    BEGIN TRY
        DECLARE @State tinyint,@Buyer int,@Pending int;
        SELECT @State=State,@Buyer=BuyerID,@Pending=SellerMailIDX FROM dbo.RC627_Auction WITH(UPDLOCK,HOLDLOCK)
        WHERE AuctionIDX=@AuctionIDX AND SellerID=@SellCharacterID;
        IF @State IN(1,3)
            SET @Result=0;
        ELSE IF @State=4
        BEGIN
            IF @Buyer=@BuyCharacterID AND @Pending=@MailIDX
            BEGIN
                UPDATE dbo.RC627_Mail SET MailState=0 WHERE MailIDX=@MailIDX AND MailState=3;
                UPDATE dbo.RC627_Auction SET State=1,BuyerID=NULL,SellerMailIDX=NULL,ClosedAt=NULL
                WHERE AuctionIDX=@AuctionIDX;
            END;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION AuctionCancelStep;
        THROW;
    END CATCH;
END;
