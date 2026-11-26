"""Round 26 N4: conversion / cooking window (specs-20261125/round26-item-cook-window.md sections 4 and 5).  SQL: round26-cook-inventory-fix627.sql.

  GameDB00  function    RC627_InventoryCapacity     type 3 (the conversion / cooking RESULT container) -> 3 cells         (CREATE OR ALTER)
  GameDB00  procedures  GetCarInventoryList         type 3 row, Capacity column -> 3                                       (CREATE OR ALTER)
                        ApplyItemTransform627       size of the type 3 container -> 3                                      (CREATE OR ALTER)
  GameDB00  data        every item row in a type 3 container (RC627_CharacterWarehouse.InventoryIDX) moves, cell by cell, into the same racer's warehouse:
                        types 10, 11 .. 15 first, then the garage, lowest empty cell first.  Only CarInventoryIDX and InventoryCellNo change.  What finds no
                        empty cell stays in the type 3 container (nothing is deleted) and is reported.

    python install-round26-cook-inventory-fix627.py              # READ-ONLY (same as --dry-run): plan, destinations, parse-only syntax check
    python install-round26-cook-inventory-fix627.py --apply      # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-round26-cook-<stamp>/  (old definitions, cook-container-rows-before.csv = every row of every type 3
container, move-plan.csv, undo.sql; after the move also leftover-rows.csv when something found no cell).
--apply then runs a self-test inside a SAVEPOINT that is rolled back (a temporary racer made with AddCharacter: capacity 3, GetCarInventoryList, GetInventoryItem,
ApplyItemTransform627 sizes, the move with exact destinations, the shortage case, a second pass that changes nothing) and commits only if everything passes.
The procedures are read per call; no GameServer restart is needed, but do not install while the servers run.
"""
import argparse
import csv
import datetime
import decimal
import re
import subprocess
import uuid
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "round26-cook-inventory-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = (("GameDB00", "GetCarInventoryList"), ("GameDB00", "ApplyItemTransform627"))
FUNCTION = "RC627_InventoryCapacity"

# every row of every type 3 container
COOK_ROWS = ("SELECT I.* FROM dbo.RC_GetInventoryItem AS I JOIN dbo.RC627_CharacterWarehouse AS W "
             "ON W.InventoryIDX = I.CarInventoryIDX AND W.CharacterID = I.CharacterID ORDER BY I.InventoryItemIDX")
SNAPSHOT = ("SELECT (SELECT COUNT(*) FROM dbo.RC_GetInventoryItem), "
            "(SELECT CHECKSUM_AGG(CHECKSUM(InventoryItemIDX, CarInventoryIDX, InventoryCellNo, ItemID)) FROM dbo.RC_GetInventoryItem), "
            "(SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT COUNT(*) FROM dbo.RC_CarInventoryList), (SELECT COUNT(*) FROM dbo.RC627_CharacterWarehouse), "
            "(SELECT COUNT(*) FROM dbo.RC_CarInfo)")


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


