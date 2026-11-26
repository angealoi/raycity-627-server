-- Round 30 (2026-11-26): mail charge on delivery, proceeds mails the 627 window can open, runes without options.  Installer: install-round30-fix627.py (dry run by default).
-- Spec: specs-20261125/round30-defects.md sections 1 and 2.  Derived from the LIVE definitions of 2026-11-26 (after round 29), so nothing installed earlier is reverted;
-- the installer refuses to run when a live definition is neither the one this file was derived from nor the one this file installs.
--
--  Values marked ARBITRARY have no original rule (the 590 bodies are lost).
--
--  1  Charge on delivery ("request payment", AttachType 3; 627 client 0x00820486 / 0x00822AB8; spec 2.2).  The sender pays nothing, the receiver pays on claiming the item.
--     SendMail                         only Attach_Type 1 (a money gift) is taken out of the sender; Attach_Type 3 stores the amount and the item, no debit.
--     MoveAttachItem2CarInventory      a mail with item + unpaid AttachMoney from a racer (RewardSource 0, FromCharacterID>0) costs the receiver AttachMoney (BuyItem
--                                      price; RetMoney = new balance).  Not enough money: Result 3 (stNeedMoreMoney), nothing changes.  Paid: ItemClaimed=1 and MoneyClaimed=1
--                                      (GetMailList then hides the mail: the attachment is complete) and the sender gets a settlement mail.
--                                      ARBITRARY: the settlement is a mail (MailType 2, RewardSource 103, sender = the receiver, Subject N'대금 청구 결제', Content = the
--                                      original subject, AttachMoney = amount, no item, no fee) that the sender claims with MoveAttachMoney2CharacterMoney.
--     MoveAttachMoney2CharacterMoney   the money of such a mail cannot be taken alone (the 627 client never sends that; this blocks an injected packet).
--     PM_MailAutoReturn                (needed by the above) mails of RewardSource<>0 are never auto-returned (they are MailType 2 now: the proceeds would have gone back
--                                      to the buyer after 3 days); of an unpaid charge-on-delivery mail only the item goes back, not the never paid money.
--     GetMailList is not changed (round 29): AttachmentType 3 / money for a charge-on-delivery mail, 1 for the settlement mail, hidden when everything is claimed.
--  2  Proceeds mails.  The 627 reading window shows the attachment only when MailType%100=2 (CL 0x00824A42); the proceeds mails were MailType 15, so the money could
--     not be taken from the UI.  They are MailType 2 now (RewardSource stays 102): BuyAuctionItem and AuctionSellItem (auction proceeds; the held MailState 3 mail
--     too), CancelAuctionItem (returned item), BuyPersonalShopItem (personal shop proceeds: same defect, same one-token change; beyond the spec's wording).
--     DATA: unclaimed MailType 15 / RewardSource 102 mails become MailType 2.  Not confirmed in the real client (spec: V6).
--  3  Runes with ItemOption1..3 = 0,0,0 wipe the saber slot when they are put in (GS 0x00486510 writes the rune value 0 over the open slot).  DATA: every rune row
--     (RC_GetItemList.type=36, unknow6>0) whose three options are all 0 gets RC627_RollItemOptions(ItemID): inventory rows, the escrow rows of running auctions
--     (State 1 or 4) and the unclaimed mail attachments.  Repeatable: a row that has an option is never touched.
--     Also DATA: a charge-on-delivery mail whose item was taken under the old rule but whose money is still unpaid gets MoneyClaimed=1 (it would otherwise stay in the
--     list for ever, the money can no longer be taken alone).  The sender's old-rule debit (100 for mail 77) is NOT refunded.
--  The installer extracts the batches by "GO" lines; the data part starts at the line "-- @@DATA".
USE [GameDB00]
GO
CREATE OR ALTER PROCEDURE dbo.SendMail
    @FromCharacterID int,
    @ToCharacterName nvarchar(50),
    @Subject nvarchar(160),
    @Content nvarchar(2000),
    @MailType tinyint,
    @ReceiveDate smalldatetime,
    @Attach_Type tinyint,
    @Attach_Money int,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @MoneyType tinyint,
    @RetMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- 580 callers: GameServer PqSendMail (0x5882D0) and MessengerAgent guild application (0x492910).
    -- Result: 0 sent, 1 no character has that name (the server then offers the current name of the character id),
    -- 2 malformed or unavailable attachment, 3 the sender cannot pay the attached money.
    -- Attach_Type is a bit set: 1 money, 2 item. The server only refreshes its inventory and money from
    -- RetMoney on Result 0, so this procedure takes the attachment out of the sender and returns the new balance.
    -- MoneyType: both servers send 121 on every call; it is stored as 0 because the claim procedures read 0.
    -- Round 30 (2026-11-26): Attach_Type 3 is the 627 "request payment" (charge on delivery) mail: the sender pays NOTHING when sending (money and item
    -- are stored in the mail); the receiver pays AttachMoney when claiming the item (MoveAttachItem2CarInventory).  Only Attach_Type 1 (a money gift)
    -- is taken out of the sender here.  RetMoney of a type 3 mail is the sender's unchanged balance.
    SELECT @RetMoney=0,@Result=1;
    DECLARE @To int,@SenderName nvarchar(50)=N'',@SenderFound bit=0;
    SELECT @RetMoney=ISNULL(CharacterMoney,0),@SenderName=ISNULL(CharacterName,N''),@SenderFound=1
    FROM dbo.RC_CharacterInfo WHERE CharacterID=@FromCharacterID;
    SELECT TOP(1) @To=CONVERT(int,CharacterID) FROM dbo.RC_CharacterInfo
    WHERE CharacterName=@ToCharacterName ORDER BY CharacterID;
    IF @To IS NULL RETURN;
    SET @Result=2;
    IF @MailType IS NULL OR ISNULL(@MoneyType,0) NOT IN(0,121) OR ISNULL(@Attach_Type,0)>3 RETURN;
    SELECT @Attach_Type=ISNULL(@Attach_Type,0);
    IF @Attach_Type&1=0 SET @Attach_Money=0;
    IF @Attach_Type&1=1 AND ISNULL(@Attach_Money,0)<=0 RETURN;
    IF @Attach_Type&2=2 AND (@CarInventoryIDX IS NULL OR @InventoryCellNo IS NULL) RETURN;
    IF @FromCharacterID<>0 AND @SenderFound=0 RETURN;
    IF @FromCharacterID=0 AND @Attach_Type<>0 RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SendMailAttachment;
    BEGIN TRY
        DECLARE @Row bigint,@ItemID int,@Bonding tinyint,@MaxEndurance int,@CurEndurance int,@Expire datetime,
                @Option1 int,@Option2 int,@Option3 int,@Ok bit=1;
        IF @Attach_Type<>0
            SELECT @RetMoney=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@FromCharacterID;
        IF @Attach_Type&2=2
        BEGIN
            SELECT TOP(1) @Row=InventoryItemIDX,@ItemID=ItemID,@Bonding=Bonding,@MaxEndurance=MaxEndurance,
                   @CurEndurance=CurEndurance,@Expire=ExpireDate,@Option1=ItemOption1,@Option2=ItemOption2,
                   @Option3=ItemOption3
            FROM dbo.RC_GetInventoryItem WITH(UPDLOCK,HOLDLOCK)
            WHERE CharacterID=@FromCharacterID AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo
            ORDER BY InventoryItemIDX;
            -- A bound item is refused as in the auction escrow; the mail carries one unit of a stacked cell.
            IF @Row IS NULL OR @ItemID<=0 OR @Bonding<>0 OR @MaxEndurance NOT BETWEEN 0 AND 32767
               OR @CurEndurance NOT BETWEEN 0 AND @MaxEndurance OR (@Expire IS NOT NULL AND @Expire<=GETDATE())
                SELECT @Ok=0,@Result=2;
        END;
        IF @Ok=1 AND @Attach_Type=1 AND @RetMoney<@Attach_Money
            SELECT @Ok=0,@Result=3;
        IF @Ok=1
        BEGIN
            IF @Attach_Type&2=2
            BEGIN
                DELETE FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=@Row;
                IF @@ROWCOUNT<>1 THROW 50690,'The attached inventory item changed while mailing.',1;
            END;
            IF @Attach_Type=1
            BEGIN
                SET @RetMoney-=@Attach_Money;
                UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@RetMoney WHERE CharacterID=@FromCharacterID;
            END;
            INSERT dbo.RC627_Mail (
                CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,ReceiveDate,MailState,
                MoneyType,AttachMoney,ItemID,Bonding,MaxEndurance,CurEndurance,ExpireDate,
                ItemOption1,ItemOption2,ItemOption3
            ) VALUES (
                @To,@FromCharacterID,@SenderName,0,@MailType,ISNULL(@Subject,N''),ISNULL(@Content,N''),
                ISNULL(@ReceiveDate,CONVERT(smalldatetime,GETDATE())),2,0,
                CASE WHEN @Attach_Type&1=1 THEN @Attach_Money ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @ItemID ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @Bonding ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @MaxEndurance ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @CurEndurance ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 AND @Expire IS NOT NULL AND @Expire<'20790606'
                     THEN CONVERT(smalldatetime,@Expire) ELSE CONVERT(smalldatetime,'20790606') END,
                CASE WHEN @Attach_Type&2=2 THEN @Option1 ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @Option2 ELSE 0 END,
                CASE WHEN @Attach_Type&2=2 THEN @Option3 ELSE 0 END
            );
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SendMailAttachment;
        THROW;
    END CATCH;
END;
GO
CREATE OR ALTER PROCEDURE dbo.MoveAttachItem2CarInventory
    @CharacterID int,
    @MailIDX int,
    @CarInventoryIDX int,
    @InventoryCellNo tinyint,
    @RetMoney int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Round 30 (2026-11-26): charge on delivery (627 "request payment", AttachType 3).  A mail from a racer (RewardSource 0, FromCharacterID>0) that carries
    -- an item AND an unpaid AttachMoney is paid by the RECEIVER here: the money is taken together with the item (BuyItem price) and RetMoney is the new balance.
    --   @Result 3  the receiver's money is less than AttachMoney (client text stNeedMoreMoney; the GS records no error state for 1 and 3); nothing changes.
    --   success    the mail gets ItemClaimed=1 and MoneyClaimed=1, and the sender gets a settlement mail (ARBITRARY rule: MailType 2, RewardSource 103,
    --              sender = the receiver, Subject N'대금 청구 결제', Content = the original subject, AttachMoney = the amount, no item).  The sender takes the money
    --              from that mail with MoveAttachMoney2CharacterMoney (a direct CharacterMoney add would not reach the sender's live GameServer session).
    -- A mail without a price (AttachType 2, system rewards, auction returns) behaves as before: price 0.
    SET @RetMoney=0;
    SET @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION ClaimMailItem;
    BEGIN TRY
        DECLARE @ItemID int,@MaxStackCnt tinyint,@Bonding tinyint,@MaxEndurance smallint,@CurEndurance smallint,
                @ExpireDate smalldatetime,@Option1 int,@Option2 int,@Option3 int,
                @AttachMoney int,@MoneyClaimed bit,@RewardSource tinyint,@FromID int,@MailSubject nvarchar(160),@Price int=0;
        SELECT @RetMoney=CharacterMoney FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@CharacterID;
        SELECT @ItemID=ItemID,@Bonding=Bonding,@MaxEndurance=MaxEndurance,@CurEndurance=CurEndurance,
               @ExpireDate=ExpireDate,@Option1=ItemOption1,@Option2=ItemOption2,@Option3=ItemOption3,
               @AttachMoney=AttachMoney,@MoneyClaimed=MoneyClaimed,@RewardSource=RewardSource,@FromID=FromCharacterID,
               @MailSubject=LEFT(Subject,160)
        FROM dbo.RC627_Mail WITH(UPDLOCK,HOLDLOCK)
        WHERE MailIDX=@MailIDX AND CharacterID=@CharacterID AND ItemClaimed=0 AND MailState IN(1,2) AND ItemID>0;
        SELECT @MaxStackCnt=CASE WHEN MaxStackCnt BETWEEN 0 AND 255 THEN CONVERT(tinyint,MaxStackCnt) END FROM GameDefinition.dbo.RC_GetItemList WHERE ID=@ItemID;
        IF @ItemID IS NOT NULL AND @MaxStackCnt IS NOT NULL AND @ExpireDate>=GETDATE()
        BEGIN
            IF @AttachMoney>0 AND @MoneyClaimed=0 AND @RewardSource=0 AND @FromID>0
                SET @Price=@AttachMoney;
            IF @Price>0 AND @RetMoney<@Price
                SET @Result=3;
            ELSE
            BEGIN
                DECLARE @Before bigint,@NewItem bigint,@ReceiverName nvarchar(50);
                SELECT @Before=ISNULL(MAX(InventoryItemIDX),0)
                FROM dbo.RC_GetInventoryItem WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX
                      AND InventoryCellNo=@InventoryCellNo;
                EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,@Price,@ItemID,
                   @Bonding,@MaxEndurance,0,@Option1,@Option2,@Option3,@RetMoney OUTPUT,@Result OUTPUT;
                IF @Result=0
                BEGIN
                    SELECT @NewItem=MAX(InventoryItemIDX) FROM dbo.RC_GetInventoryItem
                    WHERE CharacterID=@CharacterID AND CarInventoryIDX=@CarInventoryIDX AND InventoryCellNo=@InventoryCellNo
                          AND ItemID=@ItemID AND InventoryItemIDX>@Before;
                    IF @NewItem IS NULL THROW 50658,'The claimed attachment inventory row is missing.',1;
                    UPDATE dbo.RC_GetInventoryItem SET CurEndurance=@CurEndurance,ExpireDate=@ExpireDate
                    WHERE InventoryItemIDX=@NewItem;
                    UPDATE dbo.RC627_Mail SET ItemClaimed=1,MoneyClaimed=CASE WHEN @Price>0 THEN 1 ELSE MoneyClaimed END WHERE MailIDX=@MailIDX;
                    IF @Price>0 AND EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@FromID)
                    BEGIN
                        SELECT @ReceiverName=CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
                        INSERT dbo.RC627_Mail (
                            CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,ReceiveDate,MailState,
                            MoneyType,AttachMoney,ItemID,Bonding,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3
                        ) VALUES (
                            @FromID,@CharacterID,ISNULL(@ReceiverName,N''),103,2,N'대금 청구 결제',ISNULL(@MailSubject,N''),
                            CONVERT(smalldatetime,GETDATE()),2,0,@Price,0,0,0,0,CONVERT(smalldatetime,'20790606'),0,0,0
                        );
                    END;
                END;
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
GO
CREATE OR ALTER PROCEDURE dbo.MoveAttachMoney2CharacterMoney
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
              AND MoneyType=0 AND MailState IN(1,2)
              -- Round 30: the money of a charge-on-delivery mail (item + money from a racer) is paid BY the receiver together with the item
              -- (MoveAttachItem2CarInventory); it can never be taken alone.
              AND NOT (ItemID>0 AND RewardSource=0 AND FromCharacterID>0);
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
CREATE OR ALTER PROCEDURE dbo.PM_MailAutoReturn
AS
BEGIN
    SET NOCOUNT ON;
    -- CenterServer "retmail" (0x451320) reads one int column (MailIDX) and then calls SetMailState(MailIDX,0) per row.
    -- SetMailState refuses state 0 while an attachment is unclaimed, so this procedure first moves each expired
    -- attachment into a new system mail (type 102, sender 0) for the original sender and marks the original
    -- attachment claimed; the returned MailIDX then closes without conflicting with the guard.
    -- GameServer (0x5723C0) treats a type 2 mail from another character as expired after 3 days (time unit
    -- 21600 ticks per day), so the same hold period is used here.
    DECLARE @HoldDays int=3;
    DECLARE @Rows TABLE(MailIDX int PRIMARY KEY);
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION MailAutoReturn;
    BEGIN TRY
        INSERT @Rows
        SELECT M.MailIDX
        FROM dbo.RC627_Mail AS M WITH(UPDLOCK,HOLDLOCK)
        JOIN dbo.RC_CharacterInfo AS S ON S.CharacterID=M.FromCharacterID
        WHERE M.MailType=2 AND M.FromCharacterID<>0 AND M.FromCharacterID<>M.CharacterID AND M.MailState IN(1,2)
          AND M.MoneyType=0
          AND M.RewardSource=0   -- round 30: proceeds and settlement mails (RewardSource 102, 103) are type 2 now and are never sent back to the payer
          AND ((M.ItemID>0 AND M.ItemClaimed=0) OR (M.AttachMoney>0 AND M.MoneyClaimed=0))
          AND M.ReceiveDate<=DATEADD(day,-@HoldDays,GETDATE());
        INSERT dbo.RC627_Mail (
            CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,ReceiveDate,MailState,
            MoneyType,AttachMoney,ItemID,Bonding,MaxEndurance,CurEndurance,ExpireDate,
            ItemOption1,ItemOption2,ItemOption3
        )
        SELECT M.FromCharacterID,0,ISNULL(R.CharacterName,N''),0,102,LEFT(N'[반송] '+M.Subject,160),M.Content,
               CONVERT(smalldatetime,GETDATE()),2,0,
               CASE WHEN M.AttachMoney>0 AND M.MoneyClaimed=0 AND M.ItemID=0 THEN M.AttachMoney ELSE 0 END,   -- round 30: the money of a charge-on-delivery mail was never paid; only its item goes back
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.ItemID ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.Bonding ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.MaxEndurance ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.CurEndurance ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.ExpireDate ELSE CONVERT(smalldatetime,'20790606') END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.ItemOption1 ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.ItemOption2 ELSE 0 END,
               CASE WHEN M.ItemID>0 AND M.ItemClaimed=0 THEN M.ItemOption3 ELSE 0 END
        FROM dbo.RC627_Mail AS M JOIN @Rows AS W ON W.MailIDX=M.MailIDX
        LEFT JOIN dbo.RC_CharacterInfo AS R ON R.CharacterID=M.CharacterID
        ORDER BY M.MailIDX;
        UPDATE M SET ItemClaimed=CASE WHEN M.ItemID>0 THEN 1 ELSE M.ItemClaimed END,
                     MoneyClaimed=CASE WHEN M.AttachMoney>0 THEN 1 ELSE M.MoneyClaimed END
        FROM dbo.RC627_Mail AS M JOIN @Rows AS W ON W.MailIDX=M.MailIDX;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION MailAutoReturn;
        THROW;
    END CATCH;
    SELECT MailIDX FROM @Rows ORDER BY MailIDX;
END;
GO
CREATE OR ALTER PROCEDURE dbo.BuyAuctionItem @SellCharacterID int,@AuctionIDX int,@BuyCharacterID int,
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
                VALUES(@SellCharacterID,@BuyCharacterID,@BuyerName,102,2,N'경매 판매대금',ISNULL(@SellItemName,N''),@Price);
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
CREATE OR ALTER PROCEDURE dbo.AuctionSellItem @SellCharacterID int,@AuctionIDX int,@SellItemName nvarchar(160),@SellPrice int,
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
                    VALUES(@SellCharacterID,@BuyCharacterID,@BuyerName,102,2,@MailSubject,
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
CREATE OR ALTER PROCEDURE dbo.CancelAuctionItem @CharacterID int,@AuctionIDX int,@Expired tinyint,@Result tinyint OUTPUT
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
            SELECT @CharacterID,102,2,N'경매 물품 반환',N'경매 출품 물품을 반환했습니다.',@ItemID,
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
GO
CREATE OR ALTER PROCEDURE dbo.BuyPersonalShopItem
    @SellCharacterID int, @SellPersonalShopIDX int, @SellInventoryCellNo tinyint, @SellItemID int,
    @SellItemName nvarchar(160), @SellItemCount tinyint, @SellPrice int,
    @BuyCharacterID int, @BuyCarInventoryIDX int, @BuyInventoryCellNo tinyint,
    @BuyCharacterMoney int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- Runs on the seller's connection. @SellPrice is the unit price; the total is price x count. The proceeds go to the
    -- seller as a mail with AttachMoney (the server does not refresh the seller's money in memory, like auctions).
    -- 2026-11-25 (live run): the target inventory may be any inventory of the buyer (see live-fixes627c.sql); refusals are logged.
    SELECT @BuyCharacterMoney = 0, @Result = 1;
    IF @SellCharacterID IS NULL OR @SellPersonalShopIDX IS NULL OR @SellInventoryCellNo IS NULL OR @SellItemID IS NULL
       OR @SellItemCount IS NULL OR @SellItemCount < 1 OR @SellPrice IS NULL OR @SellPrice < 1
       OR @BuyCharacterID IS NULL OR @BuyCarInventoryIDX IS NULL OR @BuyInventoryCellNo IS NULL OR @BuyCharacterID = @SellCharacterID
    BEGIN
        SELECT @BuyCharacterMoney = ISNULL(CharacterMoney, 0) FROM dbo.RC_CharacterInfo WHERE CharacterID = @BuyCharacterID;
        RETURN;
    END;

    DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
    IF @Own = 1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyPersonalShopItem;
    BEGIN TRY
        DECLARE @Cap int, @Why nvarchar(60), @Money bigint, @BuyerGarage bigint, @BuyerSize int, @BuyerName nvarchar(50), @State tinyint, @Stored int,
                @Total bigint = CONVERT(bigint, @SellPrice) * @SellItemCount;
        SELECT @State = PersonalShopState FROM dbo.RC627_PersonalShop WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND CharacterID = @SellCharacterID;
        SELECT @Stored = SellPrice FROM dbo.RC627_PersonalShopPrice WITH (UPDLOCK, HOLDLOCK)
         WHERE PersonalShopIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo;
        SELECT @Money = CharacterMoney, @BuyerGarage = GarageIDX, @BuyerSize = InventorySize, @BuyerName = CharacterName
          FROM dbo.RC_CharacterInfo WITH (UPDLOCK, HOLDLOCK) WHERE CharacterID = @BuyCharacterID;
        SET @BuyCharacterMoney = ISNULL(@Money, 0);
        -- Capacity of the target inventory, found as BuyItem does: the garage or the warehouse (racer inventory size), 44 for
        -- an expansion inventory (InventoryType 1), the car's own size for a car inventory of this racer.
        SELECT @Cap = C.InventorySize
          FROM dbo.RC_CharacterInfo AS C LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID
         WHERE C.CharacterID = @BuyCharacterID AND @BuyCarInventoryIDX IN (C.GarageIDX, W.InventoryIDX);
        IF @Cap IS NULL
            SELECT @Cap = CASE L.InventoryType WHEN 1 THEN 48 ELSE V.CarInventorySize END
              FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID
             WHERE L.CharacterID = @BuyCharacterID AND L.InventoryItemIDX = @BuyCarInventoryIDX;

        IF ISNULL(@State, 0) = 0 OR @Stored IS NULL OR @Stored <> @SellPrice OR @Money IS NULL OR @Total > @Money
           OR @Cap IS NULL OR @BuyInventoryCellNo >= @Cap
           -- the cell holds only the named item, at least the requested count, none of it bound or expired
           OR NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                           WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                             AND InventoryCellNo = @SellInventoryCellNo)
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                       WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                         AND InventoryCellNo = @SellInventoryCellNo
                         AND (ItemID <> @SellItemID OR Bonding <> 0 OR ExpireDate <= GETDATE()))
           OR (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem
                WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                  AND InventoryCellNo = @SellInventoryCellNo) < @SellItemCount
           OR EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WITH (UPDLOCK, HOLDLOCK)
                       WHERE CharacterID = @BuyCharacterID AND CarInventoryIDX = @BuyCarInventoryIDX
                         AND InventoryCellNo = @BuyInventoryCellNo)
        BEGIN
            SET @Why = CASE
                WHEN ISNULL(@State, 0) = 0 THEN N'shop not open'
                WHEN @Stored IS NULL OR @Stored <> @SellPrice THEN N'price differs from the shop price list'
                WHEN @Money IS NULL THEN N'unknown buyer'
                WHEN @Total > @Money THEN N'not enough money'
                WHEN @Cap IS NULL THEN N'target inventory is not an inventory of the buyer'
                WHEN @BuyInventoryCellNo >= @Cap THEN N'target cell outside the inventory'
                WHEN NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                                  AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo)
                     THEN N'shop cell is empty'
                WHEN EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                              AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo
                              AND (ItemID <> @SellItemID OR Bonding <> 0 OR ExpireDate <= GETDATE()))
                     THEN N'item differs, is bound or expired'
                WHEN (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = @SellCharacterID
                       AND CarInventoryIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo) < @SellItemCount
                     THEN N'fewer pieces than requested'
                ELSE N'target cell is taken' END;
            INSERT dbo.RC627_PersonalShopRefusal (SellCharacterID, SellPersonalShopIDX, SellInventoryCellNo, SellItemID, SellItemCount,
                SellPrice, BuyCharacterID, BuyCarInventoryIDX, BuyInventoryCellNo, Reason)
            VALUES (@SellCharacterID, @SellPersonalShopIDX, @SellInventoryCellNo, @SellItemID, @SellItemCount, @SellPrice,
                @BuyCharacterID, @BuyCarInventoryIDX, @BuyInventoryCellNo, @Why);
            IF @Own = 1 COMMIT TRANSACTION;
            RETURN;
        END;

        UPDATE I SET CharacterID = @BuyCharacterID, CarInventoryIDX = @BuyCarInventoryIDX, InventoryCellNo = @BuyInventoryCellNo
          FROM dbo.RC_GetInventoryItem AS I
         WHERE I.InventoryItemIDX IN (SELECT TOP(@SellItemCount) InventoryItemIDX FROM dbo.RC_GetInventoryItem
                                       WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                                         AND InventoryCellNo = @SellInventoryCellNo
                                       ORDER BY InventoryItemIDX);
        UPDATE dbo.RC_CharacterInfo SET CharacterMoney = CONVERT(int, @Money - @Total) WHERE CharacterID = @BuyCharacterID;
        INSERT dbo.RC627_Mail (CharacterID, FromCharacterID, SenderName, RewardSource, MailType, Subject, Content, AttachMoney)
        VALUES (@SellCharacterID, @BuyCharacterID, ISNULL(@BuyerName, N''), 102, 2, N'개인상점 판매대금',
                ISNULL(@SellItemName, N''), CONVERT(int, @Total));
        IF NOT EXISTS (SELECT 1 FROM dbo.RC_GetInventoryItem
                        WHERE CharacterID = @SellCharacterID AND CarInventoryIDX = @SellPersonalShopIDX
                          AND InventoryCellNo = @SellInventoryCellNo)
            DELETE FROM dbo.RC627_PersonalShopPrice WHERE PersonalShopIDX = @SellPersonalShopIDX AND InventoryCellNo = @SellInventoryCellNo;
        SELECT @BuyCharacterMoney = CONVERT(int, @Money - @Total), @Result = 0;
        IF @Own = 1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        SELECT @Result = 1;
        IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION BuyPersonalShopItem;
        THROW;
    END CATCH;
