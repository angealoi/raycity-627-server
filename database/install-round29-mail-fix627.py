"""Round 29 (2026-11-26): GetMailList column 11 = 1 and the claimed-mail rule.  SQL: round29-mail-fix627.sql.  Spec: specs-20261125/round29-defects.md section 2.

  GameDB00  GetMailList   column 11 (tinyint, was MoneyType = 0) = 1; mails whose attachment is completely claimed are no longer returned (ARBITRARY rule of the spec).

    python install-round29-mail-fix627.py              # READ-ONLY (same as --dry-run): live definition vs file, shapes, SET PARSEONLY, and the new SELECT run
                                                       #   ad hoc (read-only) against an independent Python reference for every racer with mail
    python install-round29-mail-fix627.py --rehearse   # whole install + self-test inside a transaction that is ALWAYS rolled back (takes locks: not for a live server)
    python install-round29-mail-fix627.py --apply      # ONE transaction; commits only when verification and self-test pass

--rehearse and --apply refuse while server processes run (they take locks on RC627_Mail / RC_CharacterInfo).
--apply first writes verify-20261125/pre-install-round29-mail-<stamp>/  (old GetMailList definition, the lists before, undo.sql).  --rehearse writes nothing.
"""
import argparse
import datetime
import importlib.util
import re
import uuid
from pathlib import Path

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
SQL = RUN / "round29-mail-fix627.sql"
BACKUP_ROOT = RUN / "verify-20261125"
OBJECT = ("GameDB00", "GetMailList")
CALL = "EXEC GameDB00.dbo.GetMailList 1"
LIST_COLS = ["MailIDX", "FromCharacterID", "SenderName", "Subject", "Content", "ReceiveDate", "MailType", "MailState", "AttachmentType", "AttachmentMoney", "KeepFlag"]

_spec = importlib.util.spec_from_file_location("round25", RUN / "install-round25-fix627.py")
r25 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(r25)


# ---- file handling ---------------------------------------------------------------------------------------------------------------------------
def batches():
    """[(raw text, database or None)]; a batch with a database is a USE batch."""
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    out = []
    for raw in re.split(r"^GO\s*$", text, flags=re.M):
        body = "\n".join(line for line in raw.strip().split("\n") if not line.startswith("--")).strip()
        if body:
            use = re.fullmatch(r"USE \[(\w+)\]", body)
            out.append((raw.strip(), use.group(1) if use else None))
    return out


def proc_batch():
    found = [raw for raw, db in batches() if db is None and "CREATE OR ALTER PROCEDURE dbo.GetMailList" in raw]
    if len(found) != 1:
        raise SystemExit("round29-mail-fix627.sql: expected exactly one GetMailList batch")
    return found[0]


def select_text():
    """The single SELECT of the procedure body, for the read-only ad-hoc run."""
    body = "\n".join(l for l in proc_batch().split("\n") if not l.lstrip().startswith("--"))
    m = re.search(r"SET NOCOUNT ON;\s*(SELECT .*?;)\s*END;", body, re.S)
    if m is None:
        raise SystemExit("round29-mail-fix627.sql: cannot find the single SELECT of GetMailList")
    return m.group(1)


def create_or_alter(text):
    return re.sub(r"\bCREATE\s+PROCEDURE\b", "CREATE OR ALTER PROCEDURE", text.replace("\r\n", "\n"), count=1, flags=re.I)


def parse_check(cur):
    cur.execute("SET PARSEONLY ON")
    try:
        for raw, db in batches():
            if db is None:
                cur.execute(raw)
        cur.execute("DECLARE @CharacterID int; " + select_text())
    finally:
        cur.execute("SET PARSEONLY OFF")


# ---- database reads --------------------------------------------------------------------------------------------------------------------------
def shape(cur, call=CALL):
    return [tuple(r) for r in cur.execute("SELECT column_ordinal, name, system_type_name FROM sys.dm_exec_describe_first_result_set(?, NULL, 0) ORDER BY column_ordinal", call).fetchall()]


