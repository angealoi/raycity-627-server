"""Install native627/sql/credential627b.sql (InitFromAS checks the password of every account) into GlobalAccount.

WRITTEN, NOT RUN. Default mode is a dry run (contract check, SET PARSEONLY syntax check, installed-hash check); installing
needs --apply --servers-stopped. Shared helpers and the procedure of each step: install-recovery-contract-fixes627b.py.
No table is created and no column is added; the credentials live in RC627_TestCredential.KrSalt / KrVerifier.

Checks, all inside a savepoint that is rolled back and run as the SQL login of GlobalAccount:
  * the shape of InitFromAS is unchanged (3 inputs, 8 outputs);
  * an account without a credential registers with its first password (Result 0, row created with the documented
    SHA2_256(salt + UTF-16LE(password)) verifier), refuses another password, accepts the first one again;
  * an empty password neither logs in nor creates a row; an unknown account is refused;
  * testuser and testuserkr are refused a wrong password and their rows are byte for byte unchanged.
The positive login of the test accounts (their real passwords are not known here) is the verifier's check:
python arm-login627.py still finds its added_guard text in the definition.
"""

from importlib import import_module
from pathlib import Path
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "native627" / "sql" / "credential627b.sql"
# sha256 of the installed InitFromAS, read from sys.sql_modules on 2026-11-25.
EXPECTED_PRIOR = {"GlobalAccount.InitFromAS": "ddb894507ba8139014f2c0805eae2d38389d43b74540833f54f5239e1d6d36e1"}
GUARD = ("c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@AsPassword))")


def verify(cursor):
    f = base.Fixture(cursor)
    definition = f.one("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.InitFromAS','P'))")
    f.need(GUARD in definition, "The text arm-login627.py looks for is missing from InitFromAS")

    def snapshot():
        return f.rows("""
            SELECT AccountID,AsSalt,AsVerifier,GsSalt,GsVerifier,KrSalt,KrVerifier FROM dbo.RC627_TestCredential
            WHERE AccountID IN (SELECT AccountID FROM dbo.RC_Account WHERE EmailID IN (N'testuser',N'testuserkr'))
            ORDER BY AccountID""")

    def login(email, password):
        code, out, _ = f.call("InitFromAS", [email, password, "127.0.0.1"] + [None] * 8)
        f.need(code == 0, f"InitFromAS returned {code}")
        return out  # AccountID, AccountState, LastTutorialID, CreateDate, Gender, BirthYear, CashBalance, Result

    def stored(account, password):
        return f.one("""
            SELECT COUNT(*) FROM dbo.RC627_TestCredential
            WHERE AccountID=? AND KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),KrSalt)+CONVERT(varbinary(max),CONVERT(nvarchar(32),?)))
        """, account, password)

    def rows_of(account):
        return f.one("SELECT COUNT(*) FROM dbo.RC627_TestCredential WHERE AccountID=?", account)

    before = snapshot()
    fresh = f.rows("""
        SELECT TOP(3) AccountID,EmailID FROM dbo.RC_Account AS A
        WHERE EmailID NOT IN (N'testuser',N'testuserkr') AND LEN(EmailID)<=32 AND LEN(EmailID)>0
          AND NOT EXISTS (SELECT 1 FROM dbo.RC627_TestCredential AS C WHERE C.AccountID=A.AccountID)
        ORDER BY AccountID""")
    f.need(len(fresh) == 3, "Three accounts without a credential are needed for the fixtures")
    (first, first_name), (second, second_name), (third, third_name) = fresh
    first_password, other_password = "a" * 32, "b" * 32

    out = login(first_name, first_password)
    f.need(out[-1] == 0 and out[0] == first, f"First use must register and accept: {out}")
    f.need(rows_of(first) == 1 and stored(first, first_password) == 1, "The registered verifier is not SHA2_256(salt+UTF-16LE(pw))")
    out = login(first_name, other_password)
    f.need(out[-1] == 1 and out[0] is None, f"A different password must be refused: {out}")
    f.need(stored(first, first_password) == 1, "A refused login changed the stored credential")
    out = login(first_name, first_password)
    f.need(out[-1] == 0 and out[0] == first, f"The registered password must keep working: {out}")
    f.need(rows_of(first) == 1, "A repeated login created a second row")

    out = login(second_name, "")
    f.need(out[-1] == 1 and rows_of(second) == 0, f"An empty password must neither log in nor register: {out}")
    out = login("no-such-account-627", first_password)
    f.need(out[-1] == 1, "An unknown account must be refused")
    out = login(third_name, other_password)
    f.need(out[-1] == 0 and out[0] == third and stored(third, other_password) == 1,
           "Each account registers its own first password")

    for name in ("testuser", "testuserkr"):
        out = login(name, "not-the-password-627")
        f.need(out[-1] == 1 and out[0] is None, f"{name} accepted a wrong password: {out}")
    f.need(snapshot() == before, "The test accounts' credential rows changed")
    return {"first_use_registers": True, "stored_form": "SHA2_256(KrSalt + UTF-16LE(password))",
            "wrong_password_refused": True, "empty_password_refused": True, "unknown_account_refused": True,
            "test_accounts_rows_unchanged": True, "test_accounts_wrong_password_refused": True,
            "test_accounts_right_password": "untested here (password unknown); check with arm-login627.py",
            "server_login_could_write_credentials": True, "client_check": "untested"}


def main(argv=None):
    return base.main(SQL, EXPECTED_PRIOR, {"GlobalAccount": verify}, "credential627b.json", order=["GlobalAccount"], argv=argv)


if __name__ == "__main__":
    sys.exit(main())
