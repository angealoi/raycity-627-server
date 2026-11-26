"""Round 30 (2026-11-26): mail charge on delivery, proceeds mails the 627 window can open, runes without options.  SQL: round30-fix627.sql.  Spec: specs-20261125/round30-defects.md sections 1 and 2.

  GameDB00  SendMail                       Attach_Type 3 (charge on delivery) takes nothing from the sender
            MoveAttachItem2CarInventory    the receiver pays AttachMoney with the item (Result 3 when short), the sender gets a settlement mail (ARBITRARY)
            MoveAttachMoney2CharacterMoney the money of a charge-on-delivery mail cannot be taken alone
            PM_MailAutoReturn              never returns proceeds / settlement mails; a charge-on-delivery mail returns its item only
            BuyAuctionItem, AuctionSellItem, CancelAuctionItem, BuyPersonalShopItem   proceeds / return mails are MailType 2 (were 15)
            DATA: unclaimed MailType 15 mails of RewardSource 102 -> 2; charge-on-delivery mails with the item taken but the money unpaid -> MoneyClaimed=1;
                  rune rows (type 36) with options 0,0,0 -> RC627_RollItemOptions (inventory, running auction escrow, unclaimed mail attachments)

    python install-round30-fix627.py              # READ-ONLY (same as --dry-run): live definitions vs file, headers, SET PARSEONLY, counts of the data part, a sample roll
    python install-round30-fix627.py --rehearse   # whole install + self-test inside a transaction that is ALWAYS rolled back (takes locks: not for a live server)
    python install-round30-fix627.py --apply      # ONE transaction; commits only when verification and self-test pass

--rehearse and --apply refuse while server processes run.
--apply first writes verify-20261125/pre-install-round30-<stamp>/  (old definitions, the rows the data part changes, undo.sql).  --rehearse writes nothing.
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
SQL = RUN / "round30-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"

_spec = importlib.util.spec_from_file_location("round25", RUN / "install-round25-fix627.py")
r25 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(r25)
_spec29 = importlib.util.spec_from_file_location("round29", RUN / "install-round29-mail-fix627.py")
r29 = importlib.util.module_from_spec(_spec29)
_spec29.loader.exec_module(r29)

PROCS = ["SendMail", "MoveAttachItem2CarInventory", "MoveAttachMoney2CharacterMoney", "PM_MailAutoReturn",
         "BuyAuctionItem", "AuctionSellItem", "CancelAuctionItem", "BuyPersonalShopItem"]
# sha256 of the whitespace-normalised LIVE definition of 2026-11-26 (after round 29) the file was derived from
PRE_IMAGE = {
    "SendMail": "9095a64061684e2e6f246e54fa7fce9dbfbd4c9fb6249912eb34339958a12381",
    "MoveAttachItem2CarInventory": "c2ce3160b5fe376f54e45686748e4428f82af2d20cc4159299d426a99cc96aa5",
    "MoveAttachMoney2CharacterMoney": "14e1a05f1104700182b2da72702cb7f8ac3a8f9a985993568f955e669834d06d",
    "PM_MailAutoReturn": "01f14521a236a5c432aba6bb8ddd0120d9d159cb3d30fbd0f9ba229b7f88e8d6",
    "BuyAuctionItem": "f2daf10fdbc62569a8b987863e19c25feda9dc6a4d63179b50f78eddc1d71a34",
    "AuctionSellItem": "3c3d17aaca68d7e60c0abae5c1aa6247dffdfc0b4c17b89446677fa39fa1f2bc",
    "CancelAuctionItem": "19cb9de52f0d350d14cbc7738e3c7e784132d06455595abf2afa6ef63c9d0c62",
    "BuyPersonalShopItem": "bb786607a63005c6a709f313fdd80df29107cd13a8c4987ddf264d894371e27a",
}
COD = "RewardSource=0 AND FromCharacterID>0 AND ItemID>0 AND AttachMoney>0"
RUNE = "D.type=36 AND D.unknow6>0"
# the rows each data statement changes (read before and after; also written to the backup)
D1_WHERE = "RewardSource=102 AND MailType=15 AND MailState IN(1,2,3) AND ((AttachMoney>0 AND MoneyClaimed=0) OR (ItemID>0 AND ItemClaimed=0))"
D2_WHERE = f"{COD} AND ItemClaimed=1 AND MoneyClaimed=0"
Q_RUNE_INV = ("SELECT I.InventoryItemIDX, I.ItemID, I.ItemOption1, I.ItemOption2, I.ItemOption3 FROM dbo.RC_GetInventoryItem AS I JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=I.ItemID "
              f"WHERE {RUNE} AND I.ItemOption1=0 AND I.ItemOption2=0 AND I.ItemOption3=0 ORDER BY I.InventoryItemIDX")
Q_RUNE_ESC = ("SELECT E.AuctionIDX, E.SourceInventoryItemIDX, A.ItemID, E.ItemOption1, E.ItemOption2, E.ItemOption3 FROM dbo.RC627_AuctionEscrow AS E JOIN dbo.RC627_Auction AS A ON A.AuctionIDX=E.AuctionIDX "
              f"JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=A.ItemID WHERE A.State IN(1,4) AND {RUNE} AND E.ItemOption1=0 AND E.ItemOption2=0 AND E.ItemOption3=0 ORDER BY 1, 2")
Q_RUNE_MAIL = ("SELECT M.MailIDX, M.ItemID, M.ItemOption1, M.ItemOption2, M.ItemOption3 FROM dbo.RC627_Mail AS M JOIN GameDefinition.dbo.RC_GetItemList AS D ON D.id=M.ItemID "
               f"WHERE M.MailState IN(1,2,3) AND M.ItemClaimed=0 AND {RUNE} AND M.ItemOption1=0 AND M.ItemOption2=0 AND M.ItemOption3=0 ORDER BY M.MailIDX")
Q_D1 = f"SELECT MailIDX, MailType, MailState, AttachMoney, ItemID FROM dbo.RC627_Mail WHERE {D1_WHERE} ORDER BY MailIDX"
Q_D2 = f"SELECT MailIDX, MoneyClaimed, AttachMoney, ItemID FROM dbo.RC627_Mail WHERE {D2_WHERE} ORDER BY MailIDX"
SNAP = ("SELECT (SELECT COUNT(*) FROM dbo.RC627_Mail), (SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CharacterID, CharacterMoney)) FROM dbo.RC_CharacterInfo), "
        "(SELECT COUNT(*) FROM dbo.RC_GetInventoryItem), (SELECT COUNT(*) FROM dbo.RC627_Auction), (SELECT COUNT(*) FROM dbo.RC627_AuctionEscrow)")


# ---- text handling ---------------------------------------------------------------------------------------------------------------------------
def norm(text):
    return re.sub(r"\s+", " ", text.replace("\r\n", "\n")).strip()


def sha(text):
    return hashlib.sha256(norm(text).encode("utf-8")).hexdigest()


def as_create(text):
    """Comparable form: CREATE [OR ALTER] PROCEDURE -> CREATE PROCEDURE, whitespace collapsed."""
    return norm(re.sub(r"^\s*CREATE\s+(OR\s+ALTER\s+)?PROCEDURE\b", "CREATE PROCEDURE", text, count=1, flags=re.I))


def create_or_alter(text):
    return re.sub(r"^\s*CREATE\s+(OR\s+ALTER\s+)?PROCEDURE\b", "CREATE OR ALTER PROCEDURE", text.replace("\r\n", "\n"), count=1, flags=re.I)


def header_of(text):
    m = re.search(r"PROCEDURE\s+(?:\[?dbo\]?\.)?\[?\w+\]?(.*?)\bAS\b\s*BEGIN", text.replace("\r\n", "\n"), re.S | re.I)
    return norm(m.group(1)) if m else None


def split_file():
    """(code batches, data batches): [(raw text, database or None)]."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    cut = re.search(r"^-- @@DATA\b", text, flags=re.M)
    if cut is None:
        raise SystemExit("round30-fix627.sql has no '-- @@DATA' marker")
    parts = []
    for chunk in (text[:cut.start()], text[cut.start():]):
        part = []
        for raw in re.split(r"^GO\s*$", chunk, flags=re.M):
            body = "\n".join(line for line in raw.strip().split("\n") if not line.startswith("--")).strip()
            if body:
                use = re.fullmatch(r"USE \[(\w+)\]", body)
                part.append((raw.strip(), use.group(1) if use else None))
        parts.append(part)
    return parts[0], parts[1]