def table_rows(cur, char):
    """Independent reference of what the list must contain (computed from RC627_Mail, not from the procedure)."""
    out = []
    for r in cur.execute("SELECT MailIDX, FromCharacterID, SenderName, Subject, Content, ReceiveDate, MailType, MailState, AttachMoney, ItemID, ItemClaimed, MoneyClaimed "
                         "FROM dbo.RC627_Mail WHERE CharacterID = ? AND MailState IN (1, 2) ORDER BY MailIDX DESC", char).fetchall():
        idx, frm, name, subj, content, date, mtype, state, money, item, item_claimed, money_claimed = tuple(r)
        had_attach = item > 0 or money > 0
        all_claimed = (item == 0 or bool(item_claimed)) and (money == 0 or bool(money_claimed))
        if had_attach and all_claimed:
            continue
        atype = (1 if money > 0 and not money_claimed else 0) + (2 if item > 0 and not item_claimed else 0)
        out.append((idx, frm, name, subj, content, date, mtype, state, atype, 0 if money_claimed else money, 1))
    return out


def live_rows(cur, char):
    return [tuple(r) for r in cur.execute("SET NOCOUNT ON; EXEC dbo.GetMailList ?", char).fetchall()]


def adhoc_rows(cur, char):
    """The file's SELECT, run without installing anything (read-only)."""
    return [tuple(r) for r in cur.execute("DECLARE @CharacterID int = ?; " + select_text(), char).fetchall()]


def chars_with_mail(cur):
    return [r[0] for r in cur.execute("SELECT DISTINCT CharacterID FROM dbo.RC627_Mail ORDER BY CharacterID").fetchall()]


def types_of(shape_rows):
    return [(o, t) for o, _, t in shape_rows]


def servers():
    return r25.servers_running()


# ---- checks (the same code runs in the dry run on the ad-hoc SELECT and in --rehearse / --apply on the installed procedure) ------------------------
def check_lists(cur, chars, getter, label, old_rows=None):
    """getter(char) -> rows.  Compared with the table reference; column 11 must be 1; old_rows (the old procedure's rows) must equal the reference
    in columns 1..10 once the fully claimed mails are removed.  Returns (rows listed, rows hidden)."""
    shown = hidden = 0
    for char in chars:
        got = getter(char)
        want = table_rows(cur, char)
        if got != want:
            raise RuntimeError(f"{label}: GetMailList({char}) {got!r} != reference {want!r}")
        if any(len(r) != 11 or r[10] != 1 for r in got):
            raise RuntimeError(f"{label}: GetMailList({char}) column 11 is not 1 in every row")
        if old_rows is not None:
            old = old_rows[char]
            ids = {r[0] for r in want}
            kept = [r[:10] for r in old if r[0] in ids]
            if kept != [r[:10] for r in got]:
                raise RuntimeError(f"{label}: GetMailList({char}) columns 1..10 differ from the old procedure's rows")
            hidden += len(old) - len(kept)
        shown += len(got)
    return shown, hidden


