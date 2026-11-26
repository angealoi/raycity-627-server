"""Round 26 repair fix (2026-11-26; specs-20261125/round26-ui-paths.md section 4).  SQL: round26-repair-fix627.sql.

  GameDB00       procedure  RC627_RepairInventoryItem (behind RepairItem and RepairItemRP; CREATE OR ALTER): the charge is the client's cost of the worn part,
                 not the whole @Price.  RepairItem / RepairItemRP themselves are not touched (signatures unchanged).
  GameDefinition RC_QuestNPCJobList: NPC 1001, JobId 3 (repair) Param1 0 -> 20 (same as Korean NPC 5).  Other rate-0 repair NPCs are only listed.

    python install-round26-repair-fix627.py              # READ-ONLY (same as --dry-run): definitions, rows, rate-0 NPC list, parse-only syntax check,
                                                          #   and a sandbox test of the new body on TEMP tables in tempdb (nothing in GameDB00/GameDefinition is written)
    python install-round26-repair-fix627.py --apply      # refuses while server processes run; ONE transaction

Backup before --apply: verify-20261125/pre-install-round26-repair-<stamp>/ (old procedure text, npc-job-rows-before.csv, undo.sql).  --apply then runs a self-test
inside a SAVEPOINT that is rolled back (fake racer from AddCharacter, the real RepairItem / RepairItemRP) and commits only if it passes.
The procedure is read per call (no restart); the GameServer reads the NPC service list at start, so restart it for the NPC 1001 rate to show.
"""
import argparse
import datetime
import importlib.util
import random
import re
import uuid
from pathlib import Path

RUN = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("r25", RUN / "install-round25-fix627.py")
r25 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(r25)

SQL = RUN / "round26-repair-fix627.sql"
PROC = "RC627_RepairInventoryItem"
RATE = 20


def split_file():
    text = SQL.read_text(encoding="utf-8").replace("\r\n", "\n")
    cut = re.search(r"^-- @@DATA\b", text, flags=re.M)
    if cut is None:
        raise SystemExit("round26-repair-fix627.sql has no '-- @@DATA' marker")
    out = []
    for chunk in (text[:cut.start()], text[cut.start():]):
        part = []
        for raw in re.split(r"^GO\s*$", chunk, flags=re.M):
            body = "\n".join(l for l in raw.strip().split("\n") if not l.startswith("--")).strip()
            if body:
                part.append((raw.strip(), bool(re.fullmatch(r"USE \[\w+\]", body))))
        out.append(part)
    return out[0], out[1]


def client_cost(delta100, rate, buy, init100, kind124=False, lvl=0):
    """CL 0x009386EE."""
    if kind124:
        return (delta100 * rate * lvl) >> 1
    return delta100 * rate * buy // init100 // 100


def server_price(rate, buy, init, kind124=False, lvl=0):
    """GS 0x0057C910."""
    return rate * init * lvl // 200 if kind124 else rate * buy // 100


