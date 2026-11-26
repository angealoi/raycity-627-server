"""Enable the archived KR field time and Legend features in the local definition database."""

from contextlib import closing
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys


RUN = Path(__file__).resolve().parent
TIME_ONLY = [("timeChange", "true", "")]
EXPECTED = [
    *TIME_ONLY,
    ("hasLegendSystem", "true", ""),
    ("newUserLevelTable", "true", ""),
    ("newCarLevelTable", "true", ""),
    ("newCarSkill", "true", ""),
    ("newUserSkill", "true", ""),
    ("hasSkillCancel", "true", ""),
    ("Saver", "true", ""),
    ("EquipEmblem", "true", ""),
    ("TurboCharger", "true", ""),
    ("TPart", "true", ""),
    ("Exterior2Open", "true", ""),
    ("Exterior2Key", "true", ""),
    ("boosterPaint", "true", ""),
    ("coatingPaint", "true", ""),
    ("Underneon", "true", ""),
    ("VIPSystem", "true", ""),
    ("hasNewGuild2010", "true", ""),
    ("hasNewGuild2011", "true", ""),
    ("exteriorJewel", "true", ""),
    # round 28 (2026-11-26): bundle A of specs-20261125/content-keys-full.md 4.4, the same list as round28-fix627.sql
    ("DealPw", "true", ""),
    ("hasCashShop", "true", ""),
    ("hasAuction", "true", ""),
    ("hasDealSystem", "true", ""),
    ("hasUserShop", "true", ""),
    ("hasArenaTrack", "true", ""),
    ("hasBusanTrack", "true", ""),
    ("hasCarSkill", "true", ""),
    ("SellTaxinOpenMarket", "true", ""),
    ("transformWideWheel", "true", ""),
    ("zonetonerment", "true", ""),
    ("grade", "true", ""),
    ("lampEffect", "true", ""),
    ("tournamentPoint", "true", ""),
    ("InformYouNeedToTakeARest", "true", ""),
    ("seasonShop", "true", ""),
    ("NWPcBang", "true", ""),
    ("hasRentacarSystem", "true", ""),
    ("helpBeginnerSystem", "true", ""),
    ("QuestAutoComplete", "true", ""),
    ("newMatchReward", "true", ""),
    ("chkStoragePwd", "true", ""),
    ("reportRUNBug", "true", ""),
    ("BullsShop", "true", ""),
    ("metalicPaint", "true", ""),
    ("noPolish", "true", ""),
    ("auction2Menu", "true", ""),
    ("f1GuildTagEnable", "true", ""),
    ("showResidentalDistrict", "true", ""),
]
LEVEL_TABLES_ONLY = EXPECTED[:4]  # the procedure before install-skill-fix627.py
SKILL_KEYS_ONLY = EXPECTED[:7]  # after install-skill-fix627.py, before the car-info / VIP keys (2026-11-26)
JEWEL_KEYS = EXPECTED[:20]  # the 20-key state before round 28
RACE_KEYS = [(k, "true", "") for k in ("Race.NoLobby", "Race.NewLobby", "Race.NewLobby.RejoinButton", "Race.UI2", "Race.Item", "Race.ItemBeta")]
CAR_VIP_KEYS = EXPECTED[:17]  # the 17-key state, before hasNewGuild2010 / hasNewGuild2011 (2026-11-26)
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def main():
    running = servers_running()
    if running:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    report = (RUN / sys.argv[1]).resolve()
    if report.parent != RUN or not report.is_dir():
        raise ValueError("Expected a local test directory")
    instance = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9a-f]+\\tsql\\query", instance, re.IGNORECASE):
        raise ValueError("Expected a local SQL endpoint")
    spec = importlib.util.spec_from_file_location("restore", RUN / "restore-590.py")
    restore = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(restore)
    driver = f"DRIVER={{SQL Server}};SERVER={instance};DATABASE=GameDefinition;Trusted_Connection=Yes;"
    with closing(restore.pyodbc.connect(driver, autocommit=False, timeout=5)) as connection:
        sql = connection.cursor()
        identity = tuple(sql.execute("SELECT DB_NAME(), CAST(SERVERPROPERTY('IsLocalDB') AS int)").fetchone())
        if identity != ("GameDefinition", 1):
            raise RuntimeError("Expected the restored local definition database")
        before = [tuple(row) for row in sql.execute("EXEC dbo.GetContentRelease N'KR'")]
        # round 28: a procedure that already has the 49 keys, with or without the six Race.* keys (install-round28-fix627.py --with-race-keys), is left alone
        if before != EXPECTED and before != EXPECTED + RACE_KEYS:
            if before not in ([("",)], TIME_ONLY, LEVEL_TABLES_ONLY, SKILL_KEYS_ONLY, CAR_VIP_KEYS, EXPECTED[:19], JEWEL_KEYS):
                raise RuntimeError("The content procedure has its own settings")
            backup = sql.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(N'dbo.GetContentRelease'))").fetchval()
            with (report / "original-GetContentRelease.sql").open("x", encoding="utf-8") as previous:
                previous.write(backup)
            sql.execute((RUN / "time-change627-content.sql").read_text(encoding="utf-8"))
        verified = {}
        for region in ("KR", "ZZ"):
            verified[region] = [tuple(row) for row in sql.execute("EXEC dbo.GetContentRelease ?", region)]
            if verified[region] not in (EXPECTED, EXPECTED + RACE_KEYS):
                raise RuntimeError("The 627 content settings were not returned")
        connection.commit()
    (report / "time-change-content-verification.json").write_text(
        json.dumps({"before": before, "verified": verified}, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Verified {len(EXPECTED)} content keys for KR and ZZ; restart CenterServer and log the client in again")


if __name__ == "__main__":
    main()
