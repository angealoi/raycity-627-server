"""Second batch of 580-contract corrections (contract-fixes627b.sql) and the install helpers the two other 2026-11-25
installers (install-recovery-auction-salefee627.py, install-recovery-credential627b.py) use.

WRITTEN, NOT RUN. The default mode is --dry-run: it reads the catalog, checks every definition against the contract CSVs
(argument order, types, OUTPUT lengths) without a database, asks the server to PARSE every batch (SET PARSEONLY ON, nothing
is executed or created) and compares the installed definitions with the hashes recorded when the file was written. Installing
needs --apply --servers-stopped: LocalDB is shared and the game servers must be down.

--apply, per database, in one transaction:
  1. the installed definition of every procedure is saved to verify-20261125/pre-install-defs-b/<db>.<procedure>.sql;
  2. the installed definition must still hash to the recorded value (--accept-changed-prior overrides, for a procedure that
     somebody changed after this file was written);
  3. the ALTER runs and the live procedure is compared with the contract (sys.parameters and, for rowset procedures, the
     first result set), including OUTPUT string lengths;
  4. the database's SQL login (config.xml of the center server) runs the fixture checks inside a savepoint that is rolled
     back; nothing the checks write survives, and the test racers 12579 / 12585 and the test accounts are only read;
  5. commit. Any error rolls the whole database back.
The evidence goes to kr-db-recovery-batches/<evidence>.json.
"""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
from xml.etree import ElementTree

RUN = Path(__file__).resolve().parent
SPEC = RUN.parent / "analysis-v2" / "60-server627-spec" / "db-gap"
BACKUP = RUN / "verify-20261125" / "pre-install-defs-b"
OUTPUT = RUN / "kr-db-recovery-batches"
INSTANCE = "RC627H231127"
TEST_RACERS = (12579, 12585)
TEST_ACCOUNTS = ("testuser", "testuserkr")
SQL = RUN / "contract-fixes627b.sql"

# sha256 of OBJECT_DEFINITION as installed on 2026-11-25 (read from sys.sql_modules before this file was written).
EXPECTED_PRIOR = {
    "GlobalAccount.GetGuildIDX2GuildName": "772e0e4bc88d71e3149f84ed5e2da02eedf2b699dddb489a104b28b69242aeef",
    "GlobalAccount.GetGuildOilSkill": "82a2483c038817d14ea566786138b358f5e66418b1871d646061f66755244693",
    "GlobalAccount.SetClassRaceTournamentResult": "ce5426779616e10e98666d182cbec85eba7f88336dcc4dec9ab1037d61f0610f",
    "GlobalAccount.SetClassRaceTournamentSchedule": "fa74741eaf3fc3a96be9d5d48806abde37db258f95597ee316067848be3a07b3",
    "GlobalAccount.AddCharacter": "31d17d6d14bd36101b4d6a18d7b2714c8c0b1c87b965801403220cb67c0dce25",
    "GlobalAccount.InitFromGS": "180902736230b91cd94e98851d95bb2dc348324b37d537c4dfe580ac7c6569c9",
    "GameDB00.SetItemTransform": "f5634e4e203c97fd7072c22122418b1863cbec6603cf6f9541cefc2a5c089fa5",
    "GameDB00.SetSingleItemTransform": "be2284e19b5dc632ad01cc5f12cedebab47b4d906ba9ab46cfcb481aa60eab71",
    "GameDB00.BuyEventItem": "822735f5289882bd40c97b7205fb5edf078b5499a50110f88d4ce8f01e5eb8dc",
    "GameDB00.EnterGame": "1526fdee83c3675e3119bdd444d7fd5afd8465978c19fca64187ace1940f41e4",
    "GameDB00.GetCharacterPassword": "a67f0951b884a1a2fcaad113c533ebe07da7df80323d63769e36c42829f69e60",
    "GameDB00.SetCharacterPassword": "b3be3deac876c4709cc85e85bbf0c8bc9cf873de91bb766ab1ca313c02369eff",
    "GameDB00.GetCharacterInfo": "8b18839e79d8d9b6cfeb91e49f29484da2b9532a19dd5906d1d9b28abcd46216",
    "GameDB00.SetReward_Item": "7771b5694554102b00f1f71e6c28015521fd663a15d81014c490a948d10ddcca",
    "GameDefinition.GetStockList": "0ba2adeb47c93a9455d78630cacc09c9379e279836bc5f179ca0ce187071badf",
    "GameDefinition.GetCarDisplayName": "ac7d59388589c9fb77445a1e839feaa35c2af013d6d0f9aebd94758fc0e61698",
    "GameDefinition.GetItemList": "42b8df00f8e03516b8536eaab14c91774fa8a0f21bd0039cdc4c9444e9a3c4e0",
    "GameDefinition.GetSkillInstanceList": "b00fbf3ddd1d83318704936cb7743c965fc63e1bf08d7ddc4892026fd18df6c8",
}