# ---- repair environments (shared scenarios) -------------------------------------------------------------------------------------------------------
class Sandbox:
    """The new procedure body on temp tables (names swapped); the live tables are only read."""

    def __init__(self, cur, code):
        self.cur = cur
        body = next(t for t, _ in code if "CREATE OR ALTER PROCEDURE" in t)
        body = body.replace("dbo.RC_CharacterInfo", "#RC_CharacterInfo").replace("dbo.RC_GetInventoryItem", "#RC_GetInventoryItem")
        body = body.replace("CREATE OR ALTER PROCEDURE dbo.RC627_RepairInventoryItem", "CREATE PROCEDURE #core")
        cur.execute("CREATE TABLE #RC_CharacterInfo (CharacterID bigint, CharacterMoney int, CurrentRP int, AccumulatedRP int)")
        cur.execute("CREATE TABLE #RC_GetInventoryItem (InventoryItemIDX bigint IDENTITY(1,1), CharacterID bigint, ItemIDX bigint, ItemID int, CurEndurance int, MaxEndurance int, ExpireDate datetime)")
        cur.execute(body)
        self.char = 1
        cur.execute("INSERT #RC_CharacterInfo VALUES (?, 0, 0, 777)", self.char)

    def set_money(self, money, rp):
        self.cur.execute("UPDATE #RC_CharacterInfo SET CharacterMoney = ?, CurrentRP = ? WHERE CharacterID = ?", money, rp, self.char)

    def add_item(self, itemidx, itemid, cur_e, max_e):
        self.cur.execute("INSERT #RC_GetInventoryItem (CharacterID, ItemIDX, ItemID, CurEndurance, MaxEndurance, ExpireDate) VALUES (?, ?, ?, ?, ?, '20790606')",
                         self.char, itemidx, itemid, cur_e, max_e)

    def repair(self, itemidx, itemid, price, init, rp):
        row = self.cur.execute("SET NOCOUNT ON; DECLARE @m int, @a int, @r int; EXEC #core ?, ?, ?, ?, 0, 0, 100, ?, ?, @m OUTPUT, @a OUTPUT, @r OUTPUT; SELECT @m, @a, @r",
                               self.char, itemidx, itemid, price, init, 1 if rp else 0).fetchone()
        return tuple(row)

    def money(self):
        return tuple(self.cur.execute("SELECT CharacterMoney, CurrentRP FROM #RC_CharacterInfo WHERE CharacterID = ?", self.char).fetchone())

    def endurance(self, itemidx):
        return tuple(self.cur.execute("SELECT CurEndurance, MaxEndurance FROM #RC_GetInventoryItem WHERE CharacterID = ? AND ItemIDX = ?", self.char, itemidx).fetchone())


class Live:
    """The real RepairItem / RepairItemRP on a fake racer (inside the savepoint)."""

    def __init__(self, cur):
        self.cur = cur
        cur.execute("USE [GameDB00]")
        acct = cur.execute("SELECT TOP 1 AccountID FROM GlobalAccount.dbo.RC_Account ORDER BY AccountID").fetchval()
        if acct is None:
            raise RuntimeError("self-test: GlobalAccount.dbo.RC_Account has no row to hang the fake racer on")
        tag = uuid.uuid4().hex[:8]
        _, o = r25.call(cur, "GlobalAccount", "AddCharacter", AccountID=acct, CharacterName="R26" + tag, CarName="R26c" + tag, CarId=803, InventorySize=30,
                        CarInventorySize=3, CarFuelQuantity=100.0)
        self.char = o["CharacterID"]
        self.garage = cur.execute("SELECT GarageIDX FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", self.char).fetchval()
        if not (self.char > 0 and self.garage):
            raise RuntimeError("self-test: AddCharacter made no racer")
        self.cell = 100

    def set_money(self, money, rp):
        self.cur.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney = ?, CurrentRP = ? WHERE CharacterID = ?", money, rp, self.char)

    def add_item(self, itemidx, itemid, cur_e, max_e):
        self.cell += 1       # the row is found by its own ItemIDX afterwards, never by SCOPE_IDENTITY across statements
        self.cur.execute("INSERT dbo.RC_GetInventoryItem (CharacterID, CarInventoryIDX, InventoryCellNo, ItemIDX, ItemID, CurEndurance, MaxEndurance, ItemOption1, ItemOption2, ItemOption3, Bonding, ExpireDate, Duration) "
                         "VALUES (?, ?, ?, ?, ?, ?, ?, 0, 0, 0, 0, '20790606', NULL)", self.char, self.garage, self.cell % 250, itemidx, itemid, cur_e, max_e)

    def repair(self, itemidx, itemid, price, init, rp):
        if rp:
            sql = "SET NOCOUNT ON; DECLARE @m int, @a int, @r int; EXEC dbo.RepairItemRP ?, ?, ?, ?, 0, 0, 100, ?, @m OUTPUT, @a OUTPUT, @r OUTPUT; SELECT @m, @a, @r"
        else:
            sql = "SET NOCOUNT ON; DECLARE @m int; EXEC dbo.RepairItem ?, ?, ?, ?, 0, 0, 100, ?, @m OUTPUT; SELECT @m, CONVERT(int, NULL), CONVERT(int, NULL)"
        return tuple(self.cur.execute(sql, self.char, itemidx, itemid, price, init).fetchone())

    def money(self):
        return tuple(self.cur.execute("SELECT CharacterMoney, CurrentRP FROM dbo.RC_CharacterInfo WHERE CharacterID = ?", self.char).fetchone())

    def endurance(self, itemidx):
        return tuple(self.cur.execute("SELECT CurEndurance, MaxEndurance FROM dbo.RC_GetInventoryItem WHERE CharacterID = ? AND ItemIDX = ?", self.char, itemidx).fetchone())