def check_shape(before, after, label):
    """Same column count, ordinals and types; names of columns 1..10 unchanged (column 11 is renamed on purpose)."""
    if types_of(before) != types_of(after):
        raise RuntimeError(f"{label}: column types changed: {types_of(before)} -> {types_of(after)}")
    if [n for _, n, _ in before[:10]] != [n for _, n, _ in after[:10]]:
        raise RuntimeError(f"{label}: names of columns 1..10 changed")
    if len(after) != 11 or after[10][2] != "tinyint":
        raise RuntimeError(f"{label}: column 11 is {after[10:]}, expected tinyint as the 11th of 11")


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
    conn = r25.connect(args.instance, autocommit=not writes)
    cur = conn.cursor()
    mode = "APPLY" if args.apply else ("REHEARSE (always rolled back)" if args.rehearse else "dry run, SELECT / PARSEONLY only")
    print(f"{args.instance}  mode: {mode}")
    try:
        cur.execute("USE [GameDB00]")
        problems = []
        live = r25.old_definition(cur, *OBJECT)
        if live is None:
            raise SystemExit("GameDB00.dbo.GetMailList does not exist")
        shape_before = shape(cur)
        chars = chars_with_mail(cur)
        old_rows = {c: live_rows(cur, c) for c in chars}
        already = "KeepFlag" in live
        print("== GetMailList")
        print("   live shape:", shape_before)
        n_all = cur.execute("SELECT COUNT(*) FROM dbo.RC627_Mail").fetchval()
        n_claimed = cur.execute("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE MailState IN (1,2) AND (ItemID>0 OR AttachMoney>0) AND (ItemID=0 OR ItemClaimed=1) AND (AttachMoney=0 OR MoneyClaimed=1)").fetchval()
        print(f"   mail rows: {n_all} in {len(chars)} racers; fully claimed attachment mails (would be hidden): {n_claimed}")
        spec_live = "MoneyType" in live and "MailState IN(1,2)" in live and "MoneyClaimed=0 THEN AttachMoney ELSE 0 END" in live
        print("   live definition = the one the spec describes (column 11 MoneyType, MailState IN(1,2), unchanged columns 1..10):", "yes" if spec_live else "NO")
        if already:
            print("   live definition already is the round-29 version (a reinstall is a no-op)")
        elif not spec_live:
            problems.append("live GetMailList differs from the definition described in the spec: re-derive the file from the live text")
        parse_check(cur)
        print("== syntax check (SET PARSEONLY ON) of every batch of round29-mail-fix627.sql and of its SELECT: passed")
        # read-only: the new SELECT against the independent reference, and against the old procedure's rows
        shown, hidden = check_lists(cur, chars, lambda c: adhoc_rows(cur, c), "dry run (ad-hoc SELECT)", None if already else old_rows)
        print(f"== ad-hoc run of the new SELECT for {len(chars)} racers: equals the table reference, column 11 = 1 in every row; {shown} rows listed, {hidden} hidden by the claimed-mail rule")
        if problems:
            print("PROBLEMS:")
            for x in problems:
                print("  -", x)
            raise SystemExit(1)
        if not writes:
            print("dry run: nothing written.  Install (servers stopped) with:  python install-round29-mail-fix627.py --apply     (rehearsal: --rehearse)")
            return

        # ---- install (apply / rehearse) ---------------------------------------------------------------------------------------------------------
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round29-mail-{stamp}"
        if args.apply:
            target.mkdir(parents=True, exist_ok=False)
            (target / f"{OBJECT[0]}.{OBJECT[1]}.sql").write_text(live, encoding="utf-8")
            r25.write_csv(target / "GetMailList-before.csv", ["CharacterID"] + LIST_COLS, [(c,) + r for c, rows in old_rows.items() for r in rows])
            (target / "undo.sql").write_text("-- Undo of install-round29-mail-fix627.py --apply (servers stopped).\nUSE [GameDB00]\nGO\n" + create_or_alter(live) + "\nGO\n", encoding="utf-8")
            print("backup:", target)
        snap = ("SELECT (SELECT COUNT(*) FROM dbo.RC627_Mail), (SELECT CHECKSUM_AGG(CHECKSUM(MailIDX, CharacterID, MailState, ItemClaimed, MoneyClaimed, AttachMoney, ItemID)) FROM dbo.RC627_Mail), "
                "(SELECT COUNT(*) FROM dbo.RC_CharacterInfo), (SELECT CHECKSUM_AGG(CHECKSUM(CharacterID, CharacterMoney)) FROM dbo.RC_CharacterInfo), "
                "(SELECT COUNT(*) FROM dbo.RC_GetInventoryItem), (SELECT COUNT(*) FROM dbo.RC_CarInfo)")
        snap0 = tuple(cur.execute(snap).fetchone())

        def install_batches():
            for raw, db in batches():
                cur.execute(raw)
            cur.execute("USE [GameDB00]")

        install_batches()
        shape_after = shape(cur)
        check_shape(shape_before, shape_after, "verify")
        print("verify: shape after =", shape_after)
        shown, hidden = check_lists(cur, chars, lambda c: live_rows(cur, c), "verify (installed procedure)", None if already else old_rows)
        print(f"verify: installed GetMailList equals the reference for {len(chars)} racers ({shown} rows, {hidden} hidden)")
        if tuple(cur.execute(snap).fetchone()) != snap0:
            raise RuntimeError("the install changed data")
        cur.execute("SAVE TRANSACTION round29_selftest")
        result = self_test(cur, shape_before)
        for k, v in result.items():
            print("  self-test:", k, "->", v)
        cur.execute("ROLLBACK TRANSACTION round29_selftest")
        cur.execute("USE [GameDB00]")
        if tuple(cur.execute(snap).fetchone()) != snap0:
            raise RuntimeError("the self-test left rows behind")
        defs1 = r25.old_definition(cur, *OBJECT)
        install_batches()
        if r25.old_definition(cur, *OBJECT) != defs1:
            raise RuntimeError("a second pass of the batch changed the definition")
        print("second pass of the batch: nothing changed")
        if args.rehearse:
            conn.rollback()
            print("rehearsal finished: everything (install included) rolled back.")
            return
        conn.commit()
        print("committed.  GetMailList column 11 = 1.  The GS reads the procedure per call; no restart needed.  Undo:", target / "undo.sql")
    except BaseException:
        if writes:
            conn.rollback()
        raise