# ---------------------------------------------------------------------------------------------------------------
# connection
# ---------------------------------------------------------------------------------------------------------------
def pipe_name():
    """Named pipe of the shared LocalDB instance: the pipe file the other installers use, else sqllocaldb."""
    path = RUN / "sql-pipe.txt"
    text = path.read_text(encoding="ascii").strip() if path.exists() else ""
    if re.fullmatch(r"np:\\\\.\\pipe\\LOCALDB#[0-9A-F]+\\tsql\\query", text, re.IGNORECASE):
        return text
    info = subprocess.run(["sqllocaldb", "info", INSTANCE], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info)
    if found is None:
        raise RuntimeError(f"LocalDB instance {INSTANCE} is not running (sqllocaldb start {INSTANCE})")
    return found.group(0)


def connect(database, autocommit=False):
    import pyodbc
    connection = pyodbc.connect(
        f"DRIVER={{SQL Server}};SERVER={pipe_name()};DATABASE={database};Trusted_Connection=Yes;",
        autocommit=autocommit, timeout=8)
    if connection.cursor().execute("SELECT CONVERT(int,SERVERPROPERTY('IsLocalDB'))").fetchval() != 1:
        connection.close()
        raise RuntimeError("Expected the isolated LocalDB")
    return connection


def sql_login(database):
    config = ElementTree.parse(RUN / "server/CenterServer/config.xml").getroot()
    accounts = {node.attrib["account"] for node in config.iter()
                if node.get("dbName") == database and node.get("account")}
    if len(accounts) != 1:
        raise RuntimeError(f"Expected one configured SQL login for {database}")
    return next(iter(accounts))


# ---------------------------------------------------------------------------------------------------------------
# sql file
# ---------------------------------------------------------------------------------------------------------------
def sections(path):
    """{database: [batch, ...]} of a file with '-- @@DATABASE name' markers; USE batches are dropped."""
    text = Path(path).read_text(encoding="utf-8-sig").replace("\r\n", "\n")
    parts = re.split(r"^-- @@DATABASE (\w+)[ \t]*$", text, flags=re.M)
    result = {}
    for database, body in zip(parts[1::2], parts[2::2]):
        batches = [b.strip("\n") for b in re.split(r"^GO[ \t]*$", body, flags=re.M)]
        result[database] = [b for b in batches if b.strip() and not re.match(r"\s*USE\s+\[", b)]
    return result


def procedure_name(batch):
    found = re.search(r"^\s*(?:CREATE\s+OR\s+ALTER|CREATE|ALTER)\s+PROC(?:EDURE)?\s+(?:\[?dbo\]?\.)?\[?(\w+)\]?", batch,
                      re.I | re.M)
    return found.group(1) if found else None


def _strip_comments(text):
    return re.sub(r"--[^\n]*", "", re.sub(r"/\*.*?\*/", "", text, flags=re.S))


