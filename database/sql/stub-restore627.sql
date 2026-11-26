-- Shell procedure recovery. Each "-- DATABASE:" line starts the batches that are installed into that database.
-- Every batch begins directly with ALTER PROCEDURE: the shared installer matches the first statement of a batch.
-- DATABASE: GameDB00
ALTER PROCEDURE dbo.SendMail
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
        IF @Ok=1 AND @Attach_Type&1=1 AND @RetMoney<@Attach_Money
            SELECT @Ok=0,@Result=3;
        IF @Ok=1
        BEGIN
            IF @Attach_Type&2=2
            BEGIN
                DELETE FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=@Row;
                IF @@ROWCOUNT<>1 THROW 50690,'The attached inventory item changed while mailing.',1;
            END;
            IF @Attach_Type&1=1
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
ALTER PROCEDURE dbo.PM_MailAutoReturn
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
          AND ((M.ItemID>0 AND M.ItemClaimed=0) OR (M.AttachMoney>0 AND M.MoneyClaimed=0))
          AND M.ReceiveDate<=DATEADD(day,-@HoldDays,GETDATE());
        INSERT dbo.RC627_Mail (
            CharacterID,FromCharacterID,SenderName,RewardSource,MailType,Subject,Content,ReceiveDate,MailState,
            MoneyType,AttachMoney,ItemID,Bonding,MaxEndurance,CurEndurance,ExpireDate,
            ItemOption1,ItemOption2,ItemOption3
        )
        SELECT M.FromCharacterID,0,ISNULL(R.CharacterName,N''),0,102,LEFT(N'[반송] '+M.Subject,160),M.Content,
               CONVERT(smalldatetime,GETDATE()),2,0,
               CASE WHEN M.AttachMoney>0 AND M.MoneyClaimed=0 THEN M.AttachMoney ELSE 0 END,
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
ALTER PROCEDURE dbo.AddMission
    @CharacterID int,
    @CharacterLevel smallint,
    @MissionID int,
    @CarIDX int,
    @CarID smallint,
    @MissionResult tinyint,
    @MissionGrade tinyint,
    @Duration int,
    @S_EXP int,
    @S_CarEXP int,
    @S_Money int,
    @Mileage int
AS
BEGIN
    SET NOCOUNT ON;
    -- GameServer (0x5687C0, 0x569640) sends these twelve values after a mission and ignores the outcome.
    -- The database has no table for mission results, so nothing is stored here until one is approved.
END;
GO
ALTER PROCEDURE dbo.GetOilSkillUsing
    @CharacterID int,
    @CarIDX int
AS
BEGIN
    SET NOCOUNT ON;
    -- GameServer (0x65E8F0) reads columns 1..10 as the use counts of skills 901..910, in the order that
    -- AddOilSkill stores them; columns 11 and 12 are not read. Without a row the server zeroes every skill.
    SELECT RedRPM,MaxRPM,Torque,Buo,Buji,ClearMind,MissionEXP,RP,Jewelry,GLPrayer,
           CONVERT(smalldatetime,FueledAt) AS FueledAt,CONVERT(smalldatetime,FueledAt) AS UpdatedAt
    FROM dbo.RC627_CarFuelSkill WHERE CharacterID=@CharacterID AND CarIDX=@CarIDX;
