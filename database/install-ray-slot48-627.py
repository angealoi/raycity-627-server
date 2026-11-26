"""Install ray-slot48-627.sql: the capacity of a car's equipment inventory 44 -> 48 in the GameDB00 procedures that
report or check it (feature 20: the 627 client's equipment cells 42..47). No table or column is added.

Default is a dry run, which writes nothing:
  - both batches of the file are PARSED by the server (SET PARSEONLY ON: nothing is executed);
  - the installed procedures are read (SELECT from sys.sql_modules) and the change the script would make is worked out
    here with the same rule as the script (the two literal texts, the header = first CREATE followed by PROC) and
    printed: procedure, the line before and after, where its header is, whether its SET options are ON / ON.
A dry run problem is anything that would make the script stop (header not found, SET options, parse error).

Installing needs --apply --servers-stopped (LocalDB is shared with the game servers; never while they run):
  1. the current definition of every affected procedure is saved to
     verify-20261125/pre-install-defs-slot48/GameDB00.<procedure>.sql;
  2. the file runs as it is (@Apply = 1): one transaction, any error rolls everything back;
  3. check: no procedure reports 44 any more, the same procedures now hold 48, and GetInventoryItem /
     GetCarInventoryList are among them.
Running it twice is harmless (the second run finds nothing to change).
Shared helpers: install-recovery-contract-fixes627b.py (connection to the isolated LocalDB only).
"""

import argparse
from importlib import import_module
import json
from pathlib import Path
import re
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
SQL = RUN / "ray-slot48-627.sql"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-slot48"
DATABASE = "GameDB00"
OLD = ("InventoryType = 1 THEN 44 ELSE", "InventoryType WHEN 1 THEN 44 ELSE")
NEW = ("InventoryType = 1 THEN 48 ELSE", "InventoryType WHEN 1 THEN 48 ELSE")
REQUIRED = {"GetInventoryItem", "GetCarInventoryList"}  # what the server sends to the client as the capacity
FIND = """
    SELECT o.name, m.definition, m.uses_ansi_nulls, m.uses_quoted_identifier
      FROM sys.sql_modules AS m JOIN sys.objects AS o ON o.object_id = m.object_id
     WHERE o.type = 'P' AND o.schema_id = SCHEMA_ID(N'dbo') AND (m.definition LIKE ? OR m.definition LIKE ?)
     ORDER BY o.name"""


def batches():
    text = SQL.read_text(encoding="utf-8-sig").replace("\r\n", "\n")
    return [b.strip("\n") for b in re.split(r"^GO[ \t]*$", text, flags=re.M) if b.strip()]


def affected(cursor, texts):
    return [tuple(row) for row in cursor.execute(FIND, f"%{texts[0]}%", f"%{texts[1]}%").fetchall()]


def header_at(definition):
    """1-based position of the first CREATE whose next word starts with PROC (the script's rule), 0 when none."""
    position = 0
    while True:
        position = definition.upper().find("CREATE", position)
        if position < 0:
            return 0
        following = re.sub(r"[\t\r\n]", " ", definition[position + 6:position + 66]).lstrip(" ")
        if following.upper().startswith("PROC"):
            return position + 1
        position += 1


def plan(rows):
    report, problems = {}, []
    for name, definition, ansi, quoted in rows:
        at = min(i for i in (definition.find(OLD[0]), definition.find(OLD[1])) if i >= 0)
        changed = definition.replace(OLD[0], NEW[0]).replace(OLD[1], NEW[1])
        header = header_at(changed)
        places = definition.count(OLD[0]) + definition.count(OLD[1])
        report[name] = {"places": places, "before": definition[at:at + 60].split("\n")[0],
                        "after": changed[at:at + 60].split("\n")[0], "header_at": header,
                        "set_options_on": bool(ansi) and bool(quoted)}
        if header == 0:
            problems.append(f"{name}: procedure header not found")
        elif not re.match(r"CREATE\s+PROC(EDURE)?\s+(\[?dbo\]?\.)?\[?%s\]?\b" % re.escape(name),
                          changed[header - 1:], re.I):
            problems.append(f"{name}: the first CREATE ... PROC is not this procedure's header (a comment?)")
        if not (ansi and quoted):
            problems.append(f"{name}: not created with ANSI_NULLS and QUOTED_IDENTIFIER ON")
    return report, problems


def dry_run():
    problems, report = [], {}
    try:
        connection = base.connect(DATABASE, autocommit=True)
        cursor = connection.cursor()
        try:
            cursor.execute("SET PARSEONLY ON")
            for index, batch in enumerate(batches()):
                try:
                    cursor.execute(batch)
                    report[f"batch {index + 1} parse"] = "ok"
                except Exception as error:
                    report[f"batch {index + 1} parse"] = str(error)[-300:]
                    problems.append(f"batch {index + 1}: parse error {error}")
        finally:
            cursor.execute("SET PARSEONLY OFF")
        rows = affected(cursor, OLD)
        report["to change"], issues = plan(rows)
        problems += issues
        done = [row[0] for row in affected(cursor, NEW)]
        report["already 48"] = done
        missing = REQUIRED - {row[0] for row in rows} - set(done)
        if missing:
            problems.append(f"{sorted(missing)}: neither 44 nor 48 found (the procedure text changed?)")
        connection.close()
    except Exception as error:
        report["server"] = f"checks skipped: {error}"
        problems.append(f"server checks skipped: {error}")
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return problems


def apply():
    connection = base.connect(DATABASE, autocommit=True)
    cursor = connection.cursor()
    rows = affected(cursor, OLD)
    _, problems = plan(rows)
    if problems:
        raise RuntimeError("; ".join(problems))
    BACKUP.mkdir(parents=True, exist_ok=True)
    for name, definition, _, _ in rows:
        target = BACKUP / f"{DATABASE}.{name}.sql"
        if not target.exists():  # keep the first (pre-install) definition when the script is run again
            target.write_text(definition, encoding="utf-8", newline="")
    for batch in batches():
        cursor.execute(batch)
        while cursor.nextset():
            pass
    left = [row[0] for row in affected(cursor, OLD)]
    now = {row[0] for row in affected(cursor, NEW)}
    expected = {row[0] for row in rows}
    if left or not expected <= now or not REQUIRED <= now:
        raise RuntimeError(f"After the install: still 44 in {left}; 48 in {sorted(now)}; expected {sorted(expected)}")
    sys.path.insert(0, str(RUN))
    from wave3_common import assert_no_lob_result_columns
    assert_no_lob_result_columns(cursor)  # post-install (autocommit: already installed): no MAX/LOB result column
    connection.close()
    print(json.dumps({"changed": sorted(expected), "with 48 now": sorted(now), "backup": str(BACKUP)}, indent=1))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--apply", action="store_true", help="execute the script (default: dry run, nothing written)")
    parser.add_argument("--servers-stopped", action="store_true",
                        help="confirms that no game server process is connected to the shared LocalDB instance")
    arguments = parser.parse_args()
    if not arguments.apply:
        problems = dry_run()
        print("dry run: " + ("no problem found, nothing written" if not problems else f"{len(problems)} problem(s)"))
        for problem in problems:
            print("  " + problem)
        return 1 if problems else 0
    if not arguments.servers_stopped:
        parser.error("--apply needs --servers-stopped: the LocalDB instance is shared with the running game servers")
    apply()
    return 0


if __name__ == "__main__":
    sys.exit(main())
