"""Deal-trunk fix of specs-20261125/sql-deal-trunk-fix.md (2026-11-26).  SQL: deal-trunk-fix627.sql.

  T1  GameDB00 procedures MoveDealInventoryItem, MergeDealInventoryItem, ReplaceDealInventoryItem, GetTrunkItem (CREATE OR ALTER)
  T2  data: rows in a trunk (RC_CarInventoryList.InventoryType 2) whose item definition type is not 3 (GameServer would __debugbreak while loading the
      trunk) are moved, one stack (= same trunk cell + same ItemID) per cell, to a free cell of the same character's garage (RC_CharacterInfo.GarageIDX,
      cells 0..InventorySize-1); if the garage is full, to the character's warehouse (RC627_CharacterWarehouse); what still does not fit stays where it
      is (GetTrunkItem hides it, the server does not see it) and is printed.

    python install-deal-trunk-fix627.py              # READ-ONLY (same as --dry-run): plan, parse-only syntax check
    python install-deal-trunk-fix627.py --apply      # refuses while server processes run; one transaction on GameDB00

Backup before --apply: verify-20261125/pre-install-deal-trunk-fix-<stamp>/  (old definitions of the four procedures, the full rows that move as
RC_GetInventoryItem-moved.csv, plan.json, undo.sql that puts them back).  --apply then runs a self-test inside a SAVEPOINT that is rolled back (move, swap,
merge, replace, refusals, GetTrunkItem hides a non-3 row), checks that the trunks hold only type-3 rows afterwards, and commits.
No GameServer restart is needed beyond starting it again after the install.
"""
import argparse
import csv
import datetime
import json
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "deal-trunk-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
DATABASE = "GameDB00"
PROCS = ("MoveDealInventoryItem", "MergeDealInventoryItem", "ReplaceDealInventoryItem", "GetTrunkItem")
DEAL_TYPE = 3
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
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
    conn.timeout = 120
    return conn


def batches():
    """[(batch text, is_use)] in file order."""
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
    """Execute a batch and return all of its result sets as lists of tuples."""
    cur.execute(sql, *args)
    sets = []
    while True:
        if cur.description is not None:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def old_definition(cur, name):
    return cur.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?))", f"dbo.{name}").fetchval()


