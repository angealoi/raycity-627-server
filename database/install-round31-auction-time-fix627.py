"""Round 31 (2026-11-26): auction end time.  SQL: round31-auction-time-fix627.sql.  Spec: specs-20261125/round31-defects.md section 2.

  GameDB00  RC627_Auction.DurationHours smallint NOT NULL DEFAULT 24   (new column; old rows get 24)
            SetAuctionItem        stores the registered duration (12/24/48)
            GetAuctionList        column 7 = DATEADD(hour,-DurationHours,EndsAt) (registration time), column 8 = DurationHours   (were EndsAt, CurEndurance)
            GetAuctionIDX2Auction columns 6 and 7 likewise
  Result column count, order and SQL types are unchanged.

    python install-round31-auction-time-fix627.py              # READ-ONLY (same as --dry-run): live definitions vs file, SET PARSEONLY, result-set types, the rows that get the default
    python install-round31-auction-time-fix627.py --rehearse   # install + self-test inside a transaction that is ALWAYS rolled back (takes locks: not for a live server)
    python install-round31-auction-time-fix627.py --apply      # ONE transaction; commits only when verification and self-test pass

--rehearse and --apply refuse while server processes run.
--apply first writes verify-20261125/pre-install-round31-<stamp>/  (old definitions, the auction rows, undo.sql).
The installer refuses when a live definition is neither the one the file was derived from (hash in PRE_IMAGE) nor the one the file installs.
"""
import argparse
import datetime
import hashlib
import importlib.util
import re
import uuid
from pathlib import Path

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SQL = RUN / "round31-auction-time-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"

_spec = importlib.util.spec_from_file_location("round25", RUN / "install-round25-fix627.py")
r25 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(r25)

PROCS = ["SetAuctionItem", "GetAuctionList", "GetAuctionIDX2Auction"]
# sha256 of the whitespace-normalised LIVE definition of 2026-11-26 (after round 30) the file was derived from
PRE_IMAGE = {
    "SetAuctionItem": "279abb5c887dfc6fcc2663491f8b8280c41cf8d89ff3bff4d7b491e015fd060e",
    "GetAuctionList": "152f4946950810f95a710537f6e3af9011b80900cceb10567b36cbf08a8247c1",
    "GetAuctionIDX2Auction": "ef55e99bd924a70b898d72fbd348b04a0b6d99a5fad8709065936fb12bc3d33a",
}
# the result sets the AuctionAgent binds: (call, expected count of columns)
SHAPES = {"GetAuctionList": ("EXEC dbo.GetAuctionList 0, 0", 8), "GetAuctionIDX2Auction": ("EXEC dbo.GetAuctionIDX2Auction 0", 7)}
SNAP = ("SELECT (SELECT COUNT(*) FROM dbo.RC627_Auction), (SELECT CHECKSUM_AGG(CHECKSUM(AuctionIDX, SellerID, ItemID, SellPrice, EndsAt, State)) FROM dbo.RC627_Auction), "
        "(SELECT COUNT(*) FROM dbo.RC627_AuctionEscrow), (SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CharacterID, CharacterMoney)) FROM dbo.RC_CharacterInfo), "
        "(SELECT COUNT(*) FROM dbo.RC_GetInventoryItem)")


