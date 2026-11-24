"""Add one authenticated account to the restored, isolated 590 GlobalAccount database."""

import base64
import hashlib
import json
from pathlib import Path
import re
import secrets
import sys


RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN.parent.parent / "TOOLS/raycity-stack/python-env/Lib/site-packages"))
import pyodbc


def as_password(password):
    md5 = hashlib.md5(password.encode("ascii"), usedforsecurity=False).hexdigest()
    sha1 = hashlib.sha1(md5.encode("ascii"), usedforsecurity=False).digest()
    encoded = base64.b64encode(sha1).replace(b"+", b"*")
    return hashlib.md5(encoded, usedforsecurity=False).hexdigest()


def verifier(salt, representation):
    return hashlib.sha256(salt + representation.encode("utf-16-le")).digest()


def alter_header(source):
    match = re.search(r"(?i)\b(?:CREATE(?:\s+OR\s+ALTER)?|ALTER)\s+PROCEDURE\b", source)
    if not match:
        raise ValueError("Unknown procedure declaration")
    return source[:match.start()] + "ALTER PROCEDURE" + source[match.end():]


def check(cursor, as_route, user, password):
    if as_route:
        args = """
            @AsEmailID=?, @AsPassword=?, @IPAddress='127.0.0.1', @AccountID=@a OUTPUT,
            @AccountState=@state OUTPUT, @LastTutorialID=@tutorial OUTPUT,
            @AccountCreateDate=@created OUTPUT, @Gender=@gender OUTPUT, @BirthYear=@birth OUTPUT,
            @AsCashBalance=@cash OUTPUT, @Result=@result OUTPUT
        """
    else:
        args = """
            @GSUserID=?, @GSPassword=?, @AccountID=@a OUTPUT,
            @AccountState=@state OUTPUT, @LastTutorialID=@tutorial OUTPUT,
            @AccountCreateDate=@created OUTPUT, @GSGender=@gender OUTPUT, @GSBirthYear=@birth OUTPUT,
            @GSAntiAddict=@anti OUTPUT, @TodayPlayTime=@play OUTPUT, @TodayOfflineTime=@offline OUTPUT,
            @LastLogOutTime=@last OUTPUT, @GSCashBalance=@cash OUTPUT, @IsFirst=@first OUTPUT,
            @GsEmail=@email OUTPUT, @Result=@result OUTPUT
        """
    proc = "InitFromAS" if as_route else "InitFromGS"
    cursor.execute(f"""
        SET NOCOUNT ON;
        DECLARE @a int, @state smallint, @tutorial tinyint, @created smalldatetime,
                @gender tinyint, @birth smallint, @cash int, @result tinyint,
                @anti tinyint, @play int, @offline int, @last smalldatetime, @first tinyint,
                @email nvarchar(32);
        EXEC dbo.{proc} {args};
        SELECT @result, @a, @state;
    """, user, password)
    return tuple(cursor.fetchone())


def main():
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", pipe):
        raise ValueError("Not the isolated LocalDB pipe")
    user = "testuser"
    password = secrets.token_urlsafe(16)
    as_salt = secrets.token_bytes(16)
    gs_salt = secrets.token_bytes(16)
    sql_report = RUN / "auth-e2e-primary/account-verification.json"
    secret = RUN / "auth-e2e-primary/local-login-password.txt"
    if secret.exists():
        raise FileExistsError(secret)
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=GlobalAccount;Trusted_Connection=Yes;",
                          timeout=6, autocommit=False)
    try:
        cursor = conn.cursor()
        if tuple(cursor.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GlobalAccount", 1):
            raise RuntimeError("Expected isolated GlobalAccount")
        if cursor.execute("SELECT COUNT(*) FROM dbo.RC_Account WITH (UPDLOCK, HOLDLOCK) WHERE EmailID=?", user).fetchone()[0]:
            raise RuntimeError("Test account already exists")
        definitions = {}
        for name in ("InitFromAS", "InitFromGS"):
            original = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?))", "dbo." + name).fetchone()[0]
            definitions[name] = alter_header(original)
        cursor.execute("""
            CREATE TABLE dbo.RC627_TestCredential (
                AccountID int NOT NULL PRIMARY KEY,
                AsSalt binary(16) NOT NULL, AsVerifier binary(32) NOT NULL,
                GsSalt binary(16) NOT NULL, GsVerifier binary(32) NOT NULL
            );
        """)
        cursor.execute("""
            SET NOCOUNT ON;
            INSERT dbo.RC_Account
                (EmailID,Password,Gender,AccountState,BirthYear,CashBalance,CreateDate,LastTutorial,Email,Ban,Session)
            VALUES (?,NULL,1,5,1990,0,GETDATE(),0,'testuser@example.invalid',0,0);
            SELECT CONVERT(int,SCOPE_IDENTITY());
        """, user)
        account = cursor.fetchone()[0]
        cursor.execute("INSERT dbo.RC627_TestCredential VALUES (?,?,?,?,?)", account,
                       as_salt, verifier(as_salt, as_password(password)), gs_salt, verifier(gs_salt, password))
        as_guard = """
        t.EmailID = @AsEmailID
        AND (t.EmailID <> N'testuser' OR (t.Ban=0 AND EXISTS (
            SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID=t.AccountID
              AND c.AsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.AsSalt)+CONVERT(varbinary(max),@AsPassword))
        )))
        """
        new_as, count = re.subn(r"(?i)t\.EmailID\s*=\s*@AsEmailID", as_guard.strip(), definitions["InitFromAS"])
        if count != 1:
            raise RuntimeError("Unexpected InitFromAS definition")
        gs_guard = """
        EmailID = @GSUserID AND (
            (EmailID <> N'testuser' AND Password = @GSPassword)
            OR (EmailID = N'testuser' AND Ban=0 AND EXISTS (
                SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID=RC_Account.AccountID
                  AND c.GsVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.GsSalt)+CONVERT(varbinary(max),@GSPassword))
            ))
        )
        """
        new_gs, count = re.subn(r"(?i)EmailID\s*=\s*@GSUserID\s+AND\s+Password\s*=\s*@GSPassword",
                               gs_guard.strip(), definitions["InitFromGS"])
        if count != 2:
            raise RuntimeError("Unexpected InitFromGS definition")
        cursor.execute(new_as)
        cursor.execute(new_gs)
        outcomes = {}
        for key, value in (("AS", as_password(password)), ("GS", password)):
            accepted = check(cursor, key == "AS", user, value)
            rejected = check(cursor, key == "AS", user, "wrong-verify-value")
            if accepted != (0, account, 5) or rejected[0] == 0 or rejected[1] is not None:
                raise RuntimeError(f"Credential check failed for the {key} provider")
            outcomes[key] = {"valid_password": "accepted", "invalid_password": "rejected"}
        conn.commit()
        secret.write_text(password, encoding="ascii")
        sql_report.write_text(json.dumps({"database": "GlobalAccount", "user": user, "account_id": account,
                                          "test_account_only": True, "provider_tests": outcomes}, indent=2),
                              encoding="utf-8")
        print(f"Provisioned {user} (AccountID {account}). Both verified procedures accept the test password and reject the wrong password.")
    except BaseException:
        conn.rollback()
        raise
    finally:
        conn.close()


if __name__ == "__main__":
    main()
