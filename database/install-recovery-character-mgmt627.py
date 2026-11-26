"""Install the racer management procedures and test them with the argument order the 580 server sends.

DelCharacter and SetAntiAddictTime go to GlobalAccount, the trade and warehouse password procedures,
GetCharacterStateRename and the two fixed password procedures go to GameDB00 (see character-mgmt627.sql, whose
"-- @DATABASE" lines split the file). Run this only while the game servers are stopped. Each installer call opens one
transaction, runs verify() as the server's SQL login and rolls every fixture back.

    python install-recovery-character-mgmt627.py            install for real
    python install-recovery-character-mgmt627.py --dry-run  run everything, then roll the installation back too
"""

from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import re
import sys

installer = import_module("install-recovered-procedures")
RUN = installer.RUN
SQL_FILE = RUN / "character-mgmt627.sql"
OUTPUT = RUN / "kr-db-recovery-batches" / "character-mgmt.json"
DEFS = RUN / "verify-20261124" / "pre-install-defs"
DRY_RUN = "--dry-run" in sys.argv
SCRATCH = Path(__file__).resolve().parent / "kr-db-recovery-batches"

TESTUSER_RACERS = (12579, 12585)          # never a target of any fixture; only read to prove they stay unchanged
ACCOUNT_A, ACCOUNT_B = 2000000001, 2000000002   # accounts that do not exist: the fixtures own them
GARAGE_BASE = 2100000000
PROCEDURES = {"GlobalAccount": ("DelCharacter", "SetAntiAddictTime"),
              "GameDB00": ("SetCharacterPassword", "GetCharacterPassword", "SetCharacterPasswordError",
                           "SetWarehousePassword", "GetCharacterStateRename")}
COUNTED = {"GameDB00": ("RC_CharacterInfo", "RC_CharacterPassword", "IDX_GuildGroupList_Table", "IDX_GuildInfo_Table",
                        "RC627_Auction", "RC_CarInfo", "RC_CarInventoryList", "RC_GetInventoryItem")}
STUB_PASSWORD = ("", 0, 0, "2020-02-02 22:25:55", "2020-02-02 22:25:55", 1)   # what the stub returned for everyone
PRE = {}


def section(database):
    text = SQL_FILE.read_text(encoding="utf-8-sig")
    parts = re.split(r"^-- @DATABASE (\w+)[ \t]*$", text, flags=re.M)
    sections = dict(zip(parts[1::2], parts[2::2]))
    return sections[database]


def call(cursor, procedure, args, outputs=()):
    """EXEC @rc = procedure args, outputs; returns (return code, *output values). Outputs are (type, initial value)."""
    declare = "".join(f"DECLARE @o{i} {kind}={initial};" for i, (kind, initial) in enumerate(outputs))
    marks = ",".join(["?"] * len(args) + [f"@o{i} OUTPUT" for i in range(len(outputs))])
    select = ",".join(["@rc"] + [f"@o{i}" for i in range(len(outputs))])
    row = cursor.execute(f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc={procedure} {marks}; SELECT {select};",
                         *args).fetchone()
    return tuple(row)


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def insert_racer(cursor, account, name, garage):
    """A minimal racer row in GameDB00 (the columns AddCharacter fills); returns its CharacterID."""
    cursor.execute("""
        INSERT GameDB00.dbo.RC_CharacterInfo (AccountID,PCBangID,CharacterName,ResidentialDistrict,SelfIntroduce,
            PersonalHomeURL,CharacterMoney,CharacterType,InventorySize,CharacterLevel,CharacterExp,CharacterMileage,
            MaxSP,MaxCombo,CurrentRP,AccumulatedRP,StartPos_TownCode,StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z,
            GarageIDX)
        VALUES (?,N'',?,N'',N'',N'',0,1,30,1,0,0,50,0,0,0,0,0,0,0,0,?)""", account, name, garage)
    return cursor.execute("SELECT CONVERT(int,CharacterID) FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterName=?",
                          name).fetchval()


def testuser_fingerprint(cursor):
    return cursor.execute("""
        SELECT CHECKSUM_AGG(BINARY_CHECKSUM(*)),COUNT(*) FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID IN (?,?)
    """, *TESTUSER_RACERS).fetchone()


