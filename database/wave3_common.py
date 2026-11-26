"""Fixture helpers shared by the wave-3 behavior checks (wave3_verify_<file>.py). Every helper writes only inside the
caller's transaction; install-recovery-wave3.py rolls the savepoint back, so nothing stays in the database."""

import itertools

_counter = itertools.count(1)


def new_racer(cursor, money=0, level=1, name=None, account=None):
    """Creates a racer in GameDB00 (RC_CharacterInfo + RC_CharacterState) and returns (CharacterID, AccountID)."""
    number = next(_counter)
    account = account if account is not None else 900000 + number
    name = name or f"w3t{number}"
    cursor.execute("""
        SET NOCOUNT ON;
        INSERT dbo.RC_CharacterInfo(AccountID,PCBangID,CharacterName,ResidentialDistrict,SelfIntroduce,PersonalHomeURL,
            CharacterMoney,CharacterType,InventorySize,CharacterLevel,CharacterExp,CharacterMileage,MaxSP,MaxCombo,CurrentRP,
            AccumulatedRP,StartPos_TownCode,StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z,LastUseCarIDX,GarageIDX)
        OUTPUT INSERTED.CharacterID
        VALUES(?,N'',?,N'',N'',N'',?,0,64,?,0,0,0,0,0,0,0,0,0,0,0,0,0)""", account, name, money, level)
    character = cursor.fetchone()[0]
    cursor.execute("""
        IF NOT EXISTS(SELECT 1 FROM dbo.RC_CharacterState WHERE CharacterID=?)
        INSERT dbo.RC_CharacterState(CharacterID,SoloRaceWin,SoloRaceLose,SoloRaceRetire,TeamRaceWin,TeamRaceLose,FieldSoloRaceWin,
            FieldSoloRaceLose,FieldSoloRaceRetire,FieldTeamRaceWin,FieldTeamRaceLose,ItemSoloRaceWin,ItemSoloRaceLose,
            ItemSoloRaceRetire,ItemTeamRaceWin,ItemTeamRaceLose,AcquirePoint,ImprovePoint,LegendAcquirePoint)
        VALUES(?,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0)""", character, character)
    return int(character), int(account)


def new_car(cursor, character, car_id=1001, level=1):
    """Creates a car owned by `character`; returns CarIDX."""
    cursor.execute("""
        SET NOCOUNT ON;
        INSERT dbo.RC_CarInfo(CarID,NickName,CarType,CarLevel,CarExp,CarMileage,FuelQuantity,CarInventorySize,LastEquipInventoryIDX,
                              CharacterID,PaintID_0,PaintID_1,PaintID_2,StockID)
        OUTPUT INSERTED.CarIDX VALUES(?,N'w3car',0,?,0,0,100,16,0,?,0,0,0,0)""", car_id, level, character)
    return int(cursor.fetchone()[0])


def scalar(cursor, sql, *args):
    cursor.execute(sql, *args)
    row = cursor.fetchone()
    while row is None and cursor.nextset():
        row = cursor.fetchone()
    return row[0] if row else None


def rows(cursor, sql, *args):
    cursor.execute(sql, *args)
    out = []
    while True:
        if cursor.description is not None:
            out = [tuple(r) for r in cursor.fetchall()]
        if not cursor.nextset():
            break
    return out