def file_definitions(code):
    out = {}
    for raw, db in code:
        m = re.search(r"CREATE OR ALTER PROCEDURE dbo\.(\w+)", raw)
        if db is None and m:
            if m.group(1) in out:
                raise SystemExit(f"round30-fix627.sql: {m.group(1)} twice")
            out[m.group(1)] = raw[m.start():]
    if sorted(out) != sorted(PROCS):
        raise SystemExit(f"round30-fix627.sql defines {sorted(out)}, expected {sorted(PROCS)}")
    return out


def parse_check(cur, code, data):
    cur.execute("SET PARSEONLY ON")
    try:
        for raw, db in code + data:
            if db is None:
                cur.execute(raw)
    finally:
        cur.execute("SET PARSEONLY OFF")


# ---- database reads --------------------------------------------------------------------------------------------------------------------------
def live_definition(cur, name):
    return r25.old_definition(cur, "GameDB00", name)


def param_signature(cur, name):
    return [tuple(r) for r in cur.execute(
        "SELECT p.name, t.name, p.max_length, p.precision, p.scale, p.is_output FROM GameDB00.sys.parameters AS p JOIN GameDB00.sys.types AS t ON t.user_type_id = p.user_type_id "
        "WHERE p.object_id = OBJECT_ID(?) ORDER BY p.parameter_id", f"GameDB00.dbo.{name}").fetchall()]


