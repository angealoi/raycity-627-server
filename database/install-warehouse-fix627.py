"""Warehouse fix W1..W3 of specs-20261125/char610-forced-logout.md (2026-11-25).  SQL: warehouse-fix627.sql.  ARBITRARY rules are listed there.

  W1  GameDB00.GetCarInventoryList     creates the warehouse (type 3) of a racer that has none when its own garage is listed
  W2  GameDB00.RC627_CharacterWarehouse  one-time fill for every racer with a garage and no warehouse (2,550 on 2026-11-25)
  W3  GameDB00.RC_CharacterInfo.GarageIDX  new garage number for the racers that have 0 (13), their type 10 row, then W2 covers their warehouse

    python install-warehouse-fix627.py              # READ-ONLY (same as --dry-run): current state, what would change, parse-only syntax check
    python install-warehouse-fix627.py --apply      # refuses while server processes run; one transaction over GameDB00 + GlobalAccount.Sequence

Backup before --apply: verify-20261125/pre-install-warehouse-fix-<stamp>/  (the procedure definition, RC627_CharacterWarehouse.csv = every row,
Sequence.csv, the full RC_CharacterInfo rows of the garage-0 racers, the item rows with CarInventoryIDX 0, RC_CarInventoryList rows of those racers,
identity before, targets.json, undo.sql).
--apply runs the real statements, checks the numbers (no overlap with any other inventory identifier), then a self-test inside a SAVEPOINT that is
rolled back (it deletes warehouse rows of racers INSIDE the savepoint only), then a second pass that must find nothing to change, then commits.
No GameServer restart is needed for the procedure (it is read per call); restart anyway if a server was running before.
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
SQL = RUN / "warehouse-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROC, DATABASE = "GetCarInventoryList", "GameDB00"
SEQ = "SEQ_INVENTORY_ID"
RACER_610, RACER_12579 = 610, 12579
KEEP_12579_WAREHOUSE = 100001991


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


def squash(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


def norm(text):
    text = re.sub(r"CREATE\s+(OR\s+ALTER\s+)?PROC(EDURE)?", "CREATE PROCEDURE", text, count=1, flags=re.I)
    return squash(re.sub(r"\[(\w+)\]", r"\1", text)).rstrip("; ")


def batches():
    """[(database or None, batch text, is_use)] in file order; a `USE [db]` batch only switches the database."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out, database = [], None
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if not body:
            continue
        use = re.fullmatch(r"USE \[(\w+)\]", body)
        if use:
            database = use.group(1)
        out.append((database, raw.strip(), bool(use)))
    return out


def new_procedure_text(parts):
    for database, text, is_use in parts:
        match = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", text)
        if match and not is_use and match.group(1) == PROC and database == DATABASE:
            return text
    raise SystemExit(f"{SQL.name}: procedure {PROC} missing or in the wrong database section")


def live_definition(cur):
    return cur.execute(f"SELECT m.definition FROM {DATABASE}.sys.sql_modules m WHERE m.object_id=OBJECT_ID(N'{DATABASE}.dbo.{PROC}')").fetchval()


