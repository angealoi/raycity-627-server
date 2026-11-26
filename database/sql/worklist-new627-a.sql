-- Wave 3, file A (written 2026-11-25, NOT INSTALLED): cash shop, random capsule purchase, publisher login paths,
-- coupon information and small GameDB00 / GameStat procedures that the server calls and the database did not have.
-- Generated from the contract CSVs (headers) by a build script; the SQL below is the deliverable. Installed by
-- install-recovery-wave3.py (--file worklist-new627-a); checks in wave3_verify_worklist_new627_a.py.
--
-- Arbitrary rules (nothing in the 590 backup or the spec defines them; "임의 규칙"):
--   * Cash: one balance per account = RC_Account.CashBalance (the value InitFromAS and *_GetCashBalance report). The
--     GS/ME/NY/AS purchase procedures subtract @Price from it and write RC627_CashLog (NWTID 'RAY'+12 digits, feature 26);
--     not enough cash gives Result 2 and changes nothing. NW purchases were paid by the publisher: only logged.
--     (The directive suggested a separate RC627_CashBalance table; the existing column is used so that the login
--     response and the purchase procedures cannot disagree. No table or column of RC_Account is changed.)
--   * Purchase Result: 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (the whole purchase is rolled back).
--     Character name: 1 name taken, 2 not enough cash, 3 invalid name or unknown racer; names are 1..40 characters.
--   * One-time products (ChkExistCashItemStockID): inventory expansion and personal shop service. Items/cars can be rebought.
--   * Item/car grants go through BuyItem/BuyCar at price 0, so capacity and stacking rules are the game-money ones.
--   * Publisher logins ME / 9You / Pmang are password-free: the user id maps to an account created on first use
--     (RC627_PublisherAccount, RC_Account.EmailID 'ME_<id>'); existing accounts are only read, never changed.
--   * Random capsule machine 1 (RC627_CapsuleMachine): rain 1,000 40%, rain 10,000 30%, items 11948 20% / 11949 10%.
--   * Sample coupons 1 (10,000 money) and 2 (item 11948) in GameCoupon; one use per account (feature 24, result 8 is
--     decided by SetUseCoupon from RC627_CouponUse).
-- Not in this file: NW_GetPCInventory (GameDB00 already has a TABLE of that name, so the procedure cannot be created
-- without renaming/dropping the table: needs a user decision); SetClearErrorInventory and SetRentCarLevelInfo
-- already exist (trade-personalshop627.sql, car-ext-rent627.sql).

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
IF OBJECT_ID(N'dbo.RC627_CashLog',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CashLog (
        CashLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        StockID int NOT NULL,
        Price int NOT NULL,
        Kind char(1) NOT NULL,             -- T item, C car, I inventory expansion, P personal shop, N character name, G gift, R random capsule
        Publisher char(2) NOT NULL,        -- AS GS ME NW NY
        NWTID nvarchar(32) NOT NULL DEFAULT(N''),
        NWSaleID int NOT NULL DEFAULT(0),
        BalanceAfter int NOT NULL,
        LoggedAt datetime NOT NULL DEFAULT(GETDATE())
    );
    CREATE INDEX IX_RC627_CashLog_Character ON dbo.RC627_CashLog(CharacterID,StockID,Kind);
END
GO
IF OBJECT_ID(N'dbo.RC627_CashErrorLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_CashErrorLog (
        ErrorLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL, NWTID nvarchar(32) NOT NULL, NWSaleID int NOT NULL, NWCashBalance int NOT NULL,
        StockID int NOT NULL, Price int NOT NULL, Phase tinyint NOT NULL, ErrorCode tinyint NOT NULL,
        LoggedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
IF OBJECT_ID(N'dbo.RC627_PublisherAccount',N'U') IS NULL
    CREATE TABLE dbo.RC627_PublisherAccount (
        Publisher char(2) NOT NULL,        -- NW ME NY GS
        UserKey nvarchar(50) NOT NULL,     -- the publisher's user id (NW: the numeric user serial as text)
        AccountID int NOT NULL,
        CreatedAt datetime NOT NULL DEFAULT(GETDATE()),
        CONSTRAINT PK_RC627_PublisherAccount PRIMARY KEY (Publisher,UserKey)
    );
GO
CREATE OR ALTER PROCEDURE dbo.RC627_CashSpend
    @AccountID int, @CharacterID int, @StockID int, @Price int, @Kind char(1), @Publisher char(2),
    @Balance int OUTPUT, @CashLogIDX int OUTPUT, @NWTID nvarchar(32) OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Helper of the cash purchase procedures. Takes @Price from RC_Account.CashBalance (the value InitFromAS and
    -- AS_GetCashBalance report) and writes the RC627_CashLog row. Result 0 ok, 1 unknown account or bad price,
    -- 2 not enough cash (nothing changed). The caller owns the transaction.
    SET NOCOUNT ON;
    SELECT @Balance=0,@CashLogIDX=0,@NWTID=N'',@Result=1;
    IF @Price IS NULL OR @Price<0 OR @AccountID IS NULL RETURN 0;
    DECLARE @After TABLE (CashBalance int);
    UPDATE dbo.RC_Account SET CashBalance=ISNULL(CashBalance,0)-@Price
    OUTPUT inserted.CashBalance INTO @After
    WHERE AccountID=@AccountID AND ISNULL(CashBalance,0)>=@Price;
    IF @@ROWCOUNT=1
    BEGIN
        SELECT @Balance=CashBalance FROM @After;
        INSERT dbo.RC627_CashLog(AccountID,CharacterID,StockID,Price,Kind,Publisher,BalanceAfter)
        VALUES(@AccountID,@CharacterID,@StockID,@Price,@Kind,@Publisher,@Balance);
        SET @CashLogIDX=SCOPE_IDENTITY();
        SET @NWTID=N'RAY'+RIGHT(N'000000000000'+CONVERT(nvarchar(12),@CashLogIDX),12);
        UPDATE dbo.RC627_CashLog SET NWTID=@NWTID WHERE CashLogIDX=@CashLogIDX;
        SET @Result=0;
    END
    ELSE
    BEGIN
        SELECT @Balance=ISNULL(CashBalance,0),@Result=2 FROM dbo.RC_Account WHERE AccountID=@AccountID;
    END;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.RC627_CashRecord
    @AccountID int, @CharacterID int, @StockID int, @Price int, @Kind char(1), @Publisher char(2),
    @NWTID nvarchar(32), @NWSaleID int, @NWCashBalance int, @CashLogIDX int OUTPUT
AS
BEGIN
    -- Purchases of the NW publisher were paid by the publisher's billing (the server passes NWTID/NWSaleID and the
    -- balance); only the log row is written here.
    SET NOCOUNT ON;
    INSERT dbo.RC627_CashLog(AccountID,CharacterID,StockID,Price,Kind,Publisher,NWTID,NWSaleID,BalanceAfter)
    VALUES(ISNULL(@AccountID,0),@CharacterID,@StockID,ISNULL(@Price,0),@Kind,@Publisher,LEFT(ISNULL(@NWTID,N''),32),
           ISNULL(@NWSaleID,0),ISNULL(@NWCashBalance,0));
    SET @CashLogIDX=SCOPE_IDENTITY();
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.RC627_PublisherResolve
    @Publisher char(2), @UserKey nvarchar(50), @AccountID int OUTPUT, @IsNew tinyint OUTPUT
AS
BEGIN
    -- Maps a publisher user id to an account, creating the account (RC_Account row, EmailID 'XX_<key>') on first use.
    -- No password is kept: these publisher paths are password-free (arbitrary rule). Existing accounts are never changed.
    SET NOCOUNT ON;
    SELECT @AccountID=0,@IsNew=0;
    IF NULLIF(LTRIM(RTRIM(ISNULL(@UserKey,N''))),N'') IS NULL RETURN 0;
    SELECT @AccountID=AccountID FROM dbo.RC627_PublisherAccount WHERE Publisher=@Publisher AND UserKey=@UserKey;
    IF @AccountID>0 RETURN 0;
    DECLARE @Email nvarchar(50)=LEFT(@Publisher+N'_'+@UserKey,50);
    SELECT @AccountID=CONVERT(int,AccountID) FROM dbo.RC_Account WHERE EmailID=@Email;
    IF ISNULL(@AccountID,0)=0
    BEGIN
        INSERT dbo.RC_Account(EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Ban,Session)
        VALUES(@Email,NULL,0,5,1990,0,GETDATE(),0,0,0);
        SET @AccountID=CONVERT(int,SCOPE_IDENTITY());
        SET @IsNew=1;
    END;
    INSERT dbo.RC627_PublisherAccount(Publisher,UserKey,AccountID) VALUES(@Publisher,@UserKey,@AccountID);
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.AS_GetCashBalance
    @AccountID int,
    @AsCashBalance int OUTPUT
AS
BEGIN
    -- One cash balance per account: RC_Account.CashBalance (the value InitFromAS reports). Unknown account: 0.
    SET NOCOUNT ON;
    SET @AsCashBalance = 0;
    SELECT @AsCashBalance = ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_GetCashBalance
    @AccountID int,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- One cash balance per account: RC_Account.CashBalance (the value InitFromAS reports). Unknown account: 0.
    SET NOCOUNT ON;
    SET @GsCashBalance = 0;
    SELECT @GsCashBalance = ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_GetCashBalance
    @AccountID int,
    @MeCashBalance int OUTPUT
AS
BEGIN
    -- One cash balance per account: RC_Account.CashBalance (the value InitFromAS reports). Unknown account: 0.
    SET NOCOUNT ON;
    SET @MeCashBalance = 0;
    SELECT @MeCashBalance = ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_GetCashBalance
    @AccountID int,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- One cash balance per account: RC_Account.CashBalance (the value InitFromAS reports). Unknown account: 0.
    SET NOCOUNT ON;
    SET @NyCashBalance = 0;
    SELECT @NyCashBalance = ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ChkExistCashItemStockID
    @CharacterID int,
    @StockID int,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Result 1 when the racer already bought this product as a one-time cash product (inventory expansion or
    -- personal shop service, log kinds I and P). Other products can be bought again (arbitrary rule).
    SET NOCOUNT ON;
    SET @Result = CASE WHEN EXISTS (SELECT 1 FROM dbo.RC627_CashLog WHERE CharacterID=@CharacterID AND StockID=@StockID
                                     AND Kind IN ('I','P')) THEN 1 ELSE 0 END;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_AddCashItemErrorLog
    @CharacterID int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @Phase tinyint,
    @ErrorCode tinyint
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_CashErrorLog(CharacterID,NWTID,NWSaleID,NWCashBalance,StockID,Price,Phase,ErrorCode)
    VALUES(@CharacterID,LEFT(ISNULL(@NWTID,N''),32),@NWSaleID,@NWCashBalance,@StockID,@Price,@Phase,@ErrorCode);
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.AS_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT,
    @ASCashBalance int OUTPUT
AS
BEGIN
    -- Result 0 renamed; 1 the name is taken; 2 not enough cash; 3 invalid name or unknown racer (server maps 1->11, 2->12,
    -- 3->13). The name is changed in GameDB00.RC_CharacterInfo; names are 1..40 characters (arbitrary rule).
    SET NOCOUNT ON;
    SELECT @Result=3,@ASCashBalance=0;
    DECLARE @AccountID int,@Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Paid tinyint=0,@Bal int=0,@Log int,@Tid nvarchar(32);
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL OR NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0 GOTO Done;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashRename;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
        EXEC dbo.RC627_CashSpend @AccountID,@CharacterID,@StockID,@Price,'N','AS',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
        SET @ASCashBalance=@Bal;
            IF @Paid=2 SET @Result=2;
            ELSE IF @Paid<>0 SET @Result=3;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashRename;
        SET @Result=3;
    END CATCH;
    Done:
    SELECT @ASCashBalance=ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- Result 0 renamed; 1 the name is taken; 2 not enough cash; 3 invalid name or unknown racer (server maps 1->11, 2->12,
    -- 3->13). The name is changed in GameDB00.RC_CharacterInfo; names are 1..40 characters (arbitrary rule).
    SET NOCOUNT ON;
    SELECT @Result=3,@GsCashBalance=0;
    DECLARE @AccountID int,@Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Paid tinyint=0,@Bal int=0,@Log int,@Tid nvarchar(32);
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL OR NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0 GOTO Done;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashRename;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
        EXEC dbo.RC627_CashSpend @AccountID,@CharacterID,@StockID,@Price,'N','GS',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
        SET @GsCashBalance=@Bal;
            IF @Paid=2 SET @Result=2;
            ELSE IF @Paid<>0 SET @Result=3;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashRename;
        SET @Result=3;
    END CATCH;
    Done:
    SELECT @GsCashBalance=ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT,
    @MECashBalance int OUTPUT
AS
BEGIN
    -- Result 0 renamed; 1 the name is taken; 2 not enough cash; 3 invalid name or unknown racer (server maps 1->11, 2->12,
    -- 3->13). The name is changed in GameDB00.RC_CharacterInfo; names are 1..40 characters (arbitrary rule).
    SET NOCOUNT ON;
    SELECT @Result=3,@MECashBalance=0;
    DECLARE @AccountID int,@Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Paid tinyint=0,@Bal int=0,@Log int,@Tid nvarchar(32);
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL OR NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0 GOTO Done;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashRename;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
        EXEC dbo.RC627_CashSpend @AccountID,@CharacterID,@StockID,@Price,'N','ME',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
        SET @MECashBalance=@Bal;
            IF @Paid=2 SET @Result=2;
            ELSE IF @Paid<>0 SET @Result=3;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashRename;
        SET @Result=3;
    END CATCH;
    Done:
    SELECT @MECashBalance=ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Result 0 renamed; 1 the name is taken; 2 not enough cash; 3 invalid name or unknown racer (server maps 1->11, 2->12,
    -- 3->13). The name is changed in GameDB00.RC_CharacterInfo; names are 1..40 characters (arbitrary rule).
    SET NOCOUNT ON;
    SELECT @Result=3;
    DECLARE @AccountID int,@Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Paid tinyint=0,@Bal int=0,@Log int,@Tid nvarchar(32);
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL OR NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0 GOTO Done;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashRename;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
        EXEC dbo.RC627_CashRecord @AccountID,@CharacterID,@StockID,@Price,'N','NW',@NWTID,@NWSaleID,@NWCashBalance,@Log OUTPUT;
        SET @Paid=0;
            IF @Paid=2 SET @Result=2;
            ELSE IF @Paid<>0 SET @Result=3;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashRename;
        SET @Result=3;
    END CATCH;
    Done:
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyCashCharacterName
    @CharacterID int,
    @CharacterName nvarchar(50),
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- Result 0 renamed; 1 the name is taken; 2 not enough cash; 3 invalid name or unknown racer (server maps 1->11, 2->12,
    -- 3->13). The name is changed in GameDB00.RC_CharacterInfo; names are 1..40 characters (arbitrary rule).
    SET NOCOUNT ON;
    SELECT @Result=3,@NyCashBalance=0;
    DECLARE @AccountID int,@Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Paid tinyint=0,@Bal int=0,@Log int,@Tid nvarchar(32);
    SELECT @AccountID=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @AccountID IS NULL OR NULLIF(LTRIM(RTRIM(ISNULL(@CharacterName,N''))),N'') IS NULL OR LEN(@CharacterName)>40 OR ISNULL(@Price,-1)<0 GOTO Done;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashRename;
    BEGIN TRY
        IF EXISTS (SELECT 1 FROM GameDB00.dbo.RC_CharacterInfo WITH(UPDLOCK,HOLDLOCK) WHERE CharacterName=@CharacterName AND CharacterID<>@CharacterID)
            SET @Result=1;
        ELSE
        BEGIN
        EXEC dbo.RC627_CashSpend @AccountID,@CharacterID,@StockID,@Price,'N','NY',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
        SET @NyCashBalance=@Bal;
            IF @Paid=2 SET @Result=2;
            ELSE IF @Paid<>0 SET @Result=3;
            ELSE
            BEGIN
                UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterName=@CharacterName WHERE CharacterID=@CharacterID;
                SET @Result=0;
            END;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashRename; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashRename;
        SET @Result=3;
    END CATCH;
    Done:
    SELECT @NyCashBalance=ISNULL(CashBalance,0) FROM dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.AddAccount
    @UserID nvarchar(50),
    @AccountID int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Creates an account for @UserID (local authentication path). Result 0 created, 1 empty id, 2 id already exists
    -- (@AccountID then holds the existing account). No password is stored (arbitrary rule: password-free local path).
    SET NOCOUNT ON;
    SELECT @AccountID=0,@Result=1;
    IF NULLIF(LTRIM(RTRIM(ISNULL(@UserID,N''))),N'') IS NULL OR LEN(@UserID)>50 RETURN 0;
    SELECT @AccountID=CONVERT(int,AccountID) FROM dbo.RC_Account WHERE EmailID=@UserID;
    IF ISNULL(@AccountID,0)>0 BEGIN SET @Result=2; RETURN 0; END;
    INSERT dbo.RC_Account(EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Ban,Session)
    VALUES(@UserID,NULL,0,5,1990,0,GETDATE(),0,0,0);
    SELECT @AccountID=CONVERT(int,SCOPE_IDENTITY()),@Result=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.InitFromLocal
    @UserID nvarchar(50),
    @AccountID int OUTPUT,
    @AccountState smallint OUTPUT,
    @LastTutorialID tinyint OUTPUT,
    @AccountCreateDate smalldatetime OUTPUT,
    @Gender tinyint OUTPUT,
    @BirthYear smallint OUTPUT
AS
BEGIN
    -- Local authentication: finds the account named @UserID. AccountID 0 = no such (or banned) account; the server then
    -- calls AddAccount when its auto-create setting is on. Existing accounts are only read.
    SET NOCOUNT ON;
    SELECT @AccountID=0,@AccountState=0,@LastTutorialID=0,@AccountCreateDate='19000101',@Gender=0,@BirthYear=0;
    SELECT TOP(1) @AccountID=CONVERT(int,A.AccountID),@AccountState=CONVERT(smallint,ISNULL(A.AccountState,0)),
           @LastTutorialID=CONVERT(tinyint,CASE WHEN A.LastTutorial BETWEEN 0 AND 255 THEN A.LastTutorial ELSE 0 END),
           @AccountCreateDate=CASE WHEN A.CreateDate BETWEEN '19000101' AND '20790606' THEN CONVERT(smalldatetime,A.CreateDate) ELSE '19000101' END,
           @Gender=CONVERT(tinyint,CASE WHEN A.Gender BETWEEN 0 AND 255 THEN A.Gender ELSE 0 END),
           @BirthYear=CONVERT(smallint,CASE WHEN A.BirthYear BETWEEN 0 AND 32767 THEN A.BirthYear ELSE 0 END)
    FROM dbo.RC_Account AS A WHERE A.EmailID=@UserID AND A.Ban=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.InitFromPmang
    @NWUserSerial int,
    @NWUserID nvarchar(50),
    @NWRegion tinyint,
    @NWAges tinyint,
    @NWGender tinyint,
    @NWBirthYear smallint,
    @NWUserType smallint,
    @AccountID int OUTPUT,
    @AccountState smallint OUTPUT,
    @LastTutorialID tinyint OUTPUT,
    @AccountCreateDate smalldatetime OUTPUT
AS
BEGIN
    -- NW (Pmang) path: the user serial maps to an account; the account is created on first use (arbitrary rule). The
    -- server has already checked the MD5 of the request before calling.
    SET NOCOUNT ON;
    SELECT @AccountID=0,@AccountState=0,@LastTutorialID=0,@AccountCreateDate='19000101';
    DECLARE @Key int,@New tinyint,@Text nvarchar(50)=CONVERT(nvarchar(50),@NWUserSerial);
    EXEC dbo.RC627_PublisherResolve 'NW',@Text,@Key OUTPUT,@New OUTPUT;
    IF ISNULL(@Key,0)=0 RETURN 0;
    IF @New=1 UPDATE dbo.RC_Account SET Gender=@NWGender,BirthYear=@NWBirthYear WHERE AccountID=@Key;
    SELECT TOP(1) @AccountID=CONVERT(int,A.AccountID),@AccountState=CONVERT(smallint,ISNULL(A.AccountState,0)),
           @LastTutorialID=CONVERT(tinyint,CASE WHEN A.LastTutorial BETWEEN 0 AND 255 THEN A.LastTutorial ELSE 0 END),
           @AccountCreateDate=CASE WHEN A.CreateDate BETWEEN '19000101' AND '20790606' THEN CONVERT(smalldatetime,A.CreateDate) ELSE '19000101' END
    FROM dbo.RC_Account AS A WHERE A.AccountID=@Key AND A.Ban=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.InitFromME
    @MEUserID nvarchar(50),
    @MEPassword nvarchar(50),
    @AccountID int OUTPUT,
    @AccountState smallint OUTPUT,
    @LastTutorialID tinyint OUTPUT,
    @AccountCreateDate smalldatetime OUTPUT,
    @MEGender tinyint OUTPUT,
    @MEBirthYear smallint OUTPUT,
    @MEAntiAddict tinyint OUTPUT,
    @TodayPlayTime int OUTPUT,
    @TodayOfflineTime int OUTPUT,
    @LastLogOutTime smalldatetime OUTPUT,
    @MECashBalance int OUTPUT,
    @IsFirst tinyint OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- ME publisher path, password-free (arbitrary rule): the publisher user id maps to an account that is created on
    -- first use (IsFirst=1 then). Result 0 ok, 1 empty id, 2 banned account. No anti-addiction time is tracked.
    SET NOCOUNT ON;
    SELECT @AccountID=0,@AccountState=0,@LastTutorialID=0,@AccountCreateDate='19000101',@MEGender=0,@MEBirthYear=0,@MEAntiAddict=0,
           @TodayPlayTime=0,@TodayOfflineTime=0,@LastLogOutTime='19000101',@MECashBalance=0,@IsFirst=0,@Result=1;
    DECLARE @Key int,@New tinyint;
    EXEC dbo.RC627_PublisherResolve 'ME',@MEUserID,@Key OUTPUT,@New OUTPUT;
    IF ISNULL(@Key,0)=0 RETURN 0;
    SET @Result=2;
    SELECT TOP(1) @AccountID=CONVERT(int,A.AccountID),@AccountState=CONVERT(smallint,ISNULL(A.AccountState,0)),
           @LastTutorialID=CONVERT(tinyint,CASE WHEN A.LastTutorial BETWEEN 0 AND 255 THEN A.LastTutorial ELSE 0 END),
           @AccountCreateDate=CASE WHEN A.CreateDate BETWEEN '19000101' AND '20790606' THEN CONVERT(smalldatetime,A.CreateDate) ELSE '19000101' END,
           @MEGender=CONVERT(tinyint,CASE WHEN A.Gender BETWEEN 0 AND 255 THEN A.Gender ELSE 0 END),
           @MEBirthYear=CONVERT(smallint,CASE WHEN A.BirthYear BETWEEN 0 AND 32767 THEN A.BirthYear ELSE 0 END),
           @MECashBalance=ISNULL(A.CashBalance,0),@IsFirst=@New,@Result=0
    FROM dbo.RC_Account AS A WHERE A.AccountID=@Key AND A.Ban=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.InitFrom9You
    @NYUserID nvarchar(50),
    @NYPassword nvarchar(50),
    @AccountID int OUTPUT,
    @AccountState smallint OUTPUT,
    @LastTutorialID tinyint OUTPUT,
    @AccountCreateDate smalldatetime OUTPUT,
    @NyGender tinyint OUTPUT,
    @NyBirthYear smallint OUTPUT,
    @NyAntiAddict tinyint OUTPUT,
    @TodayPlayTime int OUTPUT,
    @TodayOfflineTime int OUTPUT,
    @LastLogOutTime smalldatetime OUTPUT,
    @NyCashBalance int OUTPUT,
    @IsFirst tinyint OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- NY publisher path, password-free (arbitrary rule): the publisher user id maps to an account that is created on
    -- first use (IsFirst=1 then). Result 0 ok, 1 empty id, 2 banned account. No anti-addiction time is tracked.
    SET NOCOUNT ON;
    SELECT @AccountID=0,@AccountState=0,@LastTutorialID=0,@AccountCreateDate='19000101',@NyGender=0,@NyBirthYear=0,@NyAntiAddict=0,
           @TodayPlayTime=0,@TodayOfflineTime=0,@LastLogOutTime='19000101',@NyCashBalance=0,@IsFirst=0,@Result=1;
    DECLARE @Key int,@New tinyint;
    EXEC dbo.RC627_PublisherResolve 'NY',@NYUserID,@Key OUTPUT,@New OUTPUT;
    IF ISNULL(@Key,0)=0 RETURN 0;
    SET @Result=2;
    SELECT TOP(1) @AccountID=CONVERT(int,A.AccountID),@AccountState=CONVERT(smallint,ISNULL(A.AccountState,0)),
           @LastTutorialID=CONVERT(tinyint,CASE WHEN A.LastTutorial BETWEEN 0 AND 255 THEN A.LastTutorial ELSE 0 END),
           @AccountCreateDate=CASE WHEN A.CreateDate BETWEEN '19000101' AND '20790606' THEN CONVERT(smalldatetime,A.CreateDate) ELSE '19000101' END,
           @NyGender=CONVERT(tinyint,CASE WHEN A.Gender BETWEEN 0 AND 255 THEN A.Gender ELSE 0 END),
           @NyBirthYear=CONVERT(smallint,CASE WHEN A.BirthYear BETWEEN 0 AND 32767 THEN A.BirthYear ELSE 0 END),
           @NyCashBalance=ISNULL(A.CashBalance,0),@IsFirst=@New,@Result=0
    FROM dbo.RC_Account AS A WHERE A.AccountID=@Key AND A.Ban=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_GetLockState
    @GSUserID nvarchar(50),
    @LockState tinyint OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- LockState = RC_Account.Ban (0 free, other = locked). Result 0 account found, 1 unknown id.
    SET NOCOUNT ON;
    SELECT @LockState=0,@Result=1;
    SELECT @LockState=CONVERT(tinyint,CASE WHEN Ban BETWEEN 0 AND 255 THEN Ban ELSE 1 END),@Result=0
    FROM dbo.RC_Account WHERE EmailID=@GSUserID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GetAccountID2NWUserSerial
    @AccountID int,
    @NWUserSerial int OUTPUT
AS
BEGIN
    -- The NW user serial of an account: the numeric key it was mapped from (InitFromPmang), else the account id itself.
    SET NOCOUNT ON;
    SET @NWUserSerial = ISNULL((SELECT TOP(1) CONVERT(int,UserKey) FROM dbo.RC627_PublisherAccount
                                 WHERE Publisher='NW' AND AccountID=@AccountID AND (UserKey NOT LIKE N'%[^0-9]%' AND LEN(UserKey) BETWEEN 1 AND 9)),
                               ISNULL(@AccountID,0));
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_GetCharacterName2CharacterInfo
    @CharacterName nvarchar(50),
    @NWUserSerial int OUTPUT,
    @CharacterID int OUTPUT,
    @CharacterLevel smallint OUTPUT
AS
BEGIN
    -- Racer by name: serial of its account (see GetAccountID2NWUserSerial), CharacterID and level; zeros when unknown.
    SET NOCOUNT ON;
    SELECT @NWUserSerial=0,@CharacterID=0,@CharacterLevel=0;
    DECLARE @Account int;
    SELECT @CharacterID=CONVERT(int,CharacterID),@Account=AccountID,
           @CharacterLevel=CONVERT(smallint,CASE WHEN CharacterLevel BETWEEN 0 AND 32767 THEN CharacterLevel ELSE 0 END)
    FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterName=@CharacterName;
    IF @Account IS NOT NULL
        SET @NWUserSerial = ISNULL((SELECT TOP(1) CONVERT(int,UserKey) FROM dbo.RC627_PublisherAccount
                                     WHERE Publisher='NW' AND AccountID=@Account AND (UserKey NOT LIKE N'%[^0-9]%' AND LEN(UserKey) BETWEEN 1 AND 9)),@Account);
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_SetFriendCharacterName
    @FriendCharacterID int,
    @FriendCharacterName nvarchar(50),
    @Result tinyint OUTPUT
AS
BEGIN
    -- Refreshes the cached name of a friend in every friend list that holds that racer. Result 0 (also when no list has it).
    SET NOCOUNT ON;
    SET @Result=0;
    UPDATE dbo.RC_GetFriendList SET nameunknow=LEFT(@FriendCharacterName,255) WHERE CharacterFriendID=@FriendCharacterID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GetNWFriendList
    @NWUserSerial int
AS
BEGIN
    -- Dead code in the server (no caller); implemented over RC_GetFriendList: the friends of every racer of the account.
    SET NOCOUNT ON;
    SELECT F.CharacterFriendID FROM dbo.RC_GetFriendList AS F
    JOIN GameDB00.dbo.RC_CharacterInfo AS C ON C.CharacterID=F.CharacterID
    WHERE C.AccountID=@NWUserSerial ORDER BY F.FriendIDX;
    RETURN 0;
END
GO

-- @@DATABASE GameDB00
USE [GameDB00]
GO
-- NW_BuyCashItem and NW_BuyCashCar are NOT in this file: ray-cash627.sql defines them (RAY_SpendCash cash, installed first).
IF OBJECT_ID(N'dbo.RC627_RoadFightLog',N'U') IS NULL
    CREATE TABLE dbo.RC627_RoadFightLog (
        RoadFightLogIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL, CharacterLevel tinyint NOT NULL, RoadFightID int NOT NULL, RoadFightType tinyint NOT NULL,
        MissionID int NOT NULL, MissionGrade tinyint NOT NULL, MissionResult tinyint NOT NULL, Duration int NOT NULL,
        RecordedAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
CREATE OR ALTER PROCEDURE dbo.AddRoadFightLog
    @CharacterID int,
    @CharacterLevel tinyint,
    @RoadFightID int,
    @RoadFightType tinyint,
    @MissionID int,
    @MissionGrade tinyint,
    @MissionResult tinyint,
    @Duration int
AS
BEGIN
    SET NOCOUNT ON;
    INSERT dbo.RC627_RoadFightLog(CharacterID,CharacterLevel,RoadFightID,RoadFightType,MissionID,MissionGrade,MissionResult,Duration)
    VALUES(@CharacterID,@CharacterLevel,@RoadFightID,@RoadFightType,@MissionID,@MissionGrade,@MissionResult,@Duration);
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.RC627_CashCharge
    @CharacterID int, @StockID int, @Price int, @Kind char(1), @Publisher char(2),
    @NWTID nvarchar(32), @NWSaleID int, @NWCashBalance int, @Balance int OUTPUT, @Result tinyint OUTPUT
AS
BEGIN
    -- Pays a cash purchase of @CharacterID: publisher NW only logs (paid by the publisher), the others take the price
    -- from the account's cash balance. Result 0 ok, 1 unknown racer/bad price, 2 not enough cash. Caller owns the transaction.
    SET NOCOUNT ON;
    SELECT @Balance=0,@Result=1;
    DECLARE @Account int,@Log int,@Tid nvarchar(32);
    SELECT @Account=AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    IF @Account IS NULL OR ISNULL(@Price,-1)<0 RETURN 0;
    IF @Publisher='NW'
    BEGIN
        EXEC GlobalAccount.dbo.RC627_CashRecord @Account,@CharacterID,@StockID,@Price,@Kind,'NW',@NWTID,@NWSaleID,@NWCashBalance,@Log OUTPUT;
        SELECT @Balance=ISNULL(@NWCashBalance,0),@Result=0;
    END
    ELSE
        EXEC GlobalAccount.dbo.RC627_CashSpend @Account,@CharacterID,@StockID,@Price,@Kind,@Publisher,@Balance OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Result OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.RC627_CashBalanceOf @CharacterID int, @Balance int OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET @Balance=0;
    SELECT @Balance=ISNULL(A.CashBalance,0) FROM dbo.RC_CharacterInfo AS C
    JOIN GlobalAccount.dbo.RC_Account AS A ON A.AccountID=C.AccountID WHERE C.CharacterID=@CharacterID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.RC627_GrantCashItem
    @CharacterID int, @CarInventoryIDX int, @InventoryCellNo tinyint, @MaxStackCnt tinyint, @Amount tinyint,
    @ItemID int, @Bonding tinyint, @Endurance smallint, @Duration smallint, @ItemOption1 int, @ItemOption2 int,
    @ItemOption3 int, @Result tinyint OUTPUT
AS
BEGIN
    -- Puts @Amount copies of the item into the racer's inventory cell through BuyItem at price 0 (same capacity, cell and
    -- stack rules as a game-money purchase). Result 0 ok, 3 refused. The caller owns the transaction.
    SET NOCOUNT ON;
    SET @Result=3;
    DECLARE @i int=0,@n int=CASE WHEN ISNULL(@Amount,1)<1 THEN 1 ELSE @Amount END,@Money int,@R tinyint;
    WHILE @i<@n
    BEGIN
        SET @R=1;
        EXEC dbo.BuyItem @CharacterID,@CarInventoryIDX,@InventoryCellNo,@MaxStackCnt,0,@ItemID,@Bonding,@Endurance,@Duration,
                         @ItemOption1,@ItemOption2,@ItemOption3,@Money OUTPUT,@R OUTPUT;
        IF ISNULL(@R,1)<>0 RETURN 0;
        SET @i+=1;
    END;
    SET @Result=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @_01_CarInventoryIDX int,
    @_01_InventoryCellNo tinyint,
    @_01_MaxStackCnt tinyint,
    @_01_Amount tinyint,
    @_01_ItemID int,
    @_01_Bonding tinyint,
    @_01_Endurance smallint,
    @_01_Duration smallint,
    @_01_ItemOption1 int,
    @_01_ItemOption2 int,
    @_01_ItemOption3 int,
    @_02_CarInventoryIDX int,
    @_02_InventoryCellNo tinyint,
    @_02_MaxStackCnt tinyint,
    @_02_Amount tinyint,
    @_02_ItemID int,
    @_02_Bonding tinyint,
    @_02_Endurance smallint,
    @_02_Duration smallint,
    @_02_ItemOption1 int,
    @_02_ItemOption2 int,
    @_02_ItemOption3 int,
    @_03_CarInventoryIDX int,
    @_03_InventoryCellNo tinyint,
    @_03_MaxStackCnt tinyint,
    @_03_Amount tinyint,
    @_03_ItemID int,
    @_03_Bonding tinyint,
    @_03_Endurance smallint,
    @_03_Duration smallint,
    @_03_ItemOption1 int,
    @_03_ItemOption2 int,
    @_03_ItemOption3 int,
    @_04_CarInventoryIDX int,
    @_04_InventoryCellNo tinyint,
    @_04_MaxStackCnt tinyint,
    @_04_Amount tinyint,
    @_04_ItemID int,
    @_04_Bonding tinyint,
    @_04_Endurance smallint,
    @_04_Duration smallint,
    @_04_ItemOption1 int,
    @_04_ItemOption2 int,
    @_04_ItemOption3 int,
    @_05_CarInventoryIDX int,
    @_05_InventoryCellNo tinyint,
    @_05_MaxStackCnt tinyint,
    @_05_Amount tinyint,
    @_05_ItemID int,
    @_05_Bonding tinyint,
    @_05_Endurance smallint,
    @_05_Duration smallint,
    @_05_ItemOption1 int,
    @_05_ItemOption2 int,
    @_05_ItemOption3 int,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- GS publisher, kind T. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @GsCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashItem;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'T','GS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=0;
            IF @G=0 AND ISNULL(@_01_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_01_CarInventoryIDX,@_01_InventoryCellNo,@_01_MaxStackCnt,@_01_Amount,@_01_ItemID,@_01_Bonding,@_01_Endurance,@_01_Duration,@_01_ItemOption1,@_01_ItemOption2,@_01_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_02_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_02_CarInventoryIDX,@_02_InventoryCellNo,@_02_MaxStackCnt,@_02_Amount,@_02_ItemID,@_02_Bonding,@_02_Endurance,@_02_Duration,@_02_ItemOption1,@_02_ItemOption2,@_02_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_03_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_03_CarInventoryIDX,@_03_InventoryCellNo,@_03_MaxStackCnt,@_03_Amount,@_03_ItemID,@_03_Bonding,@_03_Endurance,@_03_Duration,@_03_ItemOption1,@_03_ItemOption2,@_03_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_04_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_04_CarInventoryIDX,@_04_InventoryCellNo,@_04_MaxStackCnt,@_04_Amount,@_04_ItemID,@_04_Bonding,@_04_Endurance,@_04_Duration,@_04_ItemOption1,@_04_ItemOption2,@_04_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_05_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_05_CarInventoryIDX,@_05_InventoryCellNo,@_05_MaxStackCnt,@_05_Amount,@_05_ItemID,@_05_Bonding,@_05_Endurance,@_05_Duration,@_05_ItemOption1,@_05_ItemOption2,@_05_ItemOption3,@G OUTPUT;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashItem; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashItem;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@GsCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyCashPersonalShop
    @CharacterID int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- GS publisher, kind P. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @GsCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashShop;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'P','GS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            IF ISNULL(@ItemID,0)>0
            BEGIN
                DECLARE @Next int;
                SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH (UPDLOCK,HOLDLOCK);
                INSERT GlobalAccount.dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
                VALUES (@Next,@ItemID,ISNULL(@Duration,0),GETDATE(),@CharacterID);
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashShop; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashShop;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@GsCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- GS publisher, kind I. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @GsCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashInv;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'I','GS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            DECLARE @Garage bigint;
            DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
            INSERT @Types(InventoryType)
            SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
             WHERE V.T BETWEEN 11 AND 14;
            SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
            IF @Garage IS NOT NULL AND EXISTS (SELECT 1 FROM @Types)
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK,HOLDLOCK)
                                WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            BEGIN
                -- Expansion inventories belong to the racer (stored with CarIDX = GarageIDX), like AcceptGiftInventory.
                -- RC_CarInventoryList has no expiry column, so @Duration is not kept (permanent).
                INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashInv;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@GsCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyCashCar
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @CarId smallint,
    @CarName nvarchar(100),
    @CarLevel smallint,
    @CarExp int,
    @FrontBumperID int,
    @RearBumperID int,
    @MainSpoilerID int,
    @LampID int,
    @SkirtID int,
    @RoofID int,
    @HeadLightID int,
    @GrillID int,
    @RearLightID int,
    @HoodID int,
    @DoorOpenID int,
    @EngineID int,
    @GearID int,
    @BoosterID int,
    @SteerID int,
    @TireID int,
    @BrakeID int,
    @PlateID int,
    @GlassID int,
    @WheelID int,
    @DecalID_0 int,
    @DecalID_1 int,
    @DecalID_2 int,
    @DecalID_3 int,
    @PaintID_0 int,
    @PaintID_1 int,
    @PaintID_2 int,
    @FrontBumperEndurance int,
    @RearBumperEndurance int,
    @MainSpoilerEndurance int,
    @LampEndurance int,
    @SkirtEndurance int,
    @RoofEndurance int,
    @HeadLightEndurance int,
    @GrillEndurance int,
    @RearLightEndurance int,
    @HoodEndurance int,
    @DoorOpenEndurance int,
    @EngineEndurance int,
    @GearEndurance int,
    @BoosterEndurance int,
    @SteerEndurance int,
    @TireEndurance int,
    @BrakeEndurance int,
    @PlateEndurance int,
    @GlassEndurance int,
    @WheelEndurance int,
    @DecalEndurance_0 int,
    @DecalEndurance_1 int,
    @DecalEndurance_2 int,
    @DecalEndurance_3 int,
    @PaintEndurance_0 int,
    @PaintEndurance_1 int,
    @PaintEndurance_2 int,
    @CarInventorySize tinyint,
    @CarFuelQuantity real,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT,
    @CarIDX int OUTPUT
AS
BEGIN
    -- GS publisher, kind C. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @GsCashBalance=0,@CarIDX=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    DECLARE @Money int,@NewCar int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashCar;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'C','GS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3; SET @NewCar=0;
            EXEC dbo.BuyCar @CharacterID=@CharacterID,
                 @Price=0,
                 @CarID=@CarId,
                 @CarName=@CarName,
                 @CarLevel=@CarLevel,
                 @CarExp=@CarExp,
                 @FrontBumperID=@FrontBumperID,
                 @RearBumperID=@RearBumperID,
                 @MainSpoilerID=@MainSpoilerID,
                 @LampID=@LampID,
                 @SkirtID=@SkirtID,
                 @RoofID=@RoofID,
                 @HeadLightID=@HeadLightID,
                 @GrillID=@GrillID,
                 @RearLightID=@RearLightID,
                 @HoodID=@HoodID,
                 @DoorOpenID=@DoorOpenID,
                 @EngineID=@EngineID,
                 @GearID=@GearID,
                 @BoosterID=@BoosterID,
                 @SteerID=@SteerID,
                 @TireID=@TireID,
                 @BrakeID=@BrakeID,
                 @PlateID=@PlateID,
                 @GlassID=@GlassID,
                 @WheelID=@WheelID,
                 @DecalID_0=@DecalID_0,
                 @DecalID_1=@DecalID_1,
                 @DecalID_2=@DecalID_2,
                 @DecalID_3=@DecalID_3,
                 @PaintID_0=@PaintID_0,
                 @PaintID_1=@PaintID_1,
                 @PaintID_2=@PaintID_2,
                 @FrontBumperEndurance=@FrontBumperEndurance,
                 @RearBumperEndurance=@RearBumperEndurance,
                 @MainSpoilerEndurance=@MainSpoilerEndurance,
                 @LampEndurance=@LampEndurance,
                 @SkirtEndurance=@SkirtEndurance,
                 @RoofEndurance=@RoofEndurance,
                 @HeadLightEndurance=@HeadLightEndurance,
                 @GrillEndurance=@GrillEndurance,
                 @RearLightEndurance=@RearLightEndurance,
                 @HoodEndurance=@HoodEndurance,
                 @DoorOpenEndurance=@DoorOpenEndurance,
                 @EngineEndurance=@EngineEndurance,
                 @GearEndurance=@GearEndurance,
                 @BoosterEndurance=@BoosterEndurance,
                 @SteerEndurance=@SteerEndurance,
                 @TireEndurance=@TireEndurance,
                 @BrakeEndurance=@BrakeEndurance,
                 @PlateEndurance=@PlateEndurance,
                 @GlassEndurance=@GlassEndurance,
                 @WheelEndurance=@WheelEndurance,
                 @DecalEndurance_0=@DecalEndurance_0,
                 @DecalEndurance_1=@DecalEndurance_1,
                 @DecalEndurance_2=@DecalEndurance_2,
                 @DecalEndurance_3=@DecalEndurance_3,
                 @PaintEndurance_0=@PaintEndurance_0,
                 @PaintEndurance_1=@PaintEndurance_1,
                 @PaintEndurance_2=@PaintEndurance_2,
                 @CarInventorySize=@CarInventorySize,
                 @CarFuelQuantity=@CarFuelQuantity,
                 @CharacterMoney=@Money OUTPUT,
                 @CarIDX=@NewCar OUTPUT,
                 @Result=@G OUTPUT;
            IF ISNULL(@G,3)=0 SET @CarIDX=@NewCar;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashCar; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashCar;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@GsCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @_01_CarInventoryIDX int,
    @_01_InventoryCellNo tinyint,
    @_01_MaxStackCnt tinyint,
    @_01_Amount tinyint,
    @_01_ItemID int,
    @_01_Bonding tinyint,
    @_01_Endurance smallint,
    @_01_Duration smallint,
    @_01_ItemOption1 int,
    @_01_ItemOption2 int,
    @_01_ItemOption3 int,
    @_02_CarInventoryIDX int,
    @_02_InventoryCellNo tinyint,
    @_02_MaxStackCnt tinyint,
    @_02_Amount tinyint,
    @_02_ItemID int,
    @_02_Bonding tinyint,
    @_02_Endurance smallint,
    @_02_Duration smallint,
    @_02_ItemOption1 int,
    @_02_ItemOption2 int,
    @_02_ItemOption3 int,
    @_03_CarInventoryIDX int,
    @_03_InventoryCellNo tinyint,
    @_03_MaxStackCnt tinyint,
    @_03_Amount tinyint,
    @_03_ItemID int,
    @_03_Bonding tinyint,
    @_03_Endurance smallint,
    @_03_Duration smallint,
    @_03_ItemOption1 int,
    @_03_ItemOption2 int,
    @_03_ItemOption3 int,
    @_04_CarInventoryIDX int,
    @_04_InventoryCellNo tinyint,
    @_04_MaxStackCnt tinyint,
    @_04_Amount tinyint,
    @_04_ItemID int,
    @_04_Bonding tinyint,
    @_04_Endurance smallint,
    @_04_Duration smallint,
    @_04_ItemOption1 int,
    @_04_ItemOption2 int,
    @_04_ItemOption3 int,
    @_05_CarInventoryIDX int,
    @_05_InventoryCellNo tinyint,
    @_05_MaxStackCnt tinyint,
    @_05_Amount tinyint,
    @_05_ItemID int,
    @_05_Bonding tinyint,
    @_05_Endurance smallint,
    @_05_Duration smallint,
    @_05_ItemOption1 int,
    @_05_ItemOption2 int,
    @_05_ItemOption3 int,
    @Result tinyint OUTPUT,
    @MeCashBalance int OUTPUT
AS
BEGIN
    -- ME publisher, kind T. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @MeCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashItem;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'T','ME',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=0;
            IF @G=0 AND ISNULL(@_01_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_01_CarInventoryIDX,@_01_InventoryCellNo,@_01_MaxStackCnt,@_01_Amount,@_01_ItemID,@_01_Bonding,@_01_Endurance,@_01_Duration,@_01_ItemOption1,@_01_ItemOption2,@_01_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_02_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_02_CarInventoryIDX,@_02_InventoryCellNo,@_02_MaxStackCnt,@_02_Amount,@_02_ItemID,@_02_Bonding,@_02_Endurance,@_02_Duration,@_02_ItemOption1,@_02_ItemOption2,@_02_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_03_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_03_CarInventoryIDX,@_03_InventoryCellNo,@_03_MaxStackCnt,@_03_Amount,@_03_ItemID,@_03_Bonding,@_03_Endurance,@_03_Duration,@_03_ItemOption1,@_03_ItemOption2,@_03_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_04_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_04_CarInventoryIDX,@_04_InventoryCellNo,@_04_MaxStackCnt,@_04_Amount,@_04_ItemID,@_04_Bonding,@_04_Endurance,@_04_Duration,@_04_ItemOption1,@_04_ItemOption2,@_04_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_05_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_05_CarInventoryIDX,@_05_InventoryCellNo,@_05_MaxStackCnt,@_05_Amount,@_05_ItemID,@_05_Bonding,@_05_Endurance,@_05_Duration,@_05_ItemOption1,@_05_ItemOption2,@_05_ItemOption3,@G OUTPUT;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashItem; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashItem;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@MeCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyCashPersonalShop
    @CharacterID int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @Result tinyint OUTPUT,
    @MeCashBalance int OUTPUT
AS
BEGIN
    -- ME publisher, kind P. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @MeCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashShop;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'P','ME',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            IF ISNULL(@ItemID,0)>0
            BEGIN
                DECLARE @Next int;
                SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH (UPDLOCK,HOLDLOCK);
                INSERT GlobalAccount.dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
                VALUES (@Next,@ItemID,ISNULL(@Duration,0),GETDATE(),@CharacterID);
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashShop; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashShop;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@MeCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT,
    @MeCashBalance int OUTPUT
AS
BEGIN
    -- ME publisher, kind I. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @MeCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashInv;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'I','ME',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            DECLARE @Garage bigint;
            DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
            INSERT @Types(InventoryType)
            SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
             WHERE V.T BETWEEN 11 AND 14;
            SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
            IF @Garage IS NOT NULL AND EXISTS (SELECT 1 FROM @Types)
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK,HOLDLOCK)
                                WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            BEGIN
                -- Expansion inventories belong to the racer (stored with CarIDX = GarageIDX), like AcceptGiftInventory.
                -- RC_CarInventoryList has no expiry column, so @Duration is not kept (permanent).
                INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashInv;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@MeCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyCashCar
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @CarId smallint,
    @CarName nvarchar(100),
    @CarLevel smallint,
    @CarExp int,
    @FrontBumperID int,
    @RearBumperID int,
    @MainSpoilerID int,
    @LampID int,
    @SkirtID int,
    @RoofID int,
    @HeadLightID int,
    @GrillID int,
    @RearLightID int,
    @HoodID int,
    @DoorOpenID int,
    @EngineID int,
    @GearID int,
    @BoosterID int,
    @SteerID int,
    @TireID int,
    @BrakeID int,
    @PlateID int,
    @GlassID int,
    @WheelID int,
    @DecalID_0 int,
    @DecalID_1 int,
    @DecalID_2 int,
    @DecalID_3 int,
    @PaintID_0 int,
    @PaintID_1 int,
    @PaintID_2 int,
    @FrontBumperEndurance int,
    @RearBumperEndurance int,
    @MainSpoilerEndurance int,
    @LampEndurance int,
    @SkirtEndurance int,
    @RoofEndurance int,
    @HeadLightEndurance int,
    @GrillEndurance int,
    @RearLightEndurance int,
    @HoodEndurance int,
    @DoorOpenEndurance int,
    @EngineEndurance int,
    @GearEndurance int,
    @BoosterEndurance int,
    @SteerEndurance int,
    @TireEndurance int,
    @BrakeEndurance int,
    @PlateEndurance int,
    @GlassEndurance int,
    @WheelEndurance int,
    @DecalEndurance_0 int,
    @DecalEndurance_1 int,
    @DecalEndurance_2 int,
    @DecalEndurance_3 int,
    @PaintEndurance_0 int,
    @PaintEndurance_1 int,
    @PaintEndurance_2 int,
    @CarInventorySize tinyint,
    @CarFuelQuantity real,
    @Result tinyint OUTPUT,
    @MeCashBalance int OUTPUT,
    @CarIDX int OUTPUT
AS
BEGIN
    -- ME publisher, kind C. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @MeCashBalance=0,@CarIDX=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    DECLARE @Money int,@NewCar int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashCar;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'C','ME',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3; SET @NewCar=0;
            EXEC dbo.BuyCar @CharacterID=@CharacterID,
                 @Price=0,
                 @CarID=@CarId,
                 @CarName=@CarName,
                 @CarLevel=@CarLevel,
                 @CarExp=@CarExp,
                 @FrontBumperID=@FrontBumperID,
                 @RearBumperID=@RearBumperID,
                 @MainSpoilerID=@MainSpoilerID,
                 @LampID=@LampID,
                 @SkirtID=@SkirtID,
                 @RoofID=@RoofID,
                 @HeadLightID=@HeadLightID,
                 @GrillID=@GrillID,
                 @RearLightID=@RearLightID,
                 @HoodID=@HoodID,
                 @DoorOpenID=@DoorOpenID,
                 @EngineID=@EngineID,
                 @GearID=@GearID,
                 @BoosterID=@BoosterID,
                 @SteerID=@SteerID,
                 @TireID=@TireID,
                 @BrakeID=@BrakeID,
                 @PlateID=@PlateID,
                 @GlassID=@GlassID,
                 @WheelID=@WheelID,
                 @DecalID_0=@DecalID_0,
                 @DecalID_1=@DecalID_1,
                 @DecalID_2=@DecalID_2,
                 @DecalID_3=@DecalID_3,
                 @PaintID_0=@PaintID_0,
                 @PaintID_1=@PaintID_1,
                 @PaintID_2=@PaintID_2,
                 @FrontBumperEndurance=@FrontBumperEndurance,
                 @RearBumperEndurance=@RearBumperEndurance,
                 @MainSpoilerEndurance=@MainSpoilerEndurance,
                 @LampEndurance=@LampEndurance,
                 @SkirtEndurance=@SkirtEndurance,
                 @RoofEndurance=@RoofEndurance,
                 @HeadLightEndurance=@HeadLightEndurance,
                 @GrillEndurance=@GrillEndurance,
                 @RearLightEndurance=@RearLightEndurance,
                 @HoodEndurance=@HoodEndurance,
                 @DoorOpenEndurance=@DoorOpenEndurance,
                 @EngineEndurance=@EngineEndurance,
                 @GearEndurance=@GearEndurance,
                 @BoosterEndurance=@BoosterEndurance,
                 @SteerEndurance=@SteerEndurance,
                 @TireEndurance=@TireEndurance,
                 @BrakeEndurance=@BrakeEndurance,
                 @PlateEndurance=@PlateEndurance,
                 @GlassEndurance=@GlassEndurance,
                 @WheelEndurance=@WheelEndurance,
                 @DecalEndurance_0=@DecalEndurance_0,
                 @DecalEndurance_1=@DecalEndurance_1,
                 @DecalEndurance_2=@DecalEndurance_2,
                 @DecalEndurance_3=@DecalEndurance_3,
                 @PaintEndurance_0=@PaintEndurance_0,
                 @PaintEndurance_1=@PaintEndurance_1,
                 @PaintEndurance_2=@PaintEndurance_2,
                 @CarInventorySize=@CarInventorySize,
                 @CarFuelQuantity=@CarFuelQuantity,
                 @CharacterMoney=@Money OUTPUT,
                 @CarIDX=@NewCar OUTPUT,
                 @Result=@G OUTPUT;
            IF ISNULL(@G,3)=0 SET @CarIDX=@NewCar;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashCar; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashCar;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@MeCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashPersonalShop
    @CharacterID int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- NW publisher, kind P. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashShop;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'P','NW',@NWTID,@NWSaleID,@NWCashBalance,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            IF ISNULL(@ItemID,0)>0
            BEGIN
                DECLARE @Next int;
                SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH (UPDLOCK,HOLDLOCK);
                INSERT GlobalAccount.dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
                VALUES (@Next,@ItemID,ISNULL(@Duration,0),GETDATE(),@CharacterID);
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashShop; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashShop;
        SET @Result=3;
    END CATCH;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT
AS
BEGIN
    -- NW publisher, kind I. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashInv;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'I','NW',@NWTID,@NWSaleID,@NWCashBalance,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            DECLARE @Garage bigint;
            DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
            INSERT @Types(InventoryType)
            SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
             WHERE V.T BETWEEN 11 AND 14;
            SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
            IF @Garage IS NOT NULL AND EXISTS (SELECT 1 FROM @Types)
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK,HOLDLOCK)
                                WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            BEGIN
                -- Expansion inventories belong to the racer (stored with CarIDX = GarageIDX), like AcceptGiftInventory.
                -- RC_CarInventoryList has no expiry column, so @Duration is not kept (permanent).
                INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashInv;
        SET @Result=3;
    END CATCH;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @_01_CarInventoryIDX int,
    @_01_InventoryCellNo tinyint,
    @_01_MaxStackCnt tinyint,
    @_01_Amount tinyint,
    @_01_ItemID int,
    @_01_Bonding tinyint,
    @_01_Endurance smallint,
    @_01_Duration smallint,
    @_01_ItemOption1 int,
    @_01_ItemOption2 int,
    @_01_ItemOption3 int,
    @_02_CarInventoryIDX int,
    @_02_InventoryCellNo tinyint,
    @_02_MaxStackCnt tinyint,
    @_02_Amount tinyint,
    @_02_ItemID int,
    @_02_Bonding tinyint,
    @_02_Endurance smallint,
    @_02_Duration smallint,
    @_02_ItemOption1 int,
    @_02_ItemOption2 int,
    @_02_ItemOption3 int,
    @_03_CarInventoryIDX int,
    @_03_InventoryCellNo tinyint,
    @_03_MaxStackCnt tinyint,
    @_03_Amount tinyint,
    @_03_ItemID int,
    @_03_Bonding tinyint,
    @_03_Endurance smallint,
    @_03_Duration smallint,
    @_03_ItemOption1 int,
    @_03_ItemOption2 int,
    @_03_ItemOption3 int,
    @_04_CarInventoryIDX int,
    @_04_InventoryCellNo tinyint,
    @_04_MaxStackCnt tinyint,
    @_04_Amount tinyint,
    @_04_ItemID int,
    @_04_Bonding tinyint,
    @_04_Endurance smallint,
    @_04_Duration smallint,
    @_04_ItemOption1 int,
    @_04_ItemOption2 int,
    @_04_ItemOption3 int,
    @_05_CarInventoryIDX int,
    @_05_InventoryCellNo tinyint,
    @_05_MaxStackCnt tinyint,
    @_05_Amount tinyint,
    @_05_ItemID int,
    @_05_Bonding tinyint,
    @_05_Endurance smallint,
    @_05_Duration smallint,
    @_05_ItemOption1 int,
    @_05_ItemOption2 int,
    @_05_ItemOption3 int,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- NY publisher, kind T. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @NyCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashItem;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'T','NY',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=0;
            IF @G=0 AND ISNULL(@_01_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_01_CarInventoryIDX,@_01_InventoryCellNo,@_01_MaxStackCnt,@_01_Amount,@_01_ItemID,@_01_Bonding,@_01_Endurance,@_01_Duration,@_01_ItemOption1,@_01_ItemOption2,@_01_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_02_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_02_CarInventoryIDX,@_02_InventoryCellNo,@_02_MaxStackCnt,@_02_Amount,@_02_ItemID,@_02_Bonding,@_02_Endurance,@_02_Duration,@_02_ItemOption1,@_02_ItemOption2,@_02_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_03_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_03_CarInventoryIDX,@_03_InventoryCellNo,@_03_MaxStackCnt,@_03_Amount,@_03_ItemID,@_03_Bonding,@_03_Endurance,@_03_Duration,@_03_ItemOption1,@_03_ItemOption2,@_03_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_04_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_04_CarInventoryIDX,@_04_InventoryCellNo,@_04_MaxStackCnt,@_04_Amount,@_04_ItemID,@_04_Bonding,@_04_Endurance,@_04_Duration,@_04_ItemOption1,@_04_ItemOption2,@_04_ItemOption3,@G OUTPUT;
            IF @G=0 AND ISNULL(@_05_ItemID,0)>0
                EXEC dbo.RC627_GrantCashItem @CharacterID,@_05_CarInventoryIDX,@_05_InventoryCellNo,@_05_MaxStackCnt,@_05_Amount,@_05_ItemID,@_05_Bonding,@_05_Endurance,@_05_Duration,@_05_ItemOption1,@_05_ItemOption2,@_05_ItemOption3,@G OUTPUT;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashItem; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashItem;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@NyCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyCashPersonalShop
    @CharacterID int,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- NY publisher, kind P. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @NyCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashShop;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'P','NY',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            IF ISNULL(@ItemID,0)>0
            BEGIN
                DECLARE @Next int;
                SELECT @Next=ISNULL(MAX(test1),0)+1 FROM GlobalAccount.dbo.RC_GetServiceItem WITH (UPDLOCK,HOLDLOCK);
                INSERT GlobalAccount.dbo.RC_GetServiceItem (test1,ItemID,duration,createDate,CharacterID)
                VALUES (@Next,@ItemID,ISNULL(@Duration,0),GETDATE(),@CharacterID);
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashShop; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashShop;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@NyCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- NY publisher, kind I. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @NyCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashInv;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'I','NY',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            DECLARE @Garage bigint;
            DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
            INSERT @Types(InventoryType)
            SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
             WHERE V.T BETWEEN 11 AND 14;
            SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
            IF @Garage IS NOT NULL AND EXISTS (SELECT 1 FROM @Types)
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK,HOLDLOCK)
                                WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            BEGIN
                -- Expansion inventories belong to the racer (stored with CarIDX = GarageIDX), like AcceptGiftInventory.
                -- RC_CarInventoryList has no expiry column, so @Duration is not kept (permanent).
                INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashInv;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@NyCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyCashCar
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @CarId smallint,
    @CarName nvarchar(100),
    @CarLevel smallint,
    @CarExp int,
    @FrontBumperID int,
    @RearBumperID int,
    @MainSpoilerID int,
    @LampID int,
    @SkirtID int,
    @RoofID int,
    @HeadLightID int,
    @GrillID int,
    @RearLightID int,
    @HoodID int,
    @DoorOpenID int,
    @EngineID int,
    @GearID int,
    @BoosterID int,
    @SteerID int,
    @TireID int,
    @BrakeID int,
    @PlateID int,
    @GlassID int,
    @WheelID int,
    @DecalID_0 int,
    @DecalID_1 int,
    @DecalID_2 int,
    @DecalID_3 int,
    @PaintID_0 int,
    @PaintID_1 int,
    @PaintID_2 int,
    @FrontBumperEndurance int,
    @RearBumperEndurance int,
    @MainSpoilerEndurance int,
    @LampEndurance int,
    @SkirtEndurance int,
    @RoofEndurance int,
    @HeadLightEndurance int,
    @GrillEndurance int,
    @RearLightEndurance int,
    @HoodEndurance int,
    @DoorOpenEndurance int,
    @EngineEndurance int,
    @GearEndurance int,
    @BoosterEndurance int,
    @SteerEndurance int,
    @TireEndurance int,
    @BrakeEndurance int,
    @PlateEndurance int,
    @GlassEndurance int,
    @WheelEndurance int,
    @DecalEndurance_0 int,
    @DecalEndurance_1 int,
    @DecalEndurance_2 int,
    @DecalEndurance_3 int,
    @PaintEndurance_0 int,
    @PaintEndurance_1 int,
    @PaintEndurance_2 int,
    @CarInventorySize tinyint,
    @CarFuelQuantity real,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT,
    @CarIDX int OUTPUT
