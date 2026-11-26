-- Round 31 (2026-11-26): auction end time shown by the 627 client.  Spec: specs-20261125/round31-defects.md section 2.
-- The AuctionAgent reads column 7 of GetAuctionList (6 of GetAuctionIDX2Auction) as the REGISTRATION time and the next column (smallint) as the DURATION in hours;
-- the 627 client shows registration + duration as the end, and the AA expires an entry when registration + duration <= now (0x00415E90).
-- The old definitions returned EndsAt (the end) and CurEndurance (item durability), so the display was EndsAt + durability hours and entries with durability never expired in time.
-- Now: RC627_Auction.DurationHours (the registered 12/24/48, default 24 for old rows), column 7 = DATEADD(hour,-DurationHours,EndsAt) (smalldatetime), column 8 = DurationHours (smallint).
-- Types, column count and order are unchanged.  An auction without an escrow row is still left out (GetAuctionItemList would return no row for it).
-- Based on the LIVE definitions after round 30 (BuyAuctionItem / AuctionSellItem / CancelAuctionItem are not touched).
USE [GameDB00]
GO
IF COL_LENGTH(N'dbo.RC627_Auction',N'DurationHours') IS NULL
    ALTER TABLE dbo.RC627_Auction ADD DurationHours smallint NOT NULL CONSTRAINT DF_RC627_Auction_DurationHours DEFAULT(24);
GO
CREATE OR ALTER PROCEDURE dbo.SetAuctionItem @CharacterID int,@CharacterName nvarchar(50),@CarInventoryIDX int,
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
                INSERT dbo.RC627_Auction(SellerID,SellerName,ItemID,ItemAmount,SellPrice,RegistrationTax,EndsAt,DurationHours)
                VALUES(@CharacterID,@CharacterName,@ItemID,@ItemAmount,@SellPrice,@Tax,@End,CONVERT(smallint,@Duration));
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
CREATE OR ALTER PROCEDURE dbo.GetAuctionList @FirstAuctionIDX int,@RowCount int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT TOP(CASE WHEN ISNULL(@RowCount,0)<=0 THEN 2147483647 ELSE @RowCount END)
           A.AuctionIDX,A.SellerID,A.SellerName,A.ItemID,A.ItemAmount,A.SellPrice,
           DATEADD(hour,-A.DurationHours,A.EndsAt) AS RegisteredAt,A.DurationHours
    FROM dbo.RC627_Auction AS A
    WHERE EXISTS(SELECT 1 FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=A.AuctionIDX)
      AND A.State=1 AND A.EndsAt>GETDATE() AND A.AuctionIDX>=@FirstAuctionIDX
    ORDER BY A.AuctionIDX;
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetAuctionIDX2Auction @AuctionIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT A.SellerID,A.SellerName,A.ItemID,A.ItemAmount,A.SellPrice,
           DATEADD(hour,-A.DurationHours,A.EndsAt) AS RegisteredAt,A.DurationHours
    FROM dbo.RC627_Auction AS A
    WHERE EXISTS(SELECT 1 FROM dbo.RC627_AuctionEscrow WHERE AuctionIDX=A.AuctionIDX)
      AND A.State=1 AND A.EndsAt>GETDATE() AND A.AuctionIDX=@AuctionIDX;
END;
GO
