"""Inventory cell range (2026-11-26; specs-20261125/round23-dealer-ui-garage-range.md sections 2 and 3).  SQL: inventory-range-fix627.sql.

  GameDB00   function  RC627_InventoryCapacity                       (new)
  GameDB00   procedures GetInventoryItem, MoveCarInventoryItem, ReplaceCarInventoryItem, OverwriteCarInventoryItem, MergeCarInventoryItem,
                        RC627_GrantInventoryReward                    (CREATE OR ALTER)
  No data is changed.  Rows already outside their inventory stay in the table; GetInventoryItem stops sending them.

    python install-inventory-range-fix627.py              # READ-ONLY (same as --dry-run): plan, out-of-range row counts, parse-only syntax check
    python install-inventory-range-fix627.py --apply      # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-inventory-range-<stamp>/  (old procedure definitions, out-of-range-rows.csv, undo.sql).
--apply then runs a self-test inside a SAVEPOINT that is rolled back and commits only if everything passes.
The GameServer reads no definition of these at start, so a restart is not needed, but do not install while it runs.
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
SQL = RUN / "inventory-range-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = ("GetInventoryItem", "MoveCarInventoryItem", "ReplaceCarInventoryItem", "OverwriteCarInventoryItem", "MergeCarInventoryItem", "RC627_GrantInventoryReward")
FUNCTION = "RC627_InventoryCapacity"

# every inventory of every racer with its kind and cell count (the same rule as the function, without the priority between kinds)
CAPS = ("SELECT C.CharacterID, C.GarageIDX AS Idx, 2 AS Kind, C.InventorySize AS Cap FROM dbo.RC_CharacterInfo AS C WHERE C.GarageIDX IS NOT NULL "
        "UNION ALL SELECT W.CharacterID, W.InventoryIDX, 3, C.InventorySize FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = W.CharacterID "
        "UNION ALL SELECT L.CharacterID, L.InventoryItemIDX, L.InventoryType, CASE WHEN L.InventoryType = 10 THEN CASE WHEN C.CharacterLevel > 30 THEN 30 WHEN C.CharacterLevel < 1 THEN 1 ELSE C.CharacterLevel END ELSE 30 END "
        "FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CharacterInfo AS C ON C.CharacterID = L.CharacterID WHERE L.InventoryType BETWEEN 10 AND 15 "
        "UNION ALL SELECT L.CharacterID, L.InventoryItemIDX, L.InventoryType, CASE WHEN L.InventoryType = 1 THEN 48 ELSE V.CarInventorySize END "
        "FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX AND V.CharacterID = L.CharacterID WHERE L.InventoryType NOT BETWEEN 10 AND 15")
ROWS = ("SELECT K.Kind, G.InventoryItemIDX, G.CharacterID, G.CarInventoryIDX, G.InventoryCellNo, G.ItemID, K.Cap "
        "FROM dbo.RC_GetInventoryItem AS G LEFT JOIN (" + CAPS + ") AS K ON K.CharacterID = G.CharacterID AND K.Idx = G.CarInventoryIDX")
KIND_NAME = {1: "equipped", 2: "garage / trunk", 3: "warehouse", 10: "racer-level", 11: "expansion 11", 12: "expansion 12", 13: "expansion 13", 14: "expansion 14", 15: "expansion 15", None: "no owner / other container"}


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


def out_of_range(cur):
    """[(kind, row id, char, inventory, cell, item, cap)] rows whose cell >= the cap of their inventory; rows of unknown containers are counted apart."""
    rows = [tuple(r) for r in cur.execute(ROWS).fetchall()]
    return rows, [r for r in rows if r[6] is not None and r[4] >= r[6]]


# ---- self test ------------------------------------------------------------------------------------------------------------------------------
def self_test(cur):
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    cur.execute("USE [GameDB00]")
    cand = [tuple(r) for r in cur.execute(
        "SELECT C.CharacterID, C.GarageIDX, C.InventorySize, W.InventoryIDX, E.InventoryItemIDX, T.InventoryItemIDX, T10.InventoryItemIDX, C.CharacterLevel "
        "FROM dbo.RC_CharacterInfo AS C JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID "
        "JOIN dbo.RC_CarInventoryList AS E ON E.CharacterID = C.CharacterID AND E.InventoryType = 1 "
        "JOIN dbo.RC_CarInventoryList AS T10 ON T10.CharacterID = C.CharacterID AND T10.InventoryType = 10 "
        "LEFT JOIN dbo.RC_CarInventoryList AS T ON T.CharacterID = C.CharacterID AND T.CarIDX = E.CarIDX AND T.InventoryType = 2 "
        "WHERE C.InventorySize BETWEEN 6 AND 200 ORDER BY CASE WHEN C.CharacterID = 12585 THEN 0 ELSE 1 END, C.CharacterID").fetchall()]
    if not cand:
        raise RuntimeError("self-test: no racer with garage, warehouse, equipped and racer-level inventories")
    def n_free(inv, cap):
        used = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", inv)}
        return len([c for c in range(min(cap, 255)) if c not in used])

    # the test needs room: >= 14 free garage cells, 3 warehouse, 2 equipped, 1 racer-level cell
    picked = [c for c in cand if n_free(c[1], c[2]) >= 14 and n_free(c[3], c[2]) >= 3 and n_free(c[4], 48) >= 2 and n_free(c[6], min(max(c[7], 1), 30)) >= 1]
    if not picked:
        raise RuntimeError("self-test: no racer with enough free cells")
    char, garage, gsize, wh, eq, trunk, t10, level = picked[0]
    result["fixture (char, garage, size, warehouse, equipped, trunk, type10, level)"] = picked[0]
    stack_item = cur.execute("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt = 5 ORDER BY id").fetchval()
    plain_item = cur.execute("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt <= 1 ORDER BY id").fetchval()
    other_item = cur.execute("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt <= 1 AND id > ? ORDER BY id", plain_item).fetchval()
    foreign_garage = cur.execute("SELECT TOP 1 GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID <> ? AND GarageIDX IS NOT NULL", char).fetchval()

    def free(inv, cap, n):
        used = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", inv)}
        cells = [c for c in range(min(cap, 255)) if c not in used]
        if len(cells) < n:
            raise RuntimeError(f"self-test: inventory {inv} has fewer than {n} free cells")
        return cells[:n]

    def add_row(inv, cell, item):
        return int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                            "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                            "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, inv, cell, item)[0][0][0])

    def where(idx):
        return tuple(cur.execute("SELECT CarInventoryIDX, InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", idx).fetchone() or (None, None))

    def rows_in(inv, cell):
        return cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", inv, cell).fetchval()

    def exec_(sql, *args):
        s = run(cur, "SET NOCOUNT ON; DECLARE @rc int, @r int = 99; " + sql + "; SELECT @rc, @r", *args)
        return tuple(s[-1][0])

    move = "EXEC @rc = dbo.MoveCarInventoryItem ?, ?, ?, ?, ?, ?, ?, @r OUTPUT"
    repl = "EXEC @rc = dbo.ReplaceCarInventoryItem ?, ?, ?, ?, ?, ?, ?, ?, @r OUTPUT"
    merge = "EXEC @rc = dbo.MergeCarInventoryItem ?, ?, ?, ?, ?, ?, ?, ?, @r OUTPUT"
    over = "EXEC @rc = dbo.OverwriteCarInventoryItem ?, ?, ?, ?, ?, ?, @r OUTPUT"

    # 1  the function
    cap = lambda c, i: tuple(cur.execute("SELECT InventoryType, Capacity FROM dbo.RC627_InventoryCapacity(?, ?)", c, i).fetchone() or (None, None))
    need("capacity: garage", cap(char, garage), (2, gsize))
    need("capacity: warehouse", cap(char, wh), (3, gsize))
    need("capacity: equipped", cap(char, eq), (1, 48))
    need("capacity: racer-level", cap(char, t10), (10, min(max(level, 1), 30)))
    if trunk is not None:
        need("capacity: trunk", cap(char, trunk), (2, cur.execute("SELECT V.CarInventorySize FROM dbo.RC_CarInventoryList AS L JOIN dbo.RC_CarInfo AS V ON V.CarIDX = L.CarIDX WHERE L.InventoryItemIDX = ?", trunk).fetchval()))
    need("capacity: another racer's garage -> no row", cap(char, foreign_garage), (None, None))
    need("capacity: unknown id -> no row", cap(char, 987654321), (None, None))

    # 2  GetInventoryItem hides rows outside
    inside = free(garage, gsize, 6)
    r_in = add_row(garage, inside[0], plain_item)
    r_edge = add_row(garage, gsize - 1, plain_item) if gsize - 1 not in inside else None
    r_out = add_row(garage, gsize, plain_item)
    r_far = add_row(garage, 250, plain_item)
    cur.execute("SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @n tinyint, @r tinyint; EXEC dbo.GetInventoryItem ?, ?, @t OUTPUT, @m OUTPUT, @n OUTPUT, @r OUTPUT; SELECT @t, @m, @n, @r", char, garage)
    listed = [tuple(r) for r in cur.fetchall()]
    ncols = len(cur.description)
    cur.nextset()
    out = tuple(cur.fetchone())
    need("GetInventoryItem: 11 columns", ncols, 11)
    need("GetInventoryItem: no listed cell >= size, the in-range test row is listed, the two outside rows are not",
         (all(r[1] < gsize for r in listed), r_in in {r[0] for r in listed}, r_out in {r[0] for r in listed} or r_far in {r[0] for r in listed}), (True, True, False))
    need("GetInventoryItem: OUT (type, max, current = listed rows, result)", out, (2, gsize, len(listed), 0))
    try:
        cur.execute("DECLARE @t tinyint, @m tinyint, @n tinyint, @r tinyint; EXEC dbo.GetInventoryItem ?, ?, @t OUTPUT, @m OUTPUT, @n OUTPUT, @r OUTPUT", char, foreign_garage)
        while cur.nextset():
            pass
        raise RuntimeError("self-test GetInventoryItem foreign garage: no error")
    except pyodbc.Error:
        result["GetInventoryItem: foreign garage throws"] = "error (as before)"

    # 3  Move
    c1, c2, c3, c4, c5 = inside[1:6]
    a = add_row(garage, c1, plain_item)
    need("Move: to cell = size refused", exec_(move, char, garage, c1, plain_item, garage, gsize, 0), (1, 1))
    need("Move: to cell 255 / 300 refused", (exec_(move, char, garage, c1, plain_item, garage, 255, 0), exec_(move, char, garage, c1, plain_item, garage, 300, 0)), ((1, 1), (1, 1)))
    need("Move: from an outside cell refused", exec_(move, char, garage, gsize, plain_item, garage, c2, 0), (1, 1))
    need("Move: to equipped cell 48 refused", exec_(move, char, garage, c1, plain_item, eq, 48, 0), (1, 1))
    need("Move: to another racer's garage refused", exec_(move, char, garage, c1, plain_item, foreign_garage, 0, 0), (1, 1))
    need("Move: refusals changed nothing", (where(a), where(r_out)), ((garage, c1), (garage, gsize)))
    need("Move: in range", (exec_(move, char, garage, c1, plain_item, garage, c2, 0), where(a)), ((0, 0), (garage, c2)))
    e_cell = free(eq, 48, 2)
    need("Move: into the equipped inventory, cell 47 or free", (exec_(move, char, garage, c2, plain_item, eq, e_cell[0], 0), where(a)), ((0, 0), (eq, e_cell[0])))
    need("Move: same place", exec_(move, char, eq, e_cell[0], plain_item, eq, e_cell[0], 0), (0, 0))
    s = [add_row(garage, c3, stack_item) for _ in range(3)]
    need("Move: a stack cannot go into an equipped cell", (exec_(move, char, garage, c3, stack_item, eq, e_cell[1], 0), where(s[0])), ((1, 1), (garage, c3)))
    need("Move: the whole stack moves", (exec_(move, char, garage, c3, stack_item, garage, c4, 0), rows_in(garage, c4), rows_in(garage, c3)), ((0, 0), 3, 0))

    # 4  Replace
    b = add_row(garage, c5, other_item)
    need("Replace: to cell = size refused", exec_(repl, char, garage, c5, other_item, garage, gsize, 0, 0), (1, 1))
    need("Replace: destination holds another item than ToItemID", exec_(repl, char, garage, c5, other_item, garage, c4, plain_item, 0), (1, 1))
    need("Replace: swap with the equipped single row",
         (exec_(repl, char, garage, c5, other_item, eq, e_cell[0], plain_item, 0), where(b), where(a)), ((0, 0), (eq, e_cell[0]), (garage, c5)))
    need("Replace: a stack cannot swap into the equipped inventory", exec_(repl, char, garage, c4, stack_item, eq, e_cell[0], other_item, 0), (1, 1))

    # 5  Merge (RETURN 0, @Result 1 = refusal)
    m1 = add_row(wh, free(wh, gsize, 1)[0], stack_item)
    m1_cell = where(m1)[1]
    need("Merge: serial of another cell -> Result 1", exec_(merge, char, m1, wh, m1_cell + 1 if m1_cell + 1 < gsize else 0, stack_item, garage, c3, 5), (0, 1))
    need("Merge: other item named -> Result 1", exec_(merge, char, m1, wh, m1_cell, plain_item, garage, c3, 5), (0, 1))
    need("Merge: to cell = size -> Result 1", exec_(merge, char, m1, wh, m1_cell, stack_item, garage, gsize, 5), (0, 1))
    need("Merge: to cell 255 -> Result 1", exec_(merge, char, m1, wh, m1_cell, stack_item, garage, 255, 5), (0, 1))
    need("Merge: onto another item -> Result 1", exec_(merge, char, m1, wh, m1_cell, stack_item, garage, c5, 5), (0, 1))
    need("Merge: onto a full stack (5 rows) -> Result 1",
         (lambda: ([add_row(garage, c3, stack_item) for _ in range(5)], exec_(merge, char, m1, wh, m1_cell, stack_item, garage, c3, 5))[1])(), (0, 1))
    need("Merge: refusals changed nothing", where(m1), (wh, m1_cell))
    need("Merge: into the equipped inventory, occupied cell -> Result 1", exec_(merge, char, m1, wh, m1_cell, stack_item, eq, e_cell[0], 5), (0, 1))
    c6 = free(garage, gsize, 1)[0]
    need("Merge: empty cell ok", (exec_(merge, char, m1, wh, m1_cell, stack_item, garage, c6, 5), where(m1)), ((0, 0), (garage, c6)))
    m2 = add_row(wh, m1_cell, stack_item)
    need("Merge: same item below the limit ok", (exec_(merge, char, m2, wh, m1_cell, stack_item, garage, c6, 0), where(m2), rows_in(garage, c6)), ((0, 0), (garage, c6), 2))
    need("Merge: same place", exec_(merge, char, m2, garage, c6, stack_item, garage, c6, 5), (0, 0))
    m3 = add_row(wh, m1_cell, plain_item)
    m4 = add_row(garage, free(garage, gsize, 1)[0], plain_item)
    need("Merge: non-stackable onto the same item -> Result 1", exec_(merge, char, m3, wh, m1_cell, plain_item, garage, where(m4)[1], 1), (0, 1))

    # 6  Overwrite
    p1 = add_row(garage, free(garage, gsize, 1)[0], plain_item)
    need("Overwrite: to cell 48 refused", exec_(over, p1, garage, where(p1)[1], plain_item, eq, 48), (1, 1))
    need("Overwrite: from an empty cell refused", exec_(over, p1, garage, free(garage, gsize, 1)[0], plain_item, eq, e_cell[0]), (1, 1))
    need("Overwrite: refusals kept both rows", (where(p1)[0], where(b)[0]), (garage, eq))
    p1_cell = where(p1)[1]
    need("Overwrite: in range replaces the row of the destination", (exec_(over, p1, garage, p1_cell, plain_item, eq, e_cell[0]), where(p1), where(b)), ((0, 0), (eq, e_cell[0]), (None, None)))

    # 7  Grant
    def grant(inv, item, n, pref):
        return int(run(cur, "SET NOCOUNT ON; DECLARE @g int; EXEC dbo.RC627_GrantInventoryReward ?, ?, ?, ?, ?, @g OUTPUT; SELECT @g", char, inv, item, n, pref)[-1][0][0])

    g_cell = free(garage, gsize, 1)[0]
    need("Grant: garage, preferred cell", (grant(garage, plain_item, 1, g_cell), rows_in(garage, g_cell)), (1, 1))
    t10_cap = min(max(level, 1), 30)
    t10_free = len(free(t10, t10_cap, 1)) and (t10_cap - cur.execute("SELECT COUNT(DISTINCT InventoryCellNo) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", t10).fetchval())
    need("Grant: racer-level inventory gets exactly the free cells (never beyond its size)",
         (grant(t10, plain_item, t10_cap + 5, 0), cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo >= ?", t10, t10_cap).fetchval()), (t10_free, 0))
    need("Grant: another racer's garage grants nothing", grant(foreign_garage, plain_item, 1, 0), 0)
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
        print("== GameDB00 procedures:", ", ".join(f"{n}={'yes' if old_definition(cur, n) else 'MISSING'}" for n in PROCS),
              f"| function {FUNCTION}={'yes' if old_definition(cur, FUNCTION) else 'not yet'}")
        rows, bad = out_of_range(cur)
        print(f"== RC_GetInventoryItem rows: {len(rows)}; outside the cells of their inventory: {len(bad)}")
        by_kind = {}
        for r in rows:
            k = by_kind.setdefault(r[0], [0, 0, 0])
            k[0] += 1
            if r[6] is not None and r[4] >= r[6]:
                k[1] += 1
        for kind in sorted(by_kind, key=lambda x: (x is None, x)):
            print(f"   {KIND_NAME.get(kind, kind)!s:28} rows {by_kind[kind][0]:5}   outside {by_kind[kind][1]}")
        for r in bad[:20]:
            print("   outside row: kind %s item-row %s racer %s inventory %s cell %s item %s (size %s)" % r)
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in inventory-range-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-inventory-range-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-inventory-range-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for n in PROCS:
            text = old_definition(cur, n)
            if text:
                (target / f"GameDB00.{n}.sql").write_text(text, encoding="utf-8")
        with (target / "out-of-range-rows.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            writer.writerow(["Kind", "InventoryItemIDX", "CharacterID", "CarInventoryIDX", "InventoryCellNo", "ItemID", "Cap"])
            writer.writerows(bad)
        undo = ["-- Undo of install-inventory-range-fix627.py --apply (servers stopped).  Run each GameDB00.<proc>.sql of this folder with ALTER instead of CREATE,",
                "-- then:  DROP FUNCTION dbo.RC627_InventoryCapacity   (only after every procedure above has its old text again).",
                "-- No data was changed by the installer."]
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target)
        for text, _ in parts:
            cur.execute(text)
        cur.execute("SAVE TRANSACTION inventory_range_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION inventory_range_selftest")
        rows2, bad2 = out_of_range(cur)
        if len(rows2) != len(rows) or len(bad2) != len(bad):
            raise RuntimeError(f"self-test left rows behind: {len(rows2)} rows / {len(bad2)} outside, before {len(rows)} / {len(bad)}")
        conn.commit()
        print("committed.  No restart needed.  Rows outside their inventory are still in the table (hidden by GetInventoryItem, refused by the move procedures).")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