AS
BEGIN
    -- NY publisher, kind C. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @NyCashBalance=0,@CarIDX=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    DECLARE @Money int,@NewCar int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashCar;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'C','NY',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3; SET @NewCar=0;
            EXEC dbo.BuyCar @CharacterID=@CharacterID,
                 @Price=0,
                 @CarID=@CarId,
                 @CarName=@CarName,
                 @CarLevel=@CarLevel,
                 @CarExp=@CarExp,
                 @FrontBumperID=@FrontBumperID,
                 @RearBumperID=@RearBumperID,
                 @MainSpoilerID=@MainSpoilerID,
                 @LampID=@LampID,
                 @SkirtID=@SkirtID,
                 @RoofID=@RoofID,
                 @HeadLightID=@HeadLightID,
                 @GrillID=@GrillID,
                 @RearLightID=@RearLightID,
                 @HoodID=@HoodID,
                 @DoorOpenID=@DoorOpenID,
                 @EngineID=@EngineID,
                 @GearID=@GearID,
                 @BoosterID=@BoosterID,
                 @SteerID=@SteerID,
                 @TireID=@TireID,
                 @BrakeID=@BrakeID,
                 @PlateID=@PlateID,
                 @GlassID=@GlassID,
                 @WheelID=@WheelID,
                 @DecalID_0=@DecalID_0,
                 @DecalID_1=@DecalID_1,
                 @DecalID_2=@DecalID_2,
                 @DecalID_3=@DecalID_3,
                 @PaintID_0=@PaintID_0,
                 @PaintID_1=@PaintID_1,
                 @PaintID_2=@PaintID_2,
                 @FrontBumperEndurance=@FrontBumperEndurance,
                 @RearBumperEndurance=@RearBumperEndurance,
                 @MainSpoilerEndurance=@MainSpoilerEndurance,
                 @LampEndurance=@LampEndurance,
                 @SkirtEndurance=@SkirtEndurance,
                 @RoofEndurance=@RoofEndurance,
                 @HeadLightEndurance=@HeadLightEndurance,
                 @GrillEndurance=@GrillEndurance,
                 @RearLightEndurance=@RearLightEndurance,
                 @HoodEndurance=@HoodEndurance,
                 @DoorOpenEndurance=@DoorOpenEndurance,
                 @EngineEndurance=@EngineEndurance,
                 @GearEndurance=@GearEndurance,
                 @BoosterEndurance=@BoosterEndurance,
                 @SteerEndurance=@SteerEndurance,
                 @TireEndurance=@TireEndurance,
                 @BrakeEndurance=@BrakeEndurance,
                 @PlateEndurance=@PlateEndurance,
                 @GlassEndurance=@GlassEndurance,
                 @WheelEndurance=@WheelEndurance,
                 @DecalEndurance_0=@DecalEndurance_0,
                 @DecalEndurance_1=@DecalEndurance_1,
                 @DecalEndurance_2=@DecalEndurance_2,
                 @DecalEndurance_3=@DecalEndurance_3,
                 @PaintEndurance_0=@PaintEndurance_0,
                 @PaintEndurance_1=@PaintEndurance_1,
                 @PaintEndurance_2=@PaintEndurance_2,
                 @CarInventorySize=@CarInventorySize,
                 @CarFuelQuantity=@CarFuelQuantity,
                 @CharacterMoney=@Money OUTPUT,
                 @CarIDX=@NewCar OUTPUT,
                 @Result=@G OUTPUT;
            IF ISNULL(@G,3)=0 SET @CarIDX=@NewCar;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashCar; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashCar;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@NyCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.AS_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT,
    @ASCashBalance int OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays from the account cash balance, the
    -- recipient (@CharacterID) gets the gift row through GiftItem at price 0 (it is claimed with AcceptGift*).
    -- Result 0 ok, 1 invalid, 2 not enough cash, 3 the gift was refused (rolled back).
    SET NOCOUNT ON;
    SELECT @ASCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashGift;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @BuyCharacterID,@StockID,@Price,'G','AS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            IF ISNULL(@G,1)=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashGift;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @BuyCharacterID,@ASCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT,
    @GsCashBalance int OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays from the account cash balance, the
    -- recipient (@CharacterID) gets the gift row through GiftItem at price 0 (it is claimed with AcceptGift*).
    -- Result 0 ok, 1 invalid, 2 not enough cash, 3 the gift was refused (rolled back).
    SET NOCOUNT ON;
    SELECT @GsCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashGift;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @BuyCharacterID,@StockID,@Price,'G','GS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            IF ISNULL(@G,1)=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashGift;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @BuyCharacterID,@GsCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT,
    @MeCashBalance int OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays from the account cash balance, the
    -- recipient (@CharacterID) gets the gift row through GiftItem at price 0 (it is claimed with AcceptGift*).
    -- Result 0 ok, 1 invalid, 2 not enough cash, 3 the gift was refused (rolled back).
    SET NOCOUNT ON;
    SELECT @MeCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashGift;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @BuyCharacterID,@StockID,@Price,'G','ME',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            IF ISNULL(@G,1)=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashGift;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @BuyCharacterID,@MeCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays (NW: paid by the publisher, only logged), the
    -- recipient (@CharacterID) gets the gift row through GiftItem at price 0 (it is claimed with AcceptGift*).
    -- Result 0 ok, 1 invalid, 2 not enough cash, 3 the gift was refused (rolled back).
    SET NOCOUNT ON;
    SELECT @Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashGift;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @BuyCharacterID,@StockID,@Price,'G','NW',@NWTID,@NWSaleID,@NWCashBalance,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            IF ISNULL(@G,1)=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashGift;
        SET @Result=3;
    END CATCH;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_GiftCashItem
    @CharacterID int,
    @CharacterLevel smallint,
    @BuyCharacterID int,
    @GiftMessage nvarchar(255),
    @GiftValue int,
    @StockID int,
    @Price int,
    @CreateDate smalldatetime,
    @Result tinyint OUTPUT,
    @NyCashBalance int OUTPUT