def norm(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


def sha(text):
    return hashlib.sha256(norm(text).encode("utf-8")).hexdigest()


def as_create(text):
    return norm(re.sub(r"^\s*CREATE\s+(OR\s+ALTER\s+)?PROCEDURE\b", "CREATE PROCEDURE", text, count=1, flags=re.I))


def create_or_alter(text):
    return re.sub(r"^\s*CREATE\s+(OR\s+ALTER\s+)?PROCEDURE\b", "CREATE OR ALTER PROCEDURE", text.replace("\r\n", "\n"), count=1, flags=re.I)


def header_of(text):
    m = re.search(r"PROCEDURE\s+(?:\[?dbo\]?\.)?\[?\w+\]?(.*?)\bAS\b\s*BEGIN", text.replace("\r\n", "\n"), re.S | re.I)
    return norm(m.group(1)) if m else None


def split_file():
    """[(raw text, database or None)] for every batch of the file."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    parts = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(line for line in raw.strip().split("\n") if not line.startswith("--")).strip()
        if body:
            use = re.fullmatch(r"USE \[(\w+)\]", body)
            parts.append((raw.strip(), use.group(1) if use else None))
    return parts


def file_definitions(code):
    out = {}
    for raw, db in code:
        m = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", raw)
        if db is None and m:
            if m.group(1) in out:
                raise SystemExit(f"{SQL.name}: {m.group(1)} twice")
            out[m.group(1)] = raw[m.start():]
    if sorted(out) != sorted(PROCS):
        raise SystemExit(f"{SQL.name} defines {sorted(out)}, expected {sorted(PROCS)}")
    return out


def parse_check(cur, code):
    cur.execute("SET PARSEONLY ON")
    try:
        for raw, db in code:
            if db is None:
                cur.execute(raw)
    finally:
        cur.execute("SET PARSEONLY OFF")


def live_definition(cur, name):
    return r25.old_definition(cur, "GameDB00", name)


def param_signature(cur, name):
    return [tuple(r) for r in cur.execute(
        "SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM GameDB00.sys.parameters AS p JOIN GameDB00.sys.types AS t ON t.user_type_id = p.user_type_id "
        "WHERE p.object_id = OBJECT_ID(?) ORDER BY p.parameter_id", f"GameDB00.dbo.{name}").fetchall()]


def result_types(cur, name):
    """SQL types of the result columns, in order (metadata only; the procedure is not run)."""
    return [r[0] for r in cur.execute("SELECT system_type_name FROM sys.dm_exec_describe_first_result_set(?, NULL, 0) ORDER BY column_ordinal", SHAPES[name][0]).fetchall()]


def state_of(live, name, wanted):
    if live is None:
        return "missing"
    if as_create(live) == as_create(wanted):
        return "new"
    if sha(live) == PRE_IMAGE[name]:
        return "old"
    return "drift"


def rows(cur, sql, *args):
    return [tuple(r) for r in cur.execute(sql, *args).fetchall()]


def has_column(cur):
    return cur.execute("SELECT COL_LENGTH(N'dbo.RC627_Auction', N'DurationHours')").fetchval() is not None


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--rehearse", action="store_true", help="install + self-test in a transaction that is always rolled back")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=INSTANCE)
    parser.add_argument("--backup-root", default=str(BACKUP_ROOT))
    args = parser.parse_args()
    if sum([args.apply, args.rehearse, args.dry_run]) > 1:
        raise SystemExit("--apply, --rehearse and --dry-run exclude each other")
    writes = args.apply or args.rehearse
    running = r25.servers_running()
    if writes and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install/rehearse while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    code = split_file()
    wanted = file_definitions(code)
    conn = r25.connect(args.instance, autocommit=not writes)
    cur = conn.cursor()
    mode = "APPLY" if args.apply else ("REHEARSE (always rolled back)" if args.rehearse else "dry run, SELECT / PARSEONLY only")
    print(f"{args.instance}  mode: {mode}")
    try:
        cur.execute("USE [GameDB00]")
        problems = []
        live = {n: live_definition(cur, n) for n in PROCS}
        states = {n: state_of(live[n], n, wanted[n]) for n in PROCS}
        print("== procedures (old = the live text the file was derived from, new = already the file's text)")
        for n in PROCS:
            print(f"   {n:24s} {states[n]}")
            if states[n] in ("drift", "missing"):
                problems.append(f"{n}: live definition is {states[n]} (neither the one the file was derived from nor the one it installs): re-derive {SQL.name} from the live text")
            elif header_of(live[n]) != header_of(wanted[n]):
                problems.append(f"{n}: the parameter list of the file differs from the live one")
        sig_before = {n: param_signature(cur, n) for n in PROCS}
        types_before = {n: result_types(cur, n) for n in SHAPES}
        for n, (_, count) in SHAPES.items():
            print(f"   {n} result columns now: {types_before[n]}")
            if len(types_before[n]) != count:
                problems.append(f"{n}: {len(types_before[n])} result columns, the AuctionAgent binds {count}")
        parse_check(cur, code)
        print(f"== syntax check (SET PARSEONLY ON) of every batch of {SQL.name}: passed")
        column = has_column(cur)
        n_rows = cur.execute("SELECT COUNT(*) FROM dbo.RC627_Auction").fetchval()
        by_state = rows(cur, "SELECT State, COUNT(*) FROM dbo.RC627_Auction GROUP BY State ORDER BY State")
        print(f"== schema: RC627_Auction.DurationHours {'exists' if column else 'missing (would be added; the existing ' + str(n_rows) + ' rows get the default 24)'};  rows by State: {by_state}")
        if column:
            print("   current values:", rows(cur, "SELECT AuctionIDX, State, EndsAt, DurationHours FROM dbo.RC627_Auction ORDER BY AuctionIDX"))
        running_rows = rows(cur, "SELECT AuctionIDX, EndsAt FROM dbo.RC627_Auction WHERE State = 1 ORDER BY AuctionIDX")
        print(f"   running auctions (State 1): {running_rows}  (they would list registration = EndsAt - 24 h, duration 24, from now on)")
        if problems:
            print("PROBLEMS:")
            for x in problems:
                print("  -", x)
            raise SystemExit(1)
        if not writes:
            print(f"dry run: nothing written.  Install (servers stopped) with:  python {Path(__file__).name} --apply     (rehearsal: --rehearse)")
            return

        # ---- install (apply / rehearse) ---------------------------------------------------------------------------------------------------------
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round31-{stamp}"
        if args.apply:
            target.mkdir(parents=True, exist_ok=False)
            undo = ["-- Undo of install-round31-auction-time-fix627.py --apply (servers stopped).  Restores the three old definitions.",
                    "-- The column RC627_Auction.DurationHours stays (the old SetAuctionItem does not name it, the default 24 applies).", "USE [GameDB00]", "GO"]
            for n in PROCS:
                (target / f"GameDB00.{n}.sql").write_text(live[n], encoding="utf-8")
                undo += [create_or_alter(live[n]).strip(), "GO"]
            cols = ["AuctionIDX", "SellerID", "ItemID", "ItemAmount", "SellPrice", "RegistrationTax", "EndsAt", "State"] + (["DurationHours"] if column else [])
            r25.write_csv(target / "RC627_Auction.csv", cols, rows(cur, f"SELECT {', '.join(cols)} FROM dbo.RC627_Auction ORDER BY AuctionIDX"))
            (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
            print("backup:", target)
        snap0 = tuple(cur.execute(SNAP).fetchone())

        def run_batches():
            for raw, db in code:
                cur.execute(raw)
            cur.execute("USE [GameDB00]")

        run_batches()
        if not has_column(cur):
            raise RuntimeError("verify: DurationHours is missing after the install")
        for n in PROCS:
            if as_create(live_definition(cur, n)) != as_create(wanted[n]):
                raise RuntimeError(f"verify: {n} is not the file's definition after the install")
            if param_signature(cur, n) != sig_before[n]:
                raise RuntimeError(f"verify: the parameters of {n} changed")
        for n in SHAPES:
            if result_types(cur, n) != types_before[n]:
                raise RuntimeError(f"verify: the result column types of {n} changed: {types_before[n]} -> {result_types(cur, n)}")
        print("verify: column DurationHours present, the 3 procedures equal the file, parameter lists and result column types/counts unchanged")
        if tuple(cur.execute(SNAP).fetchone()) != snap0:
            raise RuntimeError("the install changed rows it must not (auction / escrow / character / inventory counts and checksums)")
        bad = cur.execute("SELECT COUNT(*) FROM dbo.RC627_Auction WHERE DurationHours NOT IN (12, 24, 48)").fetchval()
        print(f"verify: auction rows and the money checksum unchanged; rows with DurationHours outside 12/24/48: {bad} (old rows hold the default 24)")
        cur.execute("SAVE TRANSACTION round31_selftest")
        result = self_test(cur)
        for k, v in result.items():
            print("  self-test:", k, "->", v)
        cur.execute("ROLLBACK TRANSACTION round31_selftest")
        cur.execute("USE [GameDB00]")
        if tuple(cur.execute(SNAP).fetchone()) != snap0:
            raise RuntimeError("the self-test left rows behind")
        defs1 = {n: live_definition(cur, n) for n in PROCS}
        run_batches()
        if {n: live_definition(cur, n) for n in PROCS} != defs1 or tuple(cur.execute(SNAP).fetchone()) != snap0:
            raise RuntimeError("a second pass of the batches changed a definition or a row")
        print("second pass of the batches: nothing changed")
        if args.rehearse:
            conn.rollback()
            print("rehearsal finished: everything (install included) rolled back.")
            return
        conn.commit()
        print("committed.  The GS and the AuctionAgent read the procedures per call; no restart needed (an AA that already cached its list refreshes it itself).  Undo:", target / "undo.sql")
    except BaseException:
        if writes:
            conn.rollback()
        raise


# ---- self test (inside a savepoint the caller rolls back) -------------------------------------------------------------------------------------------
def self_test(cur):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *a):
        return cur.execute(sql, *a).fetchval()

    def call(name, **kw):
        return r25.call(cur, "GameDB00", name, **kw)

    cur.execute("USE [GameDB00]")
    acct = val("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID")
    if acct is None:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racer on")
    tag = uuid.uuid4().hex[:8]
    name = f"R31A{tag}"
    _, o = r25.call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName=name, CarName=f"R31a{tag}", CarId=803, InventorySize=30, CarInventorySize=3, CarFuelQuantity=100.0)
    char = o["CharacterID"]
    need("temporary racer made", char > 0, True)
    garage = val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", char)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 5000000 WHERE CharacterID = ?", char)
    item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type NOT IN (3, 101, 36) AND MaxStackCnt <= 1 ORDER BY id")

    def add_item(cell, endurance):
        return int(r25.run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                                "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, ?, ?, 0, 0, 0, 0, '20790606', NULL); "
                                "SELECT CONVERT(bigint, SCOPE_IDENTITY())", char, garage, cell, item, endurance, endurance)[0][0][0])

    def register(cell, endurance, hours):
        add_item(cell, endurance)
        _, o = call("SetAuctionItem", CharacterID=char, CharacterName=name, CarInventoryIDX=garage, InventoryCellNo=cell, ItemID=item, ItemAmount=1, SellPrice=10_000,
                    Duration=hours, Tax=300)
        if o["Result"] != 0:
            raise RuntimeError(f"self-test: SetAuctionItem({hours} h, endurance {endurance}) returned {o['Result']}")
        return o["AuctionIDX"]

    hour = datetime.timedelta(hours=1)
    made = {}
    for cell, endurance, hours in ((10, 0, 12), (11, 800, 24), (12, 800, 48)):
        idx = register(cell, endurance, hours)
        made[idx] = (hours, endurance)
        ends, stored = cur.execute("SELECT EndsAt, DurationHours FROM dbo.RC627_Auction WHERE AuctionIDX = ?", idx).fetchone()
        need(f"registered {hours} h, endurance {endurance}: stored DurationHours", stored, hours)
        listed = call("GetAuctionList", FirstAuctionIDX=idx, RowCount=1)[0][0]
        need(f"auction {idx}: GetAuctionList returns exactly its row", (len(listed), listed[0][0] if listed else None), (1, idx))
        row = listed[0]
        need(f"auction {idx}: GetAuctionList column count", len(row), 8)
        need(f"auction {idx}: list column 8 = registered duration (not the endurance)", row[7], hours)
        need(f"auction {idx}: list column 7 + column 8 hours = EndsAt", row[6] + row[7] * hour, ends)
        one = call("GetAuctionIDX2Auction", AuctionIDX=idx)[0][0]
        need(f"auction {idx}: GetAuctionIDX2Auction row count / column count", (len(one), len(one[0])), (1, 7))
        need(f"auction {idx}: IDX2 column 7 = duration", one[0][6], hours)
        need(f"auction {idx}: IDX2 column 6 + column 7 hours = EndsAt", one[0][5] + one[0][6] * hour, ends)
        need(f"auction {idx}: IDX2 columns 1-5 = list columns 2-6", one[0][:5], row[1:6])
    first = min(made)
    reg = call("GetAuctionList", FirstAuctionIDX=first, RowCount=1)[0][0][0][6]
    need("registration time (column 7) is within 2 minutes of now", abs((datetime.datetime.now() - reg).total_seconds()) < 150, True)
    # an auction without escrow rows is left out (GetAuctionItemList would return nothing for it)
    cur.execute("INSERT dbo.RC627_Auction (SellerID, SellerName, ItemID, ItemAmount, SellPrice, RegistrationTax, EndsAt, DurationHours) VALUES (?, ?, ?, 1, 1000, 300, DATEADD(hour, 12, GETDATE()), 12)", char, name, item)
    noesc = val("SELECT MAX(AuctionIDX) FROM dbo.RC627_Auction")
    need("an auction without escrow rows is not listed", (len([r for r in call("GetAuctionList", FirstAuctionIDX=noesc, RowCount=1)[0][0] if r[0] == noesc]),
                                                       len(call("GetAuctionIDX2Auction", AuctionIDX=noesc)[0][0])), (0, 0))
    need("DurationHours is smallint NOT NULL with default 24", tuple(cur.execute(
        "SELECT t.name, c.is_nullable, dc.definition FROM sys.columns AS c JOIN sys.types AS t ON t.user_type_id = c.user_type_id "
        "LEFT JOIN sys.default_constraints AS dc ON dc.object_id = c.default_object_id WHERE c.object_id = OBJECT_ID('dbo.RC627_Auction') AND c.name = 'DurationHours'").fetchone()),
         ("smallint", False, "((24))"))
    cur.execute("INSERT dbo.RC627_Auction (SellerID, SellerName, ItemID, ItemAmount, SellPrice, RegistrationTax, EndsAt) VALUES (?, ?, ?, 1, 1000, 300, DATEADD(hour, 5, GETDATE()))", char, name, item)
    need("a row inserted without the column (old SetAuctionItem) gets 24", val("SELECT DurationHours FROM dbo.RC627_Auction WHERE AuctionIDX = (SELECT MAX(AuctionIDX) FROM dbo.RC627_Auction)"), 24)
    # the AA expiry rule (registration + duration <= now) agrees with the DB end for a past auction
    cur.execute("UPDATE dbo.RC627_Auction SET EndsAt = DATEADD(minute, -2, GETDATE()) WHERE AuctionIDX = ?", first)
    expired_by_aa = val("SELECT CASE WHEN DATEADD(hour, DurationHours, DATEADD(hour, -DurationHours, EndsAt)) <= GETDATE() THEN 1 ELSE 0 END FROM dbo.RC627_Auction WHERE AuctionIDX = ?", first)
    need("registration (col 7) + duration (col 8) <= now for an auction whose EndsAt passed", expired_by_aa, 1)
    need("a passed auction is no longer listed", len([r for r in call("GetAuctionList", FirstAuctionIDX=first, RowCount=1)[0][0] if r[0] == first]), 0)
    return result


if __name__ == "__main__":
    main()
