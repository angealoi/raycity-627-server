"""Content release switches for the 627 client: newUserLevelTable (character level cap 50) and newCarLevelTable (car level cap 200)
(2026-11-25).

The 627 client reads the key newUserLevelTable at CL 0x005B4A65 (true: cap 50, absent/false: 45; the HUD level icon 0x0059B8EE cuts the
level at it) and newCarLevelTable at 0x005B4AC0 (true: 200, else 150).  The settings map reaches the client only through
GameDefinition.dbo.GetContentRelease (CS 0x00449AE0 folds column 1 -> column 2; analysis-v2/60-server627-spec/settings/README.md), which so
far returned timeChange and hasLegendSystem only.  The GS caps are already 50 / 200 (GetCountryRelease @MaxLevel=50, @MaxCarLevel=200),
so the switches only make the client agree with the server.

What it does: CREATE OR ALTER dbo.GetContentRelease with the text of time-change627-content.sql (the same file the old installer
install-kr-time-change.py reads, so a reinstall does not go back).  Procedure only, no table, no data row.

    python install-content-release627.py            # READ-ONLY: current result rows, rows after the install (nothing written)
    python install-content-release627.py --apply    # refuses while server processes run
Backup of the old procedure text: verify-20261125/pre-install-content-release/<stamp>/GetContentRelease.sql
Restart CenterServer after the install (the CS reads the procedure once at start-up, inferred) and log the client in again.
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
DATABASE = "GameDefinition"
SQL = RUN / "time-change627-content.sql"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
KEYS = re.compile(r"\(N'([^']+)',\s*(\d+)\)")


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=False, timeout=8)


def planned():
    text = SQL.read_text(encoding="utf-8")
    keys = [k for k, _ in sorted(((m.group(1), int(m.group(2))) for m in KEYS.finditer(text)), key=lambda kv: kv[1])]
    if not keys or "CREATE OR ALTER PROCEDURE dbo.GetContentRelease" not in text:
        raise SystemExit(f"{SQL.name}: no key list found")
    return [(k, "true", "") for k in keys]


def current(cur, country):
    return [tuple(r) for r in cur.execute("EXEC dbo.GetContentRelease ?", country)]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (the comparison is read-only):", running)
    want = planned()
    conn = connect(args.instance)
    cur = conn.cursor()
    try:
        database = cur.execute("SELECT DB_NAME()").fetchval()
        before = current(cur, "KR")
        print(f"{args.instance} / {database}")
        print("GetContentRelease now :", [r[0] for r in before])
        print("GetContentRelease then:", [r[0] for r in want])
        # round 28: the live procedure may also return the Race.* keys (install-round28-fix627.py --with-race-keys); they are kept
        race = [r for r in before[len(want):] if r[0].startswith("Race.")]
        if before[:len(want)] == want and len(race) == len(before) - len(want):
            want = want + race
        add = [r[0] for r in want if r not in before]
        gone = [r[0] for r in before if r not in want]
        print(f"rows to add: {add}; rows to drop: {gone}; procedure text to replace: {'no' if before == want else 'yes'}")
        if not args.apply:
            print("read-only comparison: nothing written")
            conn.rollback()
            return
        if before != want:
            old = cur.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetContentRelease'))").fetchval()
            backup = RUN / "verify-20261125" / "pre-install-content-release" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            backup.mkdir(parents=True, exist_ok=False)
            (backup / "GetContentRelease.sql").write_text(old or "", encoding="utf-8")
            print("backup:", backup)
            cur.execute(SQL.read_text(encoding="utf-8"))
        for country in ("KR", "ZZ"):
            got = current(cur, country)
            if got != want:
                raise RuntimeError(f"GetContentRelease {country} returned {got}")
        from wave3_common import assert_no_lob_result_columns
        assert_no_lob_result_columns(cur, ["GetContentRelease"])
        conn.commit()
        print("committed: GetContentRelease returns", [r[0] for r in want], "; restart CenterServer, log the client in again")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
