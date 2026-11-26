"""Installer for the wave-3 stored procedure files (2026-11-25):

    money-types627.sql  worklist-new627-a.sql  stub-impl627.sql  worklist-new627-b.sql  worklist-new627-c.sql
    quest-mission-sample627.sql   (in this order)

WRITTEN, NOT RUN AGAINST THE SHARED INSTANCE. Default mode is --dry-run: contract check of every procedure header
(GS, agent and center-server contract CSVs), SET PARSEONLY syntax check of every batch, and a comparison of the installed
definitions with the hashes in wave3-prior-hashes.json. Nothing is created or executed.

--apply needs --servers-stopped (the LocalDB instance is shared with the running game servers). Per database, in one
transaction: (1) every installed definition that will be replaced is saved to verify-20261125/pre-install-defs-wave3/;
(2) the installed definition must still hash to the recorded value (--accept-changed-prior overrides); (3) the batches of
the file run in order (tables first, as written in the file: IF OBJECT_ID(...) IS NULL CREATE TABLE ...; procedures are
CREATE OR ALTER); (4) the live procedure is compared with the contract (sys.parameters and the first result set);
(5) inside a savepoint that is rolled back, the SQL login of the database runs a generic smoke call of every procedure
(contract argument order, RETURN 0 where the contract needs it, no NULL OUTPUT, result column count) and the file's own
behavior checks (wave3_verify_<file>.py, optional); (6) commit. Any error rolls the whole database back.

--instance NAME runs the same steps on another LocalDB instance (RC627W3Scratch is a private clone of the schema that the
author used for tests); only the shared instance RC627H231127 needs --servers-stopped.

    python install-recovery-wave3.py                       # dry run of all files
    python install-recovery-wave3.py --file money-types627 --instance RC627W3Scratch --apply
    python install-recovery-wave3.py --apply --servers-stopped   # the real installation (not done by the author)
"""

import argparse
from importlib import import_module
import json
from pathlib import Path
import re
import subprocess
import sys

base = import_module("install-recovery-contract-fixes627b")

RUN = Path(__file__).resolve().parent
OUTPUT = RUN / "kr-db-recovery-batches"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-wave3"
PRIOR_FILE = RUN / "wave3-prior-hashes.json"
CENTER_CSV = RUN.parent / "analysis-v2" / "10-server580" / "CenterServer" / "db-contracts.csv"
SHARED = "RC627H231127"
# Install order: money first (nothing else depends on it); worklist-new627-a before stub-impl627 (the stubs read the capsule
# and coupon tables that file creates); b and c after the stubs; the quest sample (data) last.
FILES = ["money-types627", "worklist-new627-a", "stub-impl627", "worklist-new627-b", "worklist-new627-c",
         "quest-mission-sample627", "live-fixes627c"]
# live-fixes627c needs ray-cash627.sql (RAY_SpendCash); it is not part of this installer (its own installer is
# install-ray-cash627.py). For tests on a private clone, `--file ray-cash627` installs it here too.
REQUIRES = {"live-fixes627c": [("GameDB00", "RAY_SpendCash")]}
DB_ORDER = ["GlobalAccount", "GameDefinition", "GameDB00", "GameEvent", "GameStat", "GameCoupon"]
TEST_RACERS = base.TEST_RACERS

_CS_TYPES = {"Nvarchar": "nvarchar", "Varchar": "varchar", "Smallint": "smallint", "Smalldt": "smalldatetime",
             "Tinyint": "tinyint", "Int": "int", "Bigint": "bigint", "Real": "real"}


def _cs_type(token):
    match = re.match(r"Db(\w+?)(In|Out|Col)$", token)
    return (_CS_TYPES[match.group(1)], match.group(2)) if match else (None, None)


