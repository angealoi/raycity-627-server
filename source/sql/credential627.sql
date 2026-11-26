-- native627 / rc627gs login route: per-account credentials for InitFromAS. WRITTEN ONLY - NOT INSTALLED.
-- Target database: GlobalAccount. Stop the server before installing (README: "install while the server is down").
-- Batches are separated by GO lines (same convention as play-event627.sql); run them in order, once or repeatedly.
--
-- What the server sends. rc627gs replaces ClientTcpCommunicator vtable slot 27 (0x554B20) by a wrapper around
-- 0x627240 for every client connection. 0x627240 converts the client's password with the connection's own
-- slot 25 (0x554B00 -> 0x5549C0; for the KR client that is the lower-case MD5 hex of the password, 32 characters,
-- verified by arm-login627.py: kr_string = md5(password).hexdigest()) and calls
--     InitFromAS(@AsEmailID = account name, @AsPassword = that 32 character string, @IPAddress, ... OUTPUT ...)
-- through sub_764300 (outputs: AccountID, AccountState, LastTutorialID, AccountCreateDate, Gender, BirthYear,
-- AsCashBalance, Result; Result 0 = accepted, anything else = rejected). The procedure signature below is the
-- one of the installed procedure and must not change.
--
-- Stored form. A credential is   Verifier = SHA2_256( Salt || UTF-16LE(md5hex(password)) )   with a per-account
-- random 16 byte Salt. This is exactly the KrSalt / KrVerifier form of dbo.RC627_TestCredential, so the existing
-- test accounts keep working with the passwords they have now (the migration below copies those rows).
--
-- Compatibility with the Frida route (arm-login627.py prepare_credentials): it rewrites KrSalt/KrVerifier of
-- dbo.RC627_TestCredential on every arm and then requires InitFromAS to contain the text of its own
-- "added_guard" ( c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword)) ).
-- The new InitFromAS therefore keeps that clause, limited to the two test accounts, as a second accepted source
-- next to dbo.RC627_Credential. Remove the legacy clause (and the RC627_TestCredential stub) when the Frida route is retired.
--
-- Behaviour change to know about: before, every account other than testuser/testuserkr could log in through
-- InitFromAS WITHOUT any password check. After this script an account can log in only when it has a row in
-- dbo.RC627_Credential (RC627_SetPassword / RC627_CreateAccount create it) and Ban = 0. The other 2506 accounts of the
-- restored database have no credential until a password is set for them.

