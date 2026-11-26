"""Result-set audit of every stored procedure in the 8 LocalDB databases (read-only).

Why: the server (GS 0x00770140) allocates its row buffer from the sum of the provider's column sizes, so a MAX/LOB result
column (ColumnSize ~2^30) kills the process with std::bad_alloc.  `lob_columns(cur)` is the shared post-install check used
by wave3_common.assert_no_lob_result_columns(); `python resultset_audit627.py` writes verify-20261125/proc-resultset-audit.csv.
"""
import csv, re, sys
from pathlib import Path

RUN = Path(__file__).resolve().parent
LOB_TYPES = ("text", "ntext", "image", "xml")
ROLE_DB = {"globalDb": ["GlobalAccount"], "gameDb": ["GameDB00"], "gameDefDb": ["GameDefinition"], "gameStatDb": ["GameStat"],
           "eventDb": ["GameEvent"], "couponDb": ["GameCoupon"]}
ALL_DBS = ["GlobalAccount", "GameDB00", "GameDefinition", "GameStat", "GameEvent", "GameCoupon"]   # role unknown: any served DB


def is_lob(type_name, max_length):
    base = (type_name or "").split("(")[0].lower()
    return max_length == -1 or base in LOB_TYPES


def lob_columns(cur, procs=None):
    """First-result-set MAX/LOB columns + MAX/LOB OUTPUT parameters of the procedures of the current database.
    Returns [(procedure, 'col:<name>:<type>' or 'param:<name>:<type>')]; procs=None checks every user procedure.
    A procedure whose result set cannot be described is skipped here (the audit CSV lists those)."""
    found = []
    where = "" if procs is None else " AND p.name IN (" + ",".join("'%s'" % n.replace("'", "''") for n in procs) + ")"
    cur.execute("SELECT p.object_id, p.name FROM sys.procedures AS p WHERE p.is_ms_shipped=0" + where)
    for object_id, name in cur.fetchall():
        try:
            for column, type_name, length in cur.execute(
                    "SELECT name, system_type_name, max_length FROM sys.dm_exec_describe_first_result_set_for_object(?,0) "
                    "WHERE is_hidden=0", object_id).fetchall():
                if is_lob(type_name, length):
                    found.append((name, f"col:{column}:{type_name}"))
        except Exception:
            pass
        for pname, type_name, length in cur.execute(
                "SELECT p.name, TYPE_NAME(p.system_type_id), p.max_length FROM sys.parameters AS p "
                "WHERE p.object_id=? AND p.is_output=1 AND p.parameter_id>0", object_id).fetchall():
            if is_lob(type_name, length):
                found.append((name, f"param:{pname}:{type_name}"))
    return found


def contract():
    spec = RUN.parent / "analysis-v2" / "60-server627-spec" / "db-gap"
    cols, procs = {}, set()
    for name in ("contracts-gs-columns.csv", "agents/contracts-agents-columns.csv"):
        with (spec / name).open(encoding="utf-8-sig", newline="") as f:
            for r in csv.DictReader(f):
                for db in ROLE_DB.get(r["db_role"], ALL_DBS):
                    cols.setdefault((db, r["proc"]), {}).setdefault(int(r["pos"]), r["sql_type"])
    for name in ("contracts-gs-params.csv", "agents/contracts-agents-params.csv"):
        with (spec / name).open(encoding="utf-8-sig", newline="") as f:
            for r in csv.DictReader(f):
                procs |= {(db, r["proc"]) for db in ROLE_DB.get(r["db_role"], ALL_DBS)}
    procs |= set(cols)
    return procs, cols


def main():
    sys.path.insert(0, str(RUN / "tools-defsync"))
    import defsync_lib as L
    procs, cols = contract()
    master = L.connect(L.SHARED, "master").cursor()
    dbs = [r[0] for r in master.execute("SELECT name FROM sys.databases WHERE database_id>4 ORDER BY name")]
    out = RUN / "verify-20261125" / "proc-resultset-audit.csv"
    rows = []
    for db in dbs:
        cur = L.connect(L.SHARED, db).cursor()
        for object_id, name, text in cur.execute(
                "SELECT p.object_id, p.name, OBJECT_DEFINITION(p.object_id) FROM sys.procedures AS p "
                "WHERE p.is_ms_shipped=0 ORDER BY p.name").fetchall():
            in_contract = (db, name) in procs
            lob, wide, mism, err, ncols = [], [], [], "", ""
            try:
                res = cur.execute("SELECT name, system_type_name, max_length FROM "
                                  "sys.dm_exec_describe_first_result_set_for_object(?,0) WHERE is_hidden=0 ORDER BY column_ordinal",
                                  object_id).fetchall()
                ncols = len(res)
                for i, (c, t, ln) in enumerate(res, 1):
                    if is_lob(t, ln):
                        lob.append(f"{i}:{c}:{t}")
                    elif t.split("(")[0] in ("nvarchar", "varchar", "nchar", "char") and ln > 2000:
                        wide.append(f"{i}:{c}:{t}")
                    want = cols.get((db, name), {}).get(i)
                    if want and in_contract:
                        have = t.split("(")[0]
                        if have != want and not (want == "nvarchar" and have in ("varchar", "nchar", "char")):
                            mism.append(f"{i}:{c} {have}!={want}")
            except Exception as e:
                err = str(e).split("]")[-1].strip()[:120]
                res = []
            outp = [f"{n}:{t}" for n, t, ln in cur.execute(
                "SELECT p.name, TYPE_NAME(p.system_type_id), p.max_length FROM sys.parameters AS p "
                "WHERE p.object_id=? AND p.is_output=1 AND p.parameter_id>0", object_id).fetchall() if is_lob(t, ln)]
            textmax = bool(re.search(r"(?i)\b(?:n?var(?:char|binary)\s*\(\s*max\s*\)|ntext|\btext\b)", text or ""))
            want_n = len(cols[(db, name)]) if (db, name) in cols else ""
            rows.append([db, name, "yes" if in_contract else "no", want_n, ncols, err,
                         "; ".join(lob), "; ".join(wide), "; ".join(outp), "; ".join(mism),
                         "diff" if (want_n != "" and ncols != "" and want_n != ncols) else "", "yes" if textmax else ""])
    rows.sort()
    with out.open("w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["database", "procedure", "in_contract", "contract_cols", "actual_cols", "describe_error", "lob_result_cols",
                    "wide_string_cols(>1000 chars)", "lob_output_params", "type_mismatch_vs_contract", "colcount_vs_contract",
                    "text_mentions_max_or_text"])
        w.writerows(rows)
    print("databases:", dbs, "procedures:", len(rows))
    for key, idx in (("lob", 6), ("lob params", 8), ("wide", 7), ("mismatch", 9), ("colcount", 10), ("describe error", 5), ("text-max", 11)):
        hits = [r for r in rows if r[idx]]
        print(f"{key}: {len(hits)}")
        for r in hits[:60]:
            print("  ", r[0], r[1], "contract" if r[2] == "yes" else "-", r[idx], r[3], r[4])


if __name__ == "__main__":
    main()
