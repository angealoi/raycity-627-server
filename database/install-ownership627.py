"""Install dbo.RAY_RowOwner: the owner lookup rc627gs.dll (0.13.0-round10, area "rowowner") asks before it lets six
row-index requests reach their 580 handlers (PqSetMailState, PqGetAttachItem, PqSetGiftState, PqDelShortcut,
PqDeleteBingoCard, PqSetCarName). Spec: specs-20261125\\native-round10-fixes.md.

One new procedure, read only: no table, column or row is created or changed, no existing procedure is altered.

    RAY_RowOwner(@Kind tinyint, @RowIDX int, @Owner int OUTPUT)   RETURN 0; @Owner = 0 when there is no such row
        @Kind 1  RC627_Mail.MailIDX                      -> CharacterID (the recipient; GetMailList lists by it)
              2  RC627_StockGift.GiftIDX                 -> CharacterID (GetGift lists by it)
              3  RC_Shortcut.Id                          -> CharacterId (GetShortcut lists by it)
              4  RC627_PlayerBingoCard.BingoCardIDX      -> CharacterID (else BingoCardList, what GetBingoCardList reads)
              5  RC_GetInventoryItem.InventoryItemIDX    -> CharacterID (PqSetCarName; the DLL only logs this one)

Until it is installed the DLL's lookup fails and every one of those requests runs as in the 580 server (the DLL logs
"not checked"), so installing is what switches the protection on. Nothing else depends on it.

Usage:
    python install-ownership627.py                              report only: is it installed, does it match (SELECTs only)
    python install-ownership627.py --apply --servers-stopped    create or alter, verify against the tables, commit
Do not apply while the game servers run (LocalDB is shared; CLAUDE.md). The existing definition, if any, is saved to
verify-20261125\\pre-install-ownership\\<timestamp>\\RAY_RowOwner.sql first.
Interpreter: one with pyodbc (TOOLS\\raycity-stack\\python-env or TOOLS\\frida-env).
"""
import datetime
import pathlib
import re
import subprocess
import sys

import pyodbc

HERE = pathlib.Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
DATABASE = "GameDB00"
NAME = "RAY_RowOwner"

# The parameters in the order the DLL binds them after the return value (native627\src\gs\h_rowowner.cpp lookup_owner).
PARAMS = [("@Kind", "tinyint", False), ("@RowIDX", "int", False), ("@Owner", "int", True)]

BODY = """PROCEDURE dbo.RAY_RowOwner
    @Kind tinyint,
    @RowIDX int,
    @Owner int OUTPUT
AS
BEGIN
    -- rc627gs.dll area "rowowner": who owns the row a request names by its index. Read only.
    -- @Owner = 0: no such row (or an unknown @Kind). The DLL lets such a request through to the 580 handler.
    SET NOCOUNT ON;
    DECLARE @O int = NULL;
    IF @Kind = 1
        SELECT TOP (1) @O = CharacterID FROM dbo.RC627_Mail WHERE MailIDX = @RowIDX;
    ELSE IF @Kind = 2
        SELECT TOP (1) @O = CharacterID FROM dbo.RC627_StockGift WHERE GiftIDX = @RowIDX;
    ELSE IF @Kind = 3
        SELECT TOP (1) @O = CharacterId FROM dbo.RC_Shortcut WHERE Id = @RowIDX;
    ELSE IF @Kind = 4
    BEGIN
        SELECT TOP (1) @O = CharacterID FROM dbo.RC627_PlayerBingoCard WHERE BingoCardIDX = @RowIDX;
        IF @O IS NULL
            SELECT TOP (1) @O = CharacterID FROM dbo.BingoCardList WHERE BingoCardIDX = @RowIDX;
    END
    ELSE IF @Kind = 5
        SELECT TOP (1) @O = CONVERT(int, CharacterID) FROM dbo.RC_GetInventoryItem
        WHERE InventoryItemIDX = @RowIDX AND CharacterID BETWEEN -2147483648 AND 2147483647;
    SET @Owner = ISNULL(@O, 0);
    RETURN 0;
END;"""

# kind -> (SELECT of (row index, owner) the procedure must agree with, taken from the tables themselves)
SAMPLES = {
    1: "SELECT TOP (200) MailIDX, CharacterID FROM dbo.RC627_Mail ORDER BY MailIDX DESC",
    2: "SELECT TOP (200) GiftIDX, CharacterID FROM dbo.RC627_StockGift ORDER BY GiftIDX DESC",
    3: "SELECT TOP (200) Id, CharacterId FROM dbo.RC_Shortcut ORDER BY Id DESC",
    4: "SELECT TOP (200) BingoCardIDX, CharacterID FROM dbo.RC627_PlayerBingoCard ORDER BY BingoCardIDX DESC",
    5: "SELECT TOP (200) CONVERT(int, InventoryItemIDX), CONVERT(int, MIN(CharacterID)) FROM dbo.RC_GetInventoryItem "
       "WHERE InventoryItemIDX BETWEEN 1 AND 2147483647 GROUP BY InventoryItemIDX HAVING COUNT(DISTINCT CharacterID) = 1 "
       "ORDER BY InventoryItemIDX DESC",
}
# the columns the body reads: (table, column)
COLUMNS = [("RC627_Mail", "MailIDX"), ("RC627_Mail", "CharacterID"), ("RC627_StockGift", "GiftIDX"),
           ("RC627_StockGift", "CharacterID"), ("RC_Shortcut", "Id"), ("RC_Shortcut", "CharacterId"),
           ("RC627_PlayerBingoCard", "BingoCardIDX"), ("RC627_PlayerBingoCard", "CharacterID"),
           ("BingoCardList", "BingoCardIDX"), ("BingoCardList", "CharacterID"),
           ("RC_GetInventoryItem", "InventoryItemIDX"), ("RC_GetInventoryItem", "CharacterID")]


