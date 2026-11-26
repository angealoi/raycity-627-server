-- native627 / rc627gs login route: InitFromAS checks the password of EVERY account (written 2026-11-25, NOT INSTALLED).
-- Replaces native627\sql\credential627.sql, which must not be run next to this file: it creates a new table
-- (RC627_Credential) and a second credential store. This version creates no table and adds no column. The credentials of
-- all accounts live in the existing GlobalAccount.dbo.RC627_TestCredential, in its KrSalt / KrVerifier columns.
-- Install with install-recovery-credential627b.py (in the run folder, GlobalAccount; stop the servers first).
--
-- What the server sends (credential627.sql, header): InitFromAS(@AsEmailID = account name, @AsPassword = the lower-case
-- MD5 hex of the password, 32 characters, @IPAddress, ... OUTPUT ...). Result 0 = accepted, anything else = rejected.
-- The signature below is the installed one and must not change.
--
-- Stored form (unchanged): KrVerifier = SHA2_256( KrSalt || UTF-16LE(@AsPassword) ), KrSalt a random 16 byte value.
-- This is the form of the rows that testuser and testuserkr already have, so those rows stay valid and are never written
-- by this procedure.
--
-- ARBITRARY RULE (no original rule exists; to be added to arbitrary-rules.csv): "register on first use". An account that
-- has no KrSalt / KrVerifier yet gets them from the password of its first login, which is accepted; every later login
-- must present the same password. The two test accounts are excluded from the registration: they keep the credentials that
-- arm-login627.py / provision-testuser.py write, and the old AsSalt / AsVerifier check stays valid for them.
-- Consequences to know about:
--   * whoever logs in first with an account name that has no credential yet owns the account;
--   * the AsSalt / AsVerifier / GsSalt / GsVerifier columns of RC627_TestCredential are NOT NULL, so a registered account
--     gets random, unmatchable values there (no other route can log in as that account through them);
--   * a registration needs no password format check beyond "not empty": the MD5 hex of an empty password is not empty, an
--     empty string can only come from a client that sent nothing and is refused (Result 1) without creating a row.
-- Before this script, every account except testuser / testuserkr logged in through InitFromAS without any password check.
--
-- Compatibility with arm-login627.py (Frida route): it rewrites KrSalt / KrVerifier of testuser and then requires the text
--   c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword))
-- to be present in the definition; it is, verbatim.

-- @@DATABASE GlobalAccount
USE [GlobalAccount]
GO
ALTER PROCEDURE [dbo].[InitFromAS] (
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
    -- Same arguments and outputs as the previous definition. Rules, in order, for the account named by @AsEmailID:
    --   1. KrVerifier matches the presented password: accepted.
    --   2. test account (testuser, testuserkr, Ban = 0 required): the old AsVerifier check is still accepted.
    --   3. any other account without a KrSalt / KrVerifier: registered with this password and accepted (first use).
    --   4. everything else: Result = 1, outputs untouched. A failed registration (error, lost race) is a refusal too.
    SET NOCOUNT ON;
    DECLARE @AccountIDTmp int, @IsTest bit = 0, @HasCredential bit = 0, @Accepted bit = 0;
    SET @Result = 0;

    SELECT @AccountIDTmp = t.AccountID,
           @IsTest = CASE WHEN t.EmailID IN (N'testuser', N'testuserkr') THEN 1 ELSE 0 END
      FROM dbo.RC_Account AS t
     WHERE t.EmailID = @AsEmailID
       AND (t.EmailID NOT IN (N'testuser', N'testuserkr') OR t.Ban = 0);

    IF @AccountIDTmp > 0
    BEGIN
        IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential AS c
                    WHERE c.AccountID = @AccountIDTmp AND c.KrSalt IS NOT NULL AND c.KrVerifier IS NOT NULL)
            SET @HasCredential = 1;

        IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID = @AccountIDTmp
                      AND c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword)))
            SET @Accepted = 1;
        ELSE IF @IsTest = 1
        BEGIN
            IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID = @AccountIDTmp
                          AND c.AsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.AsSalt)+CONVERT(varbinary(max),@AsPassword)))
                SET @Accepted = 1;
        END
        ELSE IF @HasCredential = 0 AND LEN(ISNULL(@AsPassword, N'')) > 0
        BEGIN
            DECLARE @Own bit = CASE WHEN @@TRANCOUNT = 0 THEN 1 ELSE 0 END;
            DECLARE @Salt binary(16) = CRYPT_GEN_RANDOM(16);
            DECLARE @Verifier binary(32) = HASHBYTES('SHA2_256', CONVERT(varbinary(max), @Salt) + CONVERT(varbinary(max), @AsPassword));
            BEGIN TRY
                IF @Own = 1 BEGIN TRANSACTION; ELSE SAVE TRANSACTION InitFromASRegister;
                IF NOT EXISTS (SELECT 1 FROM dbo.RC627_TestCredential WITH (UPDLOCK, HOLDLOCK) WHERE AccountID = @AccountIDTmp)
                BEGIN
                    INSERT dbo.RC627_TestCredential (AccountID, AsSalt, AsVerifier, GsSalt, GsVerifier, KrSalt, KrVerifier)
                    VALUES (@AccountIDTmp, CRYPT_GEN_RANDOM(16), CRYPT_GEN_RANDOM(32), CRYPT_GEN_RANDOM(16), CRYPT_GEN_RANDOM(32),
                            @Salt, @Verifier);
                    SET @Accepted = 1;
                END
                ELSE IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential WHERE AccountID = @AccountIDTmp
                                   AND (KrSalt IS NULL OR KrVerifier IS NULL))
                BEGIN
                    UPDATE dbo.RC627_TestCredential SET KrSalt = @Salt, KrVerifier = @Verifier WHERE AccountID = @AccountIDTmp;
                    SET @Accepted = 1;
                END
                ELSE IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID = @AccountIDTmp
                                   AND c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword)))
                    SET @Accepted = 1;  -- another login registered the same password a moment earlier
                IF @Own = 1 COMMIT TRANSACTION;
            END TRY
            BEGIN CATCH
                IF @Own = 1 AND XACT_STATE() <> 0 ROLLBACK TRANSACTION;
                ELSE IF XACT_STATE() = 1 ROLLBACK TRANSACTION InitFromASRegister;
                SET @Accepted = 0;
            END CATCH;
        END;
    END;

    IF @Accepted = 1
        SELECT @AccountID = AccountID,
               @AccountState = AccountState,
               @LastTutorialID = 0,
               @AccountCreateDate = CreateDate,
               @Gender = Gender,
               @BirthYear = BirthYear,
               @AsCashBalance = CashBalance
          FROM dbo.RC_Account
         WHERE AccountID = @AccountIDTmp;
    ELSE
        SET @Result = 1;
END;
GO
