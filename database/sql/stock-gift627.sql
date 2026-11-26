IF OBJECT_ID(N'dbo.RC627_StockGift',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_StockGift (
        GiftIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        FromCharacterID int NOT NULL,
        SenderName nvarchar(50) NOT NULL,
        StockID int NOT NULL,
        GiftMessage nvarchar(255) NOT NULL,
        GiftValue int NOT NULL,
        GiftType tinyint NOT NULL,
        GiftState tinyint NOT NULL DEFAULT(3),
        CreateDate smalldatetime NOT NULL,
        LoginEventIDX int NULL,
        AccountID int NULL
    );
    CREATE INDEX IX_RC627_StockGift_Recipient ON dbo.RC627_StockGift(CharacterID,GiftState,GiftIDX);
    CREATE UNIQUE INDEX UX_RC627_StockGift_LoginEvent
        ON dbo.RC627_StockGift(LoginEventIDX,AccountID,StockID) WHERE LoginEventIDX IS NOT NULL;
END;
GO
ALTER PROCEDURE dbo.GetRecentIDX @CharacterID int,@RecentMailIDX int OUTPUT,@RecentGiftIDX int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @RecentMailIDX=ISNULL(MAX(MailIDX),0) FROM dbo.RC627_Mail WHERE CharacterID=@CharacterID;
    SELECT @RecentGiftIDX=ISNULL(MAX(GiftIDX),0) FROM dbo.RC627_StockGift WHERE CharacterID=@CharacterID;
END;
GO
ALTER PROCEDURE dbo.GetGift @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT GiftIDX,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftState,CreateDate
    FROM dbo.RC627_StockGift
    WHERE CharacterID=@CharacterID AND GiftState IN(1,2,3)
    ORDER BY GiftIDX DESC;
END;
GO
CREATE PROCEDURE dbo.ChkExistGiftStockID @CharacterID int,@StockID int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS(
        SELECT 1 FROM dbo.RC627_StockGift WHERE CharacterID=@CharacterID AND StockID=@StockID AND GiftState IN(1,2,3)
    ) THEN 1 ELSE 0 END;
END;
GO
CREATE PROCEDURE dbo.SetSystemGiftItem @CharacterID int,@GiftMessage nvarchar(255),@StockID int,
    @GiftValue int,@GiftType tinyint,@CreateDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID)
        THROW 50660, 'The stock gift recipient does not exist.',1;
    IF NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetStockList WHERE StockID=@StockID)
        THROW 50661, 'The stock gift product does not exist.',1;
    IF @CreateDate IS NULL OR ISNULL(@GiftValue,0)=0
        THROW 50662, 'The native stock gift signature and date are required.',1;
    INSERT dbo.RC627_StockGift
        (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
    VALUES(@CharacterID,0,N'',@StockID,ISNULL(@GiftMessage,N''),@GiftValue,@GiftType,@CreateDate);
END;
GO
CREATE PROCEDURE dbo.SetLoginEventGift @StockID int,@AccountID int,@CharacterID int,@EventMessage nvarchar(255)
AS
BEGIN
    SET NOCOUNT ON;
    DECLARE @EventIDX int,@Now datetime=GETDATE();
    SELECT TOP(1) @EventIDX=E.LoginEventIDX
    FROM GameEvent.dbo.RC627_LoginEvent AS E
    JOIN GameEvent.dbo.RC627_LoginEventStock AS S ON S.LoginEventIDX=E.LoginEventIDX
    WHERE S.StockID=@StockID AND E.EventMessage=@EventMessage
      AND E.StartsAt<=@Now AND @Now<DATEADD(minute,1,CONVERT(datetime,E.EndsAt))
    ORDER BY E.StartsAt DESC,E.LoginEventIDX DESC;
    IF @EventIDX IS NULL OR NOT EXISTS (
        SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID AND AccountID=@AccountID
    ) OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetStockList WHERE StockID=@StockID)
        THROW 50663, 'The login gift is missing an active event, compatible stock or owning account.',1;

    -- The native list reader accepts a system gift marker for the login path, which has no gift value input.
    INSERT dbo.RC627_StockGift
        (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate,LoginEventIDX,AccountID)
    SELECT @CharacterID,0,N'',@StockID,@EventMessage,1245791051,4,@Now,@EventIDX,@AccountID
    WHERE NOT EXISTS (
        SELECT 1 FROM dbo.RC627_StockGift WITH(UPDLOCK,HOLDLOCK)
        WHERE LoginEventIDX=@EventIDX AND AccountID=@AccountID AND StockID=@StockID
    );
END;
GO
CREATE PROCEDURE dbo.GiftItem @CharacterID int,@BuyCharacterID int,@GiftMessage nvarchar(255),
    @GiftValue int,@StockID int,@Price int,@CreateDate smalldatetime,@CharacterMoney int OUTPUT,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SELECT @CharacterMoney=0,@Result=1;
    IF @CharacterID=@BuyCharacterID OR ISNULL(@Price,-1)<0 OR ISNULL(@GiftValue,0)=0 OR @CreateDate IS NULL
       OR NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetStockList WHERE StockID=@StockID)
       OR NOT EXISTS (SELECT 1 FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID) RETURN;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END;
    IF @Own=1 BEGIN TRANSACTION;
    ELSE SAVE TRANSACTION BuyStockGift;
    BEGIN TRY
        DECLARE @Sender nvarchar(50);
        SELECT @Sender=CharacterName,@CharacterMoney=CharacterMoney
        FROM dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterID=@BuyCharacterID;
        IF @Sender IS NOT NULL AND @CharacterMoney>=@Price
        BEGIN
            INSERT dbo.RC627_StockGift
                (CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,CreateDate)
            VALUES(@CharacterID,@BuyCharacterID,@Sender,@StockID,ISNULL(@GiftMessage,N''),@GiftValue,0,@CreateDate);
            SET @CharacterMoney-=@Price;
            UPDATE dbo.RC_CharacterInfo SET CharacterMoney=@CharacterMoney WHERE CharacterID=@BuyCharacterID;
            SET @Result=0;
        END;
        IF @Own=1 COMMIT TRANSACTION;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION BuyStockGift;
        THROW;
    END CATCH;
END;