# ---- data plan ----------------------------------------------------------------------------------------------------------------------------
def make_plan(cur):
    """Stacks (character, trunk, cell, item, [row ids]) of non-deal rows in trunks and where they go."""
    rows = cur.execute(f"""
        SELECT L.CharacterID, G.CarInventoryIDX, G.InventoryCellNo, G.ItemID, G.InventoryItemIDX
          FROM dbo.RC_GetInventoryItem AS G
          JOIN dbo.RC_CarInventoryList AS L ON L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 2
          LEFT JOIN {ITEMS} AS D ON D.id = G.ItemID
         WHERE D.id IS NULL OR D.type <> {DEAL_TYPE}
         ORDER BY L.CharacterID, G.CarInventoryIDX, G.InventoryCellNo, G.ItemID, G.InventoryItemIDX""").fetchall()
    stacks = {}
    for ch, trunk, cell, item, idx in rows:
        stacks.setdefault((ch, trunk, cell, item), []).append(idx)
    plan, left = [], []
    free = {}   # (character, inventory) -> cells still free

    def free_cells(ch, inv, size):
        key = (ch, inv)
        if key not in free:
            used = {r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ?", inv)}
            free[key] = [c for c in range(size) if c not in used]
        return free[key]

    for (ch, trunk, cell, item), ids in stacks.items():
        info = cur.execute("SELECT C.GarageIDX, C.InventorySize, W.InventoryIDX FROM dbo.RC_CharacterInfo AS C "
                           "LEFT JOIN dbo.RC627_CharacterWarehouse AS W ON W.CharacterID = C.CharacterID WHERE C.CharacterID = ?", ch).fetchone()
        target = None
        if info is not None:
            garage, size, warehouse = info
            for name, inv in (("garage", garage), ("warehouse", warehouse)):
                if inv is None:
                    continue
                cells = free_cells(ch, inv, min(size, 255))
                if cells:
                    target = (name, inv, cells.pop(0))
                    break
        entry = {"character": ch, "trunk": trunk, "cell": cell, "item": item, "rows": ids}
        if target is None:
            left.append(entry)
        else:
            entry.update(to=target[0], inventory=target[1], to_cell=target[2])
            plan.append(entry)
    return plan, left


def apply_plan(cur, plan):
    for p in plan:
        n = cur.execute("UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = ?, InventoryCellNo = ? "
                        "WHERE CarInventoryIDX = ? AND InventoryCellNo = ? AND ItemID = ? AND CharacterID = ?",
                        p["inventory"], p["to_cell"], p["trunk"], p["cell"], p["item"], p["character"]).rowcount
        if n != len(p["rows"]):
            raise RuntimeError(f"stack {p}: moved {n} rows, expected {len(p['rows'])}")


def check_data(cur, plan):
    """Trunks hold no non-deal row that was planned; no destination cell mixes two items; every moved row sits where planned."""
    bad = []
    for p in plan:
        got = cur.execute("SELECT COUNT(*), COUNT(DISTINCT ItemID) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?",
                          p["inventory"], p["to_cell"]).fetchone()
        if tuple(got) != (len(p["rows"]), 1):
            bad.append((p, tuple(got)))
    if bad:
        raise RuntimeError(f"destination cells are not exactly the moved stacks: {bad[:3]}")


# ---- self test ----------------------------------------------------------------------------------------------------------------------------
def self_test(cur):
    """Runs inside a savepoint that the caller rolls back.  Uses one real character's trunk and equipment lists."""
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    pair = cur.execute("SELECT TOP 1 T.InventoryItemIDX, T.CharacterID, E.InventoryItemIDX FROM dbo.RC_CarInventoryList AS T "
                       "JOIN dbo.RC_CarInventoryList AS E ON E.CarIDX = T.CarIDX AND E.CharacterID = T.CharacterID AND E.InventoryType = 1 "
                       "WHERE T.InventoryType = 2 AND T.CharacterID = 12585").fetchone()
    if pair is None:
        pair = cur.execute("SELECT TOP 1 T.InventoryItemIDX, T.CharacterID, E.InventoryItemIDX FROM dbo.RC_CarInventoryList AS T "
                           "JOIN dbo.RC_CarInventoryList AS E ON E.CarIDX = T.CarIDX AND E.CharacterID = T.CharacterID AND E.InventoryType = 1 WHERE T.InventoryType = 2").fetchone()
    trunk, char, other = pair
    deal = cur.execute(f"SELECT TOP 1 id FROM {ITEMS} WHERE type = {DEAL_TYPE} ORDER BY id").fetchval()
    other_deal = cur.execute(f"SELECT TOP 1 id FROM {ITEMS} WHERE type = {DEAL_TYPE} AND id <> ? ORDER BY id", deal).fetchval()
    nondeal = cur.execute(f"SELECT TOP 1 id FROM {ITEMS} WHERE type <> {DEAL_TYPE} ORDER BY id").fetchval()
    cells = [r[0] for r in cur.execute("SELECT DISTINCT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX IN (?, ?)", trunk, other)]
    a, b, c = [x for x in range(100, 200) if x not in cells][:3]

    def ins(inv, cell, item):
        sets = run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,ExpireDate,"
                        "ItemOption1,ItemOption2,ItemOption3,Bonding) VALUES (?,?,?,0,?,10,10,'20790606',0,0,0,0); SELECT CONVERT(bigint, SCOPE_IDENTITY())",
                   char, inv, cell, item)
        return sets[0][0][0]

    def where(idx):
        return tuple(cur.execute("SELECT CarInventoryIDX, InventoryCellNo, ItemIDX, InventoryItemIDX FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", idx).fetchone())

    def exec_(sql, *args):
        s = run(cur, "SET NOCOUNT ON; DECLARE @r tinyint = 99, @rc int; " + sql + "; SELECT @rc, @r", *args)
        return tuple(s[-1][0])

    x = ins(trunk, a, deal)
    y = ins(trunk, b, other_deal)
    z = ins(trunk, c, deal)
    mv = "EXEC @rc = dbo.MoveDealInventoryItem ?, ?, ?, ?, ?, 0, @r OUTPUT"
    mg = "EXEC @rc = dbo.MergeDealInventoryItem ?, ?, ?, ?, ?, ?, ?, @r OUTPUT"
    rp = "EXEC @rc = dbo.ReplaceDealInventoryItem ?, ?, ?, ?, ?, ?, 0, @r OUTPUT"
    need("move to an empty cell: (RETURN, @Result)", exec_(mv, trunk, a, deal, other, a), (0, 0))
    need("move: row moved, ItemIDX and InventoryItemIDX kept", where(x), (other, a, x, x))
    need("swap in one inventory: (RETURN, @Result)", exec_(mv, trunk, b, other_deal, trunk, c), (0, 0))
    need("swap: y and z exchanged", (where(y)[:2], where(z)[:2]), ((trunk, c), (trunk, b)))
    need("move from an empty cell refused", exec_(mv, trunk, 199, deal, trunk, 198), (1, 1))
    need("merge same item by serial: (RETURN, @Result)", exec_(mg, z, trunk, b, deal, other, a, 5), (0, 0))
    need("merge: stack of two in the destination", cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX = ? AND InventoryCellNo = ?", other, a).fetchval(), 2)
    need("merge of another item refused (RETURN 0, @Result 1)", exec_(mg, y, trunk, c, other_deal, other, a, 5), (0, 1))
    need("merge refused: row stayed", where(y)[:2], (trunk, c))
    w = ins(trunk, 196, deal)
    need("merge over the stack limit refused", exec_(mg, w, trunk, 196, deal, other, a, 2), (0, 1))
    need("merge of a wrong serial/place: @Result 1", exec_(mg, 1, trunk, 0, deal, trunk, 190, 5), (0, 1))
    need("replace with a wrong ToItemID refused", exec_(rp, trunk, 196, deal, other, a, other_deal), (1, 1))
    need("replace (swap): (RETURN, @Result)", exec_(rp, trunk, 196, deal, trunk, c, other_deal), (0, 0))
    need("replace: w and y exchanged", (where(w)[:2], where(y)[:2]), ((trunk, c), (trunk, 196)))
    # GetTrunkItem: only type 3, columns bigint/tinyint/int/int, outputs
    n = ins(trunk, 195, nondeal)
    sets = run(cur, "SET NOCOUNT ON; DECLARE @t TABLE (a bigint, b tinyint, c int, d int); DECLARE @ty tinyint, @m tinyint, @cur tinyint; "
                    "INSERT @t EXEC dbo.GetTrunkItem ?, @ty OUTPUT, @m OUTPUT, @cur OUTPUT; SELECT * FROM @t ORDER BY b, a; SELECT @ty, @m, @cur", trunk)
    got_rows = sets[0]
    need("GetTrunkItem: no non-deal row", [r for r in got_rows if r[0] == n], [])
    need("GetTrunkItem: only deal ids", sorted({r[2] for r in got_rows} - {deal, other_deal}), [])
    need("GetTrunkItem: the two deal rows left in the trunk are returned", len([r for r in got_rows if r[0] in (w, y)]), 2)
    need("GetTrunkItem: outputs (type, size, current)", (sets[1][0][0], sets[1][0][2] == len(got_rows)), (2, True))
    result["GetTrunkItem max size"] = sets[1][0][1]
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
        plan, left = make_plan(cur)
        rows_moved = sum(len(p["rows"]) for p in plan)
        print(f"== T1 procedures: {', '.join(PROCS)}  (CREATE OR ALTER; installed now: "
              + ", ".join(f"{n}={'yes' if old_definition(cur, n) else 'MISSING'}" for n in PROCS) + ")")
        print(f"== T2 data: {len(plan)} stacks / {rows_moved} rows move out of trunks; {len(left)} stacks stay (no free cell)")
        for p in plan:
            print(f"   char {p['character']}: trunk {p['trunk']} cell {p['cell']} item {p['item']} x{len(p['rows'])} -> {p['to']} {p['inventory']} cell {p['to_cell']}")
        for p in left:
            print(f"   STAYS char {p['character']}: trunk {p['trunk']} cell {p['cell']} item {p['item']} x{len(p['rows'])} (garage and warehouse full; hidden by GetTrunkItem)")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in deal-trunk-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-deal-trunk-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-deal-trunk-fix-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for name in PROCS:
            text = old_definition(cur, name)
            if text:
                (target / f"{name}.sql").write_text(text, encoding="utf-8")
        ids = [i for p in plan for i in p["rows"]]
        cols = [d[0] for d in cur.execute("SELECT * FROM dbo.RC_GetInventoryItem WHERE 1 = 0").description]
        with (target / "RC_GetInventoryItem-moved.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            writer.writerow(cols)
            for chunk in range(0, len(ids), 500):
                part = ids[chunk:chunk + 500]
                for r in cur.execute(f"SELECT * FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX IN ({','.join('?' * len(part))}) ORDER BY InventoryItemIDX", *part):
                    writer.writerow(tuple(r))
        (target / "plan.json").write_text(json.dumps({"stamp": stamp, "moved": plan, "stay": left}, indent=1, default=str), encoding="utf-8")
        undo = ["-- Undo of install-deal-trunk-fix627.py --apply (GameDB00, servers stopped).  Rows go back to their trunk cell; the four procedures: run <name>.sql of this folder",
                "-- (each file is the OBJECT_DEFINITION of the old procedure; use ALTER instead of CREATE if it exists)."]
        for p in plan:
            undo.append(f"UPDATE dbo.RC_GetInventoryItem SET CarInventoryIDX = {p['trunk']}, InventoryCellNo = {p['cell']} WHERE InventoryItemIDX IN ({','.join(map(str, p['rows']))});")
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target, f"({len(ids)} rows)")
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
        apply_plan(cur, plan)
        check_data(cur, plan)
        cur.execute("SAVE TRANSACTION deal_trunk_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION deal_trunk_selftest")
        # after the self-test rollback: no leftover rows, trunks hold deal rows only (except the stacks reported as staying)
        leftover = cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = ? AND InventoryCellNo >= 100", 12585).fetchval()
        stay = sum(len(p["rows"]) for p in left)
        now = cur.execute(f"SELECT COUNT(*) FROM dbo.RC_GetInventoryItem AS G JOIN dbo.RC_CarInventoryList AS L ON L.InventoryItemIDX = G.CarInventoryIDX AND L.InventoryType = 2 "
                          f"LEFT JOIN {ITEMS} AS D ON D.id = G.ItemID WHERE D.id IS NULL OR D.type <> {DEAL_TYPE}").fetchval()
        if now != stay:
            raise RuntimeError(f"non-deal rows still in trunks: {now}, expected {stay}")
        print(f"non-deal rows left in trunks: {now} (the stacks reported as staying); rows at cell >= 100 of 12585: {leftover}")
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