def state(cur):
    """What the install would change right now (read-only)."""
    q = lambda s, *a: cur.execute(s, *a).fetchval()
    garage0 = [r[0] for r in cur.execute("SELECT CharacterID FROM dbo.RC_CharacterInfo WHERE ISNULL(GarageIDX,0)=0 ORDER BY CharacterID")]
    no_wh = q("SELECT COUNT(*) FROM dbo.RC_CharacterInfo C WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse W WHERE W.CharacterID=C.CharacterID)")
    no_wh_garage = q("SELECT COUNT(*) FROM dbo.RC_CharacterInfo C WHERE C.GarageIDX>0 AND NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse W WHERE W.CharacterID=C.CharacterID)")
    no_t10 = q("SELECT COUNT(*) FROM dbo.RC_CharacterInfo C WHERE C.GarageIDX>0 AND NOT EXISTS (SELECT 1 FROM dbo.RC_CarInventoryList L WHERE L.CharacterID=C.CharacterID AND L.InventoryType=10)")
    items0 = q("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=0")
    items0_garage0 = 0
    if garage0:
        marks = ",".join("?" * len(garage0))
        items0_garage0 = q(f"SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=0 AND CharacterID IN ({marks})", *garage0)
        items_any = q(f"SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID IN ({marks})", *garage0)
    else:
        items_any = 0
    return {"garage0": garage0, "no_warehouse": no_wh, "no_warehouse_with_garage": no_wh_garage, "no_type10_with_garage": no_t10,
            "items_with_inventory_0": items0, "items_with_inventory_0_of_garage0_racers": items0_garage0,
            "items_of_garage0_racers_anywhere": items_any,
            "sequence": tuple(cur.execute("SELECT current_val, increment_val FROM GlobalAccount.dbo.Sequence WHERE seq_name=?", SEQ).fetchone())}


def pending(st):
    return bool(st["garage0"] or st["no_warehouse_with_garage"] or st["no_type10_with_garage"])


def parse_check(cur, parts):
    """Syntax check only: SET PARSEONLY ON, nothing is executed or created."""
    cur.execute("SET PARSEONLY ON")
    try:
        for database, text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def server_login_rights(cur):
    """The login the servers use (CenterServer config) and its rights on GlobalAccount (needed by SEQ_NEXTVAL inside GetCarInventoryList)."""
    config = (RUN / "server" / "CenterServer" / "config.xml").read_bytes()
    text = config.decode("utf-16") if config[:2] in (b"\xff\xfe", b"\xfe\xff") else config.decode("utf-8", "replace")
    accounts = sorted(set(re.findall(r"dbName='GameDB00'[^>]*account='([^']*)'", text)) | set(re.findall(r"dbName='GlobalAccount'[^>]*account='([^']*)'", text)))
    out = {}
    for account in accounts:
        roles = [r[0] for r in cur.execute(
            "SELECT r.name FROM GlobalAccount.sys.database_role_members m JOIN GlobalAccount.sys.database_principals r ON r.principal_id=m.role_principal_id "
            "JOIN GlobalAccount.sys.database_principals u ON u.principal_id=m.member_principal_id WHERE u.name=?", account)]
        out[account] = {"GlobalAccount roles": roles}
    return out


