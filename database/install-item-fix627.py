"""Item fixes D3 and D2 of specs-20261125/item-inventory-and-test-matrix.md (2026-11-25).  SQL: item-fix627.sql.  ARBITRARY rules are listed there.

  D3  GameDefinition.GetSkillInstanceList     ORDER BY SkillID, level (the 580 loader indexes by level, so this is belt and braces)
  D2  GameDB00.RC627_RollItemOptions (new)    the server's option roll (equipment candidates / rune groups / jewel table) inside the database
      GameDB00.RC627_GrantInventoryReward     grants rolled options instead of 0,0,0
  D6b GameDefinition.RC_GetItemList row 19534 (jewel charm): SkillID and CharmType copied from 11339 (1001, 1); the row is backed up first

    python install-item-fix627.py              # READ-ONLY (same as --dry-run): current state, what would change, parse-only syntax check,
                                               # plus the read-only findings for D4 / D6 / D7
    python install-item-fix627.py --apply      # refuses while server processes run; one transaction over GameDefinition + GameDB00

Backup before --apply: verify-20261125/pre-install-item-fix-<stamp>/ (the three procedure definitions as .sql, and RC_GetItemList-19534-11339.csv =
the two charm rows before D6b; the test-racer rows are backed up by verify-20261125/set_item_test_spec.py).
--apply runs the real statements first, then a self-test inside a SAVEPOINT that is rolled back (it empties and refills the garage of a test
racer INSIDE the savepoint only), then a second pass that must find nothing to change, then commits.  Restart GameServer afterwards
(the GS reads the skill tables at log-in).
"""
import argparse
import csv
import datetime
import itertools
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "item-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
PROCS = {  # procedure -> database
    "GetSkillInstanceList": "GameDefinition",
    "RC627_RollItemOptions": "GameDB00",
    "RC627_GrantInventoryReward": "GameDB00",
}
SKILL_INSTANCE_COLUMNS = ["SkillID", "unknow1", "needSP", "unknow3", "unknow4", "unknow5", "unknow6", "unknow7", "unknow8",
                          "SkillListDescription", "SkillLevel", "SkillListPreDesc", "SkillPrice"]
TEST_CHARACTERS = (12690, 12585, 12579)
CHARM_SOURCE, CHARM_TARGET = 11339, 19534


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDefinition;Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)