def self_test(cur, shape_before):
    """Runs inside a SAVEPOINT that the caller rolls back.  Two fake racers (AddCharacter), mails sent with SendMail."""
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    def val(sql, *a):
        return cur.execute(sql, *a).fetchval()

    def mail_list(char):
        return r25.call(cur, "GameDB00", "GetMailList", CharacterID=char)[0][0]

    cur.execute("USE [GameDB00]")
    accts = [r[0] for r in cur.execute("SELECT TOP 2 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID").fetchall()]
    if not accts:
        raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racers on")
    accts = (accts + accts)[:2]
    tag = uuid.uuid4().hex[:8]
    names, ids = [], []
    for i, acct in enumerate(accts):
        names.append(f"R29{'AB'[i]}{tag}")
        _, o = r25.call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName=names[i], CarName=f"R29{'ab'[i]}{tag}", CarId=803, InventorySize=30,
                        CarInventorySize=3, CarFuelQuantity=100.0)
        ids.append(o["CharacterID"])
    a, b = ids
    need("two racers made", (a > 0, b > 0, a != b), (True, True, True))
    garage_a = val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", a)
    garage_b = val("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", b)
    cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = 1000000 WHERE CharacterID = ?", a)
    item = val("SELECT TOP 1 id FROM GameDefinition.dbo.RC_GetItemList WHERE type NOT IN (3, 101) AND MaxStackCnt <= 1 ORDER BY id")

    def add_item(cell):
        return int(r25.run(cur, "SET NOCOUNT ON; INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, "
                                "ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) VALUES (?, ?, ?, 0, ?, 0, 0, 0, 0, 0, 0, '20790606', NULL); "
                                "SELECT CONVERT(bigint, SCOPE_IDENTITY())", a, garage_a, cell, item)[0][0][0])

    def send(subject, attach_type, money, cell):
        if attach_type & 2:
            add_item(cell)
        _, o = r25.call(cur, "GameDB00", "SendMail", FromCharacterID=a, ToCharacterName=names[1], Subject=subject, Content="c " + subject, MailType=1,
                        ReceiveDate=datetime.datetime.now().replace(second=0, microsecond=0), Attach_Type=attach_type, Attach_Money=money,
                        CarInventoryIDX=garage_a, InventoryCellNo=cell, MoneyType=121)
        need(f"SendMail {subject}: Result 0", o["Result"], 0)
        return val("SELECT MAX(MailIDX) FROM dbo.RC627_Mail WHERE CharacterID = ?", b)

    m_plain = send("plain", 0, 0, 0)
    m_money = send("money", 1, 500, 0)
    m_item = send("item", 2, 0, 10)
    m_both = send("both", 3, 700, 11)

    # 1  the list of the receiver: 4 mails, newest first, column 11 = 1, shape, types, equal to the table reference
    sets, _ = r25.call(cur, "GameDB00", "GetMailList", CharacterID=b)
    shown = sets[0]
    need("GetMailList(receiver): 1 result set, 4 rows, newest first", (len(sets), [r[0] for r in shown]), (1, [m_both, m_item, m_money, m_plain]))
    need("GetMailList(receiver): 11 columns, column 11 = 1 in every row", ({len(r) for r in shown}, [r[10] for r in shown]), ({11}, [1, 1, 1, 1]))
    check_shape(shape_before, shape(cur), "self-test")
    need("GetMailList: shape = the old one, column 11 a tinyint", shape(cur)[10][2], "tinyint")
    need("GetMailList(receiver): (AttachmentType, AttachmentMoney) of plain, money, item, both", [(r[8], r[9]) for r in reversed(shown)], [(0, 0), (1, 500), (2, 0), (3, 700)])
    need("GetMailList(receiver) = the table reference", [tuple(r) for r in shown], table_rows(cur, b))
    need("GetMailList(sender): no mail", mail_list(a), [])

    # 2  reading a mail (state 2 -> 1) keeps it listed with column 11 = 1 (the defect: 0 made the client drop it)
    _, o = r25.call(cur, "GameDB00", "SetMailState", MailIDX=m_plain, MailState=1)
    need("SetMailState read: Result 0", o["Result"], 0)
    after = {r[0]: r for r in mail_list(b)}
    need("a read mail stays listed: (state, column 11, ids)", (after[m_plain][7], after[m_plain][10], sorted(after)), (1, 1, sorted([m_both, m_item, m_money, m_plain])))

    # 3  money claim hides the money-only mail; the both-mail stays (item left) with AttachmentType 2, money 0
    for mail in (m_money, m_both):
        _, o = r25.call(cur, "GameDB00", "MoveAttachMoney2CharacterMoney", CharacterID=b, MailIDX=mail)
        need(f"MoveAttachMoney2CharacterMoney mail {mail}: Result 0", o["Result"], 0)
    after = {r[0]: r for r in mail_list(b)}
    need("money claimed: (ids, both-mail (type, money), item-mail (type, column 11))",
         (sorted(after), (after[m_both][8], after[m_both][9]), (after[m_item][8], after[m_item][10])), (sorted([m_both, m_item, m_plain]), (2, 0), (2, 1)))
    # the item claim goes through the real procedure when it can; otherwise the flag is set directly (the claim procedure is not part of this change)
    for mail, cell in ((m_item, 20), (m_both, 21)):
        try:
            _, o = r25.call(cur, "GameDB00", "MoveAttachItem2CarInventory", CharacterID=b, MailIDX=mail, CarInventoryIDX=garage_b, InventoryCellNo=cell)
            ok = o["Result"] == 0 and val("SELECT ItemClaimed FROM dbo.RC627_Mail WHERE MailIDX = ?", mail) == 1
        except Exception:
            ok = False
        if not ok:
            cur.execute("UPDATE dbo.RC627_Mail SET ItemClaimed = 1 WHERE MailIDX = ?", mail)
        result[f"item claim of mail {mail}"] = "MoveAttachItem2CarInventory" if ok else "direct ItemClaimed=1 (the procedure refused)"
    need("everything claimed: only the plain mail is listed", sorted(r[0] for r in mail_list(b)), [m_plain])
    need("GetMailList(receiver) = the table reference after the claims", [tuple(r) for r in mail_list(b)], table_rows(cur, b))
    need("claimed mails are still in the table in state 1/2", val("SELECT COUNT(*) FROM dbo.RC627_Mail WHERE MailIDX IN (?, ?, ?) AND MailState IN (1, 2)", m_money, m_item, m_both), 3)

    # 4  deleting the read plain mail (state 0) removes it
    _, o = r25.call(cur, "GameDB00", "SetMailState", MailIDX=m_plain, MailState=0)
    need("SetMailState delete: (Result, list)", (o["Result"], mail_list(b)), (0, []))
    return result


if __name__ == "__main__":
    main()