def split_file():
    """(code batches, data batches); a batch is (text, is_use)."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    cut = re.search(r"^-- @@DATA\b", text, flags=re.M)
    if cut is None:
        raise SystemExit(f"{SQL.name} has no '-- @@DATA' marker")
    out = []
    for chunk in (text[:cut.start()], text[cut.start():]):
        part = []
        for raw in re.split(r"^GO\s*$", chunk, flags=re.M):
            body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
            if body:
                part.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
        out.append(part)
    return out[0], out[1]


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
                       "WHERE o.name = ? AND o.schema_id = SCHEMA_ID('dbo')", name).fetchval()


def lit(v):
    if v is None:
        return "NULL"
    if isinstance(v, bool):
        return "1" if v else "0"
    if isinstance(v, (int, float, decimal.Decimal)):
        return str(v)
    if isinstance(v, datetime.datetime):
        return f"CONVERT(datetime, '{v.strftime('%Y-%m-%dT%H:%M:%S.%f')[:-3]}', 126)"
    return "N'" + str(v).replace("'", "''") + "'"


def write_csv(path, cols, rows):
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows(rows)


def move_batch(data):
    for text, is_use in data:
        if not is_use and "@@PLAN-END" in text:
            return text
    raise SystemExit("no move batch (@@PLAN-END) in the SQL file")


def plan_of(cur, data):
    """The destinations the move batch would choose now (SELECT-only: the batch up to the marker, then a SELECT of its table variable)."""
    text = move_batch(data).split("-- @@PLAN-END")[0] + "\nSELECT CharacterID, SrcIDX, SrcCell, DstIDX, DstType, DstCell FROM @Map ORDER BY CharacterID, SrcCell;"
    return [tuple(r) for r in run(cur, text)[-1]]


def apply_move(cur, data):
    """Runs the move batch; returns (moved rows, moved cells, rows left in type 3 containers)."""
    return tuple(run(cur, move_batch(data))[-1][0])


def cook_rows(cur):
    cols = [r[0] for r in cur.execute("SELECT name FROM sys.columns WHERE object_id = OBJECT_ID('dbo.RC_GetInventoryItem') ORDER BY column_id").fetchall()]
    return cols, [tuple(r) for r in cur.execute(COOK_ROWS).fetchall()]


# ---- generic procedure call (parameters read from sys.parameters; unnamed ones get a neutral value) --------------------------------------------------
INT_TYPES = ("int", "bigint", "smallint", "tinyint", "bit")


def call(cur, db, name, **over):
    params = [tuple(r) for r in cur.execute(
        f"SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM {db}.sys.parameters AS p JOIN {db}.sys.types AS t ON t.user_type_id = p.user_type_id "
        f"WHERE p.object_id = OBJECT_ID('{db}.dbo.{name}') ORDER BY p.parameter_id").fetchall()]
    decl, args, values, outs = [], [], [], []
    for pname, tname, maxlen, prec, scale, is_out in params:
        key = pname[1:]
        if is_out:
            if tname in ("nvarchar", "varchar"):
                t = f"{tname}({'max' if maxlen == -1 else (maxlen // 2 if tname == 'nvarchar' else maxlen)})"
            elif tname in ("decimal", "numeric"):
                t = f"decimal({prec},{scale})"
            else:
                t = tname
            decl.append(f"@o_{key} {t}")
            args.append(f"{pname} = @o_{key} OUTPUT")
            outs.append(key)
            continue
        if key in over:
            v = over.pop(key)
        elif tname in INT_TYPES + ("real", "float", "decimal"):
            v = 0
        elif tname in ("nvarchar", "varchar"):
            v = ""
        elif tname in ("smalldatetime", "datetime"):
            v = datetime.datetime(2079, 6, 6)
        else:
            raise RuntimeError(f"call {name}: no neutral value for {pname} {tname}")
        args.append(f"{pname} = ?")
        values.append(v)
    if over:
        raise RuntimeError(f"call {name}: unknown parameters {sorted(over)}")
    stmt = "SET NOCOUNT ON; " + ("DECLARE " + ", ".join(decl) + "; " if decl else "") + f"EXEC {db}.dbo.{name} " + ", ".join(args) + "; " + \
           ("SELECT " + ", ".join(f"@o_{k}" for k in outs) if outs else "SELECT 0")
    sets = run(cur, stmt, *values)
    last = sets[-1][0] if sets else ()
    return sets[:-1], dict(zip(outs, last))


# ---- self test ------------------------------------------------------------------------------------------------------------------------------------
def self_test(cur, data, real_chars):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *args):
        return cur.execute(sql, *args).fetchval()

    def where(idx):
        return tuple(cur.execute("SELECT CarInventoryIDX, InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", idx).fetchone() or (None, None))

    cur.execute("USE [GameDB00]")
    acct = val("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    if acct is None:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the temporary racer on")
    stack_item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt = 5 ORDER BY id")
    plain_item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt <= 1 ORDER BY id")
    other_item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE MaxStackCnt <= 1 AND id > ? ORDER BY id", plain_item)
    tag = uuid.uuid4().hex[:8]

    # the temporary racer: level 5 (type 10 holds 5 cells), garage 30 cells, a type 3 container, an extra type 11 inventory
    _, o = call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName="R26" + tag, CarName="R26c" + tag, CarId=803, InventorySize=30,
                CarInventorySize=3, CarFuelQuantity=100.0)
    char = o["CharacterID"]
    need("AddCharacter: a racer", char > 0, True)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterLevel = 5 WHERE CharacterID = ?", char)
    garage = val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", char)
    wh = val("SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse WHERE CharacterID = ?", char)
    t10 = val("SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList WHERE CharacterID = ? AND InventoryType = 10", char)
    t11 = int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_CarInventoryList (CharacterID, CarIDX, InventoryType) VALUES (?, ?, 11); SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, garage)[0][0][0])
    need("fixture: garage, type 3 container, type 10 and type 11 inventories exist, all different", (all(v is not None and v > 0 for v in (garage, wh, t10, t11)), len({garage, wh, t10, t11})), (True, 4))
    need("fixture: the new racer starts with an empty garage, type 3, type 10 and type 11",
         val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX IN (?, ?, ?, ?)", garage, wh, t10, t11), 0)

    def add_row(inv, cell, item):
        return int(run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                            "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                            "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, inv, cell, item)[0][0][0])

    # 1  capacity of every kind of inventory
    cap = lambda i: tuple(cur.execute("SELECT InventoryType, Capacity FROM dbo.RC627_InventoryCapacity(?, ?)", char, i).fetchone() or (None, None))
    need("capacity: type 3 = 3, garage 30, type 10 = level 5, type 11 = 30", (cap(wh), cap(garage), cap(t10), cap(t11)), ((3, 3), (2, 30), (10, 5), (11, 30)))

    # 2  GetCarInventoryList: the type 3 row says 3, the other rows keep their numbers; four columns as before
    sets, o = call(cur, "GameDB00", "GetCarInventoryList", CharacterID=char, CarIDX=garage)
    listed = {r[1]: r for r in sets[0]}
    need("GetCarInventoryList: Result 0, 4 columns, type 3 row = the container with capacity 3, garage 30, type 10 = 5, type 11 = 30",
         (o["Result"], len(sets[0][0]), listed[3][0] == wh, listed[3][2], listed[2][2], listed[10][2], listed[11][2]), (0, 4, True, 3, 30, 5, 30))

    # 3  ApplyItemTransform627: the type 3 container as destination takes cells 0..2 only
    mat = add_row(garage, 20, plain_item)

    def transform(cell):
        s = run(cur, "SET NOCOUNT ON; DECLARE @m dbo.RC627_TransformMaterials, @p dbo.RC627_TransformProducts, @money int, @r tinyint; "
                     "INSERT @m VALUES (0, ?, 20, ?, NULL); INSERT @p VALUES (0, ?, 1, ?, 0, 0, 0, 0, 0, 0); "
                     "EXEC dbo.ApplyItemTransform627 ?, 0, ?, ?, @m, @p, @money OUTPUT, @r OUTPUT; SELECT @r",
                plain_item, mat, cell, other_item, char, garage, wh)
        return s[-1][0][0]
    r3 = transform(3)
    kept = where(mat)
    r2 = transform(2)
    need("ApplyItemTransform627: result cell 3 refused and the material kept; cell 2 accepted, material consumed, one product row in the type 3 container cell 2",
         (r3, kept, r2, where(mat), val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = 2 AND ItemID = ?", wh, other_item)),
         (1, (garage, 20), 0, (None, None), 1))
    cur.execute("DELETE FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", wh)

    # 4  rows in the type 3 container: cell 0 twice (a stack), 1, 2, 5, 9.  Type 10 already holds cells 0 and 2.
    groups = [(0, [add_row(wh, 0, stack_item), add_row(wh, 0, stack_item)]), (1, [add_row(wh, 1, plain_item)]), (2, [add_row(wh, 2, other_item)]),
              (5, [add_row(wh, 5, plain_item)]), (9, [add_row(wh, 9, other_item)])]
    add_row(t10, 0, plain_item)
    add_row(t10, 2, plain_item)
    cur.execute("SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @n tinyint, @r tinyint; EXEC dbo.GetInventoryItem ?, ?, @t OUTPUT, @m OUTPUT, @n OUTPUT, @r OUTPUT; SELECT @t, @m, @n, @r", char, wh)
    sent = [tuple(r) for r in cur.fetchall()]
    cur.nextset()
    out = tuple(cur.fetchone())
    need("GetInventoryItem on the type 3 container: only cells 0..2 are sent, OUT (type 3, max 3, current 4, result 0)", ([r[1] for r in sent], out), ([0, 0, 1, 2], (3, 3, 4, 0)))

    def free_slots():
        """empty cells of type 10 (5 cells), type 11 (30), garage (30), in the order the move uses (the rule restated here, not read from the batch)."""
        slots = []
        for inv, size, typ in ((t10, 5, 10), (t11, 30, 11), (garage, 30, 2)):
            used = {r[0] for r in cur.execute("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", inv).fetchall()}
            slots += [(inv, c) for c in range(size) if c not in used]
        return slots

    def check_move(groups, label):
        expected = free_slots()
        snap = tuple(cur.execute(SNAPSHOT).fetchone())
        total_before = val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = ?", char)
        moved_rows, moved_cells, left = apply_move(cur, data)
        n_move = min(len(groups), len(expected))
        want_rows = sum(len(g[1]) for g in groups[:n_move])
        need(f"{label}: moved rows / moved cells / rows left in the type 3 container", (moved_rows, moved_cells, left_for_char(left)), (want_rows, n_move, sum(len(g[1]) for g in groups[n_move:])))
        for k, (cell, ids) in enumerate(groups[:n_move]):
            need(f"{label}: source cell {cell} -> {expected[k]} with all its rows", [where(i) for i in ids], [expected[k]] * len(ids))
            need(f"{label}: destination {expected[k]} holds exactly those rows", val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", *expected[k]), len(ids))
        for cell, ids in groups[n_move:]:
            need(f"{label}: source cell {cell} found no empty cell and stayed", [where(i) for i in ids], [(wh, cell)] * len(ids))
        need(f"{label}: no row lost or made", val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = ?", char), total_before)
        need(f"{label}: rows left in the type 3 container", val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", wh), sum(len(g[1]) for g in groups[n_move:]))
        snap1 = tuple(cur.execute(SNAPSHOT).fetchone())
        again = apply_move(cur, data)
        need(f"{label}: second run moves nothing and changes nothing", (again[0], again[1], tuple(cur.execute(SNAPSHOT).fetchone()) == snap1), (0, 0, True))
        return snap

    base_left = val("SELECT COUNT(*) FROM dbo.RC627_CharacterWarehouse AS W JOIN dbo.RC_GetInventoryItem AS I ON I.CarInventoryIDX = W.InventoryIDX AND I.CharacterID = W.CharacterID "
                    "WHERE W.CharacterID <> ?", char)

    def left_for_char(total_left):
        return total_left - base_left

    check_move(groups, "move A (room for all)")

    # 5  shortage: 100 source cells, fewer empty destination cells -> the rest stays
    groups_b = [(c, [add_row(wh, c, plain_item)]) for c in range(100)]
    check_move(groups_b, "move B (not enough room)")

    # 6  the real racers whose type 3 container was emptied
    for rc in real_chars:
        rgarage, rwh = tuple(cur.execute("SELECT C.GarageIDX, W.InventoryIDX FROM dbo.RC_CharacterInfo AS C JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID WHERE C.CharacterID = ?", rc).fetchone())
        sets, o = call(cur, "GameDB00", "GetCarInventoryList", CharacterID=rc, CarIDX=rgarage)
        t3 = [r for r in sets[0] if r[1] == 3]
        cur.execute("SET NOCOUNT ON; DECLARE @t tinyint, @m tinyint, @n tinyint, @r tinyint; EXEC dbo.GetInventoryItem ?, ?, @t OUTPUT, @m OUTPUT, @n OUTPUT, @r OUTPUT; SELECT @t, @m, @n, @r", rc, rwh)
        sent = [tuple(r) for r in cur.fetchall()]
        cur.nextset()
        out = tuple(cur.fetchone())
        need(f"racer {rc}: GetCarInventoryList type 3 row (container, 3, capacity 3) and GetInventoryItem OUT (3, 3, rows sent, 0)",
             (o["Result"], [(r[0], r[1], r[2]) for r in t3], out[:2], out[3], len(sent) == out[2]), (0, [(rwh, 3, 3)], (3, 3), 0, True))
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
    code, data = split_file()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        cur.execute("USE [GameDB00]")
        fn_text = old_definition(cur, "GameDB00", FUNCTION)
        print(f"== prerequisite function {FUNCTION}:", "yes" if fn_text else "MISSING")
        if not fn_text:
            raise SystemExit("install inventory-range-fix627.py first")
        print("== definitions now:", f"{FUNCTION}: type 3 =", "3 cells (already installed)" if re.search(r"SELECT 2, 3, 3\b", fn_text) else "racer inventory size (old)", "|",
              ", ".join(f"{n}={'yes' if old_definition(cur, db, n) else 'MISSING'}" for db, n in PROCS))
        cols, before_rows = cook_rows(cur)
        by_char = {}
        for r in before_rows:
            by_char.setdefault(r[cols.index("CharacterID")], []).append(r)
        print(f"== item rows in type 3 containers: {len(before_rows)}, racers: {len(by_char)}")
        plan = plan_of(cur, data)
        cell_of = lambda r: (r[cols.index("CarInventoryIDX")], r[cols.index("InventoryCellNo")])
        mapped = {(p[1], p[2]): p for p in plan}
        names = {2: "garage", 10: "type 10 (racer-level warehouse)", 11: "type 11 warehouse", 12: "type 12 warehouse", 13: "type 13 warehouse", 14: "type 14 warehouse", 15: "type 15 warehouse"}
        for ch, rs in sorted(by_char.items()):
            src_cells = sorted({cell_of(r) for r in rs})
            moved_cells = [c for c in src_cells if c in mapped]
            moved_rows = [r for r in rs if cell_of(r) in mapped]
            dest = {}
            for c in moved_cells:
                p = mapped[c]
                key = (names.get(p[4], p[4]), p[3])
                n_rows = len([r for r in rs if cell_of(r) == c])
                d = dest.setdefault(key, [0, 0, []])
                d[0] += 1
                d[1] += n_rows
                d[2].append(p[5])
            print(f"   racer {ch}: container {src_cells[0][0]}: {len(rs)} rows in {len(src_cells)} cells (cells {src_cells[0][1]}..{src_cells[-1][1]}) -> moves {len(moved_rows)} rows / {len(moved_cells)} cells, "
                  f"stays {len(rs) - len(moved_rows)} rows / {len(src_cells) - len(moved_cells)} cells")
            for (name, idx), (n_cells, n_rows, cells) in dest.items():
                print(f"        -> {name} {idx}: {n_cells} cells ({n_rows} rows), destination cells {min(cells)}..{max(cells)}")
        left_plan = len(before_rows) - len([r for r in before_rows if cell_of(r) in mapped])
        print(f"== plan: moves {len(before_rows) - left_plan} of {len(before_rows)} rows ({len(plan)} cells); would stay in type 3: {left_plan} rows")
        parse_check(cur, code + data)
        print(f"== syntax check (SET PARSEONLY ON) of every batch in {SQL.name}: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round26-cook-inventory-fix627.py --apply")
            return

        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round26-cook-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        cur.execute("USE [GameDB00]")
        old = {("GameDB00", FUNCTION): fn_text}
        for db, n in PROCS:
            old[(db, n)] = old_definition(cur, db, n)
        for (db, n), text in old.items():
            if text:
                (target / f"{db}.{n}.sql").write_text(text, encoding="utf-8")
        write_csv(target / "cook-container-rows-before.csv", cols, before_rows)
        write_csv(target / "move-plan.csv", ["CharacterID", "SrcContainer", "SrcCell", "DstContainer", "DstType", "DstCell"], plan)
        print("backup:", target)
        snap0 = tuple(cur.execute(SNAPSHOT).fetchone())

        for text, _ in code:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        moved_rows, moved_cells, left = apply_move(cur, data)
        print(f"data: moved {moved_rows} rows in {moved_cells} cells; rows still in type 3 containers: {left}")

        # check the real move against the backup, row by row
        idx_col, inv_col, cell_col = cols.index("InventoryItemIDX"), cols.index("CarInventoryIDX"), cols.index("InventoryCellNo")
        after = {r[idx_col]: r for r in (tuple(x) for x in cur.execute("SELECT * FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX IN (%s)" % ",".join(str(r[idx_col]) for r in before_rows)).fetchall())} if before_rows else {}
        if len(after) != len(before_rows):
            raise RuntimeError(f"rows lost: {len(before_rows)} before, {len(after)} after")
        warehouses = {r[0] for r in cur.execute("SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse").fetchall()}
        changed, left_rows, groups = [], [], {}
        for b in before_rows:
            a = after[b[idx_col]]
            if [v for i, v in enumerate(a) if i not in (inv_col, cell_col)] != [v for i, v in enumerate(b) if i not in (inv_col, cell_col)]:
                raise RuntimeError(f"row {b[idx_col]}: a column other than container / cell changed")
            if a[inv_col] in warehouses:
                left_rows.append(b)
                if (a[inv_col], a[cell_col]) != (b[inv_col], b[cell_col]):
                    raise RuntimeError(f"row {b[idx_col]} moved from one type 3 container to another")
            else:
                changed.append((b, a))
            groups.setdefault((b[inv_col], b[cell_col]), []).append(a)
        for (src, cell), members in groups.items():
            where_now = {(m[inv_col], m[cell_col]) for m in members}
            if len(where_now) != 1:
                raise RuntimeError(f"source cell {src}/{cell} was split: {where_now}")
            dst = next(iter(where_now))
            if dst != (src, cell) and cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", *dst).fetchval() != len(members):
                raise RuntimeError(f"destination {dst} holds other rows than the source cell {src}/{cell}")
            if (src, cell) in mapped and dst != (mapped[(src, cell)][3], mapped[(src, cell)][5]):
                raise RuntimeError(f"source cell {src}/{cell} went to {dst}, the plan said {mapped[(src, cell)][3:6]}")
        if len(left_rows) != left or len(changed) != moved_rows:
            raise RuntimeError(f"counts differ: left {len(left_rows)} / {left}, moved {len(changed)} / {moved_rows}")
        if left_rows:
            write_csv(target / "leftover-rows.csv", cols, left_rows)
            print(f"WARNING: {len(left_rows)} rows found no empty cell and stay in their type 3 container (not deleted): {target / 'leftover-rows.csv'}")
        snap1 = tuple(cur.execute(SNAPSHOT).fetchone())
        if snap1[:1] != snap0[:1] or snap1[2:] != snap0[2:]:
            raise RuntimeError(f"rows or objects were made or lost by the install: {snap0} -> {snap1}")

        undo = ["-- Undo of install-round26-cook-inventory-fix627.py --apply (servers stopped).  Batches are separated by GO.",
                "-- Rows go back to the container and cell they had; then the old procedure / function texts return.", "USE [GameDB00]", "GO"]
        for b, a in changed:
            undo.append(f"UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = {lit(b[inv_col])}, InventoryCellNo = {lit(b[cell_col])} WHERE InventoryItemIDX = {lit(b[idx_col])};")
        undo.append("GO")
        for (db, n), text in old.items():
            if text:
                undo += [f"USE [{db}]", "GO", re.sub(r"^\s*CREATE\s+(PROCEDURE|FUNCTION)", r"ALTER \1", text.replace("\r\n", "\n"), count=1), "GO"]
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")

        cur.execute("USE [GameDB00]")
        cur.execute("SAVE TRANSACTION round26_cook_selftest")
        print("self-test:", self_test(cur, data, sorted(by_char)))
        cur.execute("ROLLBACK TRANSACTION round26_cook_selftest")
        cur.execute("USE [GameDB00]")
        snap2 = tuple(cur.execute(SNAPSHOT).fetchone())
        if snap2 != snap1:
            raise RuntimeError(f"self-test left rows behind: {snap2} != {snap1}")
        again = apply_move(cur, data)
        if again[0] != 0 or tuple(cur.execute(SNAPSHOT).fetchone()) != snap1:
            raise RuntimeError(f"the second run of the move changed something: {again}")
        print("second run of the move: nothing changed")
        conn.commit()
        print(f"committed.  Type 3 containers hold {left} rows.  No restart needed.  Undo:", target / "undo.sql")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
