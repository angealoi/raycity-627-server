"""Quest dialog markup (specs-20261125/dealer-quest-menu-hang.md).  SQL: quest-dialog-markup627.sql.

  GameDefinition.dbo.RC_GetQuestList   Nvarchar3 / Nvarchar5 -> nvarchar(400);  Nvarchar3 (offer dialog) and Nvarchar5 (reward dialog) of every row
                                       become <d><p><t>..</t></p></d>  (627 client: one page per <p>, plain text = 0 pages = accept button never shown)

    python install-quest-dialog-markup627.py             # READ-ONLY (same as --dry-run): counts, longest result, parse-only syntax check
    python install-quest-dialog-markup627.py --apply     # refuses while server processes run; ONE transaction; commits only if the checks pass

Backup before --apply: verify-20261125/pre-install-quest-dialog-markup-<stamp>/ (RC_GetQuestList-before.csv with Int1, Nvarchar3, Nvarchar4, Nvarchar5,
undo.sql = values + column widths back).  Checks inside the transaction (a failure rolls everything back): every row's Nvarchar3 and Nvarchar5 parse as XML
with root d and >= 1 <p><t>, longest value <= 400, a second run of the UPDATEs changes 0 rows, dbo.GetQuestList still returns 19 columns and 1,596 rows.
GameServer must be restarted afterwards (quest definitions are read at start).
"""
import argparse
import csv
import datetime
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
sys.path.insert(0, str(RUN))
from quest_dialog_markup627 import COLUMN_CHARS, PAGE_MAX, to_markup  # noqa: E402

INSTANCE = "RC627H231127"
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")
SQL = RUN / "quest-dialog-markup627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
TABLE = "GameDefinition.dbo.RC_GetQuestList"
ESC = "REPLACE(REPLACE(REPLACE({}, N'&', N'&amp;'), N'<', N'&lt;'), N'>', N'&gt;')"
SRC3 = "COALESCE(NULLIF(Nvarchar3, N''), Nvarchar1)"
SRC5 = "COALESCE(NULLIF(Nvarchar4, N''), N'보상을 받으세요.')"
TODO3 = f"ISNULL(Nvarchar3, N'') NOT LIKE N'<d>%' AND COALESCE(NULLIF(Nvarchar3, N''), Nvarchar1, N'') <> N''"
TODO5 = "ISNULL(Nvarchar5, N'') = N''"


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance, autocommit):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    conn = pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE=GameDefinition;Trusted_Connection=Yes;", autocommit=autocommit, timeout=8)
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


def widths(cur):
    return {r[0]: r[1] for r in cur.execute("SELECT name, max_length FROM GameDefinition.sys.columns WHERE object_id = OBJECT_ID(N'dbo.RC_GetQuestList') "
                                            "AND name IN (N'Nvarchar3', N'Nvarchar5')")}


def plan(cur):
    n3 = cur.execute(f"SELECT COUNT(*) FROM {TABLE} WHERE {TODO3}").fetchval()
    n5 = cur.execute(f"SELECT COUNT(*) FROM {TABLE} WHERE {TODO5}").fetchval()
    empty3 = cur.execute(f"SELECT COUNT(*) FROM {TABLE} WHERE {TODO3} AND ISNULL(Nvarchar3, N'') = N''").fetchval()
    empty4 = cur.execute(f"SELECT COUNT(*) FROM {TABLE} WHERE {TODO5} AND ISNULL(Nvarchar4, N'') = N''").fetchval()
    longest_src = cur.execute(f"SELECT ISNULL(MAX(LEN({SRC3})), 0) FROM {TABLE} WHERE {TODO3}").fetchval()
    longest_src5 = cur.execute(f"SELECT ISNULL(MAX(LEN({SRC5})), 0) FROM {TABLE} WHERE {TODO5}").fetchval()
    longest3 = cur.execute(f"SELECT ISNULL(MAX(LEN(N'<d><p><t>' + {ESC.format(SRC3)} + N'</t></p></d>')), 0) FROM {TABLE} WHERE {TODO3}").fetchval()
    longest5 = cur.execute(f"SELECT ISNULL(MAX(LEN(N'<d><p><t>' + {ESC.format(SRC5)} + N'</t></p></d>')), 0) FROM {TABLE} WHERE {TODO5}").fetchval()
    total = cur.execute(f"SELECT COUNT(*) FROM {TABLE}").fetchval()
    return dict(rows=total, nvarchar3_to_change=n3, nvarchar5_to_change=n5, nvarchar3_empty_uses_name=empty3, nvarchar5_empty_uses_fallback=empty4,
                longest_source=max(longest_src, longest_src5), longest_result_nvarchar3=longest3, longest_result_nvarchar5=longest5, page_max=PAGE_MAX)