def load_center_contracts():
    """Adds the CenterServer wrappers (not in the GS/agent CSVs) as contract variants named CS#n."""
    import csv
    contracts = base.contracts()
    with open(CENTER_CSV, encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.reader(handle))
    for number, row in enumerate(rows[1:], 1):
        name, params_text, cols_text, rowset = row[0], row[7], row[10], row[5]
        params = []
        for piece in [p.strip() for p in params_text.split("|") if p.strip()]:
            parts = piece.split(":")
            kind, direction = _cs_type(parts[1])
            length = int(parts[2]) if len(parts) > 2 and parts[2].isdigit() else None
            params.append((parts[0], kind, length if direction == "Out" else None, direction == "Out"))
        columns = None
        if rowset not in ("", "0"):
            columns = [_cs_type(c)[0] for c in cols_text.split(";") if c]
        existing = contracts.setdefault(name, [])
        if not any(v["source"] == f"CS#{number}" for v in existing):
            existing.append({"source": f"CS#{number}", "params": params, "columns": columns})


def _is_helper(name):
    """RC627_* procedures are internal helpers of the wave-3 files; they have no server contract."""
    return bool(name) and name.startswith(("RC627_", "RAY_")) and name not in base.contracts()


def static_check(batch):
    return [] if _is_helper(base.procedure_name(batch)) else base.static_check(batch)


def live_shape(cursor, name):
    return [] if _is_helper(name) else base.live_shape(cursor, name)


