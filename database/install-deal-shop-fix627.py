"""Deal-shop fix of specs-20261125/sql-deal-shop-fix.md (2026-11-26).  SQL: deal-shop-fix627.sql.

  GameDefinition  GetDealShopList (cols 4/5 grid), GetDealShopPolList (+4 corners), GetDealItemList (origin/base price/per km), RC627_DealItem (+3 columns, +9 goods)
  GameDB00        table RC627_DealPurchase; BuyDealItem, SellDealItem, SetDealReward_Item, SetQuestReward_DealItem, AddDealItem, DelDealItem, AddDealClient,
                  DelDealClient, GetDealItemList, GetDealInventory  (CREATE OR ALTER)

    python install-deal-shop-fix627.py              # READ-ONLY (same as --dry-run): plan + parse-only syntax check
    python install-deal-shop-fix627.py --apply      # refuses while server processes run; ONE transaction over both databases

Backup before --apply: verify-20261125/pre-install-deal-shop-fix-<stamp>/ (old definitions as <db>.<proc>.sql, RC627_DealItem-before.csv, undo.sql).
--apply then runs a self-test inside a SAVEPOINT that is rolled back (buy/stack/refusals/sell/reward/contracts/shop grid) and commits only if all pass.
"""
import argparse
import csv
import datetime
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "deal-shop-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
DEF_PROCS = ("GetDealShopList", "GetDealShopPolList", "GetDealItemList")
DB_PROCS = ("BuyDealItem", "SellDealItem", "SetDealReward_Item", "SetQuestReward_DealItem", "AddDealItem", "DelDealItem", "AddDealClient",
            "DelDealClient", "GetDealItemList", "GetDealInventory")
ITEMS = "GameDefinition.dbo.RC_GetItemList"


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDB00;Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
    conn.timeout = 120
    return conn


def batches():
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
    return out


def parse_check(cur, parts):
    cur.execute("SET PARSEONLY ON")
    try:
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def run(cur, sql, *args):
    cur.execute(sql, *args)
    sets = []
    while True:
        if cur.description is not None:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def old_definition(cur, db, name):
    return cur.execute(f"SELECT m.definition FROM {db}.sys.sql_modules AS m JOIN {db}.sys.objects AS o ON o.object_id = m.object_id "
                       f"WHERE o.name = ? AND o.schema_id = SCHEMA_ID('dbo')", name).fetchval()


def missing_items(cur):
    return [r[0] for r in cur.execute("SELECT DISTINCT S.DealSellItem FROM GameDefinition.dbo.RC_GetDealSellItemList AS S "
                                      "WHERE NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_DealItem AS X WHERE X.DealItemID = S.DealSellItem) ORDER BY 1")]


