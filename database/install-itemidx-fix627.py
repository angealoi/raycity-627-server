"""ItemIDX 0 fix of specs-20261125/charm-use-failures.md section 1 (2026-11-26).  SQL: itemidx-fix627.sql.

  I1  GameDB00.RC_GetInventoryItem  rows with ItemIDX 0 / NULL  ->  ItemIDX = InventoryItemIDX   (310 rows on 2026-11-26)
  I2  AFTER INSERT trigger dbo.RC627_InventoryItemIDXFill     a new row that arrives with ItemIDX 0 / NULL gets the same value

    python install-itemidx-fix627.py              # READ-ONLY (same as --dry-run): current state, collision check, parse-only syntax check
    python install-itemidx-fix627.py --apply      # refuses while server processes run; one transaction on GameDB00

Backup before --apply: verify-20261125/pre-install-itemidx-fix-<stamp>/  (every row that will change as RC_GetInventoryItem-itemidx0.csv, trigger
definition if one exists, targets.json, undo.sql).  --apply then checks the numbers, runs a self-test inside a SAVEPOINT that is rolled back
(insert with ItemIDX 0 -> filled; insert with a value -> kept; SCOPE_IDENTITY and @@ROWCOUNT of the insert unchanged; the self-test burns one
identity value, which is a gap and harmless), then a second pass that must find nothing to change, then commits.
No GameServer restart is needed (the server reads the table through GetInventoryItem on each login / inventory open).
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
SQL = RUN / "itemidx-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
DATABASE, TABLE, TRIGGER = "GameDB00", "dbo.RC_GetInventoryItem", "RC627_InventoryItemIDXFill"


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


def squash(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


def norm(text):
    text = re.sub(r"CREATE\s+(OR\s+ALTER\s+)?TRIGGER", "CREATE TRIGGER", text, count=1, flags=re.I)
    return squash(re.sub(r"\[(\w+)\]", r"\1", text)).rstrip("; ")


def batches():
    """[(batch text, is_use)] in file order."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
    return out


def trigger_text(parts):
    for text, is_use in parts:
        if not is_use and re.search(rf"CREATE OR ALTER TRIGGER dbo\.{TRIGGER}\b", text):
            return text
    raise SystemExit(f"{SQL.name}: trigger {TRIGGER} missing")


def live_trigger(cur):
    return cur.execute("SELECT m.definition FROM sys.sql_modules m JOIN sys.triggers t ON t.object_id=m.object_id "
                       "WHERE t.name=? AND t.parent_id=OBJECT_ID(?)", TRIGGER, TABLE).fetchval()


def state(cur):
    q = lambda s, *a: cur.execute(s, *a).fetchval()
    zero = f"(ItemIDX = 0 OR ItemIDX IS NULL)"
    return {
        "rows": q(f"SELECT COUNT(*) FROM {TABLE}"),
        "itemidx_zero_or_null": q(f"SELECT COUNT(*) FROM {TABLE} WHERE {zero}"),
        "itemidx_equals_inventoryitemidx": q(f"SELECT COUNT(*) FROM {TABLE} WHERE ItemIDX = InventoryItemIDX"),
        "itemidx_other_value": q(f"SELECT COUNT(*) FROM {TABLE} WHERE NOT {zero} AND ItemIDX <> InventoryItemIDX"),
        "duplicate_itemidx_after_update": q(f"SELECT COUNT(*) FROM (SELECT COALESCE(NULLIF(ItemIDX,0), InventoryItemIDX) v FROM {TABLE} GROUP BY COALESCE(NULLIF(ItemIDX,0), InventoryItemIDX) HAVING COUNT(*) > 1) x"),
        "racers_affected": [tuple(r) for r in cur.execute(f"SELECT CharacterID, COUNT(*) FROM {TABLE} WHERE {zero} GROUP BY CharacterID ORDER BY 1")],
    }


def parse_check(cur, parts):
    cur.execute("SET PARSEONLY ON")
    try:
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def dump(cur, path, sql, *args):
    cur.execute(sql, *args)
    cols = [d[0] for d in cur.description]
    rows = cur.fetchall()
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(cols)
        writer.writerows([tuple(r) for r in rows])
    return len(rows)


def backup(cur, stamp, st, root):
    target = root / f"pre-install-itemidx-fix-{stamp}"
    target.mkdir(parents=True, exist_ok=False)
    old_trigger = live_trigger(cur)
    if old_trigger:
        (target / f"{TRIGGER}.sql").write_text(old_trigger, encoding="utf-8")
    rows = dump(cur, target / "RC_GetInventoryItem-itemidx0.csv", f"SELECT * FROM {TABLE} WHERE ItemIDX = 0 OR ItemIDX IS NULL ORDER BY InventoryItemIDX")
    (target / "targets.json").write_text(json.dumps({"stamp": stamp, "state": st, "csv_rows": rows, "trigger existed": bool(old_trigger)}, indent=1, default=str), encoding="utf-8")
    (target / "undo.sql").write_text(
        "-- Undo of install-itemidx-fix627.py --apply (GameDB00, servers stopped).  Rows to set back are the InventoryItemIDX column of RC_GetInventoryItem-itemidx0.csv\n"
        "-- (their old ItemIDX was 0; NULL is not possible, the column is NOT NULL).\n"
        f"DROP TRIGGER IF EXISTS dbo.{TRIGGER};\n"
        "-- UPDATE dbo.RC_GetInventoryItem SET ItemIDX = 0 WHERE InventoryItemIDX IN (<InventoryItemIDX column of the csv>);\n", encoding="utf-8")
    print("backup:", target, f"({rows} rows)")
    return target