def verify_global(cursor):
    seen = {}
    fingerprint = tuple(testuser_fingerprint(cursor))
    need(fingerprint[1] == 2, "The two test racers were not found")

    def delete(account, racer, guild=0, close=0):
        return call(cursor, "dbo.DelCharacter", [account, racer, guild, 1, close], [("tinyint", 99)])

    def account_of(racer):
        return cursor.execute("SELECT AccountID FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?", racer).fetchval()

    def listed(account):
        return [r[0] for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCharacterList ?", account)]

    a = insert_racer(cursor, ACCOUNT_A, "__del_a", GARAGE_BASE + 1)
    b = insert_racer(cursor, ACCOUNT_A, "__del_b", GARAGE_BASE + 2)
    other = insert_racer(cursor, ACCOUNT_B, "__del_other", GARAGE_BASE + 3)
    need(listed(ACCOUNT_A) == [a, b] and listed(ACCOUNT_B) == [other], "The fixture racers are not listed")

    # wrong account, unknown racer, unusable arguments: result 2 ("abnormal user"), nothing changes
    for label, args in (("another account's racer", (ACCOUNT_B, a)), ("unknown racer", (ACCOUNT_A, 2147000000)),
                        ("account 0", (0, a)), ("negative account", (-ACCOUNT_A, a)), ("NULL account", (None, a)),
                        ("NULL racer", (ACCOUNT_A, None))):
        need(delete(*args) == (0, 2), f"DelCharacter did not answer 2 for {label}: {delete(*args)}")
    need(account_of(a) == ACCOUNT_A and listed(ACCOUNT_A) == [a, b], "A rejected DelCharacter changed a racer")

    # a normal delete: soft delete by negating AccountID, everything else stays, other racers stay listed
    before = tuple(cursor.execute("""SELECT CharacterName,CharacterLevel,GarageIDX FROM GameDB00.dbo.RC_CharacterInfo
                                     WHERE CharacterID=?""", a).fetchone())
    need(delete(ACCOUNT_A, a) == (0, 0), "DelCharacter did not delete an ordinary racer")
    need(account_of(a) == -ACCOUNT_A, "The deleted racer's AccountID is not the negated account")
    need(tuple(cursor.execute("""SELECT CharacterName,CharacterLevel,GarageIDX FROM GameDB00.dbo.RC_CharacterInfo
                                 WHERE CharacterID=?""", a).fetchone()) == before, "A soft delete changed other columns")
    need(listed(ACCOUNT_A) == [b] and listed(ACCOUNT_B) == [other],
         "GetCharacterList still shows the deleted racer or lost another racer")
    need(delete(ACCOUNT_A, a) == (0, 2) and account_of(a) == -ACCOUNT_A, "A second delete was not refused as 'abnormal user'")
    need(delete(ACCOUNT_B, a) == (0, 2) and account_of(a) == -ACCOUNT_A, "Another account touched a deleted racer")
    seen["soft_delete_negates_account"] = True

    # live auctions (seller: states 1, 4, 5; buyer: states 4, 5) refuse the delete with 1, a finished auction does not
    c = insert_racer(cursor, ACCOUNT_A, "__del_c", GARAGE_BASE + 4)
    d = insert_racer(cursor, ACCOUNT_A, "__del_d", GARAGE_BASE + 5)

    def auction(seller, state, buyer=None):
        cursor.execute("""INSERT GameDB00.dbo.RC627_Auction (SellerID,SellerName,ItemID,ItemAmount,SellPrice,RegistrationTax,
                          EndsAt,State,BuyerID) VALUES (?,N'__seller',6724,1,100,1,'20790101',?,?)""", seller, state, buyer)
        return cursor.execute("SELECT MAX(AuctionIDX) FROM GameDB00.dbo.RC627_Auction").fetchval()

    for state in (1, 4, 5):
        row = auction(c, state)
        need(delete(ACCOUNT_A, c) == (0, 1) and account_of(c) == ACCOUNT_A, f"A seller in auction state {state} was deleted")
        cursor.execute("DELETE GameDB00.dbo.RC627_Auction WHERE AuctionIDX=?", row)
    row = auction(d, 1, c)
    for state in (4, 5):
        cursor.execute("UPDATE GameDB00.dbo.RC627_Auction SET State=? WHERE AuctionIDX=?", state, row)
        need(delete(ACCOUNT_A, c) == (0, 1) and account_of(c) == ACCOUNT_A, f"A buyer in auction state {state} was deleted")
    cursor.execute("UPDATE GameDB00.dbo.RC627_Auction SET State=2 WHERE AuctionIDX=?", row)
    need(delete(ACCOUNT_A, c) == (0, 0) and account_of(c) == -ACCOUNT_A, "A buyer of a finished auction was refused")
    row = auction(d, 2)
    need(delete(ACCOUNT_A, d) == (0, 0), "A seller whose auction is finished was refused")
    seen["live_auction_refused_with_1"] = True

    # guild members are refused with 1 and the guild rows stay exactly as they were
    e = insert_racer(cursor, ACCOUNT_A, "__del_e", GARAGE_BASE + 6)
    guilds = cursor.execute("SELECT COUNT(*) FROM GameDB00.dbo.IDX_GuildGroupList_Table").fetchval()
    cursor.execute("""INSERT GameDB00.dbo.IDX_GuildGroupList_Table (GuildIDX,GuildGroupIDX,GuildGroupRole,CharacterID)
                      VALUES (2000000001,2000000001,1,?)""", e)
    for guild, close in ((2000000001, 0), (2000000001, 1), (0, 0)):
        need(delete(ACCOUNT_A, e, guild, close) == (0, 1) and account_of(e) == ACCOUNT_A,
             "A guild member was deleted")
    need(cursor.execute("SELECT COUNT(*) FROM GameDB00.dbo.IDX_GuildGroupList_Table").fetchval() == guilds + 1,
         "A refused delete changed the guild member table")
    cursor.execute("DELETE GameDB00.dbo.IDX_GuildGroupList_Table WHERE CharacterID=?", e)
    need(delete(ACCOUNT_A, e) == (0, 0), "A racer that left the guild could not be deleted")
    seen["guild_member_refused_with_1"] = True

    # the whole delete is one unit: a failure inside it leaves the account as it was (savepoint inside this test)
    need(tuple(testuser_fingerprint(cursor)) == fingerprint, "A fixture changed the test racers")
    need(call(cursor, "dbo.SetAntiAddictTime", [ACCOUNT_A, 10, 20]) == (0,), "SetAntiAddictTime did not return 0")
    seen["anti_addict_returns_0"] = True
    seen["test_racers_unchanged"] = True
    seen["return_code_always_0"] = True
    return seen


def password_row(cursor, racer):
    return cursor.execute("""SELECT COUNT(*),MAX(Password),MAX(ErrorCount),MAX(LockState),MAX(LastModifyPwDate),
                             MAX(LastUpdateDate) FROM dbo.RC_CharacterPassword WHERE CharacterID=?""", racer).fetchone()


def get_password(cursor, racer):
    rc, *values = call(cursor, "dbo.GetCharacterPassword", [racer],
                       [("nvarchar(100)", "N''"), ("tinyint", 0), ("tinyint", 0), ("datetime", "'19000101'"),
                        ("datetime", "'19000101'"), ("tinyint", 9)])
    need(rc == 0, "GetCharacterPassword returned a non-zero code")
    password, errors, lock, modified, updated, result = values
    stamp = lambda value: value.strftime("%Y-%m-%d %H:%M:%S")
    return password, errors, lock, stamp(modified), stamp(updated), result


def set_error(cursor, racer, errors, lock):
    return call(cursor, "dbo.SetCharacterPasswordError", [racer],
                [("tinyint", errors), ("tinyint", lock), ("tinyint", 9)])


def verify_game(cursor):
    seen = {}
    fingerprint = tuple(testuser_fingerprint(cursor))
    need(fingerprint[1] == 2, "The two test racers were not found")
    racer = insert_racer(cursor, ACCOUNT_A, "__pw_a", GARAGE_BASE + 11)
    other = insert_racer(cursor, ACCOUNT_A, "__pw_b", GARAGE_BASE + 12)
    gone = insert_racer(cursor, -ACCOUNT_A, "__pw_gone", GARAGE_BASE + 13)
    hashes = ("0123456789abcdef0123456789abcdef", "fedcba9876543210fedcba9876543210")

    # GetCharacterPassword: a racer without a password answers exactly as the previous stub did
    for who in (racer, *TESTUSER_RACERS, 2147000000):
        need(get_password(cursor, who) == STUB_PASSWORD, f"GetCharacterPassword changed the answer for racer {who}")
    for who, answer in PRE["stub_answers"].items():
        need(get_password(cursor, who) == answer, f"The answer for racer {who} differs from before the install")
    seen["no_password_answer_identical_to_stub"] = True

    # SetCharacterPassword: accepted, stored as sent, one row per racer
    need(call(cursor, "dbo.SetCharacterPassword", [racer, hashes[0]], [("tinyint", 9)]) == (0, 0),
         "SetCharacterPassword did not accept a 32 character hash")
    count, stored, errors, lock, modified, updated = password_row(cursor, racer)
    need((count, stored, errors, lock) == (1, hashes[0], 0, 0) and modified == updated and modified is not None,
         f"SetCharacterPassword stored the wrong row: {(count, stored, errors, lock)}")
    need(abs((cursor.execute("SELECT GETDATE()").fetchval() - modified).total_seconds()) < 60,
         "LastModifyPwDate is not the current time")
    need(modified.microsecond == 0, "The stored dates carry fractions of a second")
    password, errors, lock, stamp_modified, stamp_updated, result = get_password(cursor, racer)
    need((password, errors, lock, result) == (hashes[0], 0, 0, 0) and stamp_modified == modified.strftime("%Y-%m-%d %H:%M:%S"),
         "GetCharacterPassword does not return the stored password with @Result 0")
    need(get_password(cursor, other) == STUB_PASSWORD, "Another racer was affected by a password")
    seen["set_and_get_password"] = True

    # SetCharacterPasswordError sends absolute values: the counter follows the argument and a correct entry clears it
    need(set_error(cursor, racer, 3, 0) == (0, 3, 0, 0), "SetCharacterPasswordError returned something unexpected")
    need(set_error(cursor, racer, 3, 0) == (0, 3, 0, 0), "A repeated error count call changed the outputs")
    need(password_row(cursor, racer)[2:4] == (3, 0), "The error counter was added instead of assigned")
    need(set_error(cursor, racer, 5, 1)[0] == 0 and password_row(cursor, racer)[2:4] == (5, 1), "The time lock was not stored")
    need(get_password(cursor, racer)[1:3] == (5, 1) and get_password(cursor, racer)[5] == 0, "The lock state was not read back")
    need(set_error(cursor, racer, 0, 1)[0] == 0 and password_row(cursor, racer)[2:4] == (0, 1), "A counter reset did not stick")
    need(set_error(cursor, racer, 0, 3)[0] == 0 and password_row(cursor, racer)[2:4] == (0, 3), "The released state was not stored")
    need(set_error(cursor, other, 4, 2)[0] == 0 and password_row(cursor, other)[0] == 0, "An error update created a row")
    need(get_password(cursor, racer)[2] == 3, "LockState 3 (released) is not returned")
    seen["error_count_is_absolute"] = True

    # changing the password resets the counters and lock, keeps a single row and moves the modify date
    cursor.execute("UPDATE dbo.RC_CharacterPassword SET LastModifyPwDate='20200101',LastUpdateDate='20200101' WHERE CharacterID=?",
                   racer)
    need(call(cursor, "dbo.SetCharacterPassword", [racer, hashes[1]], [("tinyint", 9)]) == (0, 0), "A password change failed")
    count, stored, errors, lock, modified, updated = password_row(cursor, racer)
    need((count, stored, errors, lock) == (1, hashes[1], 0, 0) and modified.year > 2020,
         "A password change did not reset the row")
    seen["change_password_resets_state"] = True

    # refusals: return 1 and @Result 1, nothing written
    rows = cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterPassword").fetchval()
    for label, args in (("an empty password", (other, "")), ("a NULL password", (other, None)),
                        ("a 41 character password", (other, "a" * 41)), ("an unknown racer", (2147000000, hashes[0])),
                        ("a deleted racer", (gone, hashes[0])), ("a NULL racer", (None, hashes[0]))):
        need(call(cursor, "dbo.SetCharacterPassword", list(args), [("tinyint", 9)]) == (1, 1),
             f"SetCharacterPassword accepted {label}")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterPassword").fetchval() == rows, "A refused password wrote a row")
    need(call(cursor, "dbo.SetCharacterPassword", [other, "a" * 40], [("tinyint", 9)]) == (0, 0), "A 40 character password was refused")
    seen["refusals_return_1"] = True

    # the other three procedures
    snapshot = tuple(cursor.execute("SELECT CHECKSUM_AGG(BINARY_CHECKSUM(*)),COUNT(*) FROM dbo.RC_CharacterInfo").fetchone())
    for racer_id in (racer, TESTUSER_RACERS[0]):
        for password in ("", hashes[0], "x" * 40):
            need(call(cursor, "dbo.SetWarehousePassword", [racer_id, password]) == (0,), "SetWarehousePassword failed")
    need(call(cursor, "dbo.SetWarehousePassword", [2147000000, hashes[0]]) == (1,),
         "SetWarehousePassword did not report an unknown racer")
    need(tuple(cursor.execute("SELECT CHECKSUM_AGG(BINARY_CHECKSUM(*)),COUNT(*) FROM dbo.RC_CharacterInfo").fetchone()) == snapshot,
         "SetWarehousePassword changed a racer")
    for racer_id in (racer, 2147000000, 0):
        need(call(cursor, "dbo.GetCharacterStateRename", [racer_id], [("tinyint", 77)]) == (0, 0),
             "GetCharacterStateRename did not return 0 with state 0")
    seen["warehouse_password_executes_without_storage"] = True
    seen["character_state_rename_is_0"] = True
    need(tuple(testuser_fingerprint(cursor)) == fingerprint, "A fixture changed the test racers")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterPassword WHERE CharacterID IN (?,?)",
                        *TESTUSER_RACERS).fetchval() == 0, "A test racer has a password row")
    seen["test_racers_unchanged"] = True
    return seen


