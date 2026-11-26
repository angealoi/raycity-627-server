"""Install warehouse-password627.sql: RC627_WarehousePassword (new table, GameDB00) + SetWarehousePassword + GetCharacterInfo.

Default is a dry run; installing needs --apply --servers-stopped (shared helpers: install-recovery-contract-fixes627b.py).
The fixtures use a racer that is not a test racer and are rolled back.
"""

from importlib import import_module
from pathlib import Path
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "warehouse-password627.sql"

TABLE = """
IF OBJECT_ID(N'dbo.RC627_WarehousePassword', N'U') IS NULL
    CREATE TABLE dbo.RC627_WarehousePassword (
        CharacterID int NOT NULL CONSTRAINT PK_RC627_WarehousePassword PRIMARY KEY,
        WarehousePassword nvarchar(40) NOT NULL,
        UpdatedAt datetime NOT NULL CONSTRAINT DF_RC627_WarehousePassword_UpdatedAt DEFAULT (GETDATE())
    )
"""


def verify(cursor):
    f = base.Fixture(cursor)
    who = f.one("SELECT TOP(1) CharacterID FROM dbo.RC_CharacterInfo WHERE CharacterID NOT IN (?,?) ORDER BY CharacterID",
                *base.TEST_RACERS)
    f.need(who is not None, "A racer that is not a test racer is needed")

    def stored():
        info = f.call("GetCharacterInfo", [who] + [None] * 41)
        return info[1][4]            # @WarehousePassword is argument 7, the 5th OUTPUT

    f.need(stored() == "", "A racer without a row must read an empty password")
    code, _, sets = f.call("SetWarehousePassword", [who, "pw!한글12"])
    f.need(code == 0 and sets == [], f"SetWarehousePassword returned {code} / {sets}")
    f.need(stored() == "pw!한글12", "GetCharacterInfo did not read the stored password")
    f.call("SetWarehousePassword", [who, "second"])
    f.need(stored() == "second" and f.one("SELECT COUNT(*) FROM dbo.RC627_WarehousePassword WHERE CharacterID=?", who) == 1,
           "A second Set did not replace the row")
    f.call("SetWarehousePassword", [who, "x" * 60])
    f.need(stored() == "x" * 40, "A long password was not cut to 40")
    f.call("SetWarehousePassword", [who, ""])
    f.need(stored() == "" and f.one("SELECT COUNT(*) FROM dbo.RC627_WarehousePassword WHERE CharacterID=?", who) == 0,
           "An empty password did not remove the row")
    f.need(f.call("SetWarehousePassword", [-1, "nobody"])[0] == 1, "A missing racer must return 1")
    return {"set_get_roundtrip": True, "empty_removes": True, "cut_at_40": True, "missing_racer_return": 1}


def main(argv=None):
    if argv is None:
        argv = sys.argv[1:]
    if "--apply" in argv and "--servers-stopped" in argv:
        connection = base.connect("GameDB00")
        connection.cursor().execute(TABLE)
        connection.commit()
        connection.close()
    return base.main(SQL, {}, {"GameDB00": verify}, "warehouse-password.json", order=["GameDB00"], argv=argv)


if __name__ == "__main__":
    sys.exit(main())