END;
GO
ALTER PROCEDURE dbo.SetShortCut
    @CharacterID int,
    @KeyCode smallint,
    @FunctionGroup tinyint,
    @FunctionID int,
    @ShortCutIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    -- The server stores the returned index as the identity of the shortcut and later passes it to DelShortcut.
    -- A repeated key code keeps its index and only changes the function.
    SET @ShortCutIDX=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION SetShortcutRow;
    BEGIN TRY
        UPDATE dbo.RC_Shortcut WITH(UPDLOCK,HOLDLOCK) SET Unknow1=@FunctionGroup,Unknow2=@FunctionID
        WHERE CharacterId=@CharacterID AND ShortcutId=@KeyCode;
        IF @@ROWCOUNT=0
        BEGIN
            INSERT dbo.RC_Shortcut(CharacterId,ShortcutId,Unknow1,Unknow2,Unknow3)
            VALUES(@CharacterID,@KeyCode,@FunctionGroup,@FunctionID,1);
            SET @ShortCutIDX=CONVERT(int,SCOPE_IDENTITY());
        END
        ELSE
            SELECT @ShortCutIDX=MAX(Id) FROM dbo.RC_Shortcut WHERE CharacterId=@CharacterID AND ShortcutId=@KeyCode;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION SetShortcutRow;
        THROW;
    END CATCH;
END;
GO
ALTER PROCEDURE dbo.GetShortcut
    @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- GameServer shortcut loader (0x53BE70) reads (index int, key code smallint, function group tinyint,
    -- function id int) and keeps the highest index when a key code repeats.
    SELECT CONVERT(int,Id) AS ShortcutIDX,CONVERT(smallint,ShortcutId) AS KeyCode,
           CONVERT(tinyint,Unknow1) AS FunctionGroup,CONVERT(int,Unknow2) AS FunctionID
    FROM dbo.RC_Shortcut
    WHERE CharacterId=@CharacterID AND ShortcutId BETWEEN -32768 AND 32767 AND Unknow1 BETWEEN 0 AND 255
    ORDER BY Id;
END;
GO
ALTER PROCEDURE dbo.DelShortcut
    @ShortcutIDX int
AS
BEGIN
    SET NOCOUNT ON;
    -- The index is the one SetShortCut returned. Rows that repeat the key of the same character go too,
    -- otherwise the loader would bring back an older row for that key on the next login.
    DELETE S FROM dbo.RC_Shortcut AS S
    JOIN dbo.RC_Shortcut AS T ON T.Id=@ShortcutIDX AND S.CharacterId=T.CharacterId AND S.ShortcutId=T.ShortcutId;
END;
GO
ALTER PROCEDURE dbo.GetAuctionSellLog
    @MaxDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    -- AuctionAgent (0x416A50) runs this hourly and finishes every returned row through GetAuctionBuyLog.
    -- The single-shard escrow keeps no three-step sell log, so there is nothing to restore.
    SELECT CONVERT(int,NULL) AS AuctionIDX,CONVERT(int,NULL) AS SellCharacterDBID,CONVERT(tinyint,NULL) AS Col3,
           CONVERT(int,NULL) AS SellCharacterID,CONVERT(int,NULL) AS SellItemID,CONVERT(int,NULL) AS Col6,
           CONVERT(tinyint,NULL) AS SellItemCount,CONVERT(smalldatetime,NULL) AS SoldAt
    WHERE 1=0;
END;
GO
-- DATABASE: GlobalAccount
ALTER PROCEDURE dbo.GetBonusTime
AS
BEGIN
    SET NOCOUNT ON;
    -- GameServer (0x46EDF0) and RaceAgent (0x4C1FF0) expect 13 columns per bonus window: name, start, end and
    -- ten values. No bonus-time data exists in the database or the 590 backup, so the list is empty.
    SELECT CONVERT(nvarchar(100),NULL) AS BonusName,CONVERT(smalldatetime,NULL) AS StartDate,
           CONVERT(smalldatetime,NULL) AS EndDate,CONVERT(int,NULL) AS Value1,CONVERT(int,NULL) AS Value2,
           CONVERT(int,NULL) AS Value3,CONVERT(int,NULL) AS Value4,CONVERT(int,NULL) AS Value5,
           CONVERT(int,NULL) AS Value6,CONVERT(int,NULL) AS Value7,CONVERT(int,NULL) AS Value8,
           CONVERT(int,NULL) AS Value9,CONVERT(int,NULL) AS Value10
    WHERE 1=0;
END;