def call(cursor, name, spec):
    """EXEC dbo.<name> with positional values; `spec` is a list of (sqltype, value) where value is the string 'OUT' for an
    OUTPUT argument (or ('OUT', initial)). Returns (return code, [OUTPUT values], [result sets as row lists])."""
    declare, marks, binds, outs = "", [], [], []
    for index, (kind, value) in enumerate(spec):
        if isinstance(value, tuple) and value and value[0] == "OUT":
            declare += f"DECLARE @o{index} {kind}" + (f"={value[1]!r}" if len(value) > 1 else "") + ";"
            marks.append(f"@o{index} OUTPUT")
            outs.append(f"@o{index}")
        elif value == "OUT":
            declare += f"DECLARE @o{index} {kind};"
            marks.append(f"@o{index} OUTPUT")
            outs.append(f"@o{index}")
        else:
            marks.append("?")
            binds.append(value)
    batch = (f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc=dbo.{name} {','.join(marks)}; "
             f"SELECT @rc{''.join(',' + o for o in outs)};")
    cursor.execute(batch, *binds)
    sets = []
    while True:
        if cursor.description is not None:
            sets.append([tuple(r) for r in cursor.fetchall()])
        if not cursor.nextset():
            break
    final = sets[-1][0]
    return final[0], list(final[1:]), sets[:-1]


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def call_named(cursor, name, **values):
    """Positional EXEC of dbo.<name> (the server binds by position) with every argument taken from `values` by name
    (without '@'), zero/empty defaults, OUTPUT arguments left to the procedure. Returns (RETURN, {output name: value},
    [result sets]). The procedure may live in another database: pass name as 'Db.dbo.Proc' via `database`."""
    database = values.pop("_database", None)
    prefix = f"{database}." if database else ""
    schema_name = name
    parameters = rows(cursor, f"SELECT p.name,TYPE_NAME(p.system_type_id),p.max_length,p.precision,p.scale,p.is_output "
                              f"FROM {prefix}sys.parameters AS p WHERE p.object_id=OBJECT_ID('{prefix}dbo.{schema_name}','P') "
                              f"AND p.parameter_id>0 ORDER BY p.parameter_id")
    declare, marks, binds, outs, order = "", [], [], [], []
    for index, (pname, kind, length, precision, scale, is_out) in enumerate(parameters):
        key = pname[1:]
        if kind in ("nvarchar", "nchar"):
            sql_type = f"{kind}({'max' if length < 0 else length // 2})"
        elif kind in ("varchar", "char", "binary", "varbinary"):
            sql_type = f"{kind}({'max' if length < 0 else length})"
        elif kind in ("decimal", "numeric"):
            sql_type = f"{kind}({precision},{scale})"
        else:
            sql_type = kind
        if is_out:
            declare += f"DECLARE @o{index} {sql_type};"
            marks.append(f"@o{index} OUTPUT")
            outs.append(f"@o{index}")
            order.append(key)
        else:
            default = "" if kind in ("nvarchar", "varchar", "nchar", "char") else (0.0 if kind in ("real", "float") else 0)
            if kind in ("smalldatetime", "datetime", "date"):
                import datetime
                default = datetime.datetime.now().replace(microsecond=0, second=0)
            marks.append("?")
            binds.append(values.get(key, default))
    batch = (f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc={prefix}dbo.{name} {','.join(marks)}; "
             f"SELECT @rc{''.join(',' + o for o in outs)};")
    cursor.execute(batch, *binds)
    sets = []
    while True:
        if cursor.description is not None:
            sets.append([tuple(r) for r in cursor.fetchall()])
        if not cursor.nextset():
            break
    final = sets[-1][0]
    return final[0], dict(zip(order, final[1:])), sets[:-1]


def assert_no_lob_result_columns(cursor, procs=None):
    """Post-install check shared by every installer: no procedure of the current database may return a MAX/LOB column
    (nvarchar(max), varchar(max), varbinary(max), text, ntext, image, xml) in its first result set or as an OUTPUT parameter.
    The 580 servers size the OLE DB row buffer from the sum of the column sizes (GS 0x00770596), so one such column makes the
    process die with std::bad_alloc (2026-11-25, GetRoadFightRivalNPC).  Raises RuntimeError listing the offenders; `procs`
    limits the check to those procedure names (default: every user procedure of the database)."""
    from resultset_audit627 import lob_columns
    found = lob_columns(cursor, procs)
    if found:
        database = cursor.execute("SELECT DB_NAME()").fetchval()
        raise RuntimeError(f"{database}: MAX/LOB result columns or OUTPUT parameters (the server's row buffer would overflow): "
                           + "; ".join(f"{p} {what}" for p, what in found))
    return 0