def state_of(live, name, wanted):
    """'old' (the definition the file was derived from), 'new' (the one the file installs) or 'drift'."""
    if live is None:
        return "missing"
    if as_create(live) == as_create(wanted):
        return "new"
    if sha(live) == PRE_IMAGE[name]:
        return "old"
    return "drift"


def rows(cur, sql, *args):
    return [tuple(r) for r in cur.execute(sql, *args).fetchall()]


def roll(cur, item):
    _, o = r25.call(cur, "GameDB00", "RC627_RollItemOptions", ItemID=item)
    return o["Option1"], o["Option2"], o["Option3"]


def rune_option_ids(cur, item):
    """The option ids a rune of this item can carry, per rune group (read from the definition tables)."""
    return {g: {o for (o,) in rows(cur, "SELECT OptionID FROM GameDefinition.dbo.RC627_RuneGroupOption WHERE GroupID = ?", g)}
            for (g,) in rows(cur, "SELECT GroupID FROM GameDefinition.dbo.RC627_RuneItemGroup WHERE ItemID = ?", item)}


def check_rune_options(cur, item, got, label):
    """A rolled rune: min(grade, 3) options, each from a different group of the rune, the rest 0."""
    grade = min(3, cur.execute("SELECT unknow6 FROM GameDefinition.dbo.RC_GetItemList WHERE id = ?", item).fetchval())
    groups = rune_option_ids(cur, item)
    used = set()
    for position, value in enumerate(got):
        if position < grade:
            hit = [g for g, opts in groups.items() if value in opts and g not in used]
            if not hit:
                raise RuntimeError(f"{label}: option {position + 1} = {value} of rune {item} is not an option of an unused group of that rune")
            used.add(hit[0])
        elif value != 0:
            raise RuntimeError(f"{label}: option {position + 1} of rune {item} (grade {grade}) is {value}, expected 0")


def servers():
    return r25.servers_running()


