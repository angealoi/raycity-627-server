"""LocalDB storage for the recovered 627 help-key event."""

import importlib.util
import json
from contextlib import closing
from pathlib import Path
import re
import uuid


RUN = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("restore_590", RUN / "restore-590.py")
restore = importlib.util.module_from_spec(spec)
spec.loader.exec_module(restore)


class PlayEventStore:
    def __init__(self, korean_account):
        folders = ["auth-e2e-primary"]
        if korean_account:
            folders.append("auth-e2e-kr")
        self.accounts = sorted({
            json.loads((RUN / folder / "account-verification.json").read_bytes())["account_id"]
            for folder in folders
        })
        self.visit_prefix = str(uuid.uuid4())[:24]
        self.pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
        if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-F]+\\tsql\\query", self.pipe, re.IGNORECASE):
            raise ValueError("Expected the isolated LocalDB named pipe")

    def connect(self):
        connection = restore.pyodbc.connect(
            f"DRIVER={{SQL Server}};SERVER={self.pipe};DATABASE=GameDB00;Trusted_Connection=Yes;",
            timeout=3, autocommit=True,
        )
        connection.timeout = 4
        return connection

    def install(self):
        sql_path = RUN / "play-event627.sql"
        batches = re.split(r"^GO\s*$", sql_path.read_text(encoding="ascii"), flags=re.MULTILINE)
        with closing(self.connect()) as connection:
            sql = connection.cursor()
            if tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone()) != ("GameDB00", 1):
                raise RuntimeError("Expected the restored local game database")
            for batch in batches:
                sql.execute(batch)

    @staticmethod
    def execute(sql, visit, event, account, character):
        return tuple(sql.execute("EXEC dbo.RC627_RecordPlayEvent ?, ?, ?, ?", visit, event, account, character).fetchone())

    @staticmethod
    def count(sql, event, account, character):
        row = sql.execute("""
            SELECT (SELECT COUNT_BIG(*) FROM dbo.RC627_PlayEventVisit
                     WHERE AccountID = C.AccountID AND CharacterID = C.CharacterID AND EventID = ?)
              FROM dbo.RC_CharacterInfo AS C WHERE C.AccountID = ? AND C.CharacterID = ?
        """, event, account, character).fetchone()
        return None if row is None else min(row[0], 0xffffffff)

    def self_check(self):
        with closing(self.connect()) as connection:
            sql = connection.cursor()
            account = self.accounts[0]
            character = sql.execute(
                "SELECT TOP (1) CharacterID FROM dbo.RC_CharacterInfo WHERE AccountID = ? ORDER BY CharacterID", account,
            ).fetchone()[0]
            visit = str(uuid.uuid4())
            sql.execute("BEGIN TRANSACTION")
            try:
                previous = self.count(sql, 1, account, character)
                first = self.execute(sql, visit, 1, account, character)
                repeated = self.execute(sql, visit, 1, account, character)
                foreign = self.execute(sql, visit, 1, 0, character)
                unknown = self.execute(sql, visit, 2, account, character)
                if (first, repeated, foreign, unknown) != ((True, True), (True, False), (False, False), (False, False)):
                    raise RuntimeError("Unexpected play-event persistence results")
                if self.count(sql, 1, account, character) != previous + 1 or self.count(sql, 1, 0, character) is not None:
                    raise RuntimeError("Unexpected play-event history results")
            finally:
                sql.execute("IF @@TRANCOUNT > 0 ROLLBACK TRANSACTION")

    def identity(self, payload):
        visit = str(uuid.UUID(payload["visit_id"]))
        event, account, character = (payload[k] for k in ("event_id", "account_id", "character_id"))
        # Any account is accepted: RC627_RecordPlayEvent records a visit only when the
        # (account, character) pair exists in RC_CharacterInfo. self.accounts is only the self-check fixture.
        if (event != 1 or type(account) is not int or not 0 < account <= 0x7fffffff or
                type(character) is not int or not 0 < character <= 0x7fffffff or
                not visit.startswith(self.visit_prefix)):
            return None
        return visit, event, account, character

    def record(self, payload):
        identity = self.identity(payload)
        if identity is None:
            return False, False
        with closing(self.connect()) as connection:
            return self.execute(connection.cursor(), *identity)

    def history(self, payload):
        identity = self.identity(payload)
        if identity is None:
            return None
        _, event, account, character = identity
        with closing(self.connect()) as connection:
            return self.count(connection.cursor(), event, account, character)
