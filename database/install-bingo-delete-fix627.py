"""Bingo card delete: make GetBingoCardList hide cards that are no longer active (2026-11-25).

What the GS does (PqDeleteBingoCard, GS 0x00576B00): EXEC SetBingoCardState @BingoCardIDX=<request+0x14>, @BingoCardState=0 (0 = deleted;
SetBingoCardState is also called with 2 = reward taken by PqRewardBingoCard); result byte 0 only when the EXEC succeeded, then the card is
dropped from the session list (0x00574780).  There is no procedure called DeleteBingoCard.
What the DB does (already installed, verified here by a rolled-back test): SetBingoCardState sets RC627_PlayerBingoCard.CardState=0 and deletes
the BingoCardList row.  The card and cell rows STAY in RC627_PlayerBingoCard / RC627_PlayerBingoCell with CardState 0 - that is the
"row stays" seen in the live run; it is the delete (every other procedure - GetBingoCellList, SetStampBingoCell, SetBingoReward_Item -
only works on CardState=1).  ARBITRARY: rows are kept as history (soft delete) instead of being removed.
The only gap fixed here: GetBingoCardList read BingoCardList alone, so a leftover list row of a state 0/2 card would still be listed.  It now
joins RC627_PlayerBingoCard and shows only CardState 1 (cards without a player row, if any, still show).  Same columns, order and types.

    python install-bingo-delete-fix627.py            # READ-ONLY: shows whether the definition is already current
    python install-bingo-delete-fix627.py --apply    # installs in every GameDB* database that has RC627_PlayerBingoCard; refuses while servers run
Backup of the old definition: verify-20261125/pre-install-bingo-delete-fix/<stamp>/<db>.GetBingoCardList.sql
"""
import argparse
import datetime
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
NEW = """CREATE OR ALTER PROCEDURE dbo.GetBingoCardList @CharacterID int
AS
BEGIN
    SET NOCOUNT ON;
    -- a card deleted (state 0) or rewarded (state 2) never shows up, even if a BingoCardList row of it is left over
    SELECT L.BingoCardIDX,L.BingoCardID FROM dbo.BingoCardList AS L
    LEFT JOIN dbo.RC627_PlayerBingoCard AS P ON P.BingoCardIDX=L.BingoCardIDX
    WHERE L.CharacterID=@CharacterID AND ISNULL(P.CardState,1)=1 ORDER BY L.BingoCardIDX;
END;
"""


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, database):
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={database};Trusted_Connection=Yes;", autocommit=True, timeout=8)


def selftest(conn):
    """delete -> list, inside a transaction that is rolled back (the identity counter moves, nothing else stays)."""
    cur = conn.cursor()
    conn.autocommit = False
    try:
        cur.execute("INSERT dbo.RC627_PlayerBingoCard(CharacterID,BingoCardID,RewardType,RewardValue,RewardAmount,CardState) VALUES (999999990,1,1,1,1,1)")
        idx = int(cur.execute("SELECT SCOPE_IDENTITY()").fetchval())
        cur.execute("INSERT dbo.BingoCardList(CharacterID,BingoCardID,BingoCardIDX) VALUES (999999990,1,?)", idx)
        cur.execute("INSERT dbo.RC627_PlayerBingoCell(BingoCardIDX,CellNo,BingoCellID,RequiredCount,CellState) VALUES (?,1,1,1,0)", idx)
        before = [tuple(r) for r in cur.execute("EXEC dbo.GetBingoCardList 999999990")]
        cur.execute("EXEC dbo.SetBingoCardState ?,0", idx)
        after = [tuple(r) for r in cur.execute("EXEC dbo.GetBingoCardList 999999990")]
        state = cur.execute("SELECT CardState FROM dbo.RC627_PlayerBingoCard WHERE BingoCardIDX=?", idx).fetchval()
        cur.execute("INSERT dbo.BingoCardList(CharacterID,BingoCardID,BingoCardIDX) VALUES (999999990,1,?)", idx)  # stale list row
        stale = [tuple(r) for r in cur.execute("EXEC dbo.GetBingoCardList 999999990")]
        cells = [tuple(r) for r in cur.execute("DECLARE @a tinyint,@b int,@c tinyint; EXEC dbo.GetBingoCellList ?,@a OUTPUT,@b OUTPUT,@c OUTPUT", idx)]
        ok = before == [(idx, 1)] and after == [] and state == 0 and stale == [] and cells == []
        print(f"  self-test (rolled back): list before delete {before}, after {after}, CardState {state}, stale list row hidden {stale == []}, cells of deleted card {cells}")
        return ok
    finally:
        conn.rollback()
        conn.autocommit = True


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    master = connect(args.instance, "master")
    dbs = [r[0] for r in master.cursor().execute("SELECT name FROM sys.databases WHERE name LIKE 'GameDB%' ORDER BY name")]
    backup = RUN / "verify-20261125" / "pre-install-bingo-delete-fix" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    for db in dbs:
        conn = connect(args.instance, db)
        cur = conn.cursor()
        if cur.execute("SELECT OBJECT_ID('dbo.RC627_PlayerBingoCard')").fetchval() is None:
            print(db, "has no RC627_PlayerBingoCard, skipped")
            continue
        old = cur.execute("SELECT definition FROM sys.sql_modules WHERE object_id=OBJECT_ID('dbo.GetBingoCardList')").fetchval()
        print(db, "GetBingoCardList already filters CardState:", old is not None and "CardState" in old)
        if not args.apply:
            continue
        backup.mkdir(parents=True, exist_ok=True)
        (backup / f"{db}.GetBingoCardList.sql").write_text(old or "-- not present\n", encoding="utf-8")
        cur.execute(NEW)
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur, ["GetBingoCardList"])
        if not selftest(conn):
            raise RuntimeError(f"{db}: self-test failed")
        print(db, "installed; backup", backup)
    if not args.apply:
        print("read-only: nothing written")


if __name__ == "__main__":
    main()