def squash(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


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
            out.append((database, raw.strip(), True))
        else:
            out.append((database, raw.strip(), False))
    return out


def procedure_texts(parts):
    found = {}
    for database, text, is_use in parts:
        match = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", text)
        if match and not is_use:
            found[match.group(1)] = (database, text)
    return found


def check_sources(parts):
    new = procedure_texts(parts)
    for name, database in PROCS.items():
        if name not in new or new[name][0] != database:
            raise SystemExit(f"{SQL.name}: procedure {name} missing or in the wrong database section")
    return new


def live_definition(cur, database, name):
    return cur.execute(f"SELECT m.definition FROM {database}.sys.sql_modules m WHERE m.object_id=OBJECT_ID(N'{database}.dbo.{name}')").fetchval()


def param_list(cur, database, name):
    rows = cur.execute(f"SELECT p.name, TYPE_NAME(p.user_type_id), p.is_output FROM {database}.sys.parameters p WHERE p.object_id=OBJECT_ID(N'{database}.dbo.{name}') ORDER BY p.parameter_id").fetchall()
    return [f"{r[0]}:{r[1]}{' OUT' if r[2] else ''}" for r in rows]


def norm(text):
    text = re.sub(r"CREATE\s+(OR\s+ALTER\s+)?PROC(EDURE)?", "CREATE PROCEDURE", text, count=1, flags=re.I)
    return squash(re.sub(r"\[(\w+)\]", r"\1", text)).rstrip("; ")


def charm_rows(cur):
    """{item id: (SkillID, CharmType)} of the source charm and the charm that must carry the same link."""
    return {r[0]: (r[1], r[2]) for r in cur.execute("SELECT id, SkillID, CharmType FROM GameDefinition.dbo.RC_GetItemList WHERE id IN (?, ?)", CHARM_SOURCE, CHARM_TARGET)}


def charm_pending(cur):
    rows = charm_rows(cur)
    return CHARM_SOURCE in rows and CHARM_TARGET in rows and rows[CHARM_TARGET] != rows[CHARM_SOURCE]


def plan(cur, new):
    """{procedure: live definition} for the procedures whose live text differs from item-fix627.sql."""
    changes = {}
    for name, database in PROCS.items():
        live = live_definition(cur, database, name)
        if live is None or norm(live) != norm(new[name][1]):
            changes[name] = live
    return changes


def parse_check(cur, parts):
    """Syntax check only: SET PARSEONLY ON, nothing is executed or created."""
    cur.execute("SET PARSEONLY ON")
    try:
        for database, text, is_use in parts:
            if not is_use:
                cur.execute(text)
    finally:
        cur.execute("SET PARSEONLY OFF")


def skill_orders(cur):
    """(skills whose rows come back in a non-ascending level order, total skills) - read through the real procedure."""
    skills = [r[0] for r in cur.execute("SELECT DISTINCT SkillID FROM GameDefinition.dbo.RC_GetSkillInstanceList ORDER BY SkillID").fetchall()]
    unsorted = []
    for skill in skills:
        levels = [r[1] for r in cur.execute("EXEC GameDefinition.dbo.GetSkillInstanceList ?", skill).fetchall()]
        if levels != sorted(levels):
            unsorted.append(skill)
    return unsorted, len(skills)


def show_findings(cur):
    """Read-only reports for D4 / D6 / D7 (nothing is changed for them)."""
    print("== D6 charms (types 10, 30) whose SkillID is 0 (NOT linked: the KR client cache 04 has SkillID 0 for all of them)")
    for r in cur.execute("SELECT id, name, type, CharmType, IconID, Bonding FROM GameDefinition.dbo.RC_GetItemList WHERE type IN (10,30) AND ISNULL(SkillID,0)=0 ORDER BY id"):
        print("  ", tuple(r))
    print("== D7 sets without members (the KR client cache 07 lists the same four with an empty member list)")
    for r in cur.execute("SELECT S.ItemSetIDX, S.ItemSetNAme, S.OptionID, (SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetOptionDef D WHERE D.PerfOptionGroupIDX=S.OptionID) AS option_rows "
                         "FROM GameDefinition.dbo.RC_GetSetItemList S WHERE NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC_GetSetItemDef M WHERE M.ItemSetIDX=S.ItemSetIDX) ORDER BY 1"):
        print("  ", tuple(r))
    n = cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetOptionDef WHERE Ops LIKE N'%MissionTime%'").fetchval()
    print(f"== D4 option groups with US_MissionTime: {n} (report only, not touched)")


def show_dry_run(cur, parts, new):
    unsorted, total = skill_orders(cur)
    print(f"== D3 GetSkillInstanceList: {len(unsorted)} of {total} skills come back in a non-ascending level order now: {unsorted[:20]}")
    first = [tuple(r[:2]) for r in cur.execute("EXEC GameDefinition.dbo.GetSkillInstanceList 1005").fetchall()]
    print("   1005 (SkillID, level) now:", first)
    changes = plan(cur, new)
    print("== D2 procedures")
    for name, database in PROCS.items():
        live = live_definition(cur, database, name)
        state = "will be created" if live is None else ("will be replaced" if name in changes else "already installed")
        print(f"  {database}.{name}: {state}")
        if live is not None:
            print(f"     now : {', '.join(param_list(cur, database, name))}")
    grant = live_definition(cur, "GameDB00", "RC627_GrantInventoryReward")
    print("   grant currently rolls options:", bool(grant and "RC627_RollItemOptions" in grant))
    rows = charm_rows(cur)
    print(f"== D6b charm {CHARM_TARGET} (SkillID, CharmType) now {rows.get(CHARM_TARGET)}, source {CHARM_SOURCE} {rows.get(CHARM_SOURCE)}: "
          f"{'will be updated' if charm_pending(cur) else 'already linked'}")
    show_findings(cur)
    parse_check(cur, parts)
    print("== syntax check (SET PARSEONLY ON) of every batch in item-fix627.sql: passed")
    return changes, unsorted


def backup(cur, stamp, root):
    target = root / f"pre-install-item-fix-{stamp}"
    target.mkdir(parents=True, exist_ok=False)
    for name, database in PROCS.items():
        definition = live_definition(cur, database, name)
        (target / f"{database}.{name}.sql").write_text(definition if definition is not None else "-- did not exist before this install\n", encoding="utf-8")
    cur.execute("SELECT * FROM GameDefinition.dbo.RC_GetItemList WHERE id IN (?, ?) ORDER BY id", CHARM_SOURCE, CHARM_TARGET)
    with (target / f"RC_GetItemList-{CHARM_TARGET}-{CHARM_SOURCE}.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow([d[0] for d in cur.description])
        writer.writerows([tuple(r) for r in cur.fetchall()])
    print("backup:", target)
    return target


def roll(cur, item):
    cur.execute("SET NOCOUNT ON; DECLARE @a int,@b int,@c int; EXEC GameDB00.dbo.RC627_RollItemOptions ?, @a OUTPUT, @b OUTPUT, @c OUTPUT; SELECT @a,@b,@c", item)
    while cur.description is None:
        cur.nextset()
    return tuple(cur.fetchone())


def self_test(cur):
    """Behaviour tests; the caller rolls back to the savepoint."""
    result = {}

    def need(name, got, want):
        result[name] = got
        if got != want:
            raise RuntimeError(f"self-test {name}: {got!r} != {want!r}")

    # D3 -------------------------------------------------------------------------------------------------------------------
    unsorted, total = skill_orders(cur)
    need("D3 skills with unsorted levels", unsorted, [])
    cur.execute("EXEC GameDefinition.dbo.GetSkillInstanceList 1005")
    need("D3 column names unchanged", [d[0] for d in cur.description], SKILL_INSTANCE_COLUMNS)
    rows = cur.fetchall()
    need("D3 1005 levels", [r[1] for r in rows], [1, 2, 3, 4, 5, 6])
    need("D3 1005 level 1 value (12814 is x1.5)", float(rows[0][5]), 150.0)
    need("D3 row count equals the table", sum(len(cur.execute("EXEC GameDefinition.dbo.GetSkillInstanceList ?", s).fetchall())
                                              for s in [r[0] for r in cur.execute("SELECT DISTINCT SkillID FROM GameDefinition.dbo.RC_GetSkillInstanceList")]),
         cur.execute("SELECT COUNT(*) FROM GameDefinition.dbo.RC_GetSkillInstanceList").fetchval())

    # D6b ----------------------------------------------------------------------------------------------------------------------
    rows = charm_rows(cur)
    need("D6b 19534 carries the link of 11339", rows[CHARM_TARGET], rows[CHARM_SOURCE])
    need("D6b link is skill 1001, charm type 1", rows[CHARM_TARGET], (1001, 1))
    need("D6b other charms with skill 1001 untouched", sorted(r[0] for r in cur.execute("SELECT id FROM GameDefinition.dbo.RC_GetItemList WHERE SkillID=1001 AND type IN (10,30)")), [11339, 14186, 18548, 19534])

    # D2 roll ---------------------------------------------------------------------------------------------------------------
    def candidates(item):
        rows = cur.execute("""SELECT CONVERT(int,O.[option]), CONVERT(int,O.optionIDX) FROM GameDefinition.dbo.RC_GetItemEquipOptionList O
                               WHERE O.ItemID=? AND NOT EXISTS (SELECT 1 FROM GameDefinition.dbo.RC627_BindEquipOptionOrder K WHERE K.ItemID=O.ItemID)
                              UNION ALL SELECT CONVERT(int,OptionSlot), CONVERT(int,OptionID) FROM GameDefinition.dbo.RC627_BindEquipOptionOrder WHERE ItemID=?""", item, item).fetchall()
        return {s: {c for slot, c in rows if slot == s} for s in (1, 2, 3)}

    for item in (8602, 9958, 9978, 19798, 20750, 20620):  # engine, booster, steer, emblem, turbo, type 130
        cand = candidates(item)
        seen = [set(), set(), set()]
        for _ in range(60):
            got = roll(cur, item)
            for i in range(3):
                if cand[i + 1]:
                    if got[i] not in cand[i + 1]:
                        raise RuntimeError(f"self-test roll {item}: slot {i + 1} gave {got[i]} outside {sorted(cand[i + 1])[:6]}")
                elif got[i] != 0:
                    raise RuntimeError(f"self-test roll {item}: slot {i + 1} has no candidate but gave {got[i]}")
                seen[i].add(got[i])
        for i in range(3):
            if len(cand[i + 1]) >= 4 and len(seen[i]) < 2:
                raise RuntimeError(f"self-test roll {item}: slot {i + 1} never varied over 60 rolls")
        result[f"D2 roll {item} slots with candidates"] = [len(cand[s]) for s in (1, 2, 3)]
    for item in (8655, 12814, 3550, 6680, 999999999):  # gear (no candidates), charm, paint, bumper, unknown
        need(f"D2 roll {item} is 0,0,0", roll(cur, item), (0, 0, 0))
    need("D2 jewel 14576", roll(cur, 14576), (360, 0, 0))
    need("D2 jewel 14574", roll(cur, 14574), (348, 0, 0))
    need("D2 jewel 14589", roll(cur, 14589), (438, 0, 0))
    for rune, count in ((18926, 1), (18938, 2), (18940, 3), (18942, 3), (19139, 0)):
        groups = [r[0] for r in cur.execute("SELECT GroupID FROM GameDefinition.dbo.RC627_RuneItemGroup WHERE ItemID=? ORDER BY Ordinal", rune)]
        options = {g: {r[0] for r in cur.execute("SELECT OptionID FROM GameDefinition.dbo.RC627_RuneGroupOption WHERE GroupID=?", g)} for g in groups}
        for _ in range(20):
            got = roll(cur, rune)
            filled = [v for v in got if v]
            if len(filled) != count or got[count:] != (0,) * (3 - count):
                raise RuntimeError(f"self-test rune {rune}: {got} does not fill exactly the first {count} slots")
            if count and not any(all(got[i] in options[g[i]] for i in range(count)) for g in itertools.permutations(groups, count)):
                raise RuntimeError(f"self-test rune {rune}: {got} is not one option from each of {count} different groups")
        result[f"D2 rune {rune} fills slots"] = count

    # D2 grant on a test racer's garage (emptied inside the savepoint) -----------------------------------------------------
    char = garage = None
    for c in TEST_CHARACTERS:
        row = cur.execute("SELECT CharacterID, GarageIDX, InventorySize FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID=?", c).fetchone()
        if row and row[1]:
            char, garage, size = row
            break
    if char is None:
        raise RuntimeError("no test racer found for the grant self-test")
    result["grant racer"] = (char, garage)
    cur.execute("DELETE GameDB00.dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", char, garage)

    def grant(item, amount, preferred=None):
        cur.execute("SET NOCOUNT ON; DECLARE @g int; EXEC GameDB00.dbo.RC627_GrantInventoryReward ?, ?, ?, ?, ?, @g OUTPUT; SELECT @g", char, garage, item, amount, preferred)
        while cur.description is None:
            cur.nextset()
        return cur.fetchone()[0]

    def rows_of(item):
        return [tuple(r) for r in cur.execute("SELECT ItemIDX, InventoryItemIDX, InventoryCellNo, ItemOption1, ItemOption2, ItemOption3 FROM GameDB00.dbo.RC_GetInventoryItem "
                                              "WHERE CharacterID=? AND CarInventoryIDX=? AND ItemID=? ORDER BY InventoryItemIDX", char, garage, item)]

    need("D2 grant 6 engines", grant(8602, 6), 6)
    engines = rows_of(8602)
    need("D2 engine rows ItemIDX = InventoryItemIDX", all(r[0] == r[1] for r in engines), True)
    need("D2 engine rows each in its own cell (stack 1)", len({r[2] for r in engines}), 6)
    cand = candidates(8602)
    need("D2 engine options come from the candidates", all(r[3 + i] in cand[i + 1] for r in engines for i in range(3) if cand[i + 1]), True)
    need("D2 engine rows are not all 0,0,0", any(r[3] or r[4] or r[5] for r in engines), True)
    need("D2 grant 3 charms 12814", grant(12814, 3), 3)
    charms = rows_of(12814)
    need("D2 charm rows 0,0,0 in one cell", ({r[3:] for r in charms}, len({r[2] for r in charms})), ({(0, 0, 0)}, 1))
    need("D2 grant rune 18940", grant(18940, 1), 1)
    need("D2 rune row has 3 options", all(rows_of(18940)[0][3:]), True)
    cur.execute("SET NOCOUNT ON; DECLARE @g int; EXEC GameDB00.dbo.RC627_GrantInventoryReward ?, ?, 8602, 1, NULL, @g OUTPUT; SELECT @g", -987654, garage)
    while cur.description is None:
        cur.nextset()
    need("D2 grant for a racer that does not own the inventory is refused", cur.fetchone()[0], 0)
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
    new = check_sources(parts)
    running = servers_running()
    if args.apply and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    conn = connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        changes, unsorted = show_dry_run(cur, parts, new)
        if not args.apply:
            print("dry run: nothing written.  Install with:  python install-item-fix627.py --apply")
            return
        if not changes and not charm_pending(cur):
            print("nothing to install (already applied)")
            conn.rollback()
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        backup(cur, stamp, Path(args.backup_root))
        for database, text, is_use in parts:
            cur.execute(text)
        cur.execute("USE GameDefinition")
        cur.execute("SAVE TRANSACTION item_fix_selftest")
        print("self-test:", self_test(cur))
        cur.execute("ROLLBACK TRANSACTION item_fix_selftest")
        cur.execute("USE GameDefinition")
        again = plan(cur, new)
        if again or charm_pending(cur):
            raise RuntimeError(f"second pass would still change {sorted(again)}")
        print("second pass changes: 0")
        conn.commit()
        print("committed.  Restart GameServer.")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