AS
BEGIN
    -- Gift of a cash product: the buyer (@BuyCharacterID) pays from the account cash balance, the
    -- recipient (@CharacterID) gets the gift row through GiftItem at price 0 (it is claimed with AcceptGift*).
    -- Result 0 ok, 1 invalid, 2 not enough cash, 3 the gift was refused (rolled back).
    SET NOCOUNT ON;
    SELECT @NyCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=1,@Money int;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashGift;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @BuyCharacterID,@StockID,@Price,'G','NY',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            EXEC dbo.GiftItem @CharacterID,@BuyCharacterID,@GiftMessage,@GiftValue,@StockID,0,@CreateDate,@Money OUTPUT,@G OUTPUT;
            IF ISNULL(@G,1)=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashGift; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashGift;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @BuyCharacterID,@NyCashBalance OUTPUT;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.AS_BuyCashInventory
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @ItemID int,
    @Duration smallint,
    @InventoryType tinyint,
    @InventoryType2 tinyint,
    @InventoryType3 tinyint,
    @InventoryType4 tinyint,
    @Result tinyint OUTPUT,
    @ASCashBalance int OUTPUT
AS
BEGIN
    -- AS publisher, kind I. Result 0 ok, 1 invalid request, 2 not enough cash, 3 the grant was refused (everything is rolled back).
    SET NOCOUNT ON;
    SELECT @ASCashBalance=0,@Result=1;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Bal int,@R tinyint,@G tinyint=3;
    IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CashInv;
    BEGIN TRY
        EXEC dbo.RC627_CashCharge @CharacterID,@StockID,@Price,'I','AS',N'',0,0,@Bal OUTPUT,@R OUTPUT;
        IF @R<>0 SET @Result=@R;
        ELSE
        BEGIN
            SET @G=3;
            DECLARE @Garage bigint;
            DECLARE @Types TABLE (InventoryType int NOT NULL PRIMARY KEY);
            INSERT @Types(InventoryType)
            SELECT DISTINCT V.T FROM (VALUES (@InventoryType),(@InventoryType2),(@InventoryType3),(@InventoryType4)) AS V(T)
             WHERE V.T BETWEEN 11 AND 14;
            SELECT @Garage=GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
            IF @Garage IS NOT NULL AND EXISTS (SELECT 1 FROM @Types)
               AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList WITH (UPDLOCK,HOLDLOCK)
                                WHERE CharacterID=@CharacterID AND InventoryType IN (SELECT InventoryType FROM @Types))
            BEGIN
                INSERT dbo.RC_CarInventoryList (CharacterID,CarIDX,InventoryType) SELECT @CharacterID,@Garage,InventoryType FROM @Types;
                SET @G=0;
            END;
            IF @G=0 SET @Result=0; ELSE SET @Result=3;
        END;
        IF @Result=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
        ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CashInv; END;
    END TRY
    BEGIN CATCH
        IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
        ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CashInv;
        SET @Result=3;
    END CATCH;
    EXEC dbo.RC627_CashBalanceOf @CharacterID,@ASCashBalance OUTPUT;
    RETURN 0;
