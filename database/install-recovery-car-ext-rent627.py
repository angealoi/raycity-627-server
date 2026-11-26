"""Install the exterior cell and rental car procedures (car-ext-rent627.sql) and test them with the 580 argument order.

Run this only while the game servers are stopped. The installer opens one transaction, runs verify() as the
server's SQL login and rolls every fixture back (the RC627_CarExt table and the procedures stay).
AcceptItemCar and GetRentCarList were installed by car-acquire627.sql after the audit baseline was taken, so their
recovered hashes are added to a temporary copy of the baseline (the auction installer does the same).
"""

from contextlib import closing
from datetime import datetime, timedelta
from importlib import import_module
import hashlib
import json
from pathlib import Path
import tempfile

installer = import_module("install-recovered-procedures")

RECIPIENT, OTHER = 12585, 12579
CELL_ITEM, TICKET_ITEM, CAR_ID = 9990011, 9990012, 14
TABLES = ("RC_CarInfo", "RC_Enchant", "RC_CarInventoryList", "RC_GetInventoryItem")
# marker of the text that car-acquire627.sql installed; only then is the prior definition accepted for ALTER
KNOWN_PRIOR = {("GameDB00", "AcceptItemCar"): "Car acquisition ticket (PqAcquireCar",
               ("GameDB00", "GetRentCarList"): "Legacy13"}
PRE = {}


def connect():
    connection = import_module("install-kr-region-catalog").local_connection()
    cursor = connection.cursor()
    cursor.execute("USE [GameDB00]")
    return connection, cursor


def counts(cursor):
    return tuple(cursor.execute(f"SELECT COUNT(*) FROM dbo.{t}").fetchval() for t in TABLES)