def show_dry_run(cur, parts):
    text = new_procedure_text(parts)
    live = live_definition(cur)
    print(f"== W1 {DATABASE}.{PROC}: {'will be replaced' if live is None or norm(live) != norm(text) else 'already installed'}")
    print("   live definition creates the warehouse:", bool(live and "RC627_CharacterWarehouse" in live and "SEQ_NEXTVAL" in live))
    st = state(cur)
    print(f"== W2 racers with a garage and no warehouse: {st['no_warehouse_with_garage']}  (all racers without a warehouse row: {st['no_warehouse']})")
    print(f"== W3 racers with GarageIDX 0: {len(st['garage0'])} {st['garage0']}")
    print(f"   item rows of those racers (any inventory): {st['items_of_garage0_racers_anywhere']}; with CarInventoryIDX 0 (enchant pending rows, would be the only candidate to move): {st['items_with_inventory_0_of_garage0_racers']}")
    print(f"   item rows with CarInventoryIDX 0 in the whole table: {st['items_with_inventory_0']}")
    print(f"   racers with a garage and no type 10 row (filled by the same install): {st['no_type10_with_garage']}")
    print(f"== Sequence {SEQ} (current_val, increment_val): {st['sequence']}; reserve at most {len(st['garage0']) + st['no_warehouse_with_garage'] + len(st['garage0'])} numbers")
    print("== server login rights:", json.dumps(server_login_rights(cur)))
    parse_check(cur, parts)
    print("== syntax check (SET PARSEONLY ON) of every batch in warehouse-fix627.sql: passed")
    return (live is None or norm(live) != norm(text)), st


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
    target = root / f"pre-install-warehouse-fix-{stamp}"
    target.mkdir(parents=True, exist_ok=False)
    (target / f"{DATABASE}.{PROC}.sql").write_text(live_definition(cur) or "", encoding="utf-8")
    counts = {"RC627_CharacterWarehouse.csv": dump(cur, target / "RC627_CharacterWarehouse.csv", "SELECT * FROM dbo.RC627_CharacterWarehouse ORDER BY CharacterID"),
              "Sequence.csv": dump(cur, target / "Sequence.csv", "SELECT * FROM GlobalAccount.dbo.Sequence WHERE seq_name=?", SEQ)}
    g0 = st["garage0"]
    marks = ",".join("?" * len(g0)) if g0 else "NULL"
    counts["RC_CharacterInfo-garage0.csv"] = dump(cur, target / "RC_CharacterInfo-garage0.csv", f"SELECT * FROM dbo.RC_CharacterInfo WHERE CharacterID IN ({marks}) ORDER BY CharacterID", *g0)
    counts["RC_GetInventoryItem-inventory0.csv"] = dump(cur, target / "RC_GetInventoryItem-inventory0.csv", "SELECT * FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=0")
    counts["RC_CarInventoryList-garage0.csv"] = dump(cur, target / "RC_CarInventoryList-garage0.csv", f"SELECT * FROM dbo.RC_CarInventoryList WHERE CharacterID IN ({marks}) ORDER BY InventoryItemIDX", *g0)
    counts["RC_CharacterInfo-warehouse-targets.csv"] = dump(cur, target / "RC_CharacterInfo-warehouse-targets.csv",
        "SELECT CharacterID, GarageIDX FROM dbo.RC_CharacterInfo C WHERE NOT EXISTS (SELECT 1 FROM dbo.RC627_CharacterWarehouse W WHERE W.CharacterID=C.CharacterID) ORDER BY CharacterID")
    ident = int(cur.execute("SELECT CONVERT(bigint, IDENT_CURRENT('dbo.RC_CarInventoryList'))").fetchval())
    t10 = cur.execute("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE InventoryType=10").fetchval()
    meta = {"stamp": stamp, "state": st, "csv_rows": counts, "RC_CarInventoryList identity before": ident, "type 10 rows before": t10}
    (target / "targets.json").write_text(json.dumps(meta, indent=1, default=str), encoding="utf-8")
    seq_before = st["sequence"][0]
    old_garage0 = ",".join(map(str, g0)) or "NULL"
    (target / "undo.sql").write_text(
        "-- Undo of install-warehouse-fix627.py --apply (run on GameDB00 with the servers stopped).  The type 10 rows added for the garage-0 racers are\n"
        "-- removed by identity; warehouse rows are removed when their CharacterID is not in RC627_CharacterWarehouse.csv.\n"
        f"DELETE dbo.RC_CarInventoryList WHERE InventoryType = 10 AND InventoryItemIDX > {ident};\n"
        f"UPDATE dbo.RC_CharacterInfo SET GarageIDX = 0 WHERE CharacterID IN ({old_garage0});\n"
        "-- DELETE dbo.RC627_CharacterWarehouse WHERE CharacterID NOT IN (<CharacterID column of RC627_CharacterWarehouse.csv>);\n"
        f"UPDATE GlobalAccount.dbo.Sequence SET current_val = {seq_before} WHERE seq_name = '{SEQ}';\n", encoding="utf-8")
    print("backup:", target)
    return target


def run_sets(cur, batch, params=()):
    cur.execute(batch, *params)
    sets = []
    while True:
        if cur.description:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def list_inventories(cur, char, idx):
    sets = run_sets(cur, "SET NOCOUNT ON; DECLARE @r tinyint; EXEC GameDB00.dbo.GetCarInventoryList ?, ?, @r OUTPUT; SELECT @r", (char, idx))
    if len(sets) != 2:
        raise RuntimeError(f"GetCarInventoryList returned {len(sets)} result sets, expected the list and the output")
    return sets[0], sets[1][0][0]