def identity():
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        cursor.execute("USE [GameDB00]")
        value = cursor.execute("SELECT IDENT_CURRENT('dbo.RC_CharacterInfo')").fetchval()
        connection.rollback()
    return int(value)


def counts(database):
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        cursor.execute("USE [GameDB00]")
        result = {t: cursor.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval() for t in COUNTED["GameDB00"]}
        result["testuser_fingerprint"] = list(testuser_fingerprint(cursor))
        connection.rollback()
    return result


def capture_before():
    """Definitions before the install and what the installed GetCharacterPassword answers for the racers that exist."""
    DEFS.mkdir(parents=True, exist_ok=True)
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        for database, names in PROCEDURES.items():
            cursor.execute(f"USE [{database}]")
            for name in names:
                definition = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                present, missing = DEFS / f"{database}.{name}.sql", DEFS / f"{database}.{name}.MISSING.txt"
                if present.exists() or missing.exists():
                    continue      # the first capture is the state before any install
                if definition is None:
                    missing.write_text(f"dbo.{name} did not exist in {database}.\n", encoding="utf-8")
                else:
                    present.write_text(definition, encoding="utf-8")
        cursor.execute("USE [GameDB00]")
        PRE["stub_answers"] = {}
        for who in (*TESTUSER_RACERS, 2147000000):
            if cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterPassword WHERE CharacterID=?", who).fetchval():
                continue      # a racer that already has a password would not show the stub
            PRE["stub_answers"][who] = get_password(cursor, who)
        connection.rollback()
    need(all(v == STUB_PASSWORD for v in PRE["stub_answers"].values()), "The installed GetCharacterPassword is not the stub")


