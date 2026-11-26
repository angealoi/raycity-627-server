"""Dealer quest fix (2026-11-25): DealQuestList pointed at quest ids that RC_GetQuestList does not define.

GS 0x006DEAD0 (called while answering PqTalkDealClient) walks the dealer's quest ids and looks each one up with 0x006A03B0;
a missing quest is a __debugbreak (crash at 0x6DEB33).  DealQuestList came from the 627 KR client cache (data02.post: shop ->
quest ids, 142 rows country 'k' + the 580 placeholder row (1677,'0',0)), the quest definitions came from data16.b (NPC -> quest
ids); the two id sets are disjoint, so all 143 rows dangled.  The cache has no dealer quest content, so this installer

  1. writes definitions for the missing ids (ARBITRARY content, same generator rules as tools-quest/gen_quests.py: dealer visit
     objective, exp / car exp / Rain rewards from the level tables, no prerequisite),
  2. removes the placeholder row (1677,'0',0) (country '0' is never asked for: the GS passes 'kr' which the 1 char parameter of
     GetDealQuestList truncates to 'k'; quest id 0 can not be defined, the GS aborts on id 0),
  3. checks that no DealQuestList row dangles and that nothing else in the dealer path dangles.

Only inserts missing rows (NOT EXISTS), never overwrites; one transaction; default is a dry run (rolled back).
    python install-dealquest-fix627.py                         # dry run on the shared instance
    python install-dealquest-fix627.py --apply --servers-stopped
Backup of the rows touched: verify-20261125/pre-install-dealquest-fix/<stamp>/ (CSV).
"""
import argparse
import csv
import datetime
import json
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
from quest_dialog_markup627 import to_markup, reward_markup  # Nvarchar3/Nvarchar5 are <d><p><t> markup in the 627 client
EVIDENCE = RUN / "verify-20261125"
SHARED = "RC627H231127"
VALID_FROM, VALID_TO = "20000101", "20790601"
OBJ_DEALER = 14
LEVELS = (1, 45)          # level of the first / last dealer quest (by id order)
COUNTRY = "k"


def josa(word, with_final, without_final):
    for ch in reversed(word.strip()):
        if "가" <= ch <= "힣":
            return with_final if (ord(ch) - 0xAC00) % 28 else without_final
        if ch.isalnum():
            break
    return f"{with_final}({without_final})"


def round10(value):
    return int(round(value / 10.0)) * 10


def connect(instance, autocommit=False):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDefinition;Trusted_Connection=Yes;",
                          autocommit=autocommit, timeout=8)


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in ("gameserver", "centerserver", "rc627server", "agent.exe") if n in out]


def step(table, level):
    top = max(table)
    level = max(1, min(level, top - 1))
    return max(1, table[level + 1] - table[level])


def plan(cur):
    """Returns the quest dicts to add (ordered by id)."""
    shops = dict(cur.execute("SELECT DealShopID, DealShopName FROM dbo.RC_GetDealShopList").fetchall())
    shop_order = sorted(shops)
    rows = cur.execute(
        "SELECT d.DealShopID, d.QuestID FROM dbo.DealQuestList AS d WHERE d.CountryCode=? AND d.QuestID<>0 "
        "AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetQuestList AS q WHERE q.Int1=d.QuestID)", COUNTRY).fetchall()
    owner = {}
    for shop, qid in rows:
        if qid in owner and owner[qid] != shop:
            raise SystemExit(f"quest {qid} is offered by two dealers ({owner[qid]}, {shop})")
        owner[qid] = shop
    ids = sorted(owner)
    user_levels = dict(cur.execute("SELECT UserLevel, LevelExp FROM dbo.RC_UserLevel").fetchall())
    car_levels = dict(cur.execute("SELECT CarLevel, LevelExp FROM dbo.RC_CarLevelTable").fetchall())
    by_shop = {}
    for qid in ids:
        by_shop.setdefault(owner[qid], []).append(qid)
    quests = []
    for rank, qid in enumerate(ids):
        shop = owner[qid]
        level = LEVELS[0] + (rank * (LEVELS[1] - LEVELS[0])) // max(1, len(ids) - 1)
        position = shop_order.index(shop)
        target = shop_order[(position + 1 + 16 * by_shop[shop].index(qid)) % len(shop_order)]
        if target == shop:
            target = shop_order[(position + 1) % len(shop_order)]
        sname, tname = shops[shop], shops[target]
        exp = max(10, round(0.25 * step(user_levels, level)))
        car_exp = max(5, round(0.25 * step(car_levels, level) / 2))
        money = round10(300 + 70 * level)
        quest = {
            "id": qid, "shop": shop, "level": level, "target": target,
            "name": f"{sname}의 의뢰 {by_shop[shop].index(qid) + 1}",
            "t4": f"[{tname}]{josa(tname, '을', '를')} 방문하세요.",
            "t5": f"{sname}의 의뢰입니다.", "t6": "의뢰를 완료했습니다. 보상을 받으세요.",
            "rewards": [(1, 1, exp), (2, 3, money), (3, 2, car_exp)],
        }
        for field in ("name", "t4", "t5", "t6"):
            if len(quest[field]) > 50:
                raise SystemExit(f"quest {qid}: {field} too long: {quest[field]}")
        quests.append(quest)
    return quests