END;
GO
-- @@DATA
USE [GameDB00]
GO
-- D1: unclaimed auction / personal-shop mails of the old type 15 become type 2 (any state but deleted: the held MailState 3 mail too)
UPDATE dbo.RC627_Mail SET MailType=2
WHERE RewardSource=102 AND MailType=15 AND MailState IN(1,2,3)
  AND ((AttachMoney>0 AND MoneyClaimed=0) OR (ItemID>0 AND ItemClaimed=0));
GO
-- D2: charge-on-delivery mail whose item was taken under the old rule: the money can not be taken alone any more, close it
UPDATE dbo.RC627_Mail SET MoneyClaimed=1
WHERE RewardSource=0 AND FromCharacterID>0 AND ItemID>0 AND AttachMoney>0 AND ItemClaimed=1 AND MoneyClaimed=0;
GO
-- D3: rune rows without options get the options a new rune gets (RC627_RollItemOptions).  Three places a rune can be: inventory, running auction escrow, unclaimed mail.
SET NOCOUNT ON;
DECLARE @Key bigint,@Id int,@O1 int,@O2 int,@O3 int;
DECLARE RuneInventory CURSOR LOCAL FAST_FORWARD FOR
    SELECT I.InventoryItemIDX,I.ItemID FROM dbo.RC_GetInventoryItem AS I JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=I.ItemID
    WHERE D.type=36 AND D.unknow6>0 AND I.ItemOption1=0 AND I.ItemOption2=0 AND I.ItemOption3=0 ORDER BY I.InventoryItemIDX;