-- ---------------------------------------------------------------------------------------------------------------
-- 1. tables
-- ---------------------------------------------------------------------------------------------------------------
IF OBJECT_ID(N'dbo.RC627_Credential', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_Credential (
        AccountID    int          NOT NULL CONSTRAINT PK_RC627_Credential PRIMARY KEY,
        Salt         binary(16)   NOT NULL,
        Verifier     binary(32)   NOT NULL,
        UpdatedAtUtc datetime2(3) NOT NULL CONSTRAINT DF_RC627_Credential_UpdatedAtUtc DEFAULT SYSUTCDATETIME()
    );
END;
GO

-- The legacy table is read by the compatibility clause of InitFromAS. On a database that never had it, a minimal
-- version is created so that the procedure compiles and runs; arm-login627.py adds the same two columns itself.
IF OBJECT_ID(N'dbo.RC627_TestCredential', N'U') IS NULL
BEGIN
    CREATE TABLE dbo.RC627_TestCredential (
        AccountID  int        NOT NULL PRIMARY KEY,
        KrSalt     binary(16) NULL,
        KrVerifier binary(32) NULL
    );
END
ELSE IF COL_LENGTH(N'dbo.RC627_TestCredential', N'KrSalt') IS NULL
BEGIN
    ALTER TABLE dbo.RC627_TestCredential ADD KrSalt binary(16) NULL, KrVerifier binary(32) NULL;
END;
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 2. migration: the credentials of testuser / testuserkr (and any other account that has KrSalt/KrVerifier)
-- ---------------------------------------------------------------------------------------------------------------
INSERT dbo.RC627_Credential (AccountID, Salt, Verifier)
SELECT t.AccountID, t.KrSalt, t.KrVerifier
  FROM dbo.RC627_TestCredential AS t
 WHERE t.KrSalt IS NOT NULL AND t.KrVerifier IS NOT NULL
   AND EXISTS (SELECT 1 FROM dbo.RC_Account AS a WHERE a.AccountID = t.AccountID)
   AND NOT EXISTS (SELECT 1 FROM dbo.RC627_Credential AS c WHERE c.AccountID = t.AccountID);
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 3. InitFromAS: password check against RC627_Credential (same signature and outputs as the installed one)
-- ---------------------------------------------------------------------------------------------------------------
CREATE OR ALTER PROCEDURE [dbo].[InitFromAS] (
    @AsEmailID nvarchar(32),
    @AsPassword nvarchar(32),
    @IPAddress nvarchar(32),
    @AccountID int OUTPUT,
    @AccountState smallint OUTPUT,
    @LastTutorialID tinyint OUTPUT,
    @AccountCreateDate smalldatetime OUTPUT,
    @Gender tinyint OUTPUT,
    @BirthYear smallint OUTPUT,
    @AsCashBalance int OUTPUT,
    @Result tinyint OUTPUT) AS
BEGIN
    declare @AccountIDTmp int;
    set @Result = 0;
    select @AccountIDTmp = AccountID
      from dbo.RC_Account as t
     where t.EmailID = @AsEmailID
        AND t.Ban = 0
        AND (
            EXISTS (
                SELECT 1 FROM dbo.RC627_Credential c WHERE c.AccountID=t.AccountID
                  AND c.Verifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.Salt)+CONVERT(varbinary(max),@AsPassword)))
            -- legacy clause kept for arm-login627.py (see the header); only the two test accounts
            OR (t.EmailID IN (N'testuser',N'testuserkr') AND EXISTS (
                SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID=t.AccountID
                  AND c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword))))
        );
    if @AccountIDTmp > 0
        select @AccountID = AccountID,
               @AccountState = AccountState,
               @LastTutorialID = 0,
               @AccountCreateDate = CreateDate,
               @Gender = Gender,
               @BirthYear = BirthYear,
               @AsCashBalance = CashBalance
          from dbo.RC_ACCOUNT
         where AccountID = @AccountIDTmp;
    else
        set @Result = 1;
END;
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 4. RC627_SetPassword: set or change the password of an existing account.
--    @Password is the plain password: printable ASCII (space..~), 1..64 characters. The MD5 hex string that the
--    client sends is derived here, so no caller has to know the stored form.
--    Return: 0 ok, 1 no such account, 2 invalid password, 3 account name is not unique
-- ---------------------------------------------------------------------------------------------------------------
CREATE OR ALTER PROCEDURE dbo.RC627_SetPassword
    @EmailID nvarchar(32), @Password varchar(64)
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;

    IF @Password IS NULL OR LEN(@Password) < 1 OR @Password LIKE '%[^ -~]%' COLLATE Latin1_General_BIN
        RETURN 2;

    DECLARE @AccountID int, @Count int;
    SELECT @Count = COUNT_BIG(*), @AccountID = MAX(CONVERT(int, AccountID)) FROM dbo.RC_Account WHERE EmailID = @EmailID;
    IF @Count = 0 RETURN 1;
    IF @Count > 1 RETURN 3;

    DECLARE @Md5Hex nvarchar(32) = LOWER(CONVERT(nvarchar(32), HASHBYTES('MD5', @Password), 2));
    DECLARE @Salt binary(16) = CRYPT_GEN_RANDOM(16);
    DECLARE @Verifier binary(32) = HASHBYTES('SHA2_256', CONVERT(varbinary(max), @Salt) + CONVERT(varbinary(max), @Md5Hex));

    BEGIN TRANSACTION;
    UPDATE dbo.RC627_Credential WITH (UPDLOCK, HOLDLOCK)
       SET Salt = @Salt, Verifier = @Verifier, UpdatedAtUtc = SYSUTCDATETIME()
     WHERE AccountID = @AccountID;
    IF @@ROWCOUNT = 0
        INSERT dbo.RC627_Credential (AccountID, Salt, Verifier) VALUES (@AccountID, @Salt, @Verifier);
    COMMIT;
    RETURN 0;