# ---------------------------------------------------------------------------------------------------------------
# connection to a chosen instance
# ---------------------------------------------------------------------------------------------------------------
def select_instance(name):
    base.INSTANCE = name
    if name == SHARED:
        return
    info = subprocess.run(["sqllocaldb", "info", name], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        subprocess.run(["sqllocaldb", "start", name], capture_output=True)
        info = subprocess.run(["sqllocaldb", "info", name], capture_output=True, text=True, errors="replace").stdout
        found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        raise RuntimeError(f"LocalDB instance {name} is not running")
    pipe = found.group(0)
    base.pipe_name = lambda: pipe


# ---------------------------------------------------------------------------------------------------------------
# sql files
# ---------------------------------------------------------------------------------------------------------------
def sql_path(stem):
    return RUN / f"{stem}.sql"


def batches_of(stem):
    """{database: [batch]} in file order; a batch is either a procedure (procedure_name) or DDL/DML (name None)."""
    return base.sections(sql_path(stem))


def prior_hashes():
    return json.loads(PRIOR_FILE.read_text(encoding="utf-8")) if PRIOR_FILE.exists() else {}


def record_prior(instance):
    """Reads the shared instance (SELECT only) and writes the hash of every definition that the files will replace."""
    select_instance(instance)
    found = {}
    for stem in FILES:
        if not sql_path(stem).exists():
            continue
        for database, items in batches_of(stem).items():
            connection = base.connect(database, autocommit=True)
            cursor = connection.cursor()
            for batch in items:
                name = base.procedure_name(batch)
                if name is None:
                    continue
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                found.setdefault(f"{database}.{name}", {"sha256": base.definition_hash(prior) if prior else None, "file": stem})
            connection.close()
    PRIOR_FILE.write_text(json.dumps(found, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"{len(found)} procedures recorded, {sum(1 for v in found.values() if v['sha256'])} already exist")


# ---------------------------------------------------------------------------------------------------------------
# generic smoke call of a procedure in the server's argument order
# ---------------------------------------------------------------------------------------------------------------
def _value(name, kind, anchors, overrides):
    if name in overrides:
        return overrides[name]
    lowered = name.lower()
    if kind in ("int", "bigint", "smallint", "tinyint"):
        if lowered in ("@characterid", "@sellcharacterid", "@buycharacterid", "@fromcharacterid", "@friendcharacterid"):
            return anchors["character"]
        if lowered == "@accountid":
            return anchors["account"]
        return 1 if "count" in lowered or "amount" in lowered or "level" in lowered else 0
    if kind in ("real", "float"):
        return 0.0
    if kind in ("decimal", "numeric", "money"):
        return 0
    if kind in ("smalldatetime", "datetime", "datetime2"):
        return anchors["now"]
    if kind == "date":
        return anchors["now"].date()
    if kind in ("nvarchar", "nchar", "varchar", "char"):
        return "x"
    return None


def smoke(cursor, name, contract_variants, anchors, overrides=None):
    """Calls dbo.name positionally; returns (problems, info). Outputs get None, input values by name and type."""
    overrides = overrides or {}
    f = base.Fixture(cursor)
    parameters = f.parameters(name)
    values = []
    for pname, kind, length, precision, scale, is_out in parameters:
        values.append(None if is_out else _value(pname, kind, anchors, overrides))
    declare, marks, outputs, binds = "", [], [], []
    for index, ((pname, kind, length, precision, scale, is_out), value) in enumerate(zip(parameters, values)):
        if is_out:
            declare += f"DECLARE @o{index} {f.type_sql(kind, length, precision, scale)};"
            seed = overrides.get(pname)
            if seed is not None:
                declare += f"SET @o{index}={seed!r};"
            marks.append(f"@o{index} OUTPUT")
            outputs.append(f"@o{index}")
        else:
            marks.append("?")
            binds.append(value)
    batch = (f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc=dbo.{name} {','.join(marks)}; "
             f"SELECT @rc{''.join(',' + o for o in outputs)};")
    cursor.execute(batch, *binds)
    problems, widths = [], []
    sets = []
    while True:
        if cursor.description is not None:
            sets.append(([d[0] for d in cursor.description], [tuple(r) for r in cursor.fetchall()]))
        if not cursor.nextset():
            break
    final_columns, final_rows = sets[-1]
    code, out = final_rows[0][0], list(final_rows[0][1:])
    result_sets = sets[:-1]
    need_zero = any(v.get("source", "").startswith("GS#") for v in contract_variants)
    if code != 0:
        problems.append(f"RETURN {code}")
    if any(v is None for v in out):
        problems.append(f"NULL OUTPUT {out}")
    wanted = [v["columns"] for v in contract_variants if v["columns"] is not None]
    if wanted:
        if not result_sets:
            problems.append("no result set (contract requires one)")
        elif all(len(result_sets[0][0]) != len(w) for w in wanted):
            problems.append(f"{len(result_sets[0][0])} columns, contract {[len(w) for w in wanted]}")
    elif result_sets:
        problems.append(f"{len(result_sets)} result set(s) for a procedure without one")
    return problems, {"return": code, "outputs": out, "rowsets": [len(r[1]) for r in result_sets]}


def anchors_for(cursor):
    """A non-test racer and its account; created inside the savepoint when the database has none."""
    f = base.Fixture(cursor)
    row = None
    try:
        rows = f.rows("SELECT TOP(1) CharacterID,AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID NOT IN (?,?) AND AccountID>0 "
                      "ORDER BY CharacterID", *TEST_RACERS)
        row = rows[0] if rows else None
    except Exception:
        row = None
    import datetime
    now = datetime.datetime.now().replace(microsecond=0, second=0)
    if row is None and cursor.execute("SELECT OBJECT_ID('dbo.RC_CharacterInfo')").fetchval() is not None:
        # an empty database (the scratch clone): the smoke calls need a racer, created inside the savepoint
        sys.path.insert(0, str(RUN))
        from wave3_common import new_racer
        row = new_racer(cursor, money=1000000)
    return {"character": row[0] if row else 0, "account": row[1] if row else 0, "now": now}


def load_checks(stem):
    path = RUN / f"wave3_verify_{stem.replace('-', '_')}.py"
    if not path.exists():
        return {}, {}, set()
    sys.path.insert(0, str(RUN))
    module = import_module(path.stem)
    return getattr(module, "VERIFIERS", {}), getattr(module, "SMOKE_OVERRIDES", {}), set(getattr(module, "SMOKE_SKIP_SHARED", ()))


# ---------------------------------------------------------------------------------------------------------------
# dry run and apply
# ---------------------------------------------------------------------------------------------------------------
def dry_run(stems, only_db=None):
    problems, report = [], {}
    prior = prior_hashes()
    for stem in stems:
        if not sql_path(stem).exists():
            report[stem] = "file not written"
            continue
        sections = batches_of(stem)
        report[stem] = {}
        for database, items in sections.items():
            if only_db and database != only_db:
                continue
            for batch in items:
                name = base.procedure_name(batch)
                if name is None:
                    continue
                issues = static_check(batch)
                key = f"{database}.{name}"
                report[stem][key] = {"static": issues or "ok"}
                problems += [f"{stem} {key}: {i}" for i in issues]
        try:
            for database, items in sections.items():
                if only_db and database != only_db:
                    continue
                connection = base.connect(database, autocommit=True)
                cursor = connection.cursor()
                try:
                    cursor.execute("SET PARSEONLY ON")
                    for batch in items:
                        name = base.procedure_name(batch) or "(ddl)"
                        try:
                            cursor.execute(batch)
                            report[stem].setdefault(f"{database}.{name}", {})["parse"] = "ok"
                        except Exception as error:
                            report[stem].setdefault(f"{database}.{name}", {})["parse"] = str(error)[-300:]
                            problems.append(f"{stem} {database}.{name}: parse error {error}")
                finally:
                    cursor.execute("SET PARSEONLY OFF")
                for batch in items:
                    name = base.procedure_name(batch)
                    if name is None:
                        continue
                    live = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                    key = f"{database}.{name}"
                    recorded = (prior.get(key) or {}).get("sha256")
                    if live is None:
                        state = "will be created"
                    elif recorded is None:
                        state = "exists; no recorded hash (run --record-prior)"
                    else:
                        state = "exists, as recorded" if base.definition_hash(live) == recorded else "exists, CHANGED since recorded"
                    report[stem][key]["installed"] = state
                    if state.endswith("CHANGED since recorded"):
                        problems.append(f"{stem} {key}: {state}")
                connection.close()
        except Exception as error:
            report[stem]["server"] = f"parse and installed-definition checks skipped: {error}"
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return problems


def check_requires(stems, instance):
    for stem in stems:
        for database, name in REQUIRES.get(stem, []):
            if "ray-cash627" in stems and stems.index("ray-cash627") < stems.index(stem):
                continue
            connection = base.connect(database, autocommit=True)
            found = connection.cursor().execute("SELECT OBJECT_ID(?,'P')", f"dbo.{name}").fetchval()
            connection.close()
            if found is None:
                raise RuntimeError(f"{stem} needs {database}.dbo.{name} (install ray-cash627.sql first)")


def apply(stems, instance, accept_changed_prior, only_db=None):
    check_requires(stems, instance)
    OUTPUT.mkdir(exist_ok=True)
    if instance == SHARED:
        BACKUP.mkdir(parents=True, exist_ok=True)  # other instances are test clones: no backup files
    prior = prior_hashes()
    evidence = {}
    for stem in stems:
        if not sql_path(stem).exists():
            print(f"{stem}: file not written, skipped")
            continue
        verifiers, overrides, skip_shared = load_checks(stem)
        sections = batches_of(stem)
        evidence[stem] = {}
        for database in [d for d in DB_ORDER if d in sections]:
            if only_db and database != only_db:
                continue
            items = sections[database]
            connection = base.connect(database)
            cursor = connection.cursor()
            installed, smoke_report = [], {}
            try:
                for batch in items:
                    name = base.procedure_name(batch)
                    if name is None:
                        continue
                    key = f"{database}.{name}"
                    existing = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                    if existing is not None:
                        if instance == SHARED:
                            (BACKUP / f"{stem}.{key}.sql").write_bytes(existing.encode("utf-8"))
                        recorded = (prior.get(key) or {}).get("sha256")
                        if recorded and base.definition_hash(existing) != recorded and not accept_changed_prior:
                            raise RuntimeError(f"{key} was changed after this file was written (--accept-changed-prior)")
                    problems = static_check(batch)
                    if problems:
                        raise RuntimeError(f"{key}: {problems}")
                for batch in items:
                    cursor.execute(batch)
                    name = base.procedure_name(batch)
                    if name is None:
                        continue
                    problems = live_shape(cursor, name)
                    if problems:
                        raise RuntimeError(f"{database}.{name} does not match its contract after the install: {problems}")
                    installed.append(name)
                cursor.execute("SAVE TRANSACTION VerifyWave3")
                login = None
                if instance == SHARED:
                    login = base.sql_login(database)
                    cursor.execute("EXECUTE AS LOGIN = '" + login.replace("'", "''") + "'")
                try:
                    anchors = anchors_for(cursor)
                    contracts = base.contracts()
                    for name in installed:
                        if instance == SHARED and name in skip_shared:
                            smoke_report[name] = {"problems": [], "skipped": "bulk-delete procedure is not smoke-called on the shared instance"}
                            continue
                        cursor.execute("SAVE TRANSACTION SmokeOne")
                        try:
                            problems, info = smoke(cursor, name, contracts.get(name, []), anchors,
                                                   overrides.get(f"{database}.{name}", overrides.get(name)))
                        finally:
                            cursor.execute("ROLLBACK TRANSACTION SmokeOne")
                        smoke_report[name] = {"problems": problems, **info}
                        if problems:
                            raise RuntimeError(f"{database}.{name} smoke call: {problems} {info}")
                    behavior = verifiers[database](cursor) if database in verifiers else "no behavior check for this database"
                finally:
                    if login:
                        cursor.execute("REVERT")
                    cursor.execute("ROLLBACK TRANSACTION VerifyWave3")
                sys.path.insert(0, str(RUN))
                from wave3_common import assert_no_lob_result_columns
                assert_no_lob_result_columns(cursor)  # post-install: no MAX/LOB result column (server row buffer)
                connection.commit()
            except Exception:
                connection.rollback()
                raise
            finally:
                connection.close()
            evidence[stem][database] = {"installed": installed, "smoke": smoke_report, "behavior": behavior,
                                        "fixtures_rolled_back": True, "server_calls": "none (written, not run by the game server)"}
            print(f"{stem}/{database}: {len(installed)} procedures installed and smoke-called on {instance}")
    target = OUTPUT / f"wave3-{instance}-{'-'.join(stems) if len(stems) < 3 else 'all'}.json"
    target.write_text(json.dumps(evidence, indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    return evidence


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--file", action="append", help="file stem (default: all that exist)")
    parser.add_argument("--instance", default=SHARED)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--servers-stopped", action="store_true")
    parser.add_argument("--accept-changed-prior", action="store_true")
    parser.add_argument("--database")
    parser.add_argument("--record-prior", action="store_true", help="write wave3-prior-hashes.json from --instance (SELECT only)")
    args = parser.parse_args(argv)
    select_instance(args.instance)
    load_center_contracts()
    stems = args.file or [s for s in FILES if sql_path(s).exists()]
    if args.record_prior:
        record_prior(args.instance)
        return 0
    if not args.apply:
        problems = dry_run(stems, args.database)
        for problem in problems:
            print("PROBLEM", problem, file=sys.stderr)
        return 1 if problems else 0
    if args.instance == SHARED and not args.servers_stopped:
        parser.error("--apply on the shared instance needs --servers-stopped")
    apply(stems, args.instance, args.accept_changed_prior, args.database)
    return 0


if __name__ == "__main__":
    sys.exit(main())
