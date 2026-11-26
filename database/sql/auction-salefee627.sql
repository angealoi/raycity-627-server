-- Auction sale fee, KR rule (written 2026-11-25, NOT INSTALLED). Replaces dbo.AuctionSellItem of auction-settlement627.sql,
-- the step that creates the seller's proceeds mail; nothing else of that file changes and that file is not edited.
-- Arbitrary rule (analysis-v2\60-server627-spec\features\arbitrary-rules.csv, 15-auction): the seller receives
-- price - 4 x registration fee, floor 0. Installed by install-recovery-auction-salefee627.py into GameDB00.
-- BuyAuctionItem (single step path of auction-escrow627.sql) is not changed: the KR server uses the three step path
-- (AuctionSellItem, AuctionCancelSellStep, AuctionBuyItem, AuctionComplete; 90-audit\db\errata.md 5-1).

-- @@DATABASE GameDB00
USE [GameDB00]
GO
ALTER PROCEDURE dbo.AuctionSellItem @SellCharacterID int,@AuctionIDX int,@SellItemName nvarchar(160),@SellPrice int,
    @SellItemCount tinyint,@BuyCharacterID int,@BuyCharacterName nvarchar(50),@BuyCharacterDBID tinyint,
    @MailIDX int OUTPUT,@MailSubject nvarchar(255) OUTPUT,@ReceiveDate smalldatetime OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Step 1 of the legacy three step purchase. State 1 (listed) becomes 4 (reserved for the buyer) and a hidden
    -- proceeds mail (MailState 3) is created. The mail carries the sale price less the sale fee: 4 x the registration fee
    -- (RC627_Auction.RegistrationTax, the Tax the seller paid when listing), never less than 0. This is the amount the 627
    -- client announces as "sell fee" (SellFee = 4 x Tax, 15-auction-kr-fee.md); the buyer still pays the full price in
    -- AuctionBuyItem. A reservation that was made before this definition keeps the amount its mail was created with.
    -- Result: 0 ok, 1 unavailable or fields differ, 2 buyer is the seller,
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
                    @Pending int,@BuyerName nvarchar(50),@Held smalldatetime,@StackSize tinyint,@Reserve bit=0,
                    @Tax int,@Fee bigint,@Net int;
            SELECT @State=State,@Price=SellPrice,@Amount=ItemAmount,@ItemID=ItemID,@Ends=EndsAt,
                   @Buyer=BuyerID,@Pending=SellerMailIDX,@Tax=RegistrationTax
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
                    SET @Fee=4*CONVERT(bigint,ISNULL(@Tax,0));
                    SET @Net=CONVERT(int,CASE WHEN CONVERT(bigint,@Price)>@Fee THEN CONVERT(bigint,@Price)-@Fee ELSE 0 END);
                    INSERT dbo.RC627_Mail(CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,
                                          Content,AttachMoney,MailState)
                    VALUES(@SellCharacterID,@BuyCharacterID,@BuyerName,102,15,@MailSubject,
                           ISNULL(@SellItemName,N''),@Net,3);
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