OPEN RuneInventory;
FETCH NEXT FROM RuneInventory INTO @Key,@Id;
WHILE @@FETCH_STATUS=0
BEGIN
    EXEC dbo.RC627_RollItemOptions @Id,@O1 OUTPUT,@O2 OUTPUT,@O3 OUTPUT;
    IF @O1<>0 UPDATE dbo.RC_GetInventoryItem SET ItemOption1=@O1,ItemOption2=@O2,ItemOption3=@O3 WHERE InventoryItemIDX=@Key;
    FETCH NEXT FROM RuneInventory INTO @Key,@Id;
END;
CLOSE RuneInventory; DEALLOCATE RuneInventory;
DECLARE @Auction int;
DECLARE RuneEscrow CURSOR LOCAL FAST_FORWARD FOR
    SELECT E.AuctionIDX,E.SourceInventoryItemIDX,A.ItemID FROM dbo.RC627_AuctionEscrow AS E
    JOIN dbo.RC627_Auction AS A ON A.AuctionIDX=E.AuctionIDX JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=A.ItemID
    WHERE A.State IN(1,4) AND D.type=36 AND D.unknow6>0 AND E.ItemOption1=0 AND E.ItemOption2=0 AND E.ItemOption3=0
    ORDER BY E.AuctionIDX,E.SourceInventoryItemIDX;
