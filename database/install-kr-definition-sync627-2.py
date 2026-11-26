"""Installer of the second KR definition sync round (2026-11-25): groups text, skillcar, world.

    text      caches 05 option groups, 07 set items, 13 block words (new table RC627_BlockKeyword, changed GetBlockKeywordList)
    skillcar  caches 11 skills + car list/skill, 14 zones, 06 regions/areas, guild level table
    world     caches 16 quest NPC, 21 mission global reward, 20 road fight, 02 deal shops (new table RC627_RoadFightRivalText,
              changed GetRoadFightRivalNPC)
    (09 strings, 10 recycling, 18 cars, 00 bingo, 03 enchant need no rows: they are measured and verified by verify_text.py)

WRITTEN, NOT RUN AGAINST THE SHARED INSTANCE.  Default mode is a dry run: it parse-checks the SQL files (SET PARSEONLY) and
prints the plan of every group (SELECT / EXEC of the definition procedures against the KR cache dump); nothing is created,
written or locked for writing.

--apply (one database transaction on GameDefinition):
  1. every table named in the `-- TABLES:` header of the group files is saved row by row to
     verify-20261125/pre-install-kr-definition-sync-2/<instance>/<time>/<table>.csv (an existing backup is never overwritten;
     a table that does not exist yet is recorded as null), and the current text of every procedure the files CREATE OR ALTER
     is saved as <name>.sql;
  2. the group files run in order (text, skillcar, world), batch by batch;
  3. each group's verify module runs the real procedures and compares them with the KR cache dump: any problem rolls the whole
     installation back;
  4. commit.
--apply on the shared instance needs --servers-stopped (the instance is shared with the running servers).
Other instances (for example RC627W3Fresh, a private clone) need only --apply.  --rollback-after runs everything and then
rolls back (a rehearsal that leaves the instance as it was).

    python install-kr-definition-sync627-2.py                                    # dry run on the shared instance
    python install-kr-definition-sync627-2.py --instance RC627W3Fresh --apply    # test on the private clone
    python install-kr-definition-sync627-2.py --apply --servers-stopped          # the real installation

Install order note: quest-mission-sample627.sql also CREATEs GetBlockKeywordList (the old single-list body).  Install it BEFORE
this file, or take that procedure out of it; otherwise the KR type-aware body written here is overwritten.
"""

import argparse
import csv
from datetime import datetime
import importlib
import json
from pathlib import Path
import re
import sys

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN / "tools-defsync"))
sys.path.insert(0, str(RUN))
import defsync_lib as L  # noqa: E402
import defsync2_lib as L2  # noqa: E402

GROUPS = ["text", "skillcar", "world"]
BACKUP_ROOT = RUN / "verify-20261125" / "pre-install-kr-definition-sync-2"
RESULT_DIR = RUN / "verify-20261125" / "kr-definition-sync"


def procs_of(text):
    return sorted(set(re.findall(r"(?im)^\s*CREATE\s+OR\s+ALTER\s+PROC(?:EDURE)?\s+(?:\[?dbo\]?\.)?\[?(\w+)\]?", text)))