def declared_params(batch):
    """[(name, type, length-or-None, is_output)] read from the header of an ALTER/CREATE PROCEDURE batch."""
    text = _strip_comments(batch)
    head = re.search(r"(?:CREATE\s+OR\s+ALTER|CREATE|ALTER)\s+PROC(?:EDURE)?\s+(?:\[?dbo\]?\.)?\[?\w+\]?", text, re.I)
    depth, end = 0, head.end()
    while end < len(text):
        char = text[end]
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
        elif depth <= 0 and re.match(r"AS\b", text[end:end + 3], re.I) and not (text[end - 1].isalnum() or text[end - 1] in "_@"):
            break
        end += 1
    header = text[head.end():end].strip()
    if header.startswith("("):
        header = header[1:header.rfind(")")]
    pieces, depth, current = [], 0, ""
    for char in header:
        depth += (char == "(") - (char == ")")
        if char == "," and depth == 0:
            pieces.append(current)
            current = ""
        else:
            current += char
    pieces.append(current)
    params = []
    for piece in (p.strip() for p in pieces if p.strip()):
        found = re.match(r"(@\w+)\s+(?:AS\s+)?(\w+)\s*(?:\(\s*(\w+)(?:\s*,\s*\d+)?\s*\))?(.*)$", piece, re.S | re.I)
        if found is None:
            raise ValueError(f"Cannot read the parameter '{piece}'")
        name, kind, length, rest = found.groups()
        params.append((name, kind.lower(), length, "OUT" in rest.upper()))
    return params


# ---------------------------------------------------------------------------------------------------------------
# contracts
# ---------------------------------------------------------------------------------------------------------------
_CONTRACTS = {}


def _read(path):
    with open(path, encoding="utf-8-sig", newline="") as handle:
        return list(csv.DictReader(handle))


def contracts():
    """{procedure: [variant]}; a variant is {"source", "params": [(name,type,len,out)], "columns": [type] or None}."""
    if _CONTRACTS:
        return _CONTRACTS
    if not (SPEC / "contracts-gs-params.csv").exists():
        raise RuntimeError(f"Contract CSVs not found under {SPEC}")

    def param(row):
        out = row["direction"] == "OUTPUT"
        return (row["name"], row["sql_type"], int(row["length"]) if row["length"] and out else None, out)

    gs_params, gs_cols, gs_rows = {}, {}, {}
    for row in _read(SPEC / "contracts-gs-params.csv"):
        gs_params.setdefault((row["idx"], row["proc"]), []).append((int(row["ordinal"]), param(row)))
    for row in _read(SPEC / "contracts-gs-columns.csv"):
        gs_cols.setdefault((row["idx"], row["proc"]), []).append((int(row["pos"]), row["sql_type"]))
    for row in _read(SPEC / "contracts-gs-merged.csv"):
        gs_rows[(row["idx"], row["proc"])] = row["rowset_flag"] not in ("", "0")
    for key in {k for k in gs_rows}:
        params = [p for _, p in sorted(gs_params.get(key, []))]
        columns = [t for _, t in sorted(gs_cols.get(key, []))] if gs_rows[key] else None
        _CONTRACTS.setdefault(key[1], []).append({"source": "GS#" + key[0], "params": params, "columns": columns})
    ag_params, ag_cols, ag_rows = {}, {}, {}
    for row in _read(SPEC / "agents" / "contracts-agents-params.csv"):
        ag_params.setdefault((row["uid"], row["proc"]), []).append((int(row["ordinal"]), param(row)))
    for row in _read(SPEC / "agents" / "contracts-agents-columns.csv"):
        ag_cols.setdefault((row["uid"], row["proc"]), []).append((int(row["pos"]), row["sql_type"]))
    for row in _read(SPEC / "agents" / "contracts-agents-merged.csv"):
        ag_rows[(row["uid"], row["proc"])] = row["rowset_flag"] not in ("", "0")
    for key in ag_rows:
        params = [p for _, p in sorted(ag_params.get(key, []))]
        columns = [t for _, t in sorted(ag_cols.get(key, []))] if ag_rows[key] else None
        _CONTRACTS.setdefault(key[1], []).append({"source": key[0], "params": params, "columns": columns})
    return _CONTRACTS


def _same_param(declared, wanted):
    name, kind, length, out = declared
    wname, wkind, wlength, wout = wanted
    if name.lower() != wname.lower() or kind != wkind or out != wout:
        return False
    if wout and wlength is not None and length is not None:
        return str(length).isdigit() and int(length) == wlength
    return True


def static_check(batch):
    """Problems of the declared arguments against every contract variant of the procedure ([] = matches one variant)."""
    name = procedure_name(batch)
    variants = contracts().get(name)
    if not variants:
        return [f"{name}: no contract"]
    declared = declared_params(batch)
    best = None
    for variant in variants:
        wanted = variant["params"]
        problems = []
        if len(wanted) != len(declared):
            problems.append(f"{variant['source']}: {len(declared)} arguments, contract {len(wanted)}")
        for index, (have, want) in enumerate(zip(declared, wanted), 1):
            if not _same_param(have, want):
                problems.append(f"{variant['source']} argument {index}: {have} != {want}")
        if not problems:
            return []
        best = problems if best is None or len(problems) < len(best) else best
    return best


