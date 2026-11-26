"""Skill cancel ticket refund fix of specs-20261125/round20-skill-remaining.md section 4 (2026-11-26).  SQL: skill-refund-fix627.sql.

  GameDB00  table RC627_SkillPointSpend (ledger of the points really spent on car skills)
            RC627_RefundSkill  (CREATE OR ALTER: refund = ledger sum, full cancel keeps the user skills 150..160)
            BuyAPSkill / BuyLegendAPSkill / SetSkillImprove  (taken from skill-fix627.sql, the single source: they write the ledger;
                                                              BuyAPSkill charges @AcquirePoint)

    python install-skill-refund-fix627.py              # READ-ONLY (same as --dry-run): plan + parse-only syntax check
    python install-skill-refund-fix627.py --apply      # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-skill-refund-fix-<stamp>/ (old definitions as GameDB00.<proc>.sql, undo.sql).  The ledger
table is new and harmless to keep.  --apply then runs a self-test inside a SAVEPOINT that is rolled back (purchases write the ledger, the four
undo procedures pay exactly the ledger, a full cancel keeps user skills, a refused cancel keeps the ticket) and commits only if all pass.
Order with install-skill-fix627.py does not matter (both install the same three procedures); run both before the servers start.
"""
import argparse
import csv
import datetime
import importlib.util
import re
import subprocess
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "skill-refund-fix627.sql"
SKILL_SQL = RUN / "skill-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = ("RC627_RefundSkill", "BuyAPSkill", "BuyLegendAPSkill", "SetSkillImprove")
LEDGER_PROCS = ("BuyAPSkill", "BuyLegendAPSkill", "SetSkillImprove")
TEST_CHARACTERS = (12585, 12579)