END;
GO

-- ---------------------------------------------------------------------------------------------------------------
-- 5. RC627_CreateAccount: new account + credential in one transaction (row shape of provision-testuser.py).
--    Return: 0 ok (@AccountID set), 1 name already used, 2 invalid name or password
-- ---------------------------------------------------------------------------------------------------------------
CREATE OR ALTER PROCEDURE dbo.RC627_CreateAccount
    @EmailID nvarchar(32), @Password varchar(64),
    @Gender int = 1, @BirthYear int = 1990, @AccountState int = 5, @Email varchar(255) = NULL,
    @AccountID int = NULL OUTPUT
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;

    IF @EmailID IS NULL OR LEN(@EmailID) < 1 OR @EmailID LIKE N'%[^A-Za-z0-9_.@-]%' COLLATE Latin1_General_BIN2
        RETURN 2;
    IF @Password IS NULL OR LEN(@Password) < 1 OR @Password LIKE '%[^ -~]%' COLLATE Latin1_General_BIN
        RETURN 2;

    DECLARE @rc int;
    BEGIN TRANSACTION;
    IF EXISTS (SELECT 1 FROM dbo.RC_Account WITH (UPDLOCK, HOLDLOCK) WHERE EmailID = @EmailID)
    BEGIN
        ROLLBACK;
        RETURN 1;
    END;
    INSERT dbo.RC_Account
        (EmailID, Password, Gender, AccountState, BirthYear, CashBalance, CreateDate, LastTutorial, Email, Ban, Session)
    VALUES (@EmailID, NULL, @Gender, @AccountState, @BirthYear, 0, GETDATE(), 0,
            ISNULL(@Email, CONVERT(varchar(255), @EmailID) + '@example.invalid'), 0, 0);
    SET @AccountID = CONVERT(int, SCOPE_IDENTITY());
    EXEC @rc = dbo.RC627_SetPassword @EmailID, @Password;
    IF @rc <> 0
    BEGIN
        ROLLBACK;
        SET @AccountID = NULL;
        RETURN 2;
    END;
    COMMIT;
    RETURN 0;
END;
GO

-- ---------------------------------------------------------------------------------------------------------------
-- Checks to run after installing (server down, read/rolled back):
--   DECLARE @a int,@s smallint,@t tinyint,@c smalldatetime,@g tinyint,@b smallint,@cash int,@r tinyint;
--   EXEC dbo.InitFromAS N'testuser', @AsPassword=<md5hex of the test password>, @IPAddress=N'127.0.0.1',
--        @AccountID=@a OUTPUT,@AccountState=@s OUTPUT,@LastTutorialID=@t OUTPUT,@AccountCreateDate=@c OUTPUT,
--        @Gender=@g OUTPUT,@BirthYear=@b OUTPUT,@AsCashBalance=@cash OUTPUT,@Result=@r OUTPUT;   -- @r = 0, @a = 42576
--   the same with a wrong string -> @r = 1 and @a stays NULL
-- Rollback: the previous InitFromAS (RC627_TestCredential guard for testuser/testuserkr, no check for anyone else)
-- can be restored by running provision-testuser.py's alteration again, or from a backup of the definition taken
-- before this script (SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.InitFromAS'))). RC627_Credential can stay.
-- ---------------------------------------------------------------------------------------------------------------