def live_shape(cursor, name):
    """Problems of the installed procedure against its contract variants ([] = the first rowset also matches)."""
    variants = contracts().get(name)
    if not variants:
        return [f"{name}: no contract"]
    rows = cursor.execute("""
        SELECT p.name,TYPE_NAME(p.system_type_id),p.max_length,p.is_output
        FROM sys.parameters AS p WHERE p.object_id=OBJECT_ID(?,'P') AND p.parameter_id>0 ORDER BY p.parameter_id
    """, "dbo." + name).fetchall()
    have = [(r[0], r[1], (r[2] // 2 if r[1] in ("nvarchar", "nchar") else r[2]) if r[2] > 0 else None, bool(r[3]))
            for r in rows]
    described = cursor.execute("""
        SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID(?,'P'),0)
        WHERE is_hidden=0 ORDER BY column_ordinal
    """, "dbo." + name).fetchall()
    columns = [r[0].split("(")[0] for r in described if r[0]]
    best = None
    for variant in variants:
        problems = []
        wanted = variant["params"]
        if len(wanted) != len(have):
            problems.append(f"{variant['source']}: {len(have)} arguments, contract {len(wanted)}")
        for index, (got, want) in enumerate(zip(have, wanted), 1):
            if not _same_param(got, want):
                problems.append(f"{variant['source']} argument {index}: {got} != {want}")
        if variant["columns"] is not None and columns != variant["columns"]:
            problems.append(f"{variant['source']} result columns {columns} != {variant['columns']}")
        if not problems:
            return []
        best = problems if best is None or len(problems) < len(best) else best
    return best


# ---------------------------------------------------------------------------------------------------------------
# fixture helpers (used by the verify functions; the cursor runs as the database's SQL login)
# ---------------------------------------------------------------------------------------------------------------
class Fixture:
    def __init__(self, cursor):
        self.cursor = cursor

    def need(self, condition, message):
        if not condition:
            raise RuntimeError(message)

    @staticmethod
    def _quiet(sql):
        """Batches that start with DECLARE or EXEC get SET NOCOUNT ON so that no row count precedes the result."""
        return "SET NOCOUNT ON; " + sql if sql.lstrip().upper().startswith(("DECLARE", "EXEC")) else sql

    def rows(self, sql, *args):
        return [tuple(r) for r in self.cursor.execute(self._quiet(sql), *args).fetchall()]

    def one(self, sql, *args):
        return self.cursor.execute(self._quiet(sql), *args).fetchval()

    def parameters(self, name):
        return self.rows("""
            SELECT p.name,TYPE_NAME(p.system_type_id),p.max_length,p.precision,p.scale,p.is_output
            FROM sys.parameters AS p WHERE p.object_id=OBJECT_ID(?,'P') AND p.parameter_id>0 ORDER BY p.parameter_id
        """, "dbo." + name)

    @staticmethod
    def type_sql(kind, max_length, precision, scale):
        if kind in ("nvarchar", "nchar"):
            return f"{kind}({'max' if max_length < 0 else max_length // 2})"
        if kind in ("varchar", "char", "binary", "varbinary"):
            return f"{kind}({'max' if max_length < 0 else max_length})"
        if kind in ("decimal", "numeric"):
            return f"{kind}({precision},{scale})"
        return kind

    def call(self, name, values):
        """EXEC dbo.name with the arguments in declaration order, as the server binds them (by position, as @RETURN_VALUE
        first). OUTPUT arguments take None in `values`. Returns (return value, [outputs], [rowsets before the outputs])."""
        parameters = self.parameters(name)
        self.need(len(values) == len(parameters), f"{name}: {len(values)} values for {len(parameters)} arguments")
        declare, marks, outputs, binds = "", [], [], []
        for index, ((pname, kind, length, precision, scale, is_out), value) in enumerate(zip(parameters, values)):
            if is_out:
                declare += f"DECLARE @o{index} {self.type_sql(kind, length, precision, scale)};"
                marks.append(f"@o{index} OUTPUT")
                outputs.append(f"@o{index}")
            else:
                marks.append("?")
                binds.append(value)
        batch = (f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc=dbo.{name} {','.join(marks)}; "
                 f"SELECT @rc{''.join(',' + o for o in outputs)};")
        self.cursor.execute(batch, *binds)
        sets = []
        while True:
            if self.cursor.description is not None:
                sets.append([tuple(r) for r in self.cursor.fetchall()])
            if not self.cursor.nextset():
                break
        final = sets[-1][0]
        return final[0], list(final[1:]), sets[:-1]

    def raises(self, sql, *args):
        import pyodbc
        try:
            self.cursor.execute(sql, *args)
            while self.cursor.nextset():
                pass
        except pyodbc.Error:
            return True
        return False

    def other_character(self):
        """A racer that is neither of the test racers and belongs to an account other than the test accounts."""
        return self.rows("""
            SELECT TOP(1) C.CharacterID,C.AccountID,C.GarageIDX,C.InventorySize
            FROM dbo.RC_CharacterInfo AS C
            WHERE C.CharacterID NOT IN (?,?) AND C.AccountID>0 AND C.GarageIDX IS NOT NULL
            ORDER BY C.CharacterID""", *TEST_RACERS)[0]

    def free_cell(self, character, garage, size):
        used = {r[0] for r in self.cursor.execute(
            "SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", character, garage)}
        cells = [c for c in range(min(size, 255)) if c not in used]
        self.need(bool(cells), f"Racer {character} has no free inventory cell")
        return cells[0]


# ---------------------------------------------------------------------------------------------------------------
# the fixture checks of this file
# ---------------------------------------------------------------------------------------------------------------
def verify_global(cursor):
    f = Fixture(cursor)
    report = {}
    guild, name = f.rows("SELECT TOP(1) GuildIDX,GuildName FROM GameDB00.dbo.IDX_GuildInfo_Table WHERE GuildIDX IS NOT NULL "
                         "ORDER BY GuildIDX")[0]
    code, out, _ = f.call("GetGuildIDX2GuildName", [guild, None])
    f.need(code == 0 and out == [(name or "")[:20]], f"GetGuildIDX2GuildName known guild: {code} {out}")
    code, out, _ = f.call("GetGuildIDX2GuildName", [-627001, None])
    f.need(code == 1 and out == [""], f"GetGuildIDX2GuildName unknown guild must be RETURN 1 without an error: {code} {out}")
    report["GetGuildIDX2GuildName"] = {"found_returns_0_with_name": True, "unknown_returns_1_no_error": True}

    # A fuel skill row with NULL dates: the previous definition returned the NULLs the servers cannot read.
    columns = [r[0] for r in f.rows("SELECT name FROM GameDB00.sys.columns WHERE object_id=OBJECT_ID('GameDB00.dbo.GuildOilSkill') "
                                    "ORDER BY column_id")]
    f.need("smalldatetime14" in columns and "GuildIDX" in columns, "GuildOilSkill columns changed")
    cursor.execute("""
        INSERT GameDB00.dbo.GuildOilSkill(GuildIDX,Smallint1,Smallint2,int3,int4,int5,int6,int7,int8,int9,int10,int11,int12,int13,
                                          smalldatetime14,Tinyint15,smalldatetime16,smalldatetime17)
        VALUES(-627001,1,2,3,4,5,6,7,8,9,10,11,12,13,NULL,NULL,NULL,NULL)""")
    rows = f.rows("EXEC dbo.GetGuildOilSkill -627001")
    f.need(len(rows) == 1 and len(rows[0]) == 17 and all(v is not None for v in rows[0]),
           f"GetGuildOilSkill returned NULLs: {rows}")
    report["GetGuildOilSkill"] = {"null_dates_replaced": True, "columns": 17}

    schedule, status = f.rows("""
        DECLARE @id int,@s tinyint; EXEC dbo.AddClassRaceTournamentSchedule 9,627001,'20380518 12:00',0,@id OUTPUT,@s OUTPUT;
        SELECT @id,@s;""")[0]
    f.need(status == 0 and schedule, "Could not stage a tournament schedule")
    f.need(f.one("DECLARE @r int; EXEC @r=dbo.SetClassRaceTournamentSchedule ?,3,2; SELECT @r;", schedule) == 0, "schedule update")
    f.need(f.one("DECLARE @r int; EXEC @r=dbo.SetClassRaceTournamentSchedule -1,3,2; SELECT @r;") == 1,
           "An unknown schedule must answer RETURN 1 without an error")
    f.need(f.one("DECLARE @r int; EXEC @r=dbo.SetClassRaceTournamentResult -1,0,0,0,0,1; SELECT @r;") == 1,
           "An unknown round must answer RETURN 1 without an error")
    report["SetClassRaceTournament"] = {"unknown_row_returns_1_no_error": True, "update_returns_0": True}

    # The login route procedure InitFromGS is only read: a wrong password is refused.
    code, out, _ = f.call("InitFromGS", ["testuser", "not-the-password"] + [None] * 14)
    f.need(out[-1] == 1, f"InitFromGS accepted a wrong password: {out}")
    report["InitFromGS"] = {"wrong_password_refused": True, "GsEmail_slot": "nvarchar(40)"}
    report["AddCharacter"] = {"types": "checked against the contract; not executed (it creates a racer)"}
    return report


def verify_gamedb(cursor):
    f = Fixture(cursor)
    report = {}
    racer, account = f.rows("SELECT CharacterID,AccountID FROM dbo.RC_CharacterInfo WHERE CharacterID=?", TEST_RACERS[0])[0]
    # EnterGame: read only; positional call in the server's order.
    code, out, _ = f.call("EnterGame", [account, racer, 1, "127.0.0.1", "127.0.0.1"] + [None] * 9)
    f.need(code == 0 and out[0] and len(out[0]) <= 40 and out[1] == f.one(
        "SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer), f"EnterGame: {code} {out}")
    report["EnterGame"] = {"positional_call": True, "name_slot": "nvarchar(40)"}

    code, out, _ = f.call("GetCharacterInfo", [racer] + [None] * 41)
    f.need(code == 0 and out[-1] == 0, f"GetCharacterInfo for the test racer: {code} {out[-1]}")
    f.need(out[0] == account and out[1] == f.one("SELECT CharacterName FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer)[:40],
           "GetCharacterInfo: account or name in the wrong slot")
    state = f.rows("SELECT AcquirePoint,ImprovePoint,LegendAcquirePoint,FieldSoloRaceWin,FieldSoloRaceLose,FieldSoloRaceRetire,"
                   "FieldTeamRaceWin,FieldTeamRaceLose FROM dbo.RC_CharacterState WHERE CharacterID=?", racer)
    if state:
        f.need(tuple(out[22:30]) == tuple(state[0]), f"GetCharacterInfo counters sit in the wrong slots: {out[22:30]} {state[0]}")
    code, out, _ = f.call("GetCharacterInfo", [-1] + [None] * 41)
    f.need(code == 0 and out[-1] == 1, "GetCharacterInfo for an unknown racer must set @Result to 1")
    report["GetCharacterInfo"] = {"positional_call_in_contract_order": True, "unknown_racer_result_1": True}

    code, out, _ = f.call("GetCharacterPassword", [racer] + [None] * 6)
    f.need(code == 0 and out[-1] in (0, 1), "GetCharacterPassword")
    code, out, _ = f.call("GetCharacterPassword", [-1] + [None] * 6)
    f.need(code == 0 and out[-1] == 1, "GetCharacterPassword for an unknown racer")
    other, other_account, garage, size = f.other_character()
    secret = "0123456789abcdef0123456789abcdef"
    code, out, _ = f.call("SetCharacterPassword", [other, secret, None])
    f.need((code, out) == (0, [0]), f"SetCharacterPassword: {code} {out}")
    code, out, _ = f.call("GetCharacterPassword", [other] + [None] * 6)
    f.need(code == 0 and out[0] == secret and out[-1] == 0 and out[1] == 0 and out[2] == 0, f"Stored password: {out}")
    code, out, _ = f.call("SetCharacterPassword", [other, "x" * 41, None])
    f.need((code, out) == (0, [1]), f"A 41 character password must give RETURN 0 and Result 1: {code} {out}")
    code, out, _ = f.call("SetCharacterPassword", [-1, secret, None])
    f.need((code, out) == (0, [1]), f"An unknown racer must give RETURN 0 and Result 1: {code} {out}")
    f.need(f.one("SELECT Password FROM dbo.RC_CharacterPassword WHERE CharacterID=?", other) == secret,
           "A refused call changed the stored password")
    report["Get/SetCharacterPassword"] = {"return_0_always": True, "refusals_in_result": True, "slot_40": True}

    # BuyEventItem in the server's order: an account that does not own the racer gives result 5 only when the event
    # arguments sit where the server puts them (in the old order @EventID received the cell number 0 and gave 1).
    code, out, _ = f.call("BuyEventItem", [-1, -1, 0, 0, 1, 1, "20000101", "20790101", 0, 1, 0, 0, 0, 0, 0, 0, None, None])
    f.need((code, out) == (0, [0, 5]), f"BuyEventItem positional order: {code} {out}")
    report["BuyEventItem"] = {"positional_call_in_contract_order": True}

    # Transformations: all zero arguments are a refused transformation: Result 1 and a non-zero RETURN.
    values = [0] * 58 + [None, None]
    code, out, _ = f.call("SetItemTransform", values)
    f.need(code == 1 and out == [0, 1], f"SetItemTransform refused call: {code} {out}")
    values = [0] * 35 + [None, None]
    code, out, _ = f.call("SetSingleItemTransform", values)
    f.need(code == 1 and out == [0, 1], f"SetSingleItemTransform refused call: {code} {out}")
    report["ItemTransform"] = {"outputs_last": True, "refusal_reported_by_return": True,
                               "executed_transformation": "not staged here; item-transform tests of install-kr-item-transform.py call by name"}

    cell = f.free_cell(other, garage, size)
    code, out, _ = f.call("SetReward_Item", [other, 1, 0, garage, cell, 1, 1, 0, 0, 0, 0, 0, 0, None, None])
    f.need(code == 0 and out[1] == 0 and out[0], f"SetReward_Item: {code} {out}")
    report["SetReward_Item"] = {"result_tinyint": True, "row_created_and_rolled_back": True}
    return report


def verify_definition(cursor):
    f = Fixture(cursor)
    report = {}
    for name, table in (("GetStockList", "RC627_StockPurchasable"), ("GetItemList", "RC_GetItemList"),
                        ("GetCarDisplayName", None), ("GetSkillInstanceList", None)):
        if name == "GetSkillInstanceList":
            skill = f.one("SELECT TOP(1) SkillID FROM dbo.RC_GetSkillInstanceList ORDER BY SkillID")
            rows = f.rows("EXEC dbo.GetSkillInstanceList ?", skill)
            f.need(rows, "GetSkillInstanceList returned no row")
        elif name == "GetCarDisplayName":
            rows = f.rows("EXEC dbo.GetCarDisplayName")
            f.need(len(rows) >= f.one("SELECT COUNT(*) FROM dbo.RC_GetCarList"), "GetCarDisplayName lost cars")
        else:
            rows = f.rows(f"EXEC dbo.{name}")
            count = f.one(f"SELECT COUNT(*) FROM dbo.{table}") if name == "GetItemList" else None
            f.need(rows and (count is None or len(rows) == count), f"{name}: {len(rows)} rows, table {count}")
        report[name] = {"rows": len(rows)}
    return report


VERIFIERS = {"GlobalAccount": verify_global, "GameDB00": verify_gamedb, "GameDefinition": verify_definition}


# ---------------------------------------------------------------------------------------------------------------
# driver
# ---------------------------------------------------------------------------------------------------------------
def definition_hash(text):
    return hashlib.sha256(text.encode("utf8")).hexdigest()


def dry_run(sql_path, expected):
    """Static contract check, server-side parse check and installed-hash comparison. Returns the list of problems."""
    problems, report = [], {}
    batches = sections(sql_path)
    for database, items in batches.items():
        for batch in items:
            name = procedure_name(batch)
            issues = static_check(batch)
            report[f"{database}.{name}"] = {"static": issues or "matches the contract"}
            problems += [f"{database}.{name}: {i}" for i in issues]
    try:
        for database, items in batches.items():
            connection = connect(database, autocommit=True)
            cursor = connection.cursor()
            try:
                cursor.execute("SET PARSEONLY ON")
                for batch in items:
                    name = procedure_name(batch)
                    try:
                        cursor.execute(batch)
                        report[f"{database}.{name}"]["parse"] = "ok"
                    except Exception as error:
                        report[f"{database}.{name}"]["parse"] = str(error)[-300:]
                        problems.append(f"{database}.{name}: parse error {error}")
            finally:
                cursor.execute("SET PARSEONLY OFF")
            for batch in items:
                name = procedure_name(batch)
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                key = f"{database}.{name}"
                state = "missing" if prior is None else (
                    "as expected" if key not in expected or definition_hash(prior) == expected[key] else "CHANGED since written")
                report[key]["installed"] = state
                if state != "as expected" and key in expected:
                    problems.append(f"{key}: installed definition is {state}")
            connection.close()
    except Exception as error:  # the instance may be off; the static checks above stand on their own
        report["server"] = f"parse and installed-definition checks skipped: {error}"
    print(json.dumps(report, indent=1, ensure_ascii=False))
    return problems


def apply(sql_path, expected, verifiers, evidence, accept_changed_prior=False, only=None, order=None):
    OUTPUT.mkdir(exist_ok=True)
    BACKUP.mkdir(parents=True, exist_ok=True)
    batches = sections(sql_path)
    results = {}
    for database in (order or list(batches)):
        if only and database != only:
            continue
        items = batches[database]
        connection = connect(database)
        cursor = connection.cursor()
        try:
            installed, checks = [], {}
            for batch in items:
                name = procedure_name(batch)
                key = f"{database}.{name}"
                prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
                if prior is None:
                    raise RuntimeError(f"{key} does not exist; this file only ALTERs installed procedures")
                (BACKUP / f"{key}.sql").write_bytes(prior.encode("utf-8"))
                if key in expected and definition_hash(prior) != expected[key] and not accept_changed_prior:
                    raise RuntimeError(f"{key} was changed after this file was written (--accept-changed-prior to replace it)")
                problems = static_check(batch)
                if problems:
                    raise RuntimeError(f"{key}: {problems}")
                cursor.execute(batch)
                problems = live_shape(cursor, name)
                if problems:
                    raise RuntimeError(f"{key} does not match its contract after the ALTER: {problems}")
                installed.append(name)
                checks[name] = "contract shape verified"
            cursor.execute("SAVE TRANSACTION VerifyRecovery")
            cursor.execute("EXECUTE AS LOGIN = '" + sql_login(database).replace("'", "''") + "'")
            try:
                verified = verifiers[database](cursor)
            finally:
                cursor.execute("REVERT")
                cursor.execute("ROLLBACK TRANSACTION VerifyRecovery")
            connection.commit()
        except Exception:
            connection.rollback()
            raise
        finally:
            connection.close()
        results[database] = {"installed": installed, "contract_shape": checks, "sql_behavior": verified,
                             "fixtures_rolled_back": True, "client_checks": "untested"}
        print(f"{database}: {len(installed)} procedures installed and verified")
    (OUTPUT / evidence).write_text(json.dumps(results, indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    return results


def main(sql_path=SQL, expected=None, verifiers=None, evidence="contract-fixes-b.json", order=None, argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true", help="install (default: dry run)")
    parser.add_argument("--servers-stopped", action="store_true", help="confirm that the game servers are down")
    parser.add_argument("--accept-changed-prior", action="store_true")
    parser.add_argument("--database")
    args = parser.parse_args(argv)
    expected = EXPECTED_PRIOR if expected is None else expected
    verifiers = VERIFIERS if verifiers is None else verifiers
    if not args.apply:
        problems = dry_run(sql_path, expected)
        for problem in problems:
            print("PROBLEM", problem, file=sys.stderr)
        return 1 if problems else 0
    if not args.servers_stopped:
        parser.error("--apply needs --servers-stopped: the LocalDB instance is shared with the running game servers")
    apply(sql_path, expected, verifiers, evidence, args.accept_changed_prior, args.database, order)
    return 0


if __name__ == "__main__":
    sys.exit(main(order=["GlobalAccount", "GameDB00", "GameDefinition"]))