END
GO

-- @@DATABASE GameEvent
USE [GameEvent]
GO
IF OBJECT_ID(N'dbo.RC627_CapsuleMachine',N'U') IS NULL
    CREATE TABLE dbo.RC627_CapsuleMachine (
        RCSIDX int NOT NULL,                -- machine id
        EntryNo tinyint NOT NULL,
        RandomType tinyint NOT NULL,        -- 1 item, 2 rain (game money)
        ItemID int NOT NULL,                -- RandomType 1
        Amount tinyint NOT NULL,
        Param1 int NOT NULL,                -- RandomType 2: the rain amount
        Weight int NOT NULL,
        CONSTRAINT PK_RC627_CapsuleMachine PRIMARY KEY (RCSIDX,EntryNo)
    );
GO
IF OBJECT_ID(N'dbo.RC627_CapsuleReward',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CapsuleReward (
        RCRIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        CharacterID int NOT NULL,
        RCSIDX int NOT NULL,
        StockID int NOT NULL,
        SourceItemID int NOT NULL,
        RandomType tinyint NOT NULL,        -- 1 item, 2 rain
        ItemID int NOT NULL,
        Amount tinyint NOT NULL,
        Param1 int NOT NULL,
        State tinyint NOT NULL DEFAULT(0),  -- 0 waiting to be claimed, 1 claimed
        CreatedAt datetime NOT NULL DEFAULT(GETDATE())
    );
    CREATE INDEX IX_RC627_CapsuleReward_Character ON dbo.RC627_CapsuleReward(CharacterID,State);
END;
GO
-- Arbitrary machine 1 (feature 30): rain 1,000 (40%), rain 10,000 (30%), two capsule-category items (20%, 10%).
IF NOT EXISTS (SELECT 1 FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=1)
    INSERT dbo.RC627_CapsuleMachine(RCSIDX,EntryNo,RandomType,ItemID,Amount,Param1,Weight) VALUES
        (1,1,2,0,1,1000,40),(1,2,2,0,1,10000,30),(1,3,1,11948,1,0,20),(1,4,1,11949,1,0,10);
GO
CREATE OR ALTER PROCEDURE dbo.AS_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @AccountID int,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @ASCashBalance int OUTPUT,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode AS. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0, @ASCashBalance=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            EXEC GlobalAccount.dbo.RC627_CashSpend @Acct,@CharacterID,@StockID,@Price,'R','AS',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
            IF @Paid<>0 SET @Fail=CASE @Paid WHEN 2 THEN 1 ELSE 2 END;
            ELSE SET @CashItemLogIDX=@Log;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    SELECT @ASCashBalance=ISNULL(CashBalance,0) FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.GS_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @AccountID int,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @GSCashBalance int OUTPUT,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode GS. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0, @GSCashBalance=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            EXEC GlobalAccount.dbo.RC627_CashSpend @Acct,@CharacterID,@StockID,@Price,'R','GS',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
            IF @Paid<>0 SET @Fail=CASE @Paid WHEN 2 THEN 1 ELSE 2 END;
            ELSE SET @CashItemLogIDX=@Log;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    SELECT @GSCashBalance=ISNULL(CashBalance,0) FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.ME_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @AccountID int,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @MECashBalance int OUTPUT,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode ME. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0, @MECashBalance=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            EXEC GlobalAccount.dbo.RC627_CashSpend @Acct,@CharacterID,@StockID,@Price,'R','ME',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
            IF @Paid<>0 SET @Fail=CASE @Paid WHEN 2 THEN 1 ELSE 2 END;
            ELSE SET @CashItemLogIDX=@Log;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    SELECT @MECashBalance=ISNULL(CashBalance,0) FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NW_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @CharacterID int,
    @CharacterLevel smallint,
    @NWTID nvarchar(32),
    @NWSaleID int,
    @NWCashBalance int,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode NW. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            EXEC GlobalAccount.dbo.RC627_CashRecord @Acct,@CharacterID,@StockID,@Price,'R','NW',@NWTID,@NWSaleID,@NWCashBalance,@Log OUTPUT;
            SET @CashItemLogIDX=@Log;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.NY_BuyRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @AccountID int,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @Price int,
    @BuyType tinyint,
    @NYCashBalance int OUTPUT,
    @CashItemLogIDX int OUTPUT,
    @LotteryItemID int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode NY. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough cash (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CashItemLogIDX=0, @NYCashBalance=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@Price,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            EXEC GlobalAccount.dbo.RC627_CashSpend @Acct,@CharacterID,@StockID,@Price,'R','NY',@Bal OUTPUT,@Log OUTPUT,@Tid OUTPUT,@Paid OUTPUT;
            IF @Paid<>0 SET @Fail=CASE @Paid WHEN 2 THEN 1 ELSE 2 END;
            ELSE SET @CashItemLogIDX=@Log;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    SELECT @NYCashBalance=ISNULL(CashBalance,0) FROM GlobalAccount.dbo.RC_Account WHERE AccountID=@AccountID;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.BuyRainRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @MoneyAmount int,
    @LotteryItemID int OUTPUT,
    @CharacterMoney int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode RAIN. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough money (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CharacterMoney=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@MoneyAmount,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            UPDATE GameDB00.dbo.RC_CharacterInfo SET CharacterMoney=CharacterMoney-@MoneyAmount
                OUTPUT inserted.CharacterMoney INTO @M WHERE CharacterID=@CharacterID AND ISNULL(CharacterMoney,0)>=@MoneyAmount AND @MoneyAmount>=0;
            IF @@ROWCOUNT=0 SET @Fail=1; ELSE SELECT @CharacterMoney=Value FROM @M;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    RETURN 0;
END
GO
CREATE OR ALTER PROCEDURE dbo.BuyRPRandomCapsule
    @RCSIDX int,
    @SourceItemID int,
    @BuyAmount tinyint,
    @CharacterID int,
    @CharacterLevel smallint,
    @StockID int,
    @RPAmount int,
    @LotteryItemID int OUTPUT,
    @CharacterMoney int OUTPUT,
    @RetAccumulatedRP int OUTPUT,
    @RetCurrentRP int OUTPUT,
    @LotteryState tinyint OUTPUT,
    @ReturnRCSIDX int OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Random capsule purchase, mode RP. BuyAmount rewards are drawn by weight from RC627_CapsuleMachine and stored
    -- in RC627_CapsuleReward (State 0); the server then reads them with GetRandomCapsuleRewardList and grants them with
    -- SetCapsuleReward_Item. Result 0 ok, 1 not enough RP (server code 10), 2 other refusal (server code 9). Everything is rolled back on refusal.
    SET NOCOUNT ON;
    SELECT @LotteryItemID=0, @LotteryState=0, @ReturnRCSIDX=@RCSIDX, @Result=2, @CharacterMoney=0, @RetAccumulatedRP=0, @RetCurrentRP=0;
    DECLARE @Own bit=CASE WHEN @@TRANCOUNT=0 THEN 1 ELSE 0 END,@Fail tinyint=0,@Total int,@i int=0,@Pick int,@Bal int,@Log int,@Tid nvarchar(32),@Paid tinyint,
            @Type tinyint,@Item int,@Qty tinyint,@P1 int,@Acct int;
    SELECT @Acct=AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=@CharacterID;
    DECLARE @M TABLE (Value int);
    DECLARE @P TABLE (Money int,Acc int,Cur int);
    SELECT @Total=SUM(Weight) FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0;
    IF @Total IS NULL OR ISNULL(@BuyAmount,0)<1 OR ISNULL(@RPAmount,-1)<0
        SET @Fail=2;
    ELSE
    BEGIN
        IF @Own=1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION CapsuleBuy;
        BEGIN TRY
            UPDATE GameDB00.dbo.RC_CharacterInfo SET CurrentRP=CurrentRP-@RPAmount
                OUTPUT inserted.CharacterMoney,inserted.AccumulatedRP,inserted.CurrentRP INTO @P WHERE CharacterID=@CharacterID AND CurrentRP>=@RPAmount AND @RPAmount>=0;
            IF @@ROWCOUNT=0 SET @Fail=1; ELSE SELECT @CharacterMoney=Money,@RetAccumulatedRP=Acc,@RetCurrentRP=Cur FROM @P;
            WHILE @Fail=0 AND @i<@BuyAmount
            BEGIN
                SET @Pick=ABS(CHECKSUM(NEWID()))%@Total;
                SELECT TOP(1) @Type=RandomType,@Item=ItemID,@Qty=Amount,@P1=Param1
                FROM (SELECT *,SUM(Weight) OVER (ORDER BY EntryNo ROWS UNBOUNDED PRECEDING) AS Cum
                      FROM dbo.RC627_CapsuleMachine WHERE RCSIDX=@RCSIDX AND Weight>0) AS X
                WHERE Cum>@Pick ORDER BY EntryNo;
                INSERT dbo.RC627_CapsuleReward(CharacterID,RCSIDX,StockID,SourceItemID,RandomType,ItemID,Amount,Param1)
                VALUES(@CharacterID,@RCSIDX,@StockID,@SourceItemID,@Type,@Item,@Qty,@P1);
                SET @LotteryItemID=CASE WHEN @Type=1 THEN @Item ELSE 0 END;
                SET @i+=1;
            END;
            IF @Fail=0
                SELECT @Result=0,@LotteryState=1;
            IF @Fail=0 BEGIN IF @Own=1 COMMIT TRANSACTION; END
            ELSE BEGIN IF @Own=1 ROLLBACK TRANSACTION; ELSE ROLLBACK TRANSACTION CapsuleBuy; END;
        END TRY
        BEGIN CATCH
            IF @Own=1 AND XACT_STATE()<>0 ROLLBACK TRANSACTION;
            ELSE IF XACT_STATE()=1 ROLLBACK TRANSACTION CapsuleBuy;
            SET @Fail=2;
        END CATCH;
    END;
    IF @Fail<>0 SELECT @Result=@Fail,@LotteryState=0,@LotteryItemID=0;
    RETURN 0;
END
GO

-- @@DATABASE GameStat
USE [GameStat]
GO
IF OBJECT_ID(N'dbo.RC627_FirstInstall',N'U') IS NULL
    CREATE TABLE dbo.RC627_FirstInstall (
        PCBangID nvarchar(32) NOT NULL PRIMARY KEY,
        PCBangIPAddress nvarchar(32) NOT NULL,
        FirstSeenAt datetime NOT NULL DEFAULT(GETDATE())
    );
GO
CREATE OR ALTER PROCEDURE dbo.ChkFirstInstall
    @PCBangID nvarchar(32),
    @PCBangIPAddress nvarchar(32),
    @ChkInstallStartDate smalldatetime,
    @ChkInstallEndDate smalldatetime,
    @RetIsFirstInstall tinyint OUTPUT
AS
BEGIN
    -- Result 1 when this PC bang id is seen for the first time and now lies inside the event window; the id is always remembered.
    SET NOCOUNT ON;
    SET @RetIsFirstInstall=0;
    IF NULLIF(LTRIM(RTRIM(ISNULL(@PCBangID,N''))),N'') IS NULL RETURN 0;
    IF NOT EXISTS (SELECT 1 FROM dbo.RC627_FirstInstall WHERE PCBangID=@PCBangID)
    BEGIN
        BEGIN TRY
            INSERT dbo.RC627_FirstInstall(PCBangID,PCBangIPAddress) VALUES(@PCBangID,ISNULL(@PCBangIPAddress,N''));
            IF GETDATE() BETWEEN ISNULL(@ChkInstallStartDate,'19000101') AND ISNULL(@ChkInstallEndDate,'20790606') SET @RetIsFirstInstall=1;
        END TRY
        BEGIN CATCH
            SET @RetIsFirstInstall=0; -- lost a race with another first call: already remembered
        END CATCH;
    END;
    RETURN 0;
END
GO

-- @@DATABASE GameCoupon
USE [GameCoupon]
GO
IF OBJECT_ID(N'dbo.RC627_Coupon',N'U') IS NULL
    CREATE TABLE dbo.RC627_Coupon (
        IssueCouponIDX int NOT NULL PRIMARY KEY,
        CouponIDX int NOT NULL,
        CountryCode nvarchar(8) NOT NULL,
        GameWorldID tinyint NULL,           -- NULL = every world
        StartDate smalldatetime NOT NULL,
        EndDate smalldatetime NOT NULL,
        MaxUsePerAccount tinyint NOT NULL DEFAULT(1)  -- arbitrary rule (feature 24): more uses -> UseCoupon result 8
    );
GO
IF OBJECT_ID(N'dbo.RC627_CouponReward',N'U') IS NULL
    CREATE TABLE dbo.RC627_CouponReward (
        IssueCouponIDX int NOT NULL,
        RewardNo tinyint NOT NULL,
        C0 int NOT NULL, C1 int NOT NULL, C2 int NOT NULL, C3 int NOT NULL, C4 int NOT NULL, C5 int NOT NULL,
        C6 int NOT NULL,                    -- c0..c5 = XOR/permutation-encoded reward, c6 = CRC32 (contracts-part4.md 1.4)
        CONSTRAINT PK_RC627_CouponReward PRIMARY KEY (IssueCouponIDX,RewardNo)
    );
GO
IF OBJECT_ID(N'dbo.RC627_CouponUse',N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_CouponUse (
        UseIDX int IDENTITY(1,1) NOT NULL PRIMARY KEY,
        IssueCouponIDX int NOT NULL,
        AccountID int NOT NULL,
        CharacterID int NOT NULL,
        UsedAt datetime NOT NULL DEFAULT(GETDATE())
    );
    CREATE INDEX IX_RC627_CouponUse_Account ON dbo.RC627_CouponUse(IssueCouponIDX,AccountID);
END;
GO
-- Arbitrary sample coupons (the real coupon data does not exist): issue 1 = 10,000 game money, issue 2 = one item 11948.
-- The reward columns are produced by the contract encoder (analysis-v2\_work\audit-db\crc_check.py, encode()).
IF NOT EXISTS (SELECT 1 FROM dbo.RC627_Coupon WHERE IssueCouponIDX IN (1,2))
BEGIN
    INSERT dbo.RC627_Coupon(IssueCouponIDX,CouponIDX,CountryCode,GameWorldID,StartDate,EndDate,MaxUsePerAccount)
    VALUES (1,1,N'kr',NULL,'20260101','20790606',1),(2,2,N'kr',NULL,'20260101','20790606',1);
    INSERT dbo.RC627_CouponReward(IssueCouponIDX,RewardNo,C0,C1,C2,C3,C4,C5,C6)
    VALUES (1,1,701867565,-645582371,-1992957555,972394813,-376094227,-1723469411,-1187645751),(2,1,701858177,-645582371,-1992957555,971346237,-392871485,-1723469411,-626083124);
END;
GO
CREATE OR ALTER PROCEDURE dbo.GetIssueCouponIDXCouponInfo
    @CountryCode nvarchar(8),
    @GameWorldID tinyint,
    @IssueCouponIDX int,
    @CouponIDX int OUTPUT,
    @StartDate smalldatetime OUTPUT,
    @EndDate smalldatetime OUTPUT,
    @Result tinyint OUTPUT
AS
BEGIN
    -- Result 0 valid coupon issue, 1 unknown issue/country/world. The validity window is returned in @StartDate/@EndDate;
    -- the server compares it with the clock (result 3). One result row per reward (7 int columns, see RC627_CouponReward).
    SET NOCOUNT ON;
    SELECT @CouponIDX=0,@StartDate='19000101',@EndDate='19000101',@Result=1;
    SELECT @CouponIDX=CouponIDX,@StartDate=StartDate,@EndDate=EndDate,@Result=0
    FROM dbo.RC627_Coupon
    WHERE IssueCouponIDX=@IssueCouponIDX AND LOWER(CountryCode)=LOWER(@CountryCode)
      AND (GameWorldID IS NULL OR GameWorldID=@GameWorldID);
    SELECT R.C0,R.C1,R.C2,R.C3,R.C4,R.C5,R.C6 FROM dbo.RC627_CouponReward AS R
    WHERE R.IssueCouponIDX=@IssueCouponIDX AND @Result=0 ORDER BY R.RewardNo;
    RETURN 0;
END
GO
