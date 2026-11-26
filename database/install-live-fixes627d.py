"""Installer for live-fixes627d.sql (2026-11-25): the DB side of the 6th live run (verify-20261125/native-stage6-live.md F1-F3).

    GlobalAccount : AddCharacter (type 10 inventory row), GetCashItemAmount (KR product names)
    GameDB00      : GetCarInventoryList, GetInventoryItem, SetMaxInventorySize (type 10), GiftItem, SetSystemGiftItem,
                    SetLoginEventGift (KR product source), and the one-time repair that adds the type 10 row to every racer
                    that has a garage and none.

It reuses the machinery of install-recovery-wave3.py (contract check of every header, PARSEONLY, definition backups, one
transaction per database, smoke call of every procedure as the database's SQL login in a rolled-back savepoint, the
behavior checks of wave3_verify_live_fixes627d.py, commit). Added here:
  * refuses to apply on the shared instance while a game server process runs (and needs --servers-stopped);
  * before the apply it saves (verify-20261125/pre-install-defs-live-fixes-d/): the full RC_CarInventoryList as CSV, the list of
    racers the repair will touch (JSON) and the rows of the four test racers; the replaced procedure definitions are saved
    by the wave-3 code as <stem>.<db>.<name>.sql;
  * smoke calls of the procedures that cannot be called with generic arguments are replaced (see smoke() below).

    python install-live-fixes627d.py                                       # dry run: headers, syntax, installed state
    python install-live-fixes627d.py --record-prior                        # write live-fixes627d-prior-hashes.json (SELECT only)
    python install-live-fixes627d.py --instance RC627W3Scratch --apply     # rehearsal on a private clone
    python install-live-fixes627d.py --apply --servers-stopped             # the real installation
"""

import csv
from importlib import import_module
import json
from pathlib import Path
import re
import subprocess
import sys

w3 = import_module("install-recovery-wave3")
base = w3.base

RUN = Path(__file__).resolve().parent
STEM = "live-fixes627d"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-live-fixes-d"
TEST_RACERS = (12579, 12585, 12669, 12687)

w3.FILES = [STEM]
w3.BACKUP = BACKUP
w3.PRIOR_FILE = RUN / "live-fixes627d-prior-hashes.json"
w3.REQUIRES = {}

SERVER_IMAGES = re.compile(r"^(GameServer|CenterServer|[A-Za-z]*Agent)\w*\.exe\s", re.I | re.M)
# These throw by design when called with the generic arguments of the smoke call (no active login event, stock 0) or create
# a racer; the behavior check covers them with real arguments.
SMOKE_SKIP = {"AddCharacter": "creates a racer; checked by wave3_verify_live_fixes627d.py",
              "SetLoginEventGift": "refuses a gift without an active login event (THROW), by design",
              "SetSystemGiftItem": "refuses stock 0 (THROW), by design; checked with a real KR product"}


def servers_running():
    listing = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout
    return sorted({m.group(0).strip() for m in SERVER_IMAGES.finditer(listing)})


def save_backup():
    BACKUP.mkdir(parents=True, exist_ok=True)
    connection = base.connect("GameDB00", autocommit=True)
    cursor = connection.cursor()
    cursor.execute("SELECT InventoryItemIDX,CharacterID,CarIDX,InventoryType FROM dbo.RC_CarInventoryList ORDER BY InventoryItemIDX")
    table = [tuple(r) for r in cursor.fetchall()]
    with open(BACKUP / "RC_CarInventoryList.before.csv", "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["InventoryItemIDX", "CharacterID", "CarIDX", "InventoryType"])
        writer.writerows(table)
    cursor.execute("SELECT C.CharacterID,C.GarageIDX,C.CharacterLevel FROM dbo.RC_CharacterInfo AS C WHERE C.GarageIDX>0 AND NOT EXISTS("
                   "SELECT 1 FROM dbo.RC_CarInventoryList AS L WHERE L.CharacterID=C.CharacterID AND L.InventoryType=10) ORDER BY C.CharacterID")
    targets = [list(map(int, r)) for r in cursor.fetchall()]
    cursor.execute("SELECT COUNT(*) FROM dbo.RC_CharacterInfo WHERE ISNULL(GarageIDX,0)=0")
    no_garage = cursor.fetchval()
    ident = cursor.execute("SELECT CONVERT(bigint,IDENT_CURRENT('dbo.RC_CarInventoryList'))").fetchval()
    test_rows = [list(map(str, r)) for r in table if r[1] in TEST_RACERS]
    (BACKUP / "type10-repair-targets.json").write_text(json.dumps(
        {"columns": ["CharacterID", "GarageIDX", "CharacterLevel"], "targets": targets, "racers_without_garage_left_alone": no_garage,
         "rows_of_test_racers_before": test_rows, "table_rows_before": len(table), "identity_before": int(ident),
         "undo": "DELETE FROM GameDB00.dbo.RC_CarInventoryList WHERE InventoryType=10 AND InventoryItemIDX > <identity_before>"},
        indent=1), encoding="utf-8")
    connection.close()
    print(f"backup: {len(table)} RC_CarInventoryList rows, {len(targets)} repair targets, {no_garage} racers without garage -> {BACKUP}")


_generic_smoke = w3.smoke


def smoke(cursor, name, contract_variants, anchors, overrides=None):
    if name in SMOKE_SKIP:
        return [], {"skipped": SMOKE_SKIP[name]}
    if name in ("SetMaxInventorySize", "GetInventoryItem"):
        row = cursor.execute("SELECT TOP(1) CharacterID,InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE InventoryType=10 "
                             "ORDER BY InventoryItemIDX").fetchone()
        if row is None:
            return [], {"skipped": "no type 10 row in this database"}
        overrides = {"@CharacterID": row[0], "@CarInventoryIDX": row[1], "@UpdateType": 1, "@InventorySize": 1}
    return _generic_smoke(cursor, name, contract_variants, anchors, overrides)


w3.smoke = smoke
_apply = w3.apply


def apply(stems, instance, accept_changed_prior, only_db=None):
    if instance == w3.SHARED:
        running = servers_running()
        if running:
            raise RuntimeError(f"game server processes are running: {running}; stop them first")
        save_backup()
    return _apply(stems, instance, accept_changed_prior, only_db)


w3.apply = apply

if __name__ == "__main__":
    sys.exit(w3.main())
