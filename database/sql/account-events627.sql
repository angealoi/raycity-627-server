IF OBJECT_ID(N'dbo.RC627_AccountDice',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_AccountDice (
        AccountID int NOT NULL PRIMARY KEY,
        CurrentCount int NOT NULL DEFAULT(0),
        DayAcquireCount int NOT NULL DEFAULT(0),
        LastAcquireDate smalldatetime NOT NULL DEFAULT('19000101'),
        LoginAcquireDate smalldatetime NOT NULL DEFAULT('19000101'),
        GiftClaimed bit NOT NULL DEFAULT(0),
        DiceState nvarchar(4000) NOT NULL DEFAULT(N'')
    );
END;
IF OBJECT_ID(N'dbo.RC627_LoginEvent',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_LoginEvent (
        LoginEventIDX int NOT NULL PRIMARY KEY,
        EventType tinyint NOT NULL,
        EventMessage nvarchar(500) NOT NULL,
        StartsAt smalldatetime NOT NULL,
        EndsAt smalldatetime NOT NULL,
        AccountCutoff smalldatetime NOT NULL
    );
END;
IF OBJECT_ID(N'dbo.RC627_LoginEventStock',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_LoginEventStock (
        LoginEventIDX int NOT NULL REFERENCES dbo.RC627_LoginEvent(LoginEventIDX),
        StockID int NOT NULL,
        PRIMARY KEY(LoginEventIDX,StockID)
    );
END;
IF OBJECT_ID(N'dbo.RC627_LoginEventClaim',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_LoginEventClaim (
        LoginEventIDX int NOT NULL REFERENCES dbo.RC627_LoginEvent(LoginEventIDX),
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        RecordedAt smalldatetime NOT NULL DEFAULT(GETDATE()),
        PRIMARY KEY(LoginEventIDX,AccountID)
    );
END;
GO
CREATE PROCEDURE dbo.GetAccountDiceInfo
    @AccountID int,
    @CurrentCNT int OUTPUT,
    @DayAcquireCNT int OUTPUT,
    @LastAcquireDate smalldatetime OUTPUT,
    @LoginAcquireDate smalldatetime OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @CurrentCNT=0;
    SET @DayAcquireCNT=0;
    SET @LastAcquireDate='19000101';
    SET @LoginAcquireDate='19000101';
    SELECT @CurrentCNT=CurrentCount,@DayAcquireCNT=DayAcquireCount,
           @LastAcquireDate=LastAcquireDate,@LoginAcquireDate=LoginAcquireDate
    FROM dbo.RC627_AccountDice WHERE AccountID=@AccountID;
END;
GO
CREATE PROCEDURE dbo.AddDiceCount
    @AccountID int,
    @UpdateSource tinyint,
    @DiceAmount tinyint,
    @AcquireDate smalldatetime
AS
BEGIN
    SET NOCOUNT ON;
    IF @DiceAmount=0 RETURN;
    DECLARE @Login bit=CASE WHEN @UpdateSource IN (121,122) THEN 1 ELSE 0 END;
    DECLARE @Gift bit=CASE WHEN @UpdateSource=102 THEN 1 ELSE 0 END;
    MERGE dbo.RC627_AccountDice WITH(HOLDLOCK) AS D
    USING(VALUES(@AccountID)) AS S(AccountID) ON D.AccountID=S.AccountID
    WHEN MATCHED AND @AcquireDate>=D.LastAcquireDate
      AND (@Login=0 OR DATEDIFF(day,D.LoginAcquireDate,@AcquireDate)>0)
      AND (@Gift=0 OR D.GiftClaimed=0)
    THEN UPDATE SET
        CurrentCount=D.CurrentCount+@DiceAmount,
        DayAcquireCount=CASE WHEN DATEDIFF(day,D.LastAcquireDate,@AcquireDate)=0
                             THEN D.DayAcquireCount+@DiceAmount ELSE @DiceAmount END,
        LastAcquireDate=@AcquireDate,
        LoginAcquireDate=CASE WHEN @Login=1 THEN @AcquireDate ELSE D.LoginAcquireDate END,
        GiftClaimed=CASE WHEN @Gift=1 THEN 1 ELSE D.GiftClaimed END
    WHEN NOT MATCHED THEN INSERT(AccountID,CurrentCount,DayAcquireCount,LastAcquireDate,LoginAcquireDate,GiftClaimed)
        VALUES(@AccountID,@DiceAmount,@DiceAmount,@AcquireDate,CASE WHEN @Login=1 THEN @AcquireDate ELSE '19000101' END,@Gift);
END;
GO
CREATE PROCEDURE dbo.NW_GetDiceState @AccountID int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT CONVERT(int,GiftClaimed) AS GiftClaimed,DiceState
    FROM dbo.RC627_AccountDice WHERE AccountID=@AccountID;
END;
GO
CREATE PROCEDURE dbo.SetDiceState @AccountID int,@DiceState nvarchar(4000)
AS
BEGIN
    SET NOCOUNT ON;
    MERGE dbo.RC627_AccountDice WITH(HOLDLOCK) AS D
    USING(VALUES(@AccountID,COALESCE(@DiceState,N''))) AS S(AccountID,DiceState) ON D.AccountID=S.AccountID
    WHEN MATCHED THEN UPDATE SET DiceState=S.DiceState
    WHEN NOT MATCHED THEN INSERT(AccountID,DiceState) VALUES(S.AccountID,S.DiceState);
END;
GO
ALTER PROCEDURE dbo.GetLoginEvent
AS
BEGIN
    SET NOCOUNT ON;
    SELECT LoginEventIDX,EventType,EventMessage,StartsAt,EndsAt,AccountCutoff
    FROM dbo.RC627_LoginEvent ORDER BY LoginEventIDX;
END;
GO
CREATE PROCEDURE dbo.ChkExistsLoginEventLog @AccountID int,@LoginEventIDX int,@Result tinyint OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Result=CASE WHEN EXISTS (
        SELECT 1 FROM dbo.RC627_LoginEventClaim WHERE LoginEventIDX=@LoginEventIDX AND AccountID=@AccountID
    ) THEN 1 ELSE 0 END;
END;
GO
CREATE PROCEDURE dbo.GetLoginEventItem @LoginEventIDX int
AS
BEGIN
    SET NOCOUNT ON;
    SELECT StockID FROM dbo.RC627_LoginEventStock WHERE LoginEventIDX=@LoginEventIDX ORDER BY StockID;
END;
GO
CREATE PROCEDURE dbo.AddLoginEventLog @LoginEventIDX int,@AccountID int,@CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_LoginEventClaim(LoginEventIDX,AccountID,CharacterID)
    SELECT @LoginEventIDX,@AccountID,@CharacterID
    WHERE NOT EXISTS (
        SELECT 1 FROM dbo.RC627_LoginEventClaim WITH(UPDLOCK,HOLDLOCK)
        WHERE LoginEventIDX=@LoginEventIDX AND AccountID=@AccountID
    );
END;