# ---- self test ----------------------------------------------------------------------------------------------------------------------------
def self_test(cur):
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    cur.execute("USE [GameDB00]")
    pick = None
    for char, trunk, size in cur.execute("SELECT L.CharacterID, L.InventoryItemIDX, V.CarInventorySize FROM dbo.RC_CarInventoryList AS L "
                                         "JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID "
                                         "WHERE L.InventoryType = 2 ORDER BY CASE WHEN L.CharacterID = 12585 THEN 0 ELSE 1 END, L.CharacterID").fetchall():
        used = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", trunk)}
        free = [c for c in range(size) if c not in used]
        if len(free) >= 2:
            pick = (char, trunk, size, free[0], free[1])
            break
    if pick is None:
        raise RuntimeError("self-test: no trunk with two free cells")
    char, trunk, size, ca, cb = pick
    result["trunk"] = pick
    shop, shop2 = 1677, 1748
    deal, deal2 = 3490, 3491
    nondeal = cur.execute(f"SELECT TOP 1 id FROM {ITEMS} WHERE type <> 3 ORDER BY id").fetchval()
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 1000 WHERE CharacterID = ?", char)   # inside the savepoint, rolled back

    def exec_(sql, *args):
        s = run(cur, "SET NOCOUNT ON; DECLARE @rc int, @r tinyint = 99, @m int = -1, @bs int = -1, @bp int = -1, @di int = -1; " + sql, *args)
        return tuple(s[-1][0])

    buy = "EXEC @rc = dbo.BuyDealItem ?, ?, ?, ?, ?, ?, ?, @m OUTPUT, @r OUTPUT; SELECT @rc, @m, @r"
    sell = "EXEC @rc = dbo.SellDealItem ?, ?, ?, ?, ?, ?, ?, @bs OUTPUT, @bp OUTPUT, @m OUTPUT, @r OUTPUT; SELECT @rc, @bs, @bp, @m, @r"
    rew = "EXEC @rc = dbo.SetDealReward_Item ?, 0, ?, ?, ?, ?, 0, 0, 0, 0, 0, 0, @r OUTPUT; SELECT @rc, @r"

    def cell_rows(cell):
        return cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", trunk, cell).fetchval()

    need("buy: (RETURN, money, Result)", exec_(buy, char, shop, trunk, ca, 2, 150, deal), (0, 850, 0))
    need("buy: one row in the cell", cell_rows(ca), 1)
    need("buy: second stack member", exec_(buy, char, shop, trunk, ca, 2, 150, deal), (0, 700, 0))
    need("buy: stack full -> Result 1, money kept", exec_(buy, char, shop, trunk, ca, 2, 150, deal), (0, 700, 1))
    need("buy: another item in an occupied cell -> 1", exec_(buy, char, shop, trunk, ca, 5, 150, deal2), (0, 700, 1))
    need("buy: money short -> 1 (never 2)", exec_(buy, char, shop, trunk, cb, 5, 100000, deal), (0, 700, 1))
    need("buy: money short left no row", cell_rows(cb), 0)
    need("buy: non-deal item -> 1", exec_(buy, char, shop, trunk, cb, 5, 10, nondeal), (0, 700, 1))
    need("buy: cell outside the trunk -> 1", exec_(buy, char, shop, trunk, size, 5, 10, deal), (0, 700, 1))
    need("buy: trunk of another character -> Result 1", exec_(buy, 1, shop, trunk, cb, 5, 10, deal)[2], 1)
    hist = run(cur, "EXEC dbo.GetDealInventory ?, ?", char, datetime.datetime.now() - datetime.timedelta(days=5))[0]
    need("GetDealInventory: (ItemID, ShopID) x2", [(r[0], r[1]) for r in hist], [(deal, shop)] * 2)
    trk = run(cur, "SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @c tinyint; EXEC dbo.GetTrunkItem ?, @t OUTPUT, @m OUTPUT, @c OUTPUT", trunk)[0]
    need("GetTrunkItem sees the bought rows", sorted((r[1], r[2]) for r in trk if r[1] == ca), [(ca, deal)] * 2)
    first = cur.execute("SELECT MIN(InventoryItemIDX) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", trunk, ca).fetchval()
    need("sell: wrong cell -> Result 1", exec_(sell, char, shop2, first, trunk, cb, 200, deal)[4], 1)
    need("sell: (RETURN, shop, price, money, Result)", exec_(sell, char, shop2, first, trunk, ca, 200, deal), (0, shop, 150, 900, 0))
    need("sell: row gone, stack 1", cell_rows(ca), 1)
    need("sell: sold twice -> Result 1, defaults = selling shop/price", exec_(sell, char, shop2, first, trunk, ca, 200, deal), (0, shop2, 200, 900, 1))
    need("sell: purchase marked", cur.execute("SELECT COUNT(*) FROM dbo.RC627_DealPurchase WHERE InventoryItemIDX = ? AND SoldAt IS NOT NULL", first).fetchval(), 1)
    need("reward: into a free cell", exec_(rew, char, trunk, cb, 5, deal2), (0, 0))
    need("reward: non-deal -> 1", exec_(rew, char, trunk, cb, 5, nondeal), (0, 1))
    need("reward: other item in the cell -> 1", exec_(rew, char, trunk, cb, 5, deal), (0, 1))
    need("SetQuestReward_DealItem", exec_("EXEC @rc = dbo.SetQuestReward_DealItem ?, ?, @di OUTPUT; SELECT @rc, @di", char, deal), (0, deal))
    need("AddDealItem idempotent", exec_("EXEC @rc = dbo.AddDealItem ?, ?, @di OUTPUT; SELECT @rc, @di", char, deal), (0, deal))
    need("unknown deal item -> RETURN 1", exec_("EXEC @rc = dbo.SetQuestReward_DealItem ?, 999999, @di OUTPUT; SELECT @rc, @di", char), (1, 0))
    need("GetDealItemList(char): (idx, item)", run(cur, "EXEC dbo.GetDealItemList ?", char)[0], [(1, deal)])
    need("DelDealItem", (exec_("EXEC @rc = dbo.DelDealItem ?, ?; SELECT @rc, 0", char, deal), run(cur, "EXEC dbo.GetDealItemList ?", char)[0]), ((0, 0), []))
    a = exec_("EXEC @rc = dbo.AddDealClient ?, 99999999, @di OUTPUT; SELECT @rc, @di", char)
    b = exec_("EXEC @rc = dbo.AddDealClient ?, 99999999, @di OUTPUT; SELECT @rc, @di", char)
    need("AddDealClient idempotent", (a[0], a == b, a[1] > 0), (0, True, True))
    exec_("EXEC @rc = dbo.DelDealClient ?, 99999999; SELECT @rc, 0", char)
    need("DelDealClient", cur.execute("SELECT COUNT(*) FROM dbo.RC627_DealClient WHERE CharacterID = ? AND DealClientID = 99999999", char).fetchval(), 0)
    # GameDefinition
    shops = run(cur, "EXEC GameDefinition.dbo.GetDealShopList")[0]
    need("GetDealShopList: 72 rows, 8 columns", (len(shops), len(shops[0])), (72, 8))
    need("GetDealShopList 1677/1748/2050 grid", {r[0]: (r[2], r[3], r[4]) for r in shops if r[0] in (1677, 1748, 2050)},
         {1677: (0, 232, 234), 1748: (0, 231, 232), 2050: (0, 232, 230)})
    pol = run(cur, "EXEC GameDefinition.dbo.GetDealShopPolList 1677")[0]
    need("GetDealShopPolList 1677: 5 points, blank separated", (len(pol), all(len(r[0].split(' ')) == 3 for r in pol)), (5, True))
    items = run(cur, "EXEC GameDefinition.dbo.GetDealItemList")[0]
    need("GetDealItemList: every sold good has a row with origin and price", cur.execute(
        "SELECT COUNT(DISTINCT S.DealSellItem) FROM GameDefinition.dbo.RC_GetDealSellItemList AS S WHERE NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_DealItem AS X "
        "WHERE X.DealItemID = S.DealSellItem AND X.OriginPos LIKE '% % %' AND X.BasePrice > 0)").fetchval(), 0)
    need("GetDealItemList: 8 columns", len(items[0]), 8)
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    parts = batches()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        def state(db, names):
            return ", ".join(f"{n}={'yes' if old_definition(cur, db, n) else 'MISSING'}" for n in names)
        print("== GameDefinition procedures:", state("GameDefinition", DEF_PROCS))
        print("== GameDB00 procedures:", state("GameDB00", DB_PROCS))
        miss = missing_items(cur)
        print(f"== RC627_DealItem: {cur.execute('SELECT COUNT(*) FROM GameDefinition.dbo.RC627_DealItem').fetchval()} rows now, {len(miss)} goods to add: {miss}")
        print("== RC627_DealPurchase:", "exists" if cur.execute("SELECT OBJECT_ID('GameDB00.dbo.RC627_DealPurchase')").fetchval() else "will be created")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in deal-shop-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-deal-shop-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-deal-shop-fix-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for db, names in (("GameDefinition", DEF_PROCS), ("GameDB00", DB_PROCS)):
            for n in names:
                text = old_definition(cur, db, n)
                if text:
                    (target / f"{db}.{n}.sql").write_text(text, encoding="utf-8")
        cur.execute("SELECT * FROM GameDefinition.dbo.RC627_DealItem ORDER BY DealItemID")
        cols = [d[0] for d in cur.description]
        with (target / "RC627_DealItem-before.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            writer.writerow(cols)
            writer.writerows(tuple(r) for r in cur.fetchall())
        (target / "undo.sql").write_text(
            "-- Undo of install-deal-shop-fix627.py --apply (servers stopped).  Procedures: run <db>.<proc>.sql of this folder with ALTER instead of CREATE.\n"
            "-- Data (GameDefinition):\n"
            "USE [GameDefinition]\nDELETE dbo.RC627_DealItem WHERE DealItemID IN (" + ",".join(map(str, miss) or ["0"]) + ");\n"
            "-- the columns OriginPos, BasePrice, PricePerKm of RC627_DealItem and the table GameDB00.dbo.RC627_DealPurchase are harmless to keep.\n", encoding="utf-8")
        print("backup:", target)
        for text, _ in parts:
            cur.execute(text)
        cur.execute("SAVE TRANSACTION deal_shop_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION deal_shop_selftest")
        left = cur.execute("SELECT COUNT(*) FROM GameDB00.dbo.RC627_DealPurchase").fetchval()
        if left:
            raise RuntimeError(f"self-test left {left} purchase rows")
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