def get_item(cur, char, idx):
    sets = run_sets(cur, "SET NOCOUNT ON; DECLARE @t tinyint,@m tinyint,@c tinyint,@r tinyint; EXEC GameDB00.dbo.GetInventoryItem ?, ?, @t OUTPUT, @m OUTPUT, @c OUTPUT, @r OUTPUT; SELECT @t,@m,@c,@r",
                    (char, idx))
    return sets[0], tuple(sets[1][0])


def check_numbers(cur, st_before, result):
    """New numbers (> the old sequence value) must not collide with any other inventory identifier or car index."""
    old = st_before["sequence"][0]
    q = lambda s, *a: cur.execute(s, *a).fetchval()
    now = q("SELECT current_val FROM GlobalAccount.dbo.Sequence WHERE seq_name=?", SEQ)
    new_garage = q("SELECT COUNT(*) FROM dbo.RC_CharacterInfo WHERE GarageIDX > ?", old)
    new_wh = q("SELECT COUNT(*) FROM dbo.RC627_CharacterWarehouse WHERE InventoryIDX > ?", old)
    ids = [r[0] for r in cur.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE GarageIDX>0 UNION ALL SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse "
                                     "UNION ALL SELECT InventoryItemIDX FROM dbo.RC_CarInventoryList")]
    if len(ids) != len(set(ids)):
        raise RuntimeError(f"inventory identifiers repeat: {len(ids) - len(set(ids))} duplicates among garage, warehouse and RC_CarInventoryList numbers")
    over = max(ids + [0])
    if over > now:
        raise RuntimeError(f"an identifier ({over}) is above the sequence value {now}")
    other = q("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX > ? AND CarInventoryIDX NOT IN (SELECT GarageIDX FROM dbo.RC_CharacterInfo UNION SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse)", old)
    car = q("SELECT COUNT(*) FROM dbo.RC_CarInfo WHERE CarIDX > ?", old)
    car_ids = q("SELECT COUNT(*) FROM dbo.RC_CarInventoryList WHERE CarIDX > ? AND InventoryType NOT BETWEEN 10 AND 15", old)
    if other or car or car_ids:
        raise RuntimeError(f"new numbers collide with other id spaces: item rows {other}, RC_CarInfo {car}, car inventory rows {car_ids}")
    result["new garage numbers"] = new_garage
    result["new warehouse numbers"] = new_wh
    result["sequence"] = (old, now)
    result["identifiers unique across garage/warehouse/RC_CarInventoryList"] = len(ids)
    return result