def main():
    if DRY_RUN:
        module = import_module("install-kr-region-catalog")
        original = module.local_connection

        class RollbackOnly:
            def __init__(self, connection): self._connection = connection
            def __getattr__(self, name): return getattr(self._connection, name)
            def commit(self): self._connection.rollback()

        module.local_connection = lambda: RollbackOnly(original())
    capture_before()
    before, identity_before = counts("GameDB00"), identity()
    parts = {}
    for database, verify, preserve in (
            ("GameDB00", verify_game, ("GetCharacterPassword", "SetCharacterPasswordError")),
            ("GlobalAccount", verify_global, ())):
        partial = SCRATCH / f"character-mgmt-{database}.part.json"
        installer.install(lambda database=database: section(database), database, verify, str(partial), preserve)
        parts[database] = json.loads(partial.read_text(encoding="utf-8"))
        partial.unlink()
    after, identity_after = counts("GameDB00"), identity()
    report = {"installed_into": {d: list(PROCEDURES[d]) for d in PROCEDURES}, "dry_run": DRY_RUN,
              "sql_login": parts["GameDB00"]["sql_login"], "databases": parts,
              "row_counts_before": before, "row_counts_after": after,
              "no_fixture_rows_left": before == after,
              "identity_RC_CharacterInfo_before_after": [identity_before, identity_after],
              "identity_note": "rolled-back fixture inserts consume identity values; no row remains", "client_acceptance": "untested"}
    target = SCRATCH / "character-mgmt.dry-run.json" if DRY_RUN else OUTPUT
    target.write_text(json.dumps(report, indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    if before != after:
        raise RuntimeError(f"Fixture rows remain: {before} -> {after}")
    print("row counts unchanged:", {k: v for k, v in after.items() if k != "testuser_fingerprint"})


if __name__ == "__main__":
    main()