def backup(cur, instance, groups):
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    folder = BACKUP_ROOT / instance / stamp
    folder.mkdir(parents=True, exist_ok=False)
    tables, procs = [], []
    for group in groups:
        text = L2.sql_path(group).read_text(encoding="utf-8")
        for table in L2.tables_of(text):
            if table not in tables:
                tables.append(table)
        for proc in procs_of(text):
            if proc not in procs:
                procs.append(proc)
    manifest = {"tables": {}, "procedures": {}}
    for table in tables:
        if cur.execute("SELECT OBJECT_ID(?, 'U')", "dbo." + table).fetchval() is None:
            manifest["tables"][table] = None
            continue
        cur.execute(f"SELECT * FROM dbo.[{table}]")
        names = [d[0] for d in cur.description]
        count = 0
        with (folder / f"{table}.csv").open("x", encoding="utf-8-sig", newline="") as out:
            writer = csv.writer(out)
            writer.writerow(names)
            while True:
                chunk = cur.fetchmany(2000)
                if not chunk:
                    break
                writer.writerows([["" if v is None else v for v in row] for row in chunk])
                count += len(chunk)
        manifest["tables"][table] = count
    for proc in procs:
        body = cur.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?))", "dbo." + proc).fetchval()
        manifest["procedures"][proc] = None if body is None else len(body)
        if body is not None:
            with (folder / f"proc-{proc}.sql").open("x", encoding="utf-8", newline="") as out:
                out.write(body)
    (folder / "manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    return folder, manifest


def short(obj, limit=40):
    """Plan dictionaries with long id lists -> counts (the full lists are in the result file of --full-plan)."""
    if isinstance(obj, dict):
        return {k: short(v, limit) for k, v in obj.items()}
    if isinstance(obj, list) and len(obj) > limit:
        return {"count": len(obj), "first": obj[:10]}
    return obj


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--instance", default=L.SHARED)
    parser.add_argument("--groups", default=",".join(GROUPS))
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    parser.add_argument("--rollback-after", action="store_true")
    parser.add_argument("--check-idempotent", action="store_true",
                        help="run the files a second time inside the transaction; any step that still changes rows is a problem")
    parser.add_argument("--full-plan", action="store_true", help="keep the complete id lists in the result file")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    groups = [g for g in args.groups.split(",") if g]
    if any(g not in GROUPS for g in groups):
        parser.error(f"groups must be among {GROUPS}")
    if args.apply and args.instance == L.SHARED and not args.servers_stopped:
        parser.error("--apply on the shared instance needs --servers-stopped")
    RESULT_DIR.mkdir(parents=True, exist_ok=True)
    modules = {g: importlib.import_module(f"verify_{g}") for g in groups}
    connection = L.connect(args.instance, "GameDefinition")
    cur = connection.cursor()
    result = {"instance": args.instance, "mode": "apply" if args.apply else "dry-run", "groups": groups}
    try:
        result["batches_parse_checked"] = {g: L2.parse_check(cur, L2.sql_path(g)) for g in groups}
        connection.rollback()
        plan = {g: modules[g].plan(cur) for g in groups}
        connection.rollback()
        result["plan"] = plan if args.full_plan else short(plan)
        if not args.apply:
            out = RESULT_DIR / f"{args.instance}-2-dry-run.json"
            out.write_text(json.dumps(result, ensure_ascii=False, indent=1, default=str), encoding="utf-8")
            print(json.dumps(result, ensure_ascii=False, indent=1, default=str)[:12000])
            return
        folder, manifest = backup(cur, args.instance, groups)
        connection.rollback()
        result["backup"] = {"folder": str(folder), "manifest": manifest}
        cur.execute("SET XACT_ABORT ON")
        problems = []
        result["log"] = {}
        result["verify"] = {}
        for g in groups:
            L2.clear_log(cur)
            L2.run_file(cur, L2.sql_path(g))
            result["log"][g] = L2.log_rows(cur)
        if args.check_idempotent:
            result["second_pass"] = {}
            for g in groups:
                L2.clear_log(cur)
                L2.run_file(cur, L2.sql_path(g))
                again = [(step, n) for step, n in L2.log_rows(cur) if n]
                result["second_pass"][g] = again
                problems += [f"{g}: second pass still changes {step}: {n} rows" for step, n in again]
        for g in groups:
            summary, probs = modules[g].verify(cur)
            result["verify"][g] = summary
            problems += [f"{g}: {p}" for p in probs]
        if problems or args.rollback_after:
            connection.rollback()
            result["problems"] = problems
            result["committed"] = False
        else:
            from wave3_common import assert_no_lob_result_columns  # post-install: no MAX/LOB result column (server row buffer)
            assert_no_lob_result_columns(cur)
            connection.commit()
            result["committed"] = True
    except BaseException:
        connection.rollback()
        raise
    finally:
        connection.close()
    out = RESULT_DIR / f"{args.instance}-2-apply-{datetime.now().strftime('%Y%m%d-%H%M%S')}.json"
    out.write_text(json.dumps(result, ensure_ascii=False, indent=1, default=str), encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False, indent=1, default=str)[:12000])
    if result.get("problems"):
        sys.exit(1)


if __name__ == "__main__":
    main()