def check_markup(cur):
    bad, longest = [], 0
    for int1, n3, n5 in cur.execute(f"SELECT Int1, Nvarchar3, Nvarchar5 FROM {TABLE}").fetchall():
        for label, text in (("Nvarchar3", n3), ("Nvarchar5", n5)):
            try:
                root = ET.fromstring(text or "")
                ok = root.tag == "d" and len(root.findall("p")) >= 1 and all(p.find("t") is not None for p in root.findall("p"))
            except ET.ParseError:
                ok = False
            longest = max(longest, len(text or ""))
            if not ok:
                bad.append((int1, label, text))
    return bad, longest


def lit(value):
    return "NULL" if value is None else "N'" + value.replace("'", "''") + "'"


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
        before = widths(cur)
        print("== column widths (bytes) before:", before, " target 800")
        info = plan(cur)
        print("== plan:", info)
        if info["longest_source"] > PAGE_MAX:
            raise SystemExit(f"a source text is longer than {PAGE_MAX} characters ({info['longest_source']}): it would need a second <p>; "
                             "split it with quest_dialog_markup627.to_markup before running this script")
        if max(info["longest_result_nvarchar3"], info["longest_result_nvarchar5"]) > COLUMN_CHARS:
            raise SystemExit("a result would be longer than the column")
        sample = [tuple(r) for r in cur.execute(f"SELECT TOP 3 Int1, Nvarchar3, Nvarchar4 FROM {TABLE} WHERE {TODO3} AND Nvarchar3 <> N'' ORDER BY Int1")]
        print("== sample (module result):", [(r[0], to_markup(r[1])) for r in sample])
        parse_check(cur, parts)
        print("== syntax check (SET PARSEONLY ON) of every batch in quest-dialog-markup627.sql: passed")
        if not args.apply:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-quest-dialog-markup627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-quest-dialog-markup-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        rows = [tuple(r) for r in cur.execute(f"SELECT Int1, Nvarchar3, Nvarchar4, Nvarchar5 FROM {TABLE} ORDER BY Int1")]
        with (target / "RC_GetQuestList-before.csv").open("w", newline="", encoding="utf-8-sig") as handle:
            writer = csv.writer(handle)
            writer.writerow(["Int1", "Nvarchar3", "Nvarchar4", "Nvarchar5"])
            writer.writerows(rows)
        undo = ["-- Undo of install-quest-dialog-markup627.py --apply (servers stopped).", "USE [GameDefinition]", "GO"]
        undo += [f"UPDATE dbo.RC_GetQuestList SET Nvarchar3 = {lit(r[1])}, Nvarchar5 = {lit(r[3])} WHERE Int1 = {r[0]};" for r in rows]
        if before.get("Nvarchar3", 0) < 800:
            undo += ["ALTER TABLE dbo.RC_GetQuestList ALTER COLUMN Nvarchar3 nvarchar(50) NULL;"]
        if before.get("Nvarchar5", 0) < 800:
            undo += ["ALTER TABLE dbo.RC_GetQuestList ALTER COLUMN Nvarchar5 nvarchar(50) NULL;"]
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target)

        for text, _ in parts:
            cur.execute(text)
        print("widths after:", widths(cur))
        bad, longest = check_markup(cur)
        if bad:
            raise RuntimeError(f"{len(bad)} rows without valid markup, first: {bad[:3]}")
        if longest > COLUMN_CHARS or any(w != 800 for w in widths(cur).values()):
            raise RuntimeError(f"width/length check failed (longest {longest})")
        again = 0
        for text, is_use in parts:
            if "UPDATE dbo.RC_GetQuestList" in text:
                cur.execute(text)
                again += max(cur.rowcount, 0)
        if again:
            raise RuntimeError(f"second run changed {again} rows (not idempotent)")
        cur.execute("EXEC dbo.GetQuestList")
        cols = len(cur.description)
        count = len(cur.fetchall())
        if (cols, count) != (19, info["rows"]):
            raise RuntimeError(f"GetQuestList shape (columns, rows) = {(cols, count)}")
        print(f"checks passed: {info['rows']} rows, longest value {longest}, second run 0 rows, GetQuestList 19 columns (contract: col0..col18)")
        conn.commit()
        print("committed.  Restart the GameServer (quest definitions are read at start).")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