def self_test(cur):
    """Behaviour tests; the caller rolls back to the savepoint."""
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    q = lambda s, *a: cur.execute(s, *a).fetchval()
    ins = (f"INSERT {TABLE} (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding) "
           "VALUES (-1,-1,0,?,3125,10,10,'20790606',0,0,0,0)")
    # insert with 0: the trigger fills it; @@ROWCOUNT and SCOPE_IDENTITY belong to the insert
    row = cur.execute("SET NOCOUNT OFF; " + ins + "; SELECT @@ROWCOUNT, CONVERT(bigint, SCOPE_IDENTITY())", 0)
    while row.description is None:
        row.nextset()
    rc, ident = tuple(row.fetchone())
    need("insert ItemIDX 0: @@ROWCOUNT", rc, 1)
    need("insert ItemIDX 0: row filled with InventoryItemIDX", q(f"SELECT CASE WHEN ItemIDX = InventoryItemIDX AND ItemIDX = ? THEN 1 ELSE 0 END FROM {TABLE} WHERE InventoryItemIDX = ?", ident, ident), 1)
    # insert with a value: untouched
    row = cur.execute("SET NOCOUNT ON; " + ins + "; SELECT CONVERT(bigint, SCOPE_IDENTITY())", 7)
    while row.description is None:
        row.nextset()
    ident2 = row.fetchone()[0]
    need("insert ItemIDX 7: value kept", q(f"SELECT ItemIDX FROM {TABLE} WHERE InventoryItemIDX = ?", ident2), 7)
    # multi-row insert
    cur.execute(f"INSERT {TABLE} (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding) "
                "SELECT -1,-1,1,0,3125,10,10,'20790606',0,0,0,0 UNION ALL SELECT -1,-1,2,0,3125,10,10,'20790606',0,0,0,0")
    need("multi-row insert: all filled", q(f"SELECT COUNT(*) FROM {TABLE} WHERE CharacterID = -1 AND ItemIDX <> InventoryItemIDX AND ItemIDX <> 7"), 0)
    # OUTPUT ... INTO @table (the form every server procedure uses) still works
    cur.execute(f"SET NOCOUNT ON; DECLARE @o TABLE (i bigint); INSERT {TABLE} (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding) "
                "OUTPUT INSERTED.InventoryItemIDX INTO @o VALUES (-1,-1,3,0,3125,10,10,'20790606',0,0,0,0); SELECT COUNT(*) FROM @o")
    need("OUTPUT INTO @table works", cur.fetchone()[0], 1)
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
    new_trigger = trigger_text(parts)
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        st = state(cur)
        live = live_trigger(cur)
        trigger_change = live is None or norm(live) != norm(new_trigger)
        print(f"== I1 {TABLE}: {st['rows']} rows; ItemIDX 0/NULL {st['itemidx_zero_or_null']} (will be set), = InventoryItemIDX {st['itemidx_equals_inventoryitemidx']}, other value {st['itemidx_other_value']}")
        print(f"   racers: {st['racers_affected']}")
        print(f"   duplicate ItemIDX after the update: {st['duplicate_itemidx_after_update']} (must be 0)")
        print(f"== I2 trigger {TRIGGER}: {'will be created/replaced' if trigger_change else 'already installed'}")
        if st["itemidx_other_value"] or st["duplicate_itemidx_after_update"]:
            raise SystemExit("rows with a foreign ItemIDX value or a duplicate would result: decide before installing")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in itemidx-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-itemidx-fix627.py --apply")
            return
        if not st["itemidx_zero_or_null"] and not trigger_change:
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup(cur, stamp, st, Path(args.backup_root))
        for text, is_use in parts:
            cur.execute(text)
        cur.execute(f"USE {DATABASE}")
        after = state(cur)
        if after["itemidx_zero_or_null"] or after["itemidx_other_value"] or after["duplicate_itemidx_after_update"]:
            raise RuntimeError(f"rows still wrong after the update: {after}")
        print("== after update:", {k: v for k, v in after.items() if k != "racers_affected"})
        cur.execute("SAVE TRANSACTION itemidx_fix_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION itemidx_fix_selftest")
        again = state(cur)
        live = live_trigger(cur)
        if norm(live or "") != norm(new_trigger) or again["itemidx_zero_or_null"] or again["rows"] != after["rows"]:
            raise RuntimeError(f"second pass would still change something or the self-test left rows: {again}")
        print("second pass changes: 0")
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