# ---- main ------------------------------------------------------------------------------------------------------------------------------------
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
    running = servers()
    if writes and running and args.instance == INSTANCE:
        raise SystemExit(f"refusing to install/rehearse while server processes run: {running}")
    if running:
        print("note: server processes running (this run is read-only):", running)
    code, data = split_file()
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
            print(f"   {n:34s} {states[n]}")
            if states[n] in ("drift", "missing"):
                problems.append(f"{n}: live definition is {states[n]} (neither the one the file was derived from nor the one it installs): re-derive round30-fix627.sql from the live text")
            elif header_of(live[n]) != header_of(wanted[n]):
                problems.append(f"{n}: the parameter list of the file differs from the live one")
        sig_before = {n: param_signature(cur, n) for n in PROCS}
        parse_check(cur, code, data)
        print("== syntax check (SET PARSEONLY ON) of every batch of round30-fix627.sql: passed")

        # ---- what the data part would touch (read-only)
        d1, d2 = rows(cur, Q_D1), rows(cur, Q_D2)
        inv, esc, mail = rows(cur, Q_RUNE_INV), rows(cur, Q_RUNE_ESC), rows(cur, Q_RUNE_MAIL)
        cod_open = cur.execute(f"SELECT COUNT(*) FROM dbo.RC627_Mail WHERE {COD} AND MailState IN(1,2) AND ItemClaimed=0 AND MoneyClaimed=0").fetchval()
        print(f"== data part (would change): D1 type 15 -> 2: {len(d1)} mails {[r[0] for r in d1]};  D2 closed charge-on-delivery mails: {len(d2)} {[r[0] for r in d2]};")
        print(f"   D3 rune rows without options: inventory {len(inv)} {[(r[0], r[1]) for r in inv]}, running-auction escrow {len(esc)}, unclaimed mail attachments {len(mail)}")
        print(f"   open charge-on-delivery mails (already stored, item + unpaid money): {cod_open}  (they are paid by the receiver from now on)")
        for item in sorted({r[1] for r in inv} | {r[2] for r in esc} | {r[1] for r in mail}):
            got = roll(cur, item)
            check_rune_options(cur, item, got, "dry run (sample roll)")
            print(f"   sample RC627_RollItemOptions({item}) = {got}  (read-only call; consistent with RC627_RuneItemGroup / RC627_RuneGroupOption)")
        if problems:
            print("PROBLEMS:")
            for x in problems:
                print("  -", x)
            raise SystemExit(1)
        if not writes:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round30-fix627.py --apply     (rehearsal: --rehearse)")
            return

        # ---- install (apply / rehearse) ---------------------------------------------------------------------------------------------------------
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round30-{stamp}"
        if args.apply:
            target.mkdir(parents=True, exist_ok=False)
            undo = ["-- Undo of install-round30-fix627.py --apply (servers stopped).  Restores the old definitions and the changed data rows.", "USE [GameDB00]", "GO"]
            for n in PROCS:
                (target / f"GameDB00.{n}.sql").write_text(live[n], encoding="utf-8")
                undo += [create_or_alter(live[n]).strip(), "GO"]
            r25.write_csv(target / "D1-mail-type15.csv", ["MailIDX", "MailType", "MailState", "AttachMoney", "ItemID"], d1)
            r25.write_csv(target / "D2-mail-cod-closed.csv", ["MailIDX", "MoneyClaimed", "AttachMoney", "ItemID"], d2)
            r25.write_csv(target / "D3-rune-inventory.csv", ["InventoryItemIDX", "ItemID", "ItemOption1", "ItemOption2", "ItemOption3"], inv)
            r25.write_csv(target / "D3-rune-escrow.csv", ["AuctionIDX", "SourceInventoryItemIDX", "ItemID", "ItemOption1", "ItemOption2", "ItemOption3"], esc)
            r25.write_csv(target / "D3-rune-mail.csv", ["MailIDX", "ItemID", "ItemOption1", "ItemOption2", "ItemOption3"], mail)
            if d1:
                undo.append("UPDATE dbo.RC627_Mail SET MailType=15 WHERE MailIDX IN (" + ",".join(str(r[0]) for r in d1) + ");")
            if d2:
                undo.append("UPDATE dbo.RC627_Mail SET MoneyClaimed=0 WHERE MailIDX IN (" + ",".join(str(r[0]) for r in d2) + ");")
            if inv:
                undo.append("UPDATE dbo.RC_GetInventoryItem SET ItemOption1=0,ItemOption2=0,ItemOption3=0 WHERE InventoryItemIDX IN (" + ",".join(str(r[0]) for r in inv) + ");")
            for r in esc:
                undo.append(f"UPDATE dbo.RC627_AuctionEscrow SET ItemOption1=0,ItemOption2=0,ItemOption3=0 WHERE AuctionIDX={r[0]} AND SourceInventoryItemIDX={r[1]};")
            if mail:
                undo.append("UPDATE dbo.RC627_Mail SET ItemOption1=0,ItemOption2=0,ItemOption3=0 WHERE MailIDX IN (" + ",".join(str(r[0]) for r in mail) + ");")
            undo.append("GO")
            (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
            print("backup:", target)
        snap0 = tuple(cur.execute(SNAP).fetchone())

        def run_batches(part):
            for raw, db in part:
                cur.execute(raw)
            cur.execute("USE [GameDB00]")

        run_batches(code)
        for n in PROCS:
            if as_create(live_definition(cur, n)) != as_create(wanted[n]):
                raise RuntimeError(f"verify: {n} is not the file's definition after the install")
            if param_signature(cur, n) != sig_before[n]:
                raise RuntimeError(f"verify: the parameters of {n} changed")
        print("verify: the 8 procedures equal the file, their parameter lists (names, types, OUTPUT) are unchanged")
        run_batches(data)
        after = tuple(cur.execute(SNAP).fetchone())
        if after != snap0:
            raise RuntimeError(f"the install changed rows it must not (mail/character/inventory/auction counts, money checksum): {snap0} -> {after}")
        if rows(cur, Q_D1) or rows(cur, Q_D2) or rows(cur, Q_RUNE_INV) or rows(cur, Q_RUNE_ESC) or rows(cur, Q_RUNE_MAIL):
            raise RuntimeError("verify: rows the data part should have changed are still there")
        for r in inv:
            got = rows(cur, "SELECT ItemOption1, ItemOption2, ItemOption3 FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", r[0])[0]
            check_rune_options(cur, r[1], got, f"verify (rune row {r[0]})")
        print(f"verify: data part done (D1 {len(d1)}, D2 {len(d2)}, runes {len(inv)} + {len(esc)} + {len(mail)}); counts and money checksum unchanged; the rune rows carry options of their groups")
        run_batches(data)
        if tuple(cur.execute(SNAP).fetchone()) != after:
            raise RuntimeError("a second run of the data part changed rows")
        print("second run of the data part: nothing changed")
        cur.execute("SAVE TRANSACTION round30_selftest")
        result = self_test(cur, data)
        for k, v in result.items():
            print("  self-test:", k, "->", v)
        cur.execute("ROLLBACK TRANSACTION round30_selftest")
        cur.execute("USE [GameDB00]")
        if tuple(cur.execute(SNAP).fetchone()) != after:
            raise RuntimeError("the self-test left rows behind")
        defs1 = {n: live_definition(cur, n) for n in PROCS}
        run_batches(code)
        if {n: live_definition(cur, n) for n in PROCS} != defs1:
            raise RuntimeError("a second pass of the procedure batches changed a definition")
        print("second pass of the procedure batches: nothing changed")
        if args.rehearse:
            conn.rollback()
            print("rehearsal finished: everything (install included) rolled back.")
            return
        conn.commit()
        print("committed.  The GS and the AuctionAgent read the procedures per call; no restart needed.  Undo:", target / "undo.sql")
    except BaseException:
        if writes:
            conn.rollback()
        raise


# ---- self test (inside a savepoint the caller rolls back) -------------------------------------------------------------------------------------------
def self_test(cur, data):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *a):
        return cur.execute(sql, *a).fetchval()

    def one(sql, *a):
        r = cur.execute(sql, *a).fetchone()
        return tuple(r) if r is not None else None

    def call(name, **kw):
        return r25.call(cur, "GameDB00", name, **kw)

    def run_data():
        for raw, db in data:
            cur.execute(raw)
        cur.execute("USE [GameDB00]")

    cur.execute("USE [GameDB00]")
    accts = [r[0] for r in cur.execute("SELECT TOP 2 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID").fetchall()]
    if not accts:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racers on")
    accts = (accts + accts)[:2]
    tag = uuid.uuid4().hex[:8]
    names, ids = [], []
    for i, acct in enumerate(accts):
        names.append(f"R30{'AB'[i]}{tag}")
        _, o = r25.call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName=names[i], CarName=f"R30{'ab'[i]}{tag}", CarId=803, InventorySize=30,
                        CarInventorySize=3, CarFuelQuantity=100.0)
        ids.append(o["CharacterID"])
    a, b = ids
    need("two racers made", (a > 0, b > 0, a != b), (True, True, True))
    garage = {c: val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", c) for c in (a, b)}
    item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type NOT IN (3, 101, 36) AND MaxStackCnt <= 1 ORDER BY id")

    def money(c):
        return val("SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", c)

    def set_money(c, v):
        cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = ? WHERE CharacterID = ?", v, c)

    def add_item(owner, cell, item_id=None, options=(0, 0, 0)):
        return int(r25.run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                                "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, ?, ?, ?, 0, '20790606', NULL); "
                                "SELECT CONVERT(bigint, SCOPE_IDENTITY())", owner, garage[owner], cell, item_id or item, *options)[0][0][0])

    def cell_count(owner, cell):
        return val("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID = ? AND CarInventoryIDX = ? AND InventoryCellNo = ?", owner, garage[owner], cell)

    def last_mail(char, where=""):
        return val(f"SELECT MAX(MailIDX) FROM dbo.RC627_Mail WHERE CharacterID = ? {where}", char)

    def mail(idx):
        return one("SELECT MailType, RewardSource, MailState, FromCharacterID, SenderName, Subject, Content, AttachMoney, ItemID, ItemClaimed, MoneyClaimed FROM dbo.RC627_Mail WHERE MailIDX = ?", idx)

    def listed(char):
        return {r[0]: r for r in call("GetMailList", CharacterID=char)[0][0]}

    def send(subject, attach_type, amount, cell, sender=a, receiver=b):
        if attach_type & 2:
            add_item(sender, cell)
        sets, o = call("SendMail", FromCharacterID=sender, ToCharacterName=names[0] if receiver == a else names[1], Subject=subject, Content="c " + subject, MailType=2 if attach_type else 1,
                       ReceiveDate=datetime.datetime.now().replace(second=0, microsecond=0), Attach_Type=attach_type, Attach_Money=amount,
                       CarInventoryIDX=garage[sender], InventoryCellNo=cell, MoneyType=121)
        return o, last_mail(receiver)

    # ---- A  a plain money gift (Attach_Type 1) still comes out of the sender; the receiver gets it when claiming
    set_money(a, 1_000_000)
    set_money(b, 50_000)
    o, m_gift = send("gift", 1, 500, 0)
    need("gift mail: (Result, RetMoney, sender money, receiver money)", (o["Result"], o["RetMoney"], money(a), money(b)), (0, 999_500, 999_500, 50_000))
    _, o = call("MoveAttachMoney2CharacterMoney", CharacterID=b, MailIDX=m_gift)
    need("gift claim: (Result, RetMoney, receiver money)", (o["Result"], o["RetMoney"], money(b)), (0, 50_500, 50_500))
    _, o = call("MoveAttachMoney2CharacterMoney", CharacterID=b, MailIDX=m_gift)
    need("gift claimed twice: Result", o["Result"], 1)
    set_money(a, 100)
    before = val("SELECT COUNT(*) FROM dbo.RC627_Mail")
    o, _ = send("poor gift", 1, 500, 0)
    need("gift without the money: (Result, money, mails)", (o["Result"], money(a), val("SELECT COUNT(*) FROM dbo.RC627_Mail") - before), (3, 100, 0))

    # ---- B  charge on delivery (Attach_Type 3)
    set_money(a, 1_000_000)
    o, m_cod = send("cod", 3, 700, 11)
    need("cod send: (Result, RetMoney, sender money unchanged, cell emptied)", (o["Result"], o["RetMoney"], money(a), cell_count(a, 11)), (0, 1_000_000, 1_000_000, 0))
    m = mail(m_cod)
    need("cod mail row: (type, RewardSource, state, from, AttachMoney, item, claimed flags)", (m[0], m[1], m[2], m[3], m[7], m[8], m[9], m[10]), (2, 0, 2, a, 700, item, False, False))
    need("cod mail in the receiver's list: (AttachmentType, money, column 11)", (listed(b)[m_cod][8], listed(b)[m_cod][9], listed(b)[m_cod][10]), (3, 700, 1))
    set_money(a, 10)
    o, m_cod2 = send("cod poor sender", 3, 700, 12)
    need("cod send by a sender with less money than the price: (Result, money)", (o["Result"], money(a)), (0, 10))
    set_money(a, 1_000_000)
    set_money(b, 1_000)
    _, o = call("MoveAttachMoney2CharacterMoney", CharacterID=b, MailIDX=m_cod)
    need("cod money alone: (Result, receiver money, MoneyClaimed)", (o["Result"], money(b), mail(m_cod)[10]), (1, 1_000, False))
    set_money(b, 699)
    settlements = val("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE CharacterID = ? AND RewardSource = 103", a)
    _, o = call("MoveAttachItem2CarInventory", CharacterID=b, MailIDX=m_cod, CarInventoryIDX=garage[b], InventoryCellNo=20)
    need("cod claim with 699 of 700: (Result, RetMoney, money, mail flags, cell, settlement mails)",
         (o["Result"], o["RetMoney"], money(b), tuple(mail(m_cod)[9:11]), cell_count(b, 20), val("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE CharacterID = ? AND RewardSource = 103", a) - settlements),
         (3, 699, 699, (False, False), 0, 0))
    set_money(b, 1_000)
    _, o = call("MoveAttachItem2CarInventory", CharacterID=b, MailIDX=m_cod, CarInventoryIDX=garage[b], InventoryCellNo=20)
    need("cod claim with 1000: (Result, RetMoney, money, flags, item in the cell)", (o["Result"], o["RetMoney"], money(b), tuple(mail(m_cod)[9:11]), cell_count(b, 20)), (0, 300, 300, (True, True), 1))
    need("cod: the sender's money is untouched until the settlement mail is claimed", money(a), 1_000_000)
    m_settle = last_mail(a, "AND RewardSource = 103")
    s = mail(m_settle)
    need("settlement mail row: (type, RewardSource, state, from, sender name, subject, content, AttachMoney, item, flags)", s, (2, 103, 2, b, names[1], "대금 청구 결제", "cod", 700, 0, False, False))
    need("settlement mail in the sender's list: (AttachmentType, money, column 11)", (listed(a)[m_settle][8], listed(a)[m_settle][9], listed(a)[m_settle][10]), (1, 700, 1))
    need("the paid cod mail left the receiver's list", m_cod in listed(b), False)
    _, o = call("MoveAttachItem2CarInventory", CharacterID=b, MailIDX=m_cod, CarInventoryIDX=garage[b], InventoryCellNo=21)
    need("cod claimed twice: (Result, money)", (o["Result"], money(b)), (1, 300))
    _, o = call("MoveAttachMoney2CharacterMoney", CharacterID=a, MailIDX=m_settle)
    need("settlement claim by the sender: (Result, RetMoney, money)", (o["Result"], o["RetMoney"], money(a)), (0, 1_000_700, 1_000_700))
    need("the claimed settlement mail left the sender's list", m_settle in listed(a), False)
    # an item-only mail (Attach_Type 2) is still free
    set_money(b, 1_000)
    o, m_item = send("item only", 2, 0, 13)
    settlements = val("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE RewardSource = 103")
    _, o = call("MoveAttachItem2CarInventory", CharacterID=b, MailIDX=m_item, CarInventoryIDX=garage[b], InventoryCellNo=22)
    need("item-only claim: (Result, RetMoney, no settlement mail)", (o["Result"], o["RetMoney"], val("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE RewardSource = 103") - settlements), (0, 1_000, 0))

    # ---- PM_MailAutoReturn: the unpaid cod mail of the poor sender goes back as an item without money; proceeds mails stay (made below, aged here)
    cur.execute("UPDATE dbo.RC627_Mail SET ReceiveDate = DATEADD(day, -5, GETDATE()) WHERE MailIDX = ?", m_cod2)

    # ---- C  proceeds mails are MailType 2 and can be claimed
    set_money(a, 1_000_000)
    set_money(b, 1_000_000)
    add_item(a, 14)
    sets, o = call("SetAuctionItem", CharacterID=a, CharacterName=names[0], CarInventoryIDX=garage[a], InventoryCellNo=14, ItemID=item, ItemAmount=1, SellPrice=10_000, Duration=12, Tax=300)
    need("auction listed: (Result, RetMoney)", (o["Result"], o["RetMoney"]), (0, 999_700))
    auction = o["AuctionIDX"]
    sets, o = call("BuyAuctionItem", SellCharacterID=a, AuctionIDX=auction, BuyCharacterID=b, BuyCarInventoryIDX=garage[b], BuyInventoryCellNo=23,
                   SellItemName="auction test", SellItemCount=1)
    need("auction bought: (Result, buyer RetMoney)", (o["Result"], o["RetMoney"]), (0, 990_000))
    m_sale = last_mail(a, "AND RewardSource = 102")
    sale = mail(m_sale)
    need("auction proceeds mail: (type, RewardSource, state, from, subject, content, AttachMoney, item)", (sale[0], sale[1], sale[2], sale[3], sale[5], sale[6], sale[7], sale[8]),
         (2, 102, 2, b, "경매 판매대금", "auction test", 10_000, 0))
    need("auction proceeds in the seller's list: (AttachmentType, money)", (listed(a)[m_sale][8], listed(a)[m_sale][9]), (1, 10_000))
    cur.execute("UPDATE dbo.RC627_Mail SET ReceiveDate = DATEADD(day, -5, GETDATE()) WHERE MailIDX = ?", m_sale)
    sets, _ = call("PM_MailAutoReturn")
    returned = {r[0] for r in sets[0]}
    need("PM_MailAutoReturn: the aged cod mail is returned, the aged proceeds mail is not", (m_cod2 in returned, m_sale in returned), (True, False))
    back = one("SELECT AttachMoney, ItemID, MailType, FromCharacterID FROM dbo.RC627_Mail WHERE CharacterID = ? AND RewardSource = 0 AND FromCharacterID = 0 AND MailType = 102 AND Subject LIKE N'[[]반송] cod poor%'", a)
    need("the returned cod mail: (money 0, item, MailType 102, from 0)", back, (0, item, 102, 0))
    need("the proceeds mail is untouched: flags", tuple(mail(m_sale)[9:11]), (False, False))
    money_before = money(a)
    _, o = call("MoveAttachMoney2CharacterMoney", CharacterID=a, MailIDX=m_sale)
    need("auction proceeds claim: (Result, RetMoney)", (o["Result"], o["RetMoney"]), (0, money_before + 10_000))
    # the three step flow (AuctionAgent): step 1 makes the held proceeds mail (MailState 3), MailType 2 too; amount = price - 4 x registration tax
    add_item(a, 15)
    sets, o = call("SetAuctionItem", CharacterID=a, CharacterName=names[0], CarInventoryIDX=garage[a], InventoryCellNo=15, ItemID=item, ItemAmount=1, SellPrice=10_000, Duration=12, Tax=300)
    need("second auction listed: Result", o["Result"], 0)
    auction2 = o["AuctionIDX"]
    sets, o = call("AuctionSellItem", SellCharacterID=a, AuctionIDX=auction2, SellItemName="step test", SellPrice=10_000, SellItemCount=1, BuyCharacterID=b,
                   BuyCharacterName=names[1], BuyCharacterDBID=0)
    held = mail(o["MailIDX"])
    need("AuctionSellItem: (Result, held mail type / RewardSource / state / AttachMoney)", (o["Result"], held[0], held[1], held[2], held[7]), (0, 2, 102, 3, 8_800))
    # a returned auction item
    add_item(a, 16)
    sets, o = call("SetAuctionItem", CharacterID=a, CharacterName=names[0], CarInventoryIDX=garage[a], InventoryCellNo=16, ItemID=item, ItemAmount=1, SellPrice=10_000, Duration=12, Tax=300)
    auction3 = o["AuctionIDX"]
    sets, o = call("CancelAuctionItem", CharacterID=a, AuctionIDX=auction3, Expired=0)
    m_ret = last_mail(a, "AND RewardSource = 102")
    ret = mail(m_ret)
    need("CancelAuctionItem: (Result, mail type, RewardSource, item)", (o["Result"], ret[0], ret[1], ret[8]), (0, 2, 102, item))
    money_before = money(a)
    _, o = call("MoveAttachItem2CarInventory", CharacterID=a, MailIDX=m_ret, CarInventoryIDX=garage[a], InventoryCellNo=17)
    need("returned auction item claimed: (Result, money unchanged)", (o["Result"], money(a)), (0, money_before))
    need("BuyPersonalShopItem stores its proceeds mail as type 2", ("102, 2, N'" in cur.execute("SELECT definition FROM sys.sql_modules WHERE object_id = OBJECT_ID('dbo.BuyPersonalShopItem')").fetchval().replace("\r\n", "\n")), True)

    # ---- D  the data part on fresh rows: runes without options, old type 15 mails, a closed cod mail
    r_power = add_item(b, 25, 18926)
    r_unique = add_item(b, 26, 18940)
    r_kept = add_item(b, 27, 18926, (545, 0, 0))
    r_none = add_item(b, 28)                      # not a rune: stays 0,0,0
    cur.execute("INSERT dbo.RC627_Mail (CharacterID, RewardSource, MailType, Subject, Content, ItemID) VALUES (?, 0, 2, N'rune mail', N'', 18940)", b)
    m_rune = last_mail(b)
    cur.execute("INSERT dbo.RC627_Mail (CharacterID, FromCharacterID, SenderName, RewardSource, MailType, Subject, Content, AttachMoney) VALUES (?, ?, N'x', 102, 15, N'old proceeds', N'', 123)", b, a)
    m_old15 = last_mail(b)
    cur.execute("INSERT dbo.RC627_Mail (CharacterID, FromCharacterID, SenderName, RewardSource, MailType, Subject, Content, AttachMoney, MoneyClaimed) VALUES (?, ?, N'x', 102, 15, N'claimed proceeds', N'', 123, 1)", b, a)
    m_claimed15 = last_mail(b)
    cur.execute("INSERT dbo.RC627_Mail (CharacterID, FromCharacterID, SenderName, RewardSource, MailType, Subject, Content, AttachMoney, ItemID, ItemClaimed) VALUES (?, ?, N'x', 0, 2, N'old cod', N'', 50, ?, 1)", b, a, item)
    m_oldcod = last_mail(b)
    run_data()
    opts = lambda i: one("SELECT ItemOption1, ItemOption2, ItemOption3 FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX = ?", i)
    check_rune_options(cur, 18926, opts(r_power), "self-test rune 18926")
    check_rune_options(cur, 18940, opts(r_unique), "self-test rune 18940")
    result["runes after the data part: 18926, 18940"] = (opts(r_power), opts(r_unique))
    need("a rune that has options is kept, a non-rune stays 0,0,0", (opts(r_kept), opts(r_none)), ((545, 0, 0), (0, 0, 0)))
    check_rune_options(cur, 18940, one("SELECT ItemOption1, ItemOption2, ItemOption3 FROM dbo.RC627_Mail WHERE MailIDX = ?", m_rune), "self-test rune mail")
    need("old proceeds mail -> type 2, claimed one stays 15", (mail(m_old15)[0], mail(m_claimed15)[0]), (2, 15))
    need("closed cod mail: MoneyClaimed", mail(m_oldcod)[10], True)
    first = (opts(r_power), opts(r_unique), opts(r_kept), opts(r_none), mail(m_old15), mail(m_oldcod))
    run_data()
    need("data part run again: the same rows, nothing re-rolled", (opts(r_power), opts(r_unique), opts(r_kept), opts(r_none), mail(m_old15), mail(m_oldcod)), first)
    return result


if __name__ == "__main__":
    main()