def self_test(cur, st_before):
    """Behaviour tests on real racers; the caller rolls back to the savepoint."""
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    q = lambda s, *a: cur.execute(s, *a).fetchval()
    wh = lambda c: q("SELECT InventoryIDX FROM dbo.RC627_CharacterWarehouse WHERE CharacterID=?", c)
    garage = lambda c: q("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", c)

    # the 627 path racer must keep its number through every call below
    need("12579 warehouse number before", wh(RACER_12579), KEEP_12579_WAREHOUSE)
    rows, res = list_inventories(cur, RACER_12579, garage(RACER_12579))
    need("12579 list: type 3 row is 100001991, Result 0", ([r[0] for r in rows if r[1] == 3], res), ([KEEP_12579_WAREHOUSE], 0))
    need("12579 warehouse number after", wh(RACER_12579), KEEP_12579_WAREHOUSE)

    # 610: take the warehouse away (inside the savepoint) and let the procedure make it again
    g610 = garage(RACER_610)
    car610 = q("SELECT LastUseCarIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", RACER_610)
    cur.execute("DELETE dbo.RC627_CharacterWarehouse WHERE CharacterID=?", RACER_610)
    rows, res = list_inventories(cur, RACER_610, car610)
    need("610 listed with its car index: no warehouse made", wh(RACER_610), None)
    rows, res = list_inventories(cur, RACER_610, g610 + 123456)
    need("610 listed with a foreign number: no warehouse made", wh(RACER_610), None)
    other = q("SELECT TOP (1) CharacterID FROM dbo.RC_CharacterInfo WHERE CharacterID <> ? AND GarageIDX > 0 ORDER BY CharacterID", RACER_610)
    rows, res = list_inventories(cur, RACER_610, garage(other))
    need("610 listed with another racer's garage: no warehouse made", wh(RACER_610), None)
    seq_before = q("SELECT current_val FROM GlobalAccount.dbo.Sequence WHERE seq_name=?", SEQ)
    rows, res = list_inventories(cur, RACER_610, g610)
    new_wh = wh(RACER_610)
    need("610 listed with its garage: warehouse made from the sequence", new_wh, seq_before + 1)
    types = [r[1] for r in rows]
    need("610 list returns the type 2 and type 3 rows, Result 0", (2 in types and 3 in types, types == sorted(types), res), (True, True, 0))
    need("610 list type 3 row is the new warehouse", [r[0] for r in rows if r[1] == 3], [new_wh])
    need("610 list type 2 row is the garage", [r[0] for r in rows if r[1] == 2], [g610])
    rows2, res2 = list_inventories(cur, RACER_610, g610)
    need("610 second listing identical, no second number used", (rows2 == rows, q("SELECT current_val FROM GlobalAccount.dbo.Sequence WHERE seq_name=?", SEQ)), (True, seq_before + 1))
    items, outs = get_item(cur, RACER_610, new_wh)
    need("610 GetInventoryItem(new warehouse): no error, type 3, no rows, Result 0", (outs[0], len(items), outs[3]), (3, 0, 0))
    items, outs = get_item(cur, RACER_610, g610)
    need("610 GetInventoryItem(garage): type 2", outs[0], 2)

    # a racer with GarageIDX 0 gets nothing from the lazy path
    probe = st_before["garage0"][0] if st_before["garage0"] else q("SELECT TOP (1) CharacterID FROM dbo.RC_CharacterInfo WHERE CharacterID NOT IN (?,?) AND GarageIDX>0 ORDER BY CharacterID DESC", RACER_610, RACER_12579)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET GarageIDX=0 WHERE CharacterID=?", probe)
    cur.execute("DELETE dbo.RC627_CharacterWarehouse WHERE CharacterID=?", probe)
    list_inventories(cur, probe, 0)
    need(f"racer {probe} with GarageIDX 0 listed with 0: no warehouse made", wh(probe), None)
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
    new_text = new_procedure_text(parts)
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        proc_changes, st = show_dry_run(cur, parts)
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-warehouse-fix627.py --apply")
            return
        if st["items_with_inventory_0_of_garage0_racers"]:
            raise RuntimeError("a garage-0 racer owns item rows with CarInventoryIDX 0 (enchant pending rows?): decide before moving anything")
        if not proc_changes and not pending(st):
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup(cur, stamp, st, Path(args.backup_root))
        for database, text, is_use in parts:
            cur.execute(text)
        cur.execute("USE GameDB00")
        after = state(cur)
        if pending(after):
            raise RuntimeError(f"racers still lack a garage / warehouse / type 10 row: {after}")
        checked = check_numbers(cur, st, {})
        print("numbers:", checked)
        cur.execute("SAVE TRANSACTION warehouse_fix_selftest")
        print("self-test:", self_test(cur, st))
        cur.execute("ROLLBACK TRANSACTION warehouse_fix_selftest")
        cur.execute("USE GameDB00")
        live = live_definition(cur)
        again = state(cur)
        if norm(live) != norm(new_text) or pending(again):
            raise RuntimeError(f"second pass would still change something: {again}")
        if again["sequence"][0] != after["sequence"][0]:
            raise RuntimeError("the self-test left a sequence number behind")
        print("second pass changes: 0")
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