def backup(cur, stamp, quests):
    folder = EVIDENCE / "pre-install-dealquest-fix" / stamp
    folder.mkdir(parents=True, exist_ok=True)
    cur.execute("SELECT DealShopID, CountryCode, QuestID FROM dbo.DealQuestList ORDER BY DealShopID, QuestID")
    with open(folder / "GameDefinition.DealQuestList.csv", "w", encoding="utf-8-sig", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow([d[0] for d in cur.description])
        writer.writerows([tuple(r) for r in cur.fetchall()])
    counts = {t: cur.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval()
              for t in ("RC_GetQuestList", "QuestOJTList", "QuestRewardList", "DealQuestList")}
    (folder / "counts-before.json").write_text(json.dumps({"counts": counts, "new_quest_ids": [q["id"] for q in quests]}, indent=1),
                                               encoding="utf-8")
    return str(folder), counts


def apply(cur, quests):
    added = {"RC_GetQuestList": 0, "QuestOJTList": 0, "QuestRewardList": 0, "DealQuestList_deleted": 0}
    for q in quests:
        cur.execute(
            "INSERT dbo.RC_GetQuestList (Int1,Nvarchar1,Tinyint1,Nvarchar2,Nvarchar3,Nvarchar4,Nvarchar5,Tinyint8,Smallint1,Smallint2,"
            "Smallint3,Tinyint2,Tinyint3,Tinyint4,Tinyint5,Tinyint6,Tinyint7,smallint4,smallint5,StartDate627,EndDate627) "
            "SELECT ?,?,1,?,?,?,?,0,1,1,0,0,?,255,1,255,0,0,0,CONVERT(smalldatetime,?),CONVERT(smalldatetime,?) "
            "WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetQuestList WHERE Int1=?)",
            q["id"], q["name"], q["t4"], to_markup(q["t5"]), q["t6"], reward_markup(q["t6"]), q["level"], VALID_FROM, VALID_TO, q["id"])
        added["RC_GetQuestList"] += cur.rowcount
        cur.execute(
            "INSERT dbo.QuestOJTList (QuestID,int1,int2,tinyint3,tinyint4,int5,int6,int7,int8,smallint9) "
            "SELECT ?,1,1,1,?,?,0,0,0,1 WHERE NOT EXISTS (SELECT 1 FROM dbo.QuestOJTList WHERE QuestID=? AND int1=1)",
            q["id"], OBJ_DEALER, q["target"], q["id"])
        added["QuestOJTList"] += cur.rowcount
        for index, kind, value in q["rewards"]:
            cur.execute(
                "INSERT dbo.QuestRewardList (QuestID,int1,tinyint2,int3,int4,tinyint5) "
                "SELECT ?,?,?,?,0,0 WHERE NOT EXISTS (SELECT 1 FROM dbo.QuestRewardList WHERE QuestID=? AND int1=?)",
                q["id"], index, kind, value, q["id"], index)
            added["QuestRewardList"] += cur.rowcount
    cur.execute("DELETE FROM dbo.DealQuestList WHERE DealShopID=1677 AND CountryCode=N'0' AND QuestID=0")
    added["DealQuestList_deleted"] = cur.rowcount
    return added


def verify(cur):
    out = {}
    out["dealquest_dangling"] = cur.execute(
        "SELECT COUNT(*) FROM dbo.DealQuestList d WHERE NOT EXISTS (SELECT 1 FROM dbo.RC_GetQuestList q WHERE q.Int1=d.QuestID)").fetchval()
    out["dealquest_rows"] = cur.execute("SELECT COUNT(*) FROM dbo.DealQuestList").fetchval()
    out["quest_id_duplicates_or_zero"] = cur.execute(
        "SELECT COUNT(*) FROM (SELECT Int1 FROM dbo.RC_GetQuestList GROUP BY Int1 HAVING COUNT(*)>1) x").fetchval() + \
        cur.execute("SELECT COUNT(*) FROM dbo.RC_GetQuestList WHERE Int1=0").fetchval()
    out["deal_objective_dangling_shop"] = cur.execute(
        "SELECT COUNT(*) FROM dbo.QuestOJTList o WHERE o.tinyint4=14 AND NOT EXISTS (SELECT 1 FROM dbo.RC_GetDealShopList s WHERE s.DealShopID=o.int5)").fetchval()
    out["quests_without_objective_or_reward"] = cur.execute(
        "SELECT COUNT(*) FROM dbo.DealQuestList d WHERE d.QuestID<>0 AND (NOT EXISTS (SELECT 1 FROM dbo.QuestOJTList o WHERE o.QuestID=d.QuestID) "
        "OR NOT EXISTS (SELECT 1 FROM dbo.QuestRewardList r WHERE r.QuestID=d.QuestID))").fetchval()
    # the server's own call, as GS sends it: 'kr' reaches the 1 character parameter as 'k'
    shop = cur.execute("SELECT TOP 1 DealShopID FROM dbo.DealQuestList ORDER BY DealShopID").fetchval()
    cur.execute("EXEC dbo.GetDealQuestList ?, ?", shop, "kr")
    out["GetDealQuestList_first_shop"] = {"shop": shop, "columns": [d[0] for d in cur.description],
                                          "quests": [r[0] for r in cur.fetchall()]}
    return out


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--instance", default=SHARED)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    args = parser.parse_args(argv)
    if args.apply and args.instance == SHARED:
        running = servers_running()
        if running or not args.servers_stopped:
            raise SystemExit(f"--apply on the shared instance needs --servers-stopped and no server running (found {running})")
    connection = connect(args.instance)
    cursor = connection.cursor()
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    report = {"instance": args.instance, "mode": "apply" if args.apply else "dry-run", "database": "GameDefinition"}
    try:
        quests = plan(cursor)
        report["quests_to_add"] = len(quests)
        report["level_range"] = [quests[0]["level"], quests[-1]["level"]] if quests else None
        if args.apply:
            report["backup"] = dict(zip(("folder", "counts"), backup(cursor, stamp, quests)))
        report["inserted"] = apply(cursor, quests)
        report["after"] = verify(cursor)
        again = apply(cursor, plan(cursor))
        report["second_pass_inserted_or_deleted"] = again
        if any(again.values()):
            raise RuntimeError(f"not idempotent: {again}")
        if report["after"]["dealquest_dangling"] or report["after"]["deal_objective_dangling_shop"] \
                or report["after"]["quests_without_objective_or_reward"] or report["after"]["quest_id_duplicates_or_zero"]:
            raise RuntimeError("verification failed")
        sys.path.insert(0, str(RUN))
        from wave3_common import assert_no_lob_result_columns
        report["no_lob_result_columns"] = assert_no_lob_result_columns(cursor)
        if args.apply:
            connection.commit()
            report["result"] = "committed"
        else:
            connection.rollback()
            report["result"] = "dry run, rolled back"
    except Exception as error:
        connection.rollback()
        report["result"] = f"ROLLED BACK: {error}"
        print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
        return 1
    finally:
        connection.close()
    EVIDENCE.mkdir(exist_ok=True)
    (EVIDENCE / f"dealquest-fix-{args.instance}-{stamp}-{'apply' if args.apply else 'dry'}.json").write_text(
        json.dumps(report, indent=1, ensure_ascii=False, default=str), encoding="utf-8")
    print(json.dumps(report, indent=1, ensure_ascii=False, default=str))
    return 0


if __name__ == "__main__":
    sys.exit(main())