def owners(cursor):
    found = [r[0] for r in cursor.execute("SELECT DISTINCT CharacterID FROM dbo.RC_CarInfo ORDER BY CharacterID")]
    step = max(1, len(found) // 3000)
    return sorted(set(found[::step]) | {RECIPIENT, OTHER})


def list_hash(cursor, who_list):
    digest = hashlib.sha256()
    for who in who_list:
        digest.update(repr((who, [tuple(r) for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", who)])).encode())
    return digest.hexdigest()


def rent_lists(cursor, who_list):
    """GetRentCarList for both states of each racer; the first call also reports the column types the server expects."""
    found = {}
    for who in who_list:
        found[who] = tuple(tuple(tuple(r) for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,?", who, state))
                           for state in (1, 0))
    return found


def baseline_with_prior_hashes():
    audit = json.loads(installer.BASELINE.read_bytes())
    connection, cursor = connect()
    with closing(connection):
        for (database, name), marker in KNOWN_PRIOR.items():
            prior = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
            if prior is None or marker not in prior:
                continue
            digest = hashlib.sha256(prior.encode("utf8")).hexdigest()
            entry = next((row for row in audit["procedures"] if row["procedure"] == name), None)
            if entry is None:
                entry = {"procedure": name, "installed": []}
                audit["procedures"].append(entry)
            known = next((p for p in entry["installed"] if p["db"] == database), None)
            if known is None:
                entry["installed"].append({"db": database, "definition_sha256": digest})
            else:
                known["definition_sha256"] = digest  # the installer compares against the first entry of the database
        connection.rollback()
    return audit


def verify(cursor):
    def need(condition, message):
        if not condition:
            raise RuntimeError(message)

    def call(sql, args, outputs):
        marks = ",".join("?" * len(args))
        declare = "".join(f"DECLARE @o{i} {kind};" for i, kind in enumerate(outputs))
        bind = ",".join(f"@o{i} OUTPUT" for i in range(len(outputs)))
        select = ",".join(f"@o{i}" for i in range(len(outputs)))
        return tuple(cursor.execute(f"SET NOCOUNT ON; {declare} EXEC {sql} {marks}{',' if args else ''}{bind}; SELECT {select};",
                                    *args).fetchone())

    def rows(sql, *args):
        return [tuple(r) for r in cursor.execute(sql, *args).fetchall()]

    def one(sql, *args):
        return cursor.execute(sql, *args).fetchval()

    def raises(sql, *args):
        try:
            cursor.execute(sql, *args)
            while cursor.nextset():
                pass
        except Exception:
            return True
        return False

    # ---- ordinary racers see exactly what they saw before ----
    sample = PRE["owners"]
    need(list_hash(cursor, sample) == PRE["list_hash"], "GetCarList output changed for racers with ordinary cars")
    need(rent_lists(cursor, sample) == PRE["rent_lists"], "GetRentCarList output changed for racers without a rental")
    need(all(lists == ((), ()) for lists in PRE["rent_lists"].values()), "A racer had a rental before the install")
    shape = [r[0] for r in cursor.execute("""
        SELECT system_type_name FROM sys.dm_exec_describe_first_result_set_for_object(OBJECT_ID('dbo.GetRentCarList','P'),0)
        ORDER BY column_ordinal""")]
    need([s.split("(")[0] for s in shape] == ["int", "smallint", "nvarchar", "tinyint", "int", "tinyint", "int", "smalldatetime",
                                              "bigint", "int", "int", "int", "int", "smalldatetime"],
         f"GetRentCarList column types differ from the native row class: {shape}")

    def garage(who):
        inventory, capacity = cursor.execute("SELECT GarageIDX,InventorySize FROM dbo.RC_CharacterInfo WHERE CharacterID=?",
                                             who).fetchone()
        used = {r[0] for r in cursor.execute(
            "SELECT InventoryCellNo FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=?", who, inventory)}
        return inventory, [c for c in range(capacity) if c not in used]

    mine, free = garage(RECIPIENT)
    theirs, free_other = garage(OTHER)
    need(len(free) >= 8 and free_other, "The test racers' garages have too few free cells")
    cells = iter(free)

    def item(item_id, who=RECIPIENT, inventory=mine, cell=None):
        cell = next(cells) if cell is None else cell
        row = cursor.execute("""
            INSERT dbo.RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,CurEndurance,
                                            ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
            OUTPUT INSERTED.InventoryItemIDX VALUES (?,?,?,0,?,0,0,'20790606',0,0,0,0)""", who, inventory, cell, item_id).fetchval()
        cursor.execute("UPDATE dbo.RC_GetInventoryItem SET ItemIDX=InventoryItemIDX WHERE InventoryItemIDX=?", row)
        return row

    present = lambda row: one("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", row)

    # ---- exterior cells ----
    car = one("SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=? ORDER BY CarIDX", RECIPIENT)
    other_car = one("SELECT TOP(1) CarIDX FROM dbo.RC_CarInfo WHERE CharacterID=? ORDER BY CarIDX", OTHER)
    ext = lambda c: call("dbo.GetCarExtState", [c], ["tinyint"])[0]
    set_ext = lambda c, who, row, old, new, item_id=CELL_ITEM: cursor.execute(
        "EXEC dbo.SetCarExtState ?,?,?,?,?,?,?", c, who, row, row, item_id, old, new)
    need(ext(car) == 0 and ext(-1) == 0, "A car that never opened a cell does not read 0")
    first = item(CELL_ITEM)
    set_ext(car, RECIPIENT, first, 0, 1)
    need(ext(car) == 1 and present(first) == 0 and one("SELECT COUNT(*) FROM dbo.RC627_CarExt WHERE CarIDX=?", car) == 1,
         "Opening a cell did not store the bit and consume the item")
    again = item(CELL_ITEM)
    need(raises("EXEC dbo.SetCarExtState ?,?,?,?,?,?,?", car, RECIPIENT, again, again, CELL_ITEM, 1, 1) and present(again) == 1
         and ext(car) == 1, "Opening an open cell did not fail cleanly")
    for label, arguments in (
        ("a bit above 4", (car, RECIPIENT, again, again, CELL_ITEM, 1, 9)),
        ("another item id", (car, RECIPIENT, again, again, CELL_ITEM + 1, 1, 3)),
        ("another racer's car", (other_car, RECIPIENT, again, again, CELL_ITEM, 0, 2)),
        ("another racer's item", (car, OTHER, again, again, CELL_ITEM, 1, 3)),
        ("no item", (car, RECIPIENT, -1, -1, CELL_ITEM, 1, 3)),
    ):
        need(raises("EXEC dbo.SetCarExtState ?,?,?,?,?,?,?", *arguments) and present(again) == 1 and ext(car) == 1,
             f"SetCarExtState accepted {label}")
    set_ext(car, RECIPIENT, again, 1, 3)
    last = item(CELL_ITEM)
    set_ext(car, RECIPIENT, last, 0, 4)       # a stale old state: the bits are ORed into the stored one
    need(ext(car) == 7 and present(again) == 0 and present(last) == 0, "The three cells did not accumulate to 7")
    need(rows("SELECT CarExtState,RentState FROM dbo.RC627_CarExt WHERE CarIDX=?", car) == [(7, 0)], "The cell row is wrong")

    # ---- rental car ----
    parts, endurance = [0] * 27, [0] * 27
    parts[0], endurance[0] = 7001, 5
    parts[24:27] = [7003] * 3

    def accept(ticket_row, name, car_type=3, expire=None, level=3, exp=250, who=RECIPIENT, stock=2924, size=3):
        args = [who, stock, TICKET_ITEM, 123456789, ticket_row, CAR_ID, name, car_type, level, exp, expire] + parts + endurance + [size, 10.0]
        need(len(args) == 67, "AcceptItemCar fixture does not have 67 inputs")
        return call("dbo.AcceptItemCar", args, ["int", "tinyint"])

    ticket = item(TICKET_ITEM)
    snapshot = counts(cursor)   # after the ticket row, which the rejected calls must leave in place
    expire = datetime.now().replace(second=0, microsecond=0) + timedelta(days=30)
    for label, result in (("no expiry date", accept(ticket, "대여 시험", expire=None)),
                          ("an expiry in the past", accept(ticket, "대여 시험", expire=datetime.now() - timedelta(days=1))),
                          ("car type 1", accept(ticket, "대여 시험", car_type=1, expire=expire)),
                          ("another racer's ticket", accept(ticket, "대여 시험", expire=expire, who=OTHER))):
        need(result == (0, 1) and present(ticket) == 1, f"AcceptItemCar did not reject {label}")
    need(counts(cursor) == snapshot and one("SELECT COUNT(*) FROM dbo.RC627_CarExt WHERE CharacterID=?", RECIPIENT) == 1,
         f"A rejected rental changed rows: {counts(cursor)} vs {snapshot}; "
         f"CarExt rows of the recipient: {rows('SELECT CarIDX,CarExtState,RentState FROM dbo.RC627_CarExt WHERE CharacterID=?', RECIPIENT)}")
    rental, result = accept(ticket, "대여 시험", expire=expire)
    need(result == 0 and rental > 0 and present(ticket) == 0, f"AcceptItemCar did not create the rental: {(rental, result)}")
    need(rows("SELECT CarID,NickName,CarType,CarLevel,CarExp,StockID,CharacterID FROM dbo.RC_CarInfo WHERE CarIDX=?", rental)
         == [(CAR_ID, "대여 시험", 3, 3, 250, 2924, RECIPIENT)], "The rental row is wrong")
    start = one("SELECT RentStartDate FROM dbo.RC627_CarExt WHERE CarIDX=?", rental)
    need(rows("SELECT CharacterID,CarExtState,RentCarExpireDate,RentCarExp,RentState FROM dbo.RC627_CarExt WHERE CarIDX=?", rental)
         == [(RECIPIENT, 0, expire, 0, 1)] and abs((datetime.now() - start).total_seconds()) < 180, "The rental ext row is wrong")
    need(counts(cursor)[:3] == tuple(a + b for a, b in zip(snapshot[:3], (1, 1, 2))), "Rental row counts are wrong")

    valid = rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", RECIPIENT)
    need(len(valid) == 1 and len(valid[0]) == 14 and valid[0][:5] == (rental, CAR_ID, "대여 시험", 3, valid[0][4])
         and valid[0][5:8] == (3, 0, expire) and valid[0][8] == 0 and valid[0][9:13] == (7003, 7003, 7003, 2924)
         and abs((valid[0][13] - start).total_seconds()) < 1, f"GetRentCarList(1) is wrong: {valid}")
    need(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,0", RECIPIENT) == [] and rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", OTHER) == [],
         "The expired list or another racer's list is not empty")
    need(rental not in [r[0] for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", RECIPIENT)],
         "The garage list shows the rental as an ordinary car")
    info = call("dbo.GetRentCarInfo", [rental], ["smallint", "nvarchar(50)", "tinyint", "int", "smallint", "int", "smalldatetime",
                                                  "bigint", "real", "int", "int", "int", "int", "tinyint"])
    need(info[:3] == (CAR_ID, "대여 시험", 3) and info[4:8] == (3, 0, expire, 0) and info[8] == 10.0 and info[9:] == (7003, 7003, 7003, 2924, 0),
         f"GetRentCarInfo is wrong: {info}")
    need(raises("""DECLARE @a smallint,@b nvarchar(50),@c tinyint,@d int,@e smallint,@f int,@g smalldatetime,@h bigint,@i real,
                          @j int,@k int,@l int,@m int,@n tinyint;
                   EXEC dbo.GetRentCarInfo ?,@a OUTPUT,@b OUTPUT,@c OUTPUT,@d OUTPUT,@e OUTPUT,@f OUTPUT,@g OUTPUT,@h OUTPUT,
                        @i OUTPUT,@j OUTPUT,@k OUTPUT,@l OUTPUT,@m OUTPUT,@n OUTPUT""", -1), "GetRentCarInfo did not raise for an unknown car")

    # ---- rental experience ----
    add = lambda c, who, amount: call("dbo.SetRentCarLevelInfo", [c, who, 3, amount], ["int"])[0]
    need(add(rental, RECIPIENT, 120) == 120 and add(rental, RECIPIENT, 30) == 150, "Rental experience did not accumulate")
    need(rows("SELECT CarLevel,CarExp FROM dbo.RC_CarInfo WHERE CarIDX=?", rental) == [(3, 250)], "The rental level or experience changed")
    cursor.execute("UPDATE dbo.RC627_CarExt SET RentCarExp=2147483600 WHERE CarIDX=?", rental)
    need(add(rental, RECIPIENT, 100) == 2147483647 and add(rental, RECIPIENT, -2147483647) == 0, "Rental experience did not clamp")
    cursor.execute("UPDATE dbo.RC627_CarExt SET RentCarExp=150 WHERE CarIDX=?", rental)
    need(raises("EXEC dbo.SetRentCarLevelInfo ?,?,3,10,0", car, RECIPIENT) and raises("EXEC dbo.SetRentCarLevelInfo ?,?,3,10,0", rental, OTHER),
         "A non-rental car or another racer's rental gained rental experience")
    need(add(rental, RECIPIENT, 0) == 150 and call("dbo.GetRentCarInfo", [rental], ["smallint", "nvarchar(50)", "tinyint", "int", "smallint",
         "int", "smalldatetime", "bigint", "real", "int", "int", "int", "int", "tinyint"])[5] == 150,
         "GetRentCarInfo does not read the accumulated experience")

    # ---- extension and expiry ----
    extend = lambda row, date, who=RECIPIENT, c=None: call("dbo.SetRentCarExpireDate", [who, rental if c is None else c, date, row, row],
                                                         ["tinyint"])[0]
    renewal = item(TICKET_ITEM)
    later = expire + timedelta(days=60)
    need(extend(renewal, later, OTHER) == 1 and extend(renewal, later, c=car) == 1 and extend(renewal, None) == 1 and extend(-1, later) == 1
         and present(renewal) == 1, "SetRentCarExpireDate accepted a bad request")
    need(extend(renewal, later) == 0 and present(renewal) == 0
         and rows("SELECT RentCarExpireDate,RentState,RentCarExp FROM dbo.RC627_CarExt WHERE CarIDX=?", rental) == [(later, 1, 150)],
         "The extension did not store the date and consume the item")
    cursor.execute("UPDATE dbo.RC627_CarExt SET RentCarExpireDate=DATEADD(day,-1,GETDATE()) WHERE CarIDX=?", rental)
    need(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", RECIPIENT) == [] and len(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,0", RECIPIENT)) == 1,
         "A rental past its date is not listed as expired")
    cursor.execute("UPDATE dbo.RC627_CarExt SET RentCarExpireDate=?,RentState=0 WHERE CarIDX=?", later, rental)
    need(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", RECIPIENT) == [] and len(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,0", RECIPIENT)) == 1,
         "A rental in state 0 is listed as valid")
    revive = item(TICKET_ITEM)
    need(extend(revive, later + timedelta(days=1)) == 0 and len(rows("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", RECIPIENT)) == 1,
         "An extension did not make an expired rental valid")

    # ---- ordinary acquired car still works and stays out of the rental list ----
    ordinary_ticket = item(TICKET_ITEM)
    ordinary, result = accept(ordinary_ticket, "획득 시험차", car_type=2)
    need(result == 0 and ordinary > 0 and one("SELECT COUNT(*) FROM dbo.RC627_CarExt WHERE CarIDX=?", ordinary) == 0
         and ordinary in [r[0] for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetCarList ?", RECIPIENT)]
         and ordinary not in [r[0] for r in cursor.execute("SET NOCOUNT ON; EXEC dbo.GetRentCarList ?,1", RECIPIENT)],
         "An ordinary acquisition changed behaviour")
    return {"get_car_list_unchanged_for_racers": len(sample), "get_rent_car_list_empty_before_and_after_for_racers": len(sample),
            "rent_list_column_types": shape, "exterior_cell_bits_or_and_item_consumed": True,
            "exterior_cell_refusals_raise_errors": ["open cell", "bit above 4", "item id", "other racer's car or item", "no item"],
            "get_car_ext_state_reads_stored_value": True, "rental_creation_and_rejections": True,
            "rental_list_expiry_by_date_and_state": True, "rental_experience_accumulates_level_unchanged": True,
            "rental_extension_consumes_item": True, "get_rent_car_info_types_and_values": True,
            "client_acceptance": "untested"}


def main():
    connection, cursor = connect()
    with closing(connection):
        PRE["counts"] = counts(cursor)
        PRE["owners"] = owners(cursor)
        PRE["list_hash"] = list_hash(cursor, PRE["owners"])
        PRE["rent_lists"] = rent_lists(cursor, PRE["owners"])
        connection.rollback()
    original = installer.BASELINE
    with tempfile.TemporaryDirectory() as folder:
        patched = Path(folder) / "procedure-audit.json"
        patched.write_text(json.dumps(baseline_with_prior_hashes()), encoding="utf-8")
        installer.BASELINE = patched
        try:
            installer.install("car-ext-rent627.sql", "GameDB00", verify, "car-ext-rent.json")
        finally:
            installer.BASELINE = original
    connection, cursor = connect()
    with closing(connection):
        post = counts(cursor)
        ext_rows = cursor.execute("SELECT COUNT(*) FROM dbo.RC627_CarExt").fetchval()
        connection.rollback()
    path = installer.RUN / "kr-db-recovery-batches" / "car-ext-rent.json"
    report = json.loads(path.read_text(encoding="utf-8"))
    report["row_counts_before"] = dict(zip(TABLES, PRE["counts"]))
    report["row_counts_after"] = dict(zip(TABLES, post))
    report["rc627_carext_rows_after"] = ext_rows
    report["no_fixture_rows_left"] = post == PRE["counts"] and ext_rows == 0
    path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if not report["no_fixture_rows_left"]:
        raise RuntimeError(f"Fixture rows remain: {PRE['counts']} -> {post}, RC627_CarExt {ext_rows}")
    print("row counts unchanged:", post)


if __name__ == "__main__":
    main()
