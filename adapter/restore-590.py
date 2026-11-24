"""Restore the original 590 backups to the isolated SQL LocalDB instance."""

import hashlib
import json
from pathlib import Path
import re
import sys


RUN = Path(__file__).resolve().parent
DEV = RUN.parent.parent
sys.path.insert(0, str(DEV / "TOOLS/raycity-stack/python-env/Lib/site-packages"))
import pyodbc


def literal(value):
    return "N'" + str(value).replace("'", "''") + "'"


def summary(cursor, db):
    cursor.execute("SELECT state_desc, user_access_desc FROM sys.databases WHERE name = ?", db)
    row = cursor.fetchone()
    return None if row is None else {"state": row[0], "access": row[1]}


def main():
    pipe = (RUN / "sql-pipe.txt").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", pipe):
        raise ValueError("Unexpected SQL LocalDB endpoint")
    folder = RUN / "restored590"
    folder.mkdir(exist_ok=True)
    ref = RUN.parent / "627-original-analysis/static-audit/590-reference/manifest.json"
    baselines = json.loads(ref.read_text(encoding="utf-8"))["database"]["backups"]
    backups = RUN.parent / "590/Database"
    operations = []
    try:
        with pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={pipe};DATABASE=master;Trusted_Connection=Yes;",
                            timeout=10, autocommit=True) as connection:
            cursor = connection.cursor()
            cursor.execute("SELECT @@SERVERNAME, CAST(SERVERPROPERTY('IsLocalDB') AS int)")
            identity = cursor.fetchone()
            if not identity or identity[1] != 1:
                raise RuntimeError("Expected isolated LocalDB")
            for record in baselines:
                path = backups / record["file"]
                db = path.stem
                step = {"database": db, "expected_sha256": record["sha256"]}
                operations.append(step)
                if hashlib.sha256(path.read_bytes()).hexdigest() != record["sha256"]:
                    raise ValueError(f"Backup hash changed for {db}")
                prior = summary(cursor, db)
                if prior is not None:
                    raise RuntimeError(f"Database {db} already exists in the test instance: {prior}")
                cursor.execute("RESTORE FILELISTONLY FROM DISK = " + literal(path))
                rows = cursor.fetchall()
                while cursor.nextset():
                    if cursor.description:
                        cursor.fetchall()
                if not rows:
                    raise RuntimeError(f"No files in the backup for {db}")
                moves = []
                for index, row in enumerate(rows):
                    logical, kind = row[0], row[2]
                    if kind not in ("D", "L"):
                        raise ValueError(f"Unsupported backup file type {kind!r} in {db}")
                    dest = folder / f"{db}-{index}.{'mdf' if kind == 'D' else 'ldf'}"
                    if dest.exists():
                        raise FileExistsError(dest)
                    moves.append(f"MOVE {literal(logical)} TO {literal(dest)}")
                sql = f"RESTORE DATABASE [{db}] FROM DISK = {literal(path)} WITH " + ", ".join(moves + ["RECOVERY"])
                cursor.execute(sql)
                while cursor.nextset():
                    if cursor.description:
                        cursor.fetchall()
                step.update(summary(cursor, db) or {})
                step["file_count"] = len(rows)
                if step.get("state") != "ONLINE":
                    raise RuntimeError(f"{db} was not ONLINE after restore")
                print(f"{db}: ONLINE ({len(rows)} database files)", flush=True)
    except Exception as exc:
        if operations:
            operations[-1]["error"] = str(exc)
        raise
    finally:
        (RUN / "sql-restore-result.json").write_text(json.dumps(operations, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