OPEN RuneEscrow;
FETCH NEXT FROM RuneEscrow INTO @Auction,@Key,@Id;
WHILE @@FETCH_STATUS=0
BEGIN
    EXEC dbo.RC627_RollItemOptions @Id,@O1 OUTPUT,@O2 OUTPUT,@O3 OUTPUT;
    IF @O1<>0 UPDATE dbo.RC627_AuctionEscrow SET ItemOption1=@O1,ItemOption2=@O2,ItemOption3=@O3 WHERE AuctionIDX=@Auction AND SourceInventoryItemIDX=@Key;
    FETCH NEXT FROM RuneEscrow INTO @Auction,@Key,@Id;
END;
CLOSE RuneEscrow; DEALLOCATE RuneEscrow;
DECLARE RuneMail CURSOR LOCAL FAST_FORWARD FOR
    SELECT M.MailIDX,M.ItemID FROM dbo.RC627_Mail AS M JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=M.ItemID
    WHERE M.MailState IN(1,2,3) AND M.ItemClaimed=0 AND D.type=36 AND D.unknow6>0 AND M.ItemOption1=0 AND M.ItemOption2=0 AND M.ItemOption3=0
    ORDER BY M.MailIDX;
OPEN RuneMail;
FETCH NEXT FROM RuneMail INTO @Key,@Id;
WHILE @@FETCH_STATUS=0
BEGIN
    EXEC dbo.RC627_RollItemOptions @Id,@O1 OUTPUT,@O2 OUTPUT,@O3 OUTPUT;
    IF @O1<>0 UPDATE dbo.RC627_Mail SET ItemOption1=@O1,ItemOption2=@O2,ItemOption3=@O3 WHERE MailIDX=@Key;
    FETCH NEXT FROM RuneMail INTO @Key,@Id;
END;
CLOSE RuneMail; DEALLOCATE RuneMail;
GO
