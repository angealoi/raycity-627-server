"""Supply 627 Korean string data through the local server's normal cache loader."""

import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import sys

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN.parent / "627-original-analysis/tools"))
from decode_resources import decode_wrapper
from export_db_seeds import Reader

spec = importlib.util.spec_from_file_location("test_user", RUN / "provision-testuser.py")
local = importlib.util.module_from_spec(spec)
spec.loader.exec_module(local)

PROCEDURE = """
ALTER PROCEDURE dbo.GetStringBagList
AS
BEGIN
    SET NOCOUNT ON;
    SELECT Code COLLATE Latin1_General_100_BIN2, UnCode COLLATE DATABASE_DEFAULT FROM dbo.RC627_StringBag
    UNION ALL
    SELECT Source.Code COLLATE Latin1_General_100_BIN2, Source.UnCode COLLATE DATABASE_DEFAULT
      FROM dbo.RC_GetStringBagList AS Source
     WHERE NOT EXISTS (
        SELECT 1 FROM dbo.RC627_StringBag AS Korean
         WHERE Korean.Code = Source.Code COLLATE Latin1_General_100_BIN2
     );
END;
"""

DB_MESSAGE_PROCEDURE = """
CREATE OR ALTER PROCEDURE dbo.InitDBMessageTable @MessageCode nvarchar(200), @Message nvarchar(4000)
AS
BEGIN
    SET NOCOUNT ON;
    SET XACT_ABORT ON;
    BEGIN TRANSACTION;
    UPDATE dbo.RC627_DBMessage WITH (UPDLOCK, SERIALIZABLE)
       SET Message = @Message WHERE MessageCode = @MessageCode;
    IF @@ROWCOUNT = 0
        INSERT dbo.RC627_DBMessage (MessageCode, Message) VALUES (@MessageCode, @Message);
    COMMIT TRANSACTION;
END;
"""

SHARD_MESSAGE_PROCEDURE = """
CREATE OR ALTER PROCEDURE dbo.InitDBMessageTable @MessageCode nvarchar(200), @Message nvarchar(4000)
AS
BEGIN
    SET NOCOUNT ON;
    EXEC GlobalAccount.dbo.InitDBMessageTable @MessageCode=@MessageCode, @Message=@Message;
END;
"""


def install_message_seeds(sql, korean):
    sql.execute("USE [GlobalAccount]")
    try:
        sql.execute("""
            IF OBJECT_ID('dbo.RC627_DBMessage', 'U') IS NULL
                CREATE TABLE dbo.RC627_DBMessage (
                    MessageCode nvarchar(200) COLLATE Latin1_General_100_BIN2 PRIMARY KEY,
                    Message nvarchar(4000) NOT NULL
                );
        """)
        previous, = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.InitDBMessageTable'))").fetchone()
        if previous and "dbo.RC627_DBMessage" not in previous:
            raise RuntimeError("Another InitDBMessageTable already exists in the copied DB")
        sql.execute(DB_MESSAGE_PROCEDURE)
        sql.execute("USE [GameDB00]")
        previous, = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.InitDBMessageTable'))").fetchone()
        if previous and "GlobalAccount.dbo.InitDBMessageTable" not in previous:
            raise RuntimeError("Another shard message initializer already exists")
        sql.execute(SHARD_MESSAGE_PROCEDURE)
        code = "DB_Gift_GMName"
        sql.execute("EXEC dbo.InitDBMessageTable @MessageCode=?, @Message=?;", code, korean[code])
        sql.execute("EXEC GlobalAccount.dbo.InitDBMessageTable @MessageCode=?, @Message=?;", code, korean[code])
        rows = sql.execute("SELECT Message FROM GlobalAccount.dbo.RC627_DBMessage WHERE MessageCode=?", code).fetchall()
        if [row[0] for row in rows] != [korean[code]]:
            raise RuntimeError("The native DB message sink did not preserve the Unicode seed")
    finally:
        sql.execute("USE [GameDefinition]")


def main():
    folder = (RUN / sys.argv[1]).resolve()
    if folder.parent != RUN or not folder.is_dir():
        raise ValueError("Expected the run's log directory")
    source = RUN.parent / "627 original clients/RayCity/DataSub/data09.0m"
    raw = source.read_bytes()
    if struct.unpack_from("<I", raw)[0] != len(raw) - 4:
        raise ValueError("Wrong on-disk string bag length")
    plain, _, _ = decode_wrapper(raw, 4)
    reader = Reader(plain)
    if reader.take("I") != (10154,):
        raise ValueError("Unexpected 627 string bag tag")
    rows = [(reader.wide(), reader.wide()) for _ in range(reader.count())]
    reader.check_end()
    korean = dict(rows)
    if not rows or len(rows) != len(korean) or not korean.get("stAlreadyProfileName"):
        raise ValueError("Expected complete 627 Korean keys and translations")
    if any(not key or "\0" in key or len(key.encode("utf-16-le")) > 400 for key in korean):
        raise ValueError("A string bag key is unsuitable for the copied DB contract")

    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    db = local.pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=GameDefinition;Trusted_Connection=Yes;",
                              autocommit=False, timeout=6)
    try:
        sql = db.cursor()
        if tuple(sql.execute("SELECT DB_NAME(),CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GameDefinition", 1):
            raise RuntimeError("Expected the copied local GameDefinition database")
        previous, = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.GetStringBagList'))").fetchone()
        if not previous:
            raise RuntimeError("Missing native GameServer string bag procedure")
        backup = folder / "original-stringbag-procedure.sql"
        if not backup.exists():
            backup.write_text(previous, encoding="utf-8")
        sql.execute("""
            IF OBJECT_ID('dbo.RC627_StringBag', 'U') IS NULL
                CREATE TABLE dbo.RC627_StringBag (
                    Code nvarchar(200) COLLATE Latin1_General_100_BIN2 PRIMARY KEY,
                    UnCode nvarchar(4000) NOT NULL
                );
        """)
        current = dict(sql.execute("SELECT Code,UnCode FROM dbo.RC627_StringBag").fetchall())
        if not current:
            sql.executemany("INSERT dbo.RC627_StringBag (Code,UnCode) VALUES (?,?)", rows)
        elif current != korean:
            raise RuntimeError("The installed Korean data differs from this source")
        legacy = dict(sql.execute("SELECT Code,UnCode FROM dbo.RC_GetStringBagList").fetchall())
        sql.execute(PROCEDURE)
        returned = sql.execute("EXEC dbo.GetStringBagList").fetchall()
        expected = legacy | korean
        if len(returned) != len(expected) or dict(returned) != expected:
            raise RuntimeError("The server procedure did not return the complete Korean overlay")
        install_message_seeds(sql, korean)
        db.commit()
        (folder / "stringbag-contract.json").write_text(json.dumps({
            "source_sha256": hashlib.sha256(raw).hexdigest(), "korean_keys": len(korean),
            "legacy_keys": len(legacy), "new_korean_keys": len(korean.keys() - legacy.keys()),
            "legacy_only_keys_preserved": len(legacy.keys() - korean.keys()), "served_keys": len(returned),
            "stAlreadyProfileName": expected["stAlreadyProfileName"],
            "bootstrap_db_message_keys": sum(k.upper().startswith("DB_") for k in expected),
        }, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    except BaseException:
        db.rollback()
        raise
    finally:
        db.close()


if __name__ == "__main__":
    main()