def load_skill_installer():
    spec = importlib.util.spec_from_file_location("install_skill_fix627", RUN / "install-skill-fix627.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


SK = load_skill_installer()


def split_batches(path):
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
        if body:
            out.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
    return out


def bare(batch):
    """Batch text without comment lines, whitespace squashed (the two files comment the table differently)."""
    return SK.squash(chr(10).join(l for l in batch.split(chr(10)) if not l.lstrip().startswith("--")))


def proc_name(batch):
    found = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", batch)
    return found.group(1) if found else None


def ledger_batches(batches):
    return [b for b, _ in batches if "RC627_SkillPointSpend" in bare(b) and "CREATE" in bare(b) and not proc_name(b)]


def plan_batches():
    """[(text, is_use)] in install order: the refund file up to the procedure, then the three ledger writers of skill-fix627.sql, then the procedure."""
    mine = split_batches(SQL)
    theirs = split_batches(SKILL_SQL)
    if [bare(b) for b in ledger_batches(mine)] != [bare(b) for b in ledger_batches(theirs)] or not ledger_batches(mine):
        raise SystemExit("the RC627_SkillPointSpend statements of skill-refund-fix627.sql and skill-fix627.sql differ: make them identical first")
    writers = {proc_name(b): b for b, _ in theirs if proc_name(b) in LEDGER_PROCS}
    if set(writers) != set(LEDGER_PROCS):
        raise SystemExit(f"skill-fix627.sql lacks {set(LEDGER_PROCS) - set(writers)}")
    for name, text in writers.items():
        if "RC627_SkillPointSpend" not in text:
            raise SystemExit(f"{name} in skill-fix627.sql does not write the ledger")
    refund = [(b, u) for b, u in mine if proc_name(b) == "RC627_RefundSkill"]
    if len(refund) != 1:
        raise SystemExit("skill-refund-fix627.sql must hold exactly one RC627_RefundSkill batch")
    head = [(b, u) for b, u in mine if proc_name(b) != "RC627_RefundSkill"]
    return head + [(writers[n], False) for n in LEDGER_PROCS] + refund


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def run(cur, sql, *args):
    cur.execute(sql, *args)
    sets = []
    while True:
        if cur.description is not None:
            sets.append([tuple(r) for r in cur.fetchall()])
        if not cur.nextset():
            break
    return sets


def parse_check(cur, parts):
    cur.execute("SET PARSEONLY ON")
    try:
        for text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def live(cur, name):
    return cur.execute("SELECT m.definition FROM GameDB00.sys.sql_modules AS m WHERE m.object_id = OBJECT_ID(?)", f"GameDB00.dbo.{name}").fetchval()


def installed(cur, parts):
    """{procedure: True when the live text equals the file text}."""
    new = {proc_name(b): b for b, _ in parts if proc_name(b)}
    return {n: (live(cur, n) is not None and SK.norm(live(cur, n)) == SK.norm(new[n])) for n in PROCS}


# ---- self test ----------------------------------------------------------------------------------------------------------------------------
def self_test(cur):
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    cur.execute("USE GameDB00")
    char = next((c for c in TEST_CHARACTERS if cur.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", c).fetchval()), None)
    if char is None:
        raise RuntimeError("self-test: no test racer with a garage")
    garage = cur.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", char).fetchval()
    result["racer"] = char
    cars = "SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2"
    legacy = 508
    # clean slate for this racer's car skills, inside the savepoint (rolled back)
    cur.execute(f"DELETE dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID IN ({cars})", char)
    cur.execute("DELETE dbo.GetSkillImprove WHERE CharacterID=?", char)
    cur.execute("DELETE dbo.RC627_SkillPointSpend WHERE CharacterID=?", char)
    cur.execute("DELETE dbo.RC_GetSkillListOwnerallUSER WHERE SkillID IN (508, 509, 510, 703)")
    cur.execute("UPDATE dbo.RC_CharacterState SET AcquirePoint=100, LegendAcquirePoint=50, ImprovePoint=70 WHERE CharacterID=?", char)
    users_before = cur.execute(f"SELECT COUNT(*) FROM dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID NOT IN ({cars})", char).fetchval()
    result["user skill rows"] = users_before
    used = {r[0] for r in cur.execute("SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CarInventoryIDX=?", garage)}
    cells = iter([c for c in range(200, 256) if c not in used])
    serial = iter(range(777000000001, 777000000100))

    def ticket(item):
        row = cur.execute(
            "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem(CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,CurEndurance,MaxEndurance,"
            "ItemOption1,ItemOption2,ItemOption3,Bonding,ExpireDate,Duration) VALUES(?,?,?,?,?,0,0,0,0,0,0,NULL,NULL); SELECT CONVERT(bigint,SCOPE_IDENTITY())",
            char, garage, next(cells), (idx := next(serial)), item).fetchval()
        return row, idx

    def points():
        return tuple(cur.execute("SELECT AcquirePoint, LegendAcquirePoint, ImprovePoint FROM dbo.RC_CharacterState WHERE CharacterID=?", char).fetchone())

    def ledger():
        return [tuple(r) for r in cur.execute("SELECT SkillID, ImproveType, Stage, PointKind, Amount FROM dbo.RC627_SkillPointSpend WHERE CharacterID=? ORDER BY SpendIDX", char)]

    def owner(skill):
        return cur.execute("SELECT COUNT(*) FROM dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID=?", char, skill).fetchval()

    def ticket_left(row):
        return cur.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", row).fetchval()

    def call(text, *args):
        return SK.call(cur, text, *args)

    ap = "dbo.BuyAPSkill;Result:tinyint,RetAcquirePoint:smallint"
    leg = "dbo.BuyLegendAPSkill;Result:tinyint,RetLegendAcquirePoint:smallint"
    imp = "dbo.SetSkillImprove;Result:tinyint,RetImprovePoint:smallint,RetImproveLevel:smallint"
    need("buy 509 (cost 4)", call(ap, char, 509, 2, 1, 4), (0, 96))
    need("buy 510 (cost 8)", call(ap, char, 510, 2, 1, 8), (0, 88))
    need("buy legend 703 (cost 1)", call(leg, char, 703, 2, 1, 1), (0, 49))
    need("improve 509 slot 0, stage 1 -> 2 (cost 1)", call(imp, char, 509, 0, 1, 1), (0, 69, 2))
    need("improve 509 slot 0, stage 2 -> 3 (cost 2)", call(imp, char, 509, 0, 1, 2), (0, 67, 3))
    need("refused improvement (wrong cost) writes no ledger row", call(imp, char, 509, 0, 1, 1), (1, 67, 3))
    need("ledger", ledger(), [(509, 255, 1, 0, 4), (510, 255, 1, 0, 8), (703, 255, 1, 1, 1), (509, 0, 2, 2, 1), (509, 0, 3, 2, 2)])
    cur.execute("INSERT dbo.RC_GetSkillListOwner(SkillID, unknow1, CharacterID) VALUES (?, 1, ?)", legacy, char)   # learned "before the fix": no ledger row

    # one tuning step: pays the ledger row of the stage the slot is at (2 points), whatever the request said
    t1 = ticket(12029)
    tune = "SET NOCOUNT ON; DECLARE @r tinyint,@l smallint,@p smallint; EXEC dbo.UndoSkillImprove ?,?,?,?,?,@r OUTPUT,@l OUTPUT,@p OUTPUT; SELECT @r,@l,@p"
    need("UndoSkillImprove with a wrong slot keeps the ticket", (tuple(run(cur, tune, char, t1[0], 509, 5, 999)[0][0]), ticket_left(t1[0])), ((1, 0, 0), 1))
    need("UndoSkillImprove (Result, level, improve points)", tuple(run(cur, tune, char, t1[0], 509, 0, 999)[0][0]), (0, 2, 69))
    need("ticket used", ticket_left(t1[0]), 0)
    need("ledger after the tuning refund", ledger()[3:], [(509, 0, 2, 2, 1)])
    # single skill: 8 points, not the 999 asked for
    one = "SET NOCOUNT ON; DECLARE @r tinyint,@l smallint,@a smallint,@p smallint; EXEC dbo.UndoSkill ?,?,?,?,?,1,@r OUTPUT,@l OUTPUT,@a OUTPUT,@p OUTPUT; SELECT @r,@l,@a,@p"
    t2 = ticket(12029)
    need("UndoSkill 510 (Result, level, AP, improve)", tuple(run(cur, one, char, t2[0], 510, 999, 999)[0][0]), (0, 0, 96, 69))
    need("510 gone, ledger of 510 gone", (owner(510), [r for r in ledger() if r[0] == 510]), (0, []))
    t3 = ticket(12029)
    need("UndoSkill of a skill without ledger rows refunds 0", tuple(run(cur, one, char, t3[0], legacy, 999, 999)[0][0]), (0, 0, 96, 69))
    need("legacy skill removed", owner(legacy), 0)
    # legend
    lg = "SET NOCOUNT ON; DECLARE @r tinyint,@l smallint,@a smallint,@p smallint; EXEC dbo.UndoLegendSkill ?,?,?,5,5,1,@r OUTPUT,@l OUTPUT,@a OUTPUT,@p OUTPUT; SELECT @r,@l,@a,@p"
    t4 = ticket(12029)
    need("UndoLegendSkill 703 (Result, level, legend AP, improve)", tuple(run(cur, lg, char, t4[0], 703)[0][0]), (0, 0, 50, 69))
    # full cancel: what is left is 509 (4 AP + the stage-2 tuning point); user skills stay
    whole = "SET NOCOUNT ON; DECLARE @r tinyint,@a smallint,@l smallint,@p smallint; EXEC dbo.UndoAllSkill ?,?,2,511,8,1,?,12028,@r OUTPUT,@a OUTPUT,@l OUTPUT,@p OUTPUT; SELECT @r,@a,@l,@p"
    t5 = ticket(12028)
    need("UndoAllSkill (Result, AP, legend, improve) = balance + ledger, not the 511/8/1 asked for", tuple(run(cur, whole, char, t5[0], t5[1])[0][0]), (0, 100, 50, 70))
    need("UndoAllSkill kept the user skills", cur.execute(f"SELECT COUNT(*) FROM dbo.RC_GetSkillListOwner WHERE CharacterID=? AND SkillID NOT IN ({cars})", char).fetchval(), users_before)
    need("UndoAllSkill removed the car skill rows and their tuning", (owner(509), cur.execute("SELECT COUNT(*) FROM dbo.GetSkillImprove WHERE CharacterID=?", char).fetchval(), ledger()), (0, 0, []))
    need("ticket used", ticket_left(t5[0]), 0)
    # nothing left to cancel: refused, ticket kept, points untouched
    t6 = ticket(12028)
    need("UndoAllSkill with no car skill refused", tuple(run(cur, whole, char, t6[0], t6[1])[0][0]), (1, 0, 0, 0))
    need("refused cancel kept the ticket and the points", (ticket_left(t6[0]), points()), (1, (100, 50, 70)))
    # the contract: no result set, argument order of the wrappers unchanged
    need("UndoAllSkill result sets", len(run(cur, "DECLARE @r tinyint,@a smallint,@l smallint,@p smallint; EXEC dbo.UndoAllSkill ?,?,2,0,0,0,?,12028,@r OUTPUT,@a OUTPUT,@l OUTPUT,@p OUTPUT", char, t6[0], t6[1])), 0)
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
    parts = plan_batches()
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = SK.connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        now = installed(cur, parts)
        print("== procedures (GameDB00):", ", ".join(f"{n}={'installed' if ok else 'will be replaced'}" for n, ok in now.items()))
        ledger_missing = not cur.execute("SELECT OBJECT_ID('GameDB00.dbo.RC627_SkillPointSpend', 'U')").fetchval()
        print("== ledger RC627_SkillPointSpend:", "will be created" if ledger_missing else
              f"exists, {cur.execute('SELECT COUNT(*) FROM GameDB00.dbo.RC627_SkillPointSpend').fetchval()} rows")
        legacy = cur.execute("SELECT O.CharacterID, COUNT(*) FROM GameDB00.dbo.RC_GetSkillListOwner AS O "
                             "WHERE O.SkillID IN (SELECT SkillID FROM GameDefinition.dbo.RC_GetSkillList WHERE SkillType=2) GROUP BY O.CharacterID").fetchall()
        print("== personal car skill rows without a ledger (they refund 0 after the fix):", [tuple(r) for r in legacy] or "none")
        print("== user skills 150..160 are kept by a full cancel after the fix; BuyAPSkill charges @AcquirePoint (before: 1)")
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of skill-refund-fix627.sql and the three ledger writers of skill-fix627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-skill-refund-fix627.py --apply")
            return
        if all(now.values()) and not ledger_missing:
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-skill-refund-fix-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        for name in PROCS:
            text = live(cur, name)
            if text:
                (target / f"GameDB00.{name}.sql").write_text(text, encoding="utf-8")
        (target / "undo.sql").write_text(
            "-- Undo of install-skill-refund-fix627.py --apply (servers stopped).  Run each GameDB00.<proc>.sql of this folder with ALTER instead of CREATE.\n"
            "-- The ledger table GameDB00.dbo.RC627_SkillPointSpend is new and harmless to keep (the old procedures do not read it).\n", encoding="utf-8")
        with (target / "RC627_SkillPointSpend-before.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            writer.writerow(["SpendIDX", "CharacterID", "SkillID", "ImproveType", "Stage", "PointKind", "Amount", "SpentAt"])
            if not ledger_missing:
                writer.writerows(tuple(r) for r in cur.execute("SELECT SpendIDX, CharacterID, SkillID, ImproveType, Stage, PointKind, Amount, SpentAt FROM GameDB00.dbo.RC627_SkillPointSpend ORDER BY SpendIDX"))
        print("backup:", target)
        for text, _ in parts:
            cur.execute(text)
        cur.execute("USE GameDB00")
        cur.execute("SAVE TRANSACTION skill_refund_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION skill_refund_selftest")
        again = installed(cur, parts)
        if not all(again.values()):
            raise RuntimeError(f"second pass would still replace {[n for n, ok in again.items() if not ok]}")
        conn.commit()
        print("committed.  The running servers need no restart for the procedures (restart only for the content keys of install-skill-fix627.py).")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