def connect():
    subprocess.run(["sqllocaldb", "start", INSTANCE], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", INSTANCE], capture_output=True, text=True, errors="replace").stdout
    pipe = re.search(r"np:\S+", info).group(0)
    return pyodbc.connect("DRIVER={SQL Server};SERVER=%s;DATABASE=%s;Trusted_Connection=yes" % (pipe, DATABASE),
                          autocommit=False)


def squeeze(text):
    return re.sub(r"\s+", "", text or "").lower()


def live_definition(cur):
    row = cur.execute("SELECT m.definition FROM sys.sql_modules m JOIN sys.objects o ON o.object_id = m.object_id "
                      "WHERE o.name = ? AND o.type = 'P' AND SCHEMA_NAME(o.schema_id) = 'dbo'", NAME).fetchone()
    return row[0] if row else None


def live_params(cur):
    rows = cur.execute("SELECT p.name, t.name, p.is_output FROM sys.parameters p JOIN sys.types t ON t.user_type_id = "
                       "p.user_type_id WHERE p.object_id = OBJECT_ID('dbo.' + ?) ORDER BY p.parameter_id", NAME).fetchall()
    return [(r[0], r[1], bool(r[2])) for r in rows]


def missing_columns(cur):
    missing = []
    for table, column in COLUMNS:
        if cur.execute("SELECT COUNT(*) FROM sys.columns WHERE object_id = OBJECT_ID('dbo.' + ?) AND name = ?",
                       table, column).fetchval() != 1:
            missing.append("%s.%s" % (table, column))
    return missing


def owner_of(cur, kind, index):
    cur.execute("DECLARE @o int, @r int; EXEC @r = dbo.RAY_RowOwner ?, ?, @o OUTPUT; SELECT @r, @o", kind, index)
    ret, owner = cur.fetchone()
    return ret, owner


def verify(cur):
    """The procedure against the tables (reads only)."""
    report = {}
    for kind, sample in SAMPLES.items():
        rows = cur.execute(sample).fetchall()
        for index, owner in rows:
            got = owner_of(cur, kind, index)
            if got != (0, owner if owner is not None else 0):
                raise RuntimeError("kind %d row %s: procedure says %r, the table says owner %r" % (kind, index, got, owner))
        report[kind] = len(rows)
        if owner_of(cur, kind, 2147483647) != (0, 0):
            raise RuntimeError("kind %d: a row index that does not exist must give owner 0" % kind)
    for kind in (0, 6, 255):
        if owner_of(cur, kind, 1) != (0, 0):
            raise RuntimeError("unknown kind %d must give owner 0" % kind)
    return report


def main():
    apply = "--apply" in sys.argv
    if apply and "--servers-stopped" not in sys.argv:
        sys.exit("--apply needs --servers-stopped (LocalDB is shared with the game servers)")
    connection = connect()
    cur = connection.cursor()
    missing = missing_columns(cur)
    if missing:
        sys.exit("the tables the procedure reads are not as expected, missing: %s" % ", ".join(missing))
    live = live_definition(cur)
    same = live is not None and squeeze(re.sub(r"^\s*CREATE\s+(OR\s+ALTER\s+)?", "", live, flags=re.I)) == squeeze(BODY)
    print("%s in %s: %s" % (NAME, DATABASE, "not installed" if live is None else "installed, same text" if same
                            else "installed, DIFFERENT text"))
    login = cur.execute("SELECT COUNT(*) FROM sys.database_role_members m JOIN sys.database_principals u ON "
                        "u.principal_id = m.member_principal_id JOIN sys.database_principals r ON r.principal_id = "
                        "m.role_principal_id WHERE u.name = 'RC627GameLocal' AND r.name = 'db_owner'").fetchval()
    print("server login RC627GameLocal is db_owner of %s: %s" % (DATABASE, "yes" if login else
                                                                "NO (it needs EXECUTE on the procedure)"))
    if not apply:
        if live is not None:
            if live_params(cur) != PARAMS:
                print("WARNING: installed parameters %r differ from the DLL's %r" % (live_params(cur), PARAMS))
            print("verified against the tables (rows per kind):", verify(cur))
        print("report only; nothing written. Install: --apply --servers-stopped")
        connection.rollback()
        return
    if same:
        print("verified against the tables (rows per kind):", verify(cur))
        print("no change needed")
        connection.rollback()
        return
    if live is not None:
        backup = HERE / "verify-20261125" / "pre-install-ownership" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup.mkdir(parents=True, exist_ok=False)
        (backup / ("%s.sql" % NAME)).write_text(live, encoding="utf-8")
        print("backup:", backup)
    try:
        cur.execute(("ALTER " if live is not None else "CREATE ") + BODY)
        if live_params(cur) != PARAMS:
            raise RuntimeError("parameters %r are not what the DLL binds %r" % (live_params(cur), PARAMS))
        print("verified against the tables (rows per kind):", verify(cur))
        if not login:
            cur.execute("GRANT EXECUTE ON dbo.RAY_RowOwner TO RC627GameLocal")
            print("granted EXECUTE to RC627GameLocal")
        connection.commit()
        print("committed")
    except Exception:
        connection.rollback()
        print("rolled back")
        raise


if __name__ == "__main__":
    main()
