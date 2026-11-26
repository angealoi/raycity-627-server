"""SetSkillUsingCancel fix of specs-20261125/round18-crash-and-buff-cancel.md section 2 (2026-11-26).  SQL: skill-cancel-fix627.sql.

  GameDB00 procedure SetSkillUsingCancel (CREATE OR ALTER): DELETE the row, @Result = 0 (580 GS 0x53CE80 erased the in-memory element first).
  No zombie-row cleanup: nothing in SkillUsingInfo marks a row as cancelled, so such rows cannot be told from buffs in use.

    python install-skill-cancel-fix627.py              # READ-ONLY (same as --dry-run): plan, parse-only syntax check
    python install-skill-cancel-fix627.py --apply      # refuses while server processes run; one transaction on GameDB00

Backup before --apply: verify-20261125/pre-install-skill-cancel-fix-<stamp>/ (old SetSkillUsingCancel definition, undo.sql).  --apply then runs a
self-test inside a SAVEPOINT that is rolled back (cancel deletes only the target row, result 0, repeat cancel is 0) and commits.
"""
import argparse
import datetime
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "skill-cancel-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
DATABASE = "GameDB00"
PROCS = ("SetSkillUsingCancel",)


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


# ---- self test ----
def self_test(cur):
    """Inside a savepoint that the caller rolls back."""
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    char = 2147000000
    cur.execute("SET NOCOUNT ON")
    for sid in (1303, 1001):
        cur.execute("INSERT dbo.SkillUsingInfo (CharacterID,SkillUsingIDX,SkillID,SpentSP,WaitTime,AffectTime,Param0,Param1,Param2,Param3,WaitRemainTick,AffectRemainTick) "
                    "VALUES (?,?,?,0,1000,1000,0,0,0,0,500,108625)", char, 2147000000 + sid, sid)

    def cancel(idx, tick):
        s = run(cur, "SET NOCOUNT ON; DECLARE @r tinyint = 99, @rc int; EXEC @rc = dbo.SetSkillUsingCancel ?, ?, ?, @r OUTPUT; SELECT @rc, @r", char, idx, tick)
        return tuple(s[-1][0])

    def left():
        return sorted(r[0] for r in cur.execute("SELECT SkillID FROM dbo.SkillUsingInfo WHERE CharacterID = ?", char))

    need("rows before", left(), [1001, 1303])
    need("cancel 1303: (RETURN, @Result)", cancel(2147000000 + 1303, 108625), (0, 0))
    need("only 1303 deleted", left(), [1001])
    need("cancel again (row gone): still 0", cancel(2147000000 + 1303, 0), (0, 0))
    need("cancel 1001 with a negative tick still deletes", (cancel(2147000000 + 1001, -1), left()), ((0, 0), []))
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
        print("installed now:", ", ".join(f"{n}={'yes' if old_definition(cur, n) else 'MISSING'}" for n in PROCS))
        total = cur.execute("SELECT COUNT(*) FROM dbo.SkillUsingInfo").fetchval()
        print(f"SkillUsingInfo rows: {total} (left untouched; cancelled rows cannot be told from buffs in use)")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in skill-cancel-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-skill-cancel-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-skill-cancel-fix-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for name in PROCS:
            text = old_definition(cur, name)
            if text:
                (target / f"{name}.sql").write_text(text, encoding="utf-8")
        (target / "undo.sql").write_text("-- Undo: run SetSkillUsingCancel.sql of this folder (OBJECT_DEFINITION of the old procedure; ALTER instead of CREATE).\n", encoding="utf-8")
        print("backup:", target)
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
        cur.execute("SAVE TRANSACTION skill_cancel_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION skill_cancel_selftest")
        if cur.execute("SELECT COUNT(*) FROM dbo.SkillUsingInfo").fetchval() != total:
            raise RuntimeError("SkillUsingInfo row count changed after the self-test rollback")
        conn.commit()
        print("committed.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
