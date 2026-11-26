"""Round-21 fixes of specs-20261125/round21-defects.md sections 1, 2, 3, 5 (2026-11-26).  SQL: round21-fix627.sql.

  GameDB00        procedures MoveDealInventoryItem, MergeDealInventoryItem, ReplaceDealInventoryItem, GetTrunkItem (trunk cell range),
                  SetQuestReward_DealClient (no dependence on the incoming OUT value), SetCarExtState (mask 1/2/4/8)  (CREATE OR ALTER)
  GameDB00 data   (a) trunk rows already in a cell >= CarInventorySize move to a free cell of the same trunk, else are only reported
                  (b) RC_CarInfo.CarExp = the table value of the current level where CarLevel > 1 and CarExp < RC_CarLevelTable.LevelExp
                  (c) RC_CharacterInfo.CharacterExp = RC_UserLevel.LevelExp likewise
  GameDefinition  data   deal quests: per dealer the lowest QuestID of DealQuestList gets reward kind 5 (the dealer) and kind 6 (each of the 3 goods
                  the dealer sells), and minimum racer level / car level 1 (ARBITRARY rule, no original data)

    python install-round21-fix627.py              # READ-ONLY (same as --dry-run): plan, counts, parse-only syntax check
    python install-round21-fix627.py --apply      # refuses while server processes run; ONE transaction over both databases

Backup before --apply: verify-20261125/pre-install-round21-fix-<stamp>/  (old procedure definitions, RC_CarInfo-before.csv, RC_CharacterInfo-before.csv,
RC_GetQuestList-before.csv, QuestRewardList-before.csv, trunk-rows-moved.csv, undo.sql).  --apply then runs a self-test inside a SAVEPOINT that is
rolled back, checks the data afterwards and commits only if everything passes.  GameServer must be restarted afterwards (quest definitions are read at start).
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
SQL = RUN / "round21-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = ("MoveDealInventoryItem", "MergeDealInventoryItem", "ReplaceDealInventoryItem", "GetTrunkItem", "SetQuestReward_DealClient", "SetCarExtState")
DEAL_ITEM = 3490            # a deal good (item type 3) of shop 1677, used by the self-test
DEAL_ITEM2 = 3491
KEY_ITEM = 13961            # exterior cell key (any id works for the test row)

# ---- data queries (all SELECT) -------------------------------------------------------------------------------------------------------------
OUT_OF_RANGE = ("SELECT G.InventoryItemIDX, G.CarInventoryIDX, G.InventoryCellNo, G.ItemID, V.CarInventorySize FROM dbo.RC_GetInventoryItem AS G "
                "JOIN dbo.RC_CarInventoryList AS L ON L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 2 "
                "JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID WHERE G.InventoryCellNo >= V.CarInventorySize "
                "ORDER BY G.CarInventoryIDX, G.InventoryCellNo, G.InventoryItemIDX")
CAR_MISMATCH = ("FROM dbo.RC_CarInfo AS C JOIN GameDefinition.dbo.RC_CarLevelTable AS T ON T.CarLevel = C.CarLevel "
                "WHERE C.CarLevel > 1 AND C.CarExp < T.LevelExp")
CHAR_MISMATCH = ("FROM dbo.RC_CharacterInfo AS C JOIN GameDefinition.dbo.RC_UserLevel AS T ON T.UserLevel = C.CharacterLevel "
                 "WHERE C.CharacterLevel > 1 AND C.CharacterExp < T.LevelExp")
PICK = ("SELECT D.DealShopID, MIN(D.QuestID) FROM GameDefinition.dbo.DealQuestList AS D "
        "JOIN GameDefinition.dbo.RC_GetDealShopList AS S ON S.DealShopID = D.DealShopID "
        "JOIN GameDefinition.dbo.RC_GetQuestList AS Q ON Q.Int1 = D.QuestID WHERE D.CountryCode = N'k' GROUP BY D.DealShopID ORDER BY D.DealShopID")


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
    conn.timeout = 300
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


def old_definition(cur, name):
    return cur.execute("SELECT m.definition FROM GameDB00.sys.sql_modules AS m JOIN GameDB00.sys.objects AS o ON o.object_id = m.object_id "
                       "WHERE o.name = ? AND o.schema_id = SCHEMA_ID('dbo')", name).fetchval()


def dump(cur, path, sql, *args):
    cur.execute(sql, *args)
    cols = [d[0] for d in cur.description]
    rows = [tuple(r) for r in cur.fetchall()]
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows(rows)
    return rows


# ---- plans ----------------------------------------------------------------------------------------------------------------------------------
def quest_plan(cur):
    """[(shop, quest, [new reward rows (int1, kind, value)], level_update_needed)]  -- rows that are missing now (idempotent)."""
    plan = []
    for shop, quest in [tuple(r) for r in cur.execute(PICK).fetchall()]:
        goods = [r[0] for r in cur.execute("SELECT DealSellItem FROM GameDefinition.dbo.RC_GetDealSellItemList WHERE DealShopID = ? ORDER BY DealSellItem", shop)]
        have = {(r[0], r[1]) for r in cur.execute("SELECT tinyint2, int3 FROM GameDefinition.dbo.QuestRewardList WHERE QuestID = ?", quest)}
        nxt = (cur.execute("SELECT ISNULL(MAX(int1), 0) FROM GameDefinition.dbo.QuestRewardList WHERE QuestID = ?", quest).fetchval() or 0) + 1
        rows = []
        for kind, value in [(5, shop)] + [(6, g) for g in goods]:
            if (kind, value) not in have:
                rows.append((nxt, kind, value))
                nxt += 1
        lv = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetQuestList WHERE Int1 = ? AND (Tinyint3 <> 1 OR Tinyint5 <> 1)", quest).fetchval()
        plan.append((shop, quest, rows, bool(lv)))
    return plan


def trunk_plan(cur):
    """Rows outside the trunk -> [(InventoryItemIDX, trunk, old cell, new cell or None)].  A whole cell (stack) goes to one free cell."""
    rows = [tuple(r) for r in cur.execute(OUT_OF_RANGE).fetchall()]
    used = {}
    out = []
    for idx, trunk, cell, item, size in rows:
        if trunk not in used:
            used[trunk] = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", trunk)}
        out.append([idx, trunk, cell, size, None])
    target = {}
    for r in out:
        key = (r[1], r[2])
        if key not in target:
            free = [c for c in range(r[3]) if c not in used[r[1]]]
            if free:
                target[key] = free[0]
                used[r[1]].add(free[0])
            else:
                target[key] = None
        r[4] = target[key]
    return [(r[0], r[1], r[2], r[4]) for r in out]


# ---- self test ------------------------------------------------------------------------------------------------------------------------------
def self_test(cur):
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    cur.execute("USE [GameDB00]")
    pick = None
    for char, trunk, car, size in cur.execute(
            "SELECT L.CharacterID, L.InventoryItemIDX, L.CarIDX, V.CarInventorySize FROM dbo.RC_CarInventoryList AS L "
            "JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID "
            "WHERE L.InventoryType = 2 AND V.CarInventorySize BETWEEN 3 AND 200 ORDER BY CASE WHEN L.CharacterID = 12585 THEN 0 ELSE 1 END, L.CharacterID").fetchall():
        used = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", trunk)}
        free = [c for c in range(size) if c not in used]
        if len(free) >= 2:
            pick = (char, trunk, car, size, free[0], free[1])
            break
    if pick is None:
        raise RuntimeError("self-test: no trunk with two free cells")
    char, trunk, car, size, ca, cb = pick
    result["fixture (char, trunk, car, size, cells)"] = pick

    def exec_(sql, *args):
        s = run(cur, "SET NOCOUNT ON; DECLARE @rc int, @r tinyint = 99, @di int = -1; " + sql, *args)
        return tuple(s[-1][0])

    def add_row(cell, item):
        return int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                            "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                            "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, trunk, cell, item)[0][0][0])

    def cell_of(idx):
        return cur.execute("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", idx).fetchval()

    move = "EXEC @rc = dbo.MoveDealInventoryItem ?, ?, ?, ?, ?, 0, @r OUTPUT; SELECT @rc, @r"
    repl = "EXEC @rc = dbo.ReplaceDealInventoryItem ?, ?, ?, ?, ?, ?, 0, @r OUTPUT; SELECT @rc, @r"
    merge = "EXEC @rc = dbo.MergeDealInventoryItem ?, ?, ?, ?, ?, ?, 0, @r OUTPUT; SELECT @rc, @r"
    row_a = add_row(ca, DEAL_ITEM)
    row_out = add_row(size, DEAL_ITEM)          # a row already outside the trunk
    need("Move: to cell = size refused", exec_(move, trunk, ca, DEAL_ITEM, trunk, size), (1, 1))
    need("Move: to cell 255 refused", exec_(move, trunk, ca, DEAL_ITEM, trunk, 255), (1, 1))
    need("Move: from an outside cell refused", exec_(move, trunk, size, DEAL_ITEM, trunk, cb), (1, 1))
    need("Move: rows stayed", (cell_of(row_a), cell_of(row_out)), (ca, size))
    need("Replace: to cell = size refused", exec_(repl, trunk, ca, DEAL_ITEM, trunk, size, 0), (1, 1))
    need("Replace: from an outside cell refused", exec_(repl, trunk, size, DEAL_ITEM, trunk, ca, DEAL_ITEM), (1, 1))
    need("Merge: to cell = size -> RETURN 0, Result 1", exec_(merge, row_a, trunk, ca, DEAL_ITEM, trunk, size), (0, 1))
    need("Merge: from an outside cell -> Result 1", exec_(merge, row_out, trunk, size, DEAL_ITEM, trunk, ca), (0, 1))
    need("refusals changed nothing", (cell_of(row_a), cell_of(row_out)), (ca, size))
    need("Move: in range", exec_(move, trunk, ca, DEAL_ITEM, trunk, cb), (0, 0))
    need("Move: row now in the new cell", cell_of(row_a), cb)
    row_b = add_row(ca, DEAL_ITEM2)
    need("Replace: in range swap", exec_(repl, trunk, cb, DEAL_ITEM, trunk, ca, DEAL_ITEM2), (0, 0))
    need("Replace: cells swapped", (cell_of(row_a), cell_of(row_b)), (ca, cb))
    need("Merge: same cell -> (0, 0)", exec_(merge, row_a, trunk, ca, DEAL_ITEM, trunk, ca), (0, 0))
    sets = run(cur, "SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @c tinyint; EXEC dbo.GetTrunkItem ?, @t OUTPUT, @m OUTPUT, @c OUTPUT", trunk)
    rows = sets[0]
    need("GetTrunkItem: no row outside the trunk, the two in-range test rows are there",
         (all(r[1] < size for r in rows), {r[0] for r in rows if r[0] in (row_a, row_b)} == {row_a, row_b}, row_out in {r[0] for r in rows}), (True, True, False))
    cur_n = cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS G JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id = G.ItemID "
                        "WHERE G.CarInventoryIDX = ? AND D.type = 3 AND G.InventoryCellNo < ?", trunk, size).fetchval()
    out = run(cur, "SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @c tinyint; EXEC dbo.GetTrunkItem ?, @t OUTPUT, @m OUTPUT, @c OUTPUT; SELECT @t, @m, @c", trunk)
    need("GetTrunkItem OUT (type, max, current)", out[-1][0], (2, size, cur_n))
    # SetQuestReward_DealClient: the OUT value the caller passes in is 0 (the old body then inserted nothing)
    shop = cur.execute("SELECT TOP 1 DealShopID FROM GameDefinition.dbo.RC_GetDealShopList WHERE DealShopID NOT IN "
                       "(SELECT DealClientID FROM dbo.RC627_DealClient WHERE CharacterID = ?) ORDER BY DealShopID", char).fetchval()
    sq = "EXEC @rc = dbo.SetQuestReward_DealClient ?, ?, @di OUTPUT; SELECT @rc, @di"
    a = exec_("SET @di = 0; " + sq, char, shop)
    b = exec_("SET @di = 0; " + sq, char, shop)
    need("SetQuestReward_DealClient: OUT input 0 -> a row, idempotent", (a[0], a[1] > 0, a == b), (0, True, True))
    need("SetQuestReward_DealClient: row exists", cur.execute("SELECT COUNT(*) FROM dbo.RC627_DealClient WHERE CharacterID = ? AND DealClientID = ?", char, shop).fetchval(), 1)
    need("SetQuestReward_DealClient: unknown dealer -> RETURN 1, idx 0", exec_("SET @di = 7; " + sq, char, 99999999), (1, 0))
    need("SetDealClient: no row for the unknown dealer", cur.execute("SELECT COUNT(*) FROM dbo.RC627_DealClient WHERE DealClientID = 99999999").fetchval(), 0)
    # SetCarExtState with the 4th bit
    stored = cur.execute("SELECT ISNULL((SELECT CarExtState FROM dbo.RC627_CarExt WHERE CarIDX = ?), 0)", car).fetchval()
    bits = [b_ for b_ in (8, 4, 2, 1) if not stored & b_]
    if bits:
        bit = bits[0]
        key = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                           "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, 250, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                           "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, trunk, KEY_ITEM)[0][0][0])
        ext = "EXEC dbo.SetCarExtState ?, ?, ?, ?, ?, ?, ?"
        cur.execute(ext, car, char, key, key, KEY_ITEM, stored, bit)
        while cur.nextset():
            pass
        need("SetCarExtState: bit %d accepted, stored state |= bit" % bit,
             cur.execute("SELECT CarExtState FROM dbo.RC627_CarExt WHERE CarIDX = ?", car).fetchval(), stored | bit)
        need("SetCarExtState: key row consumed", cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", key).fetchval(), 0)
        key2 = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                            "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, 251, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                            "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, trunk, KEY_ITEM)[0][0][0])
        for label, value in (("bit 16 refused", 16), ("same bit again refused", bit)):
            try:
                cur.execute(ext, car, char, key2, key2, KEY_ITEM, stored | bit, value)
                while cur.nextset():
                    pass
                raise RuntimeError(f"self-test SetCarExtState {label}: no error")
            except pyodbc.Error:
                result["SetCarExtState " + label] = "error (as designed)"
        need("SetCarExtState: refusals kept the key row", cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", key2).fetchval(), 1)
    else:
        result["SetCarExtState"] = "skipped: all four bits already set on the fixture car"
    return result


def data_checks(cur, plan):
    need = {}
    need["trunk rows outside (reported ones stay)"] = cur.execute("SELECT COUNT(*) FROM (" + OUT_OF_RANGE.split(" ORDER BY")[0] + ") AS X").fetchval()
    need["cars CarLevel>1 with CarExp < table"] = cur.execute("SELECT COUNT(*) " + CAR_MISMATCH).fetchval()
    need["characters CharacterLevel>1 with CharacterExp < table"] = cur.execute("SELECT COUNT(*) " + CHAR_MISMATCH).fetchval()
    bad = []
    for shop, quest, _, _ in plan:
        k5 = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.QuestRewardList WHERE QuestID = ? AND tinyint2 = 5 AND int3 = ?", quest, shop).fetchval()
        k6 = cur.execute("SELECT COUNT(DISTINCT int3) FROM GameDefinition.dbo.QuestRewardList WHERE QuestID = ? AND tinyint2 = 6 AND int3 IN "
                         "(SELECT DealSellItem FROM GameDefinition.dbo.RC_GetDealSellItemList WHERE DealShopID = ?)", quest, shop).fetchval()
        total = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetDealSellItemList WHERE DealShopID = ?", shop).fetchval()
        lv = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetQuestList WHERE Int1 = ? AND Tinyint3 = 1 AND Tinyint5 = 1", quest).fetchval()
        if (k5, k6, lv) != (1, total, 1):
            bad.append((shop, quest, k5, k6, total, lv))
    need["dealers whose lowest quest lacks kind 5 / all kind 6 / level 1"] = bad
    return need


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
        print("== GameDB00 procedures:", ", ".join(f"{n}={'yes' if old_definition(cur, n) else 'MISSING'}" for n in PROCS))
        trunk = trunk_plan(cur)
        placed = [t for t in trunk if t[3] is not None]
        print(f"== trunk rows outside their trunk: {len(trunk)} (movable to a free cell: {len(placed)}, no free cell: {len(trunk) - len(placed)})")
        plan = quest_plan(cur)
        print(f"== deal quests: {len(plan)} dealers; reward rows to add: {sum(len(p[2]) for p in plan)} "
              f"(kind 5: {sum(1 for p in plan for r in p[2] if r[1] == 5)}, kind 6: {sum(1 for p in plan for r in p[2] if r[1] == 6)}); "
              f"quests whose level conditions change to 1/1: {sum(1 for p in plan if p[3])}")
        n_car = cur.execute("SELECT COUNT(*) " + CAR_MISMATCH).fetchval()
        n_char = cur.execute("SELECT COUNT(*) " + CHAR_MISMATCH).fetchval()
        print(f"== RC_CarInfo.CarExp rows to set to the table value: {n_car} (cars above the table are left: "
              f"{cur.execute('SELECT COUNT(*) FROM dbo.RC_CarInfo AS C JOIN GameDefinition.dbo.RC_CarLevelTable AS T ON T.CarLevel = C.CarLevel WHERE C.CarLevel > 1 AND C.CarExp > T.LevelExp').fetchval()})")
        print(f"== RC_CharacterInfo.CharacterExp rows to set to the table value: {n_char}")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in round21-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round21-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round21-fix-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for n in PROCS:
            text = old_definition(cur, n)
            if text:
                (target / f"GameDB00.{n}.sql").write_text(text, encoding="utf-8")
        cars = dump(cur, target / "RC_CarInfo-before.csv", "SELECT C.CarIDX, C.CarLevel, C.CarExp " + CAR_MISMATCH + " ORDER BY C.CarIDX")
        chars = dump(cur, target / "RC_CharacterInfo-before.csv", "SELECT C.CharacterID, C.CharacterLevel, C.CharacterExp " + CHAR_MISMATCH + " ORDER BY C.CharacterID")
        quests = [p[1] for p in plan]
        marks = ",".join("?" * len(quests))
        qrows = dump(cur, target / "RC_GetQuestList-before.csv", f"SELECT Int1, Tinyint3, Tinyint5 FROM GameDefinition.dbo.RC_GetQuestList WHERE Int1 IN ({marks}) ORDER BY Int1", *quests)
        dump(cur, target / "QuestRewardList-before.csv", f"SELECT QuestID, int1, tinyint2, int3, int4, tinyint5 FROM GameDefinition.dbo.QuestRewardList WHERE QuestID IN ({marks}) ORDER BY QuestID, int1", *quests)
        dump(cur, target / "trunk-rows-moved.csv", "SELECT G.InventoryItemIDX, G.CarInventoryIDX, G.InventoryCellNo FROM dbo.RC_GetInventoryItem AS G WHERE G.InventoryItemIDX IN ("
             + ",".join(str(t[0]) for t in trunk or [(0,)]) + ") ORDER BY 1")
        undo = ["-- Undo of install-round21-fix627.py --apply (servers stopped).  Procedures: run GameDB00.<proc>.sql of this folder with ALTER instead of CREATE.",
                "-- (SetQuestReward_DealClient and SetCarExtState were CREATE PROCEDURE before; the old texts are in this folder.)",
                "USE [GameDB00]"]
        undo += [f"UPDATE dbo.RC_CarInfo SET CarExp = {r[2]} WHERE CarIDX = {r[0]};" for r in cars]
        undo += [f"UPDATE dbo.RC_CharacterInfo SET CharacterExp = {r[2]} WHERE CharacterID = {r[0]};" for r in chars]
        undo += [f"UPDATE dbo.RC_GetInventoryItem SET InventoryCellNo = {t[2]} WHERE InventoryItemIDX = {t[0]};" for t in placed]
        undo += ["USE [GameDefinition]"]
        undo += [f"UPDATE dbo.RC_GetQuestList SET Tinyint3 = {r[1]}, Tinyint5 = {r[2]} WHERE Int1 = {r[0]};" for r in qrows]
        for shop, quest, rows, _ in plan:
            for int1, kind, value in rows:
                undo.append(f"DELETE dbo.QuestRewardList WHERE QuestID = {quest} AND int1 = {int1} AND tinyint2 = {kind} AND int3 = {value};")
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target)

        for text, _ in parts:
            cur.execute(text)
        cur.execute("SAVE TRANSACTION round21_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION round21_selftest")
        # data
        for t in placed:
            cur.execute("UPDATE dbo.RC_GetInventoryItem SET InventoryCellNo = ? WHERE InventoryItemIDX = ?", t[3], t[0])
        for shop, quest, rows, _ in plan:
            for int1, kind, value in rows:
                cur.execute("INSERT GameDefinition.dbo.QuestRewardList (QuestID, int1, tinyint2, int3, int4, tinyint5) VALUES (?, ?, ?, ?, 0, 0)", quest, int1, kind, value)
        cur.execute(f"UPDATE GameDefinition.dbo.RC_GetQuestList SET Tinyint3 = 1, Tinyint5 = 1 WHERE Int1 IN ({marks}) AND (Tinyint3 <> 1 OR Tinyint5 <> 1)", *quests)
        cur.execute("UPDATE C SET CarExp = T.LevelExp " + CAR_MISMATCH)
        print("cars set:", cur.rowcount)
        cur.execute("UPDATE C SET CharacterExp = T.LevelExp " + CHAR_MISMATCH)
        print("characters set:", cur.rowcount)
        checks = data_checks(cur, plan)
        print("data checks:", checks)
        if checks["cars CarLevel>1 with CarExp < table"] or checks["characters CharacterLevel>1 with CharacterExp < table"] or checks[
                "dealers whose lowest quest lacks kind 5 / all kind 6 / level 1"] or checks["trunk rows outside (reported ones stay)"] != len(trunk) - len(placed):
            raise RuntimeError("data checks failed")
        left = cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryCellNo IN (250, 251) AND ItemID = ?", KEY_ITEM).fetchval()
        if left:
            raise RuntimeError(f"self-test left {left} rows")
        conn.commit()
        print("committed.  Restart the GameServer (quest definitions are read at start).")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