def scenarios(cur, env):
    result = {}

    def need(label, got, want):
        result[label] = got
        if got != want:
            raise RuntimeError(f"self-test {label}: {got!r} != {want!r}")

    d = [tuple(r) for r in cur.execute("SELECT id, type, BuyPrice, EnduranceMax, ReqCarLevel FROM GameDefinition.dbo.RC_GetItemList "
                                       "WHERE IsRepairable <> 0 AND EnduranceMax >= 200 AND BuyPrice > 0 AND type BETWEEN 101 AND 125").fetchall()]
    byid = {r[0]: r for r in d}
    norm = byid.get(8602) or next(r for r in d if r[1] != 124)
    k124 = next((r for r in d if r[1] == 124 and r[4] >= 2), None)
    env.set_money(1_000_000, 500_000)
    counter = [9_000_000]

    def case(item, cur_e, max_e, rp=False):
        counter[0] += 1
        ib = counter[0]
        itemid, kind, buy, init, lvl = item
        is124 = kind == 124
        price = server_price(RATE, buy, init, is124, lvl)
        env.add_item(ib, itemid, cur_e, max_e)
        before = env.money()
        out = env.repair(ib, itemid, price, init, rp)
        after = env.money()
        want = client_cost(max_e // 100 - cur_e // 100, RATE, buy, init // 100, is124, lvl)
        paid = (before[1] - after[1]) if rp else (before[0] - after[0])
        return ib, out, before, after, paid, want, price

    # 1  the worked example of the spec
    if 8602 in byid:
        i, out, b, a, paid, want, price = case(byid[8602], 300, 1000)
        need("example 8602 cur300/max1000 rate20: price 38060, charge 26642 = client cost, item full, RetMoney = money - 26642, RP untouched",
             (price, paid, want, env.endurance(i), out[0], a[1] == b[1]), (38060, 26642, 26642, (1000, 1000), b[0] - 26642, True))
    # 2  partial repairs of a normal item
    for permille in (0, 100, 500, 950, 999):
        cur_e = permille * norm[3] // 1000
        i, out, b, a, paid, want, price = case(norm, cur_e, norm[3])
        need(f"item {norm[0]} cur {cur_e}/{norm[3]}: charge = client cost, item full, RetMoney = money after",
             (paid, env.endurance(i), out[0] == a[0]), (want, (norm[3], norm[3]), True))
    # 3  already full: refused as before (OUT -1), nothing charged, nothing changed
    i, out, b, a, paid, want, price = case(norm, norm[3], norm[3])
    need("full item: RetMoney -1, no charge, item unchanged", (out[0], paid, env.endurance(i)), (-1, 0, (norm[3], norm[3])))
    # 4  type 124 (client branch (delta*rate*level)>>1)
    if k124:
        for cur_e in (0, k124[3] // 3):
            i, out, b, a, paid, want, price = case(k124, cur_e, k124[3])
            need(f"type 124 item {k124[0]} cur {cur_e}/{k124[3]}: charge = client cost", (paid, env.endurance(i)), (want, (k124[3], k124[3])))
    # 5  rounding against the client formula over a sample (the server price is cut to a whole number first: at most 1 off)
    rnd = random.Random(26)
    worst = 0
    for item in rnd.sample(d, min(60, len(d))):
        env.set_money(1_000_000_000, 500_000)
        i, out, b, a, paid, want, price = case(item, rnd.randrange(0, item[3]), item[3])
        worst = max(worst, abs(paid - want))
    need("sample of 60 items: |charge - client cost| <= 1", worst <= 1, True)
    # 6  repair all = one call per item: the sum of the charges = the sum of the client costs; the last RetMoney is the end money
    start = env.money()[0]
    want_sum, last = 0, None
    for permille in (100, 400, 800):
        i, out, b, a, paid, want, price = case(norm, permille * norm[3] // 1000, norm[3])
        want_sum += want
        last = out[0]
    need("repair all (3 items): sum of charges = sum of client costs, last RetMoney = end money", (start - env.money()[0], last), (want_sum, env.money()[0]))
    # 7  not enough Rain: one short -> refused, money and item unchanged; exactly the charge -> paid down to 0
    full_cost = client_cost(norm[3] // 100, RATE, norm[2], norm[3] // 100)
    price = server_price(RATE, norm[2], norm[3])
    counter[0] += 1
    ib = counter[0]
    env.add_item(ib, norm[0], 0, norm[3])
    env.set_money(full_cost - 1, 500_000)
    out = env.repair(ib, norm[0], price, norm[3], False)
    need("one Rain short: RetMoney -1, money and item unchanged", (out[0], env.money(), env.endurance(ib)), (-1, (full_cost - 1, 500_000), (0, norm[3])))
    env.set_money(full_cost, 500_000)
    out = env.repair(ib, norm[0], price, norm[3], False)
    need("exactly the charge in Rain: paid, money 0, item full", (out[0], env.money(), env.endurance(ib)), (0, (0, 500_000), (norm[3], norm[3])))
    # 8  RP payment: the same charge from RP, Rain untouched; one RP short refused
    env.set_money(1_000, 10_000_000)
    i, out, b, a, paid, want, price = case(norm, 0, norm[3], rp=True)
    need("RP payment: charge from RP = client cost, Rain unchanged, RetMoney = Rain, RetRP = RP after, RetAccumulatedRP unchanged",
         (paid, a[0] == b[0], out[0], out[2], out[1]), (want, True, a[0], a[1], out[1]))
    counter[0] += 1
    ib = counter[0]
    env.add_item(ib, norm[0], 0, norm[3])
    env.set_money(1_000, full_cost - 1)
    out = env.repair(ib, norm[0], price, norm[3], True)
    need("one RP short: refused (RetRP -1), money and item unchanged", (out[2], env.money(), env.endurance(ib)), (-1, (1_000, full_cost - 1), (0, norm[3])))
    return result


def npc_rows(cur):
    return [tuple(r) for r in cur.execute("SELECT QuestNpcId, JobId, Param1, Param2, Id FROM GameDefinition.dbo.RC_QuestNPCJobList WHERE JobId = 3 ORDER BY Param1, QuestNpcId").fetchall()]


COUNTS = "SELECT (SELECT COUNT(*) FROM GameDB00.dbo.RC_CharacterInfo), (SELECT COUNT(*) FROM GameDB00.dbo.RC_GetInventoryItem), (SELECT COUNT(*) FROM GameDB00.dbo.RC_CarInfo)"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--dry-run", action="store_true", help="the default; accepted for clarity")
    parser.add_argument("--instance", default=r25.INSTANCE)
    parser.add_argument("--backup-root", default=str(r25.BACKUP_ROOT))
    args = parser.parse_args()
    if args.apply and args.dry_run:
        raise SystemExit("--apply and --dry-run exclude each other")
    code, data = split_file()
    running = r25.servers_running()
    if args.apply and running and args.instance == r25.INSTANCE:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (a dry run writes nothing to GameDB00 / GameDefinition):", running)
    conn = r25.connect(args.instance, autocommit=not args.apply)
    cur = conn.cursor()
    print(f"{args.instance}  mode: {'APPLY' if args.apply else 'dry run, SELECT only'}")
    try:
        cur.execute("USE [GameDB00]")
        old = {n: r25.old_definition(cur, "GameDB00", n) for n in (PROC, "RepairItem", "RepairItemRP")}
        print("== procedures:", ", ".join(f"{n}={'yes' if t else 'MISSING'}" for n, t in old.items()))
        if not all(old.values()):
            raise SystemExit("RepairItem / RepairItemRP / RC627_RepairInventoryItem missing: install item-repair627.sql first")
        print("   RC627_RepairInventoryItem already charges by wear:", "yes" if "@Charge" in old[PROC] else "no (old body: the whole @Price)")
        rows = npc_rows(cur)
        print("== RC_QuestNPCJobList JobId 3 (repair): QuestNpcId, JobId, Param1(rate), Param2(payType), Id")
        for r in rows:
            print("  ", r)
        zero = [r[0] for r in rows if r[2] == 0]
        print("   rate 0:", zero, "| this install changes only 1001; left as they are:", [n for n in zero if n != 1001])
        r25.parse_check(cur, code + data)
        print("== syntax check (SET PARSEONLY ON) of every batch in round26-repair-fix627.sql: passed")
        if not args.apply:
            env = Sandbox(cur, code)
            print("== sandbox test of the new body (temp tables in tempdb only):")
            for k, v in scenarios(cur, env).items():
                print("   ok:", k)
            print("dry run: nothing written to GameDB00 / GameDefinition.  Install (servers stopped) with:  python install-round26-repair-fix627.py --apply")
            return
        stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
        target = Path(args.backup_root) / f"pre-install-round26-repair-{stamp}"
        target.mkdir(parents=True, exist_ok=False)
        (target / f"GameDB00.{PROC}.sql").write_text(old[PROC], encoding="utf-8")
        before_rows = [r for r in rows if r[0] == 1001]
        r25.write_csv(target / "npc-job-rows-before.csv", ["QuestNpcId", "JobId", "Param1", "Param2", "Id"], before_rows)
        undo = ["-- Undo of install-round26-repair-fix627.py --apply (servers stopped).  Batches are separated by GO.", "USE [GameDB00]", "GO",
                re.sub(r"^\s*CREATE\s+PROCEDURE", "ALTER PROCEDURE", old[PROC].replace("\r\n", "\n"), count=1), "GO", "USE [GameDefinition]", "GO"]
        for r in before_rows:
            undo.append(f"UPDATE dbo.RC_QuestNPCJobList SET Param1 = {r[2]} WHERE QuestNpcId = {r[0]} AND JobId = {r[1]};")
        undo.append("GO")
        (target / "undo.sql").write_text("\n".join(undo) + "\n", encoding="utf-8")
        print("backup:", target)
        for text, _ in code + data:
            cur.execute(text)
        cur.execute("USE [GameDB00]")
        snap1 = tuple(cur.execute(COUNTS).fetchone())
        got = [r[2] for r in npc_rows(cur) if r[0] == 1001]
        if got != [RATE]:
            raise RuntimeError(f"NPC 1001 rate after the update: {got}")
        cur.execute("SAVE TRANSACTION round26_selftest")
        for k in scenarios(cur, Live(cur)):
            print("   ok:", k)
        cur.execute("ROLLBACK TRANSACTION round26_selftest")
        cur.execute("USE [GameDB00]")
        snap2 = tuple(cur.execute(COUNTS).fetchone())
        if snap1 != snap2:
            raise RuntimeError(f"self-test left rows behind: {snap2} != {snap1}")
        for text, _ in data:
            cur.execute(text)
        if [r[2] for r in npc_rows(cur) if r[0] == 1001] != [RATE]:
            raise RuntimeError("second pass of the data batch changed NPC 1001")
        conn.commit()
        print("committed.  Restart the GameServer for the NPC 1001 rate.  Undo:", target / "undo.sql")
    except BaseException:
        if args.apply:
            conn.rollback()
        raise


if __name__ == "__main__":
    main()
