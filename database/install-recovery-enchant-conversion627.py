"""Install SetEnchantItem, SetRecoveryItem, AddRecoveryFailLog and SetItemConversion and test them with the argument
order the 580 server sends (@IsSuccess is 0 for success and 1 for failure).

Run this only while the game servers are stopped. The installer opens one transaction, runs verify() as the server's
SQL login and rolls every fixture back.

    python install-recovery-enchant-conversion627.py            install for real
    python install-recovery-enchant-conversion627.py --dry-run  run everything, then roll the installation back too
"""

from contextlib import closing
from importlib import import_module
import json
from pathlib import Path
import sys

installer = import_module("install-recovered-procedures")
RUN = installer.RUN
SQL_FILE = "enchant-conversion627.sql"
DEFS = RUN / "verify-20261124" / "pre-install-defs"
DRY_RUN = "--dry-run" in sys.argv
BATCHES = RUN / "kr-db-recovery-batches"
PROCEDURES = ("SetEnchantItem", "SetRecoveryItem", "AddRecoveryFailLog", "SetItemConversion", "RC627_GrantInventoryReward")
TABLES = ("RC_GetInventoryItem", "RC_CharacterInfo", "RC_CarInfo", "RC_CarInventoryList")

ACCOUNT = 2000000001             # an account that does not exist: the fixture racers belong to it
GARAGE_BASE = 2100000000
SCROLL, EQUIP, STACKED, RECOVERY = 11813, 6799, 3610, 14255     # scroll (type 11), equipment (104), stack of 5 (101), recovery (24)
STEEL, SHARDS, POWDER, DRILL = 11816, 12903, 14625, 18329       # reward items (stack 10) and the Diamond Drill
EXPIRE = "2079-06-06"
TESTUSER_RACERS = (12579, 12585)
PRE = {}


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def call(cursor, procedure, args, outputs=()):
    """EXEC @rc = procedure args, outputs; returns (return code, *output values). Outputs are (type, initial value)."""
    declare = "".join(f"DECLARE @o{i} {kind}={initial};" for i, (kind, initial) in enumerate(outputs))
    marks = ",".join(["?"] * len(args) + [f"@o{i} OUTPUT" for i in range(len(outputs))])
    select = ",".join(["@rc"] + [f"@o{i}" for i in range(len(outputs))])
    row = cursor.execute(f"SET NOCOUNT ON; DECLARE @rc int; {declare} EXEC @rc={procedure} {marks}; SELECT {select};",
                         *args).fetchone()
    return tuple(row)


def result_sets(cursor, sql, *args):
    cursor.execute(sql, *args)
    found = []
    while True:
        if cursor.description is not None:
            found.append([tuple(row) for row in cursor.fetchall()])
        if not cursor.nextset():
            return found


class Fixture:
    """Racers, inventories and item rows that only exist inside the installer's transaction."""

    def __init__(self, cursor):
        self.cursor = cursor
        self.next_garage = GARAGE_BASE + 100

    def racer(self, name):
        self.next_garage += 1
        self.cursor.execute("""
            INSERT dbo.RC_CharacterInfo (AccountID,PCBangID,CharacterName,ResidentialDistrict,SelfIntroduce,PersonalHomeURL,
                CharacterMoney,CharacterType,InventorySize,CharacterLevel,CharacterExp,CharacterMileage,MaxSP,MaxCombo,
                CurrentRP,AccumulatedRP,StartPos_TownCode,StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z,GarageIDX)
            VALUES (?,N'',?,N'',N'',N'',0,1,30,1,0,0,50,0,0,0,0,0,0,0,0,?)""", ACCOUNT, name, self.next_garage)
        who = self.cursor.execute("SELECT CONVERT(int,CharacterID) FROM dbo.RC_CharacterInfo WHERE CharacterName=?",
                                  name).fetchval()
        return who, self.next_garage

    def put(self, who, inventory, cell, item, options=(0, 0, 0), endurance=(0, 0)):
        """One inventory row (ItemIDX = InventoryItemIDX, as the recovered grants store it); returns its id."""
        return int(self.cursor.execute("""
            SET NOCOUNT ON;
            INSERT dbo.RC_GetInventoryItem (CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,
                CurEndurance,ExpireDate,ItemOption1,ItemOption2,ItemOption3,Bonding)
            VALUES (?,?,?,0,?,?,?,'20790606',?,?,?,0);
            DECLARE @i bigint=SCOPE_IDENTITY();
            UPDATE dbo.RC_GetInventoryItem SET ItemIDX=@i WHERE InventoryItemIDX=@i;
            SELECT @i;""", who, inventory, cell, item, endurance[0], endurance[1], *options).fetchval())

    def row(self, ident):
        found = self.cursor.execute("""SELECT CharacterID,CarInventoryIDX,InventoryCellNo,ItemIDX,ItemID,MaxEndurance,
            CurEndurance,ItemOption1,ItemOption2,ItemOption3,CONVERT(varchar(10),ExpireDate,23),Bonding
            FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?""", ident).fetchone()
        return None if found is None else tuple(found)

    def cell_rows(self, who, inventory):
        """{cell: [item ids]} of what a client would see in that inventory (GetInventoryItem filters the same way)."""
        cells = {}
        for cell, item in self.cursor.execute("""SELECT InventoryCellNo,ItemID FROM dbo.RC_GetInventoryItem
                WHERE CharacterID=? AND CarInventoryIDX=? ORDER BY InventoryCellNo,InventoryItemIDX""", who, inventory):
            cells.setdefault(cell, []).append(item)
        return cells

    def snapshot(self, *racers):
        marks = ",".join("?" * len(racers))
        return tuple(self.cursor.execute(f"""SELECT COUNT(*),CHECKSUM_AGG(BINARY_CHECKSUM(*))
            FROM dbo.RC_GetInventoryItem WHERE CharacterID IN ({marks})""", *racers).fetchone())

    def fill(self, who, inventory, skip, item=EQUIP):
        for cell in range(30):
            if cell not in skip:
                self.put(who, inventory, cell, item)


def enchant(cursor, who, scroll, scroll_item, target, target_item, seq, original, new, reward, amount, inventory, cell, outcome):
    """SetEnchantItem in the 580 argument order. outcome 0 = enchant succeeded, 1 = it failed."""
    return call(cursor, "dbo.SetEnchantItem",
                [who, scroll, scroll_item, target, target_item, 0, seq, original, new, reward, amount, inventory, cell, outcome],
                [("tinyint", 9), ("bigint", -1)])


def recover(cursor, who, source, source_item, target, target_idx, cell, kind=1):
    return call(cursor, "dbo.SetRecoveryItem",
                [who, source, source_idx(cursor, source), source_item, target, target_idx, cell, kind], [("tinyint", 9)])


def source_idx(cursor, ident):
    return cursor.execute("SELECT ItemIDX FROM dbo.RC_GetInventoryItem WHERE InventoryItemIDX=?", ident).fetchval() or 0


def verify_enchant(cursor, seen):
    fx = Fixture(cursor)
    x, garage = fx.racer("__enc_x")
    y, other_garage = fx.racer("__enc_y")
    flat = lambda cells: sorted(item for items in cells.values() for item in items)

    # 1. success (@IsSuccess 0): the scroll is consumed, the option changes, nothing is parked, no reward is granted
    scroll, target = fx.put(x, garage, 0, SCROLL), fx.put(x, garage, 5, EQUIP, (269, 0, 0))
    bystander = fx.put(x, garage, 9, EQUIP, (5, 6, 7))
    other_scroll, other_target = fx.put(y, other_garage, 0, SCROLL), fx.put(y, other_garage, 5, EQUIP, (269, 0, 0))
    others = fx.snapshot(y)
    need(enchant(cursor, x, scroll, SCROLL, target, EQUIP, 1, 269, 270, STEEL, 10, garage, 5, 0) == (0, 0, target),
         "SetEnchantItem did not return 0 with the target as @ItemEnchantLogIDX")
    need(fx.row(scroll) is None, "The scroll was not consumed")
    row = fx.row(target)
    need(row[1:3] == (garage, 5) and row[7:10] == (270, 0, 0), f"The option was not applied in place: {row}")
    need(fx.row(bystander)[7:10] == (5, 6, 7) and fx.cell_rows(x, garage) == {5: [EQUIP], 9: [EQUIP]},
         "A success changed other rows or granted a reward")
    need(fx.snapshot(y) == others, "A success changed another racer")
    seen["success_applies_option_consumes_scroll"] = True

    # option columns 2 and 3
    for seq, original, new in ((2, 0, 71), (3, 0, 72)):
        scroll = fx.put(x, garage, 1, SCROLL)
        need(enchant(cursor, x, scroll, SCROLL, target, EQUIP, seq, original, new, 0, 0, garage, 5, 0)[1] == 0,
             f"Option column {seq} was refused")
    need(fx.row(target)[7:10] == (270, 71, 72), "Option columns 2 and 3 were not written")

    # 2. failure (@IsSuccess 1): scroll consumed, target parked with every column kept, reward in the target's old cell
    scroll = fx.put(x, garage, 1, SCROLL)
    kept = fx.row(target)
    need(enchant(cursor, x, scroll, SCROLL, target, EQUIP, 1, 270, 271, STEEL, 10, garage, 5, 1) == (0, 0, target),
         "A failed enchant did not return @Result 0")
    parked = fx.row(target)
    need(parked == (kept[0], 0) + kept[2:], f"The target was not parked unchanged: {kept} -> {parked}")
    need(fx.row(scroll) is None, "The scroll was not consumed on failure")
    need(fx.cell_rows(x, garage) == {5: [STEEL] * 10, 9: [EQUIP]}, f"The reward is not 10 steel in the old cell: {fx.cell_rows(x, garage)}")
    reward = cursor.execute("""SELECT COUNT(*),SUM(CASE WHEN ItemIDX=InventoryItemIDX THEN 1 ELSE 0 END),
        SUM(CASE WHEN CONVERT(varchar(10),ExpireDate,23)=? AND ItemOption1=0 AND ItemOption2=0 AND ItemOption3=0
                  AND MaxEndurance=0 AND CurEndurance=0 AND Bonding=0 THEN 1 ELSE 0 END)
        FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=? AND ItemID=?""", EXPIRE, x, garage, STEEL).fetchone()
    need(tuple(reward) == (10, 10, 10), f"The reward rows do not follow the BuyItem row rules: {tuple(reward)}")
    seen["failure_parks_target_and_rewards_old_cell"] = True

    # 3. the parked row is invisible to the inventory procedures the client uses, but its identity is still readable
    listing = result_sets(cursor, """SET NOCOUNT ON; DECLARE @t tinyint,@m tinyint,@c tinyint,@r tinyint;
        EXEC dbo.GetInventoryItem ?,?,@t OUTPUT,@m OUTPUT,@c OUTPUT,@r OUTPUT""", x, garage)[0]
    need(target not in [r[0] for r in listing] and len(listing) == 11, "GetInventoryItem shows the parked row")
    need(cursor.execute("SELECT COUNT(*) FROM dbo.RC_GetInventoryItem WHERE CharacterID=? AND CarInventoryIDX=0", x).fetchval() == 1,
         "More than the one target is parked")
    seen["parked_row_invisible_to_GetInventoryItem"] = True

    # 4. a reward larger than one stack goes to the old cell first, then the lowest empty cells
    scroll, big = fx.put(x, garage, 1, SCROLL), fx.put(x, garage, 20, EQUIP, (269, 0, 0))
    need(enchant(cursor, x, scroll, SCROLL, big, EQUIP, 1, 269, 270, STEEL, 25, garage, 20, 1)[1] == 0, "A large reward failed")
    cells = fx.cell_rows(x, garage)
    need(cells.get(20) == [STEEL] * 10 and cells.get(0) == [STEEL] * 10 and cells.get(1) == [STEEL] * 5
         and flat(cells).count(STEEL) == 10 + 25, f"The 25 steel were not spread 10/10/5: {cells}")
    seen["reward_spreads_over_cells"] = True

    # 5. no room: every cell is taken but the scroll's and the target's, so only those two cells can take the reward.
    #    25 steel: 10 into the target's old cell (preferred), 10 into the lowest other free cell, 5 are dropped; @Result stays 0
    full, full_garage = fx.racer("__enc_full")
    scroll_full, target_full = fx.put(full, full_garage, 0, SCROLL), fx.put(full, full_garage, 7, EQUIP, (269, 0, 0))
    fx.fill(full, full_garage, {0, 7})
    need(len(fx.cell_rows(full, full_garage)) == 30, "The full garage fixture is not full")
    need(enchant(cursor, full, scroll_full, SCROLL, target_full, EQUIP, 1, 269, 270, STEEL, 25, full_garage, 7, 1) == (0, 0, target_full),
         "A reward that does not fit made the call fail")
    cells = fx.cell_rows(full, full_garage)
    need(cells.get(7) == [STEEL] * 10 and cells.get(0) == [STEEL] * 10 and flat(cells).count(STEEL) == 20,
         f"The reward should fill the two free cells and drop the rest: {cells.get(7)} {cells.get(0)}")
    seen["reward_that_does_not_fit_is_dropped_with_result_0"] = True

    # 6. refusals leave every row alone: wrong racer, item ids, option, option column, outcome flag, repeated scroll
    scroll, target = fx.put(x, garage, 2, SCROLL), fx.put(x, garage, 3, EQUIP, (269, 0, 0))
    parked_target = fx.put(x, 0, 4, EQUIP, (269, 0, 0))
    snapshot = fx.snapshot(x, y)
    # (racer, scroll, scroll item, target, target item, option column, current option, new option, outcome)
    for label, args in (
        ("another racer", (y, scroll, SCROLL, target, EQUIP, 1, 269, 270, 0)),
        ("wrong scroll item id", (x, scroll, SCROLL + 1, target, EQUIP, 1, 269, 270, 0)),
        ("wrong target item id", (x, scroll, SCROLL, target, EQUIP + 1, 1, 269, 270, 0)),
        ("wrong current option", (x, scroll, SCROLL, target, EQUIP, 1, 268, 270, 0)),
        ("option column 0", (x, scroll, SCROLL, target, EQUIP, 0, 269, 270, 0)),
        ("option column 4", (x, scroll, SCROLL, target, EQUIP, 4, 269, 270, 0)),
        ("outcome flag 2", (x, scroll, SCROLL, target, EQUIP, 1, 269, 270, 2)),
        ("scroll is the target", (x, target, EQUIP, target, EQUIP, 1, 269, 270, 0)),
        ("missing scroll", (x, 2147000000, SCROLL, target, EQUIP, 1, 269, 270, 0)),
        ("missing target", (x, scroll, SCROLL, 2147000000, EQUIP, 1, 269, 270, 0)),
        ("scroll of another racer", (x, other_scroll, SCROLL, target, EQUIP, 1, 269, 270, 0)),
        ("target of another racer", (x, scroll, SCROLL, other_target, EQUIP, 1, 269, 270, 0)),
        ("target already parked", (x, scroll, SCROLL, parked_target, EQUIP, 1, 269, 270, 0)),
        ("NULL racer", (None, scroll, SCROLL, target, EQUIP, 1, 269, 270, 0)),
    ):
        who, scroll_id, scroll_item, target_id, target_item, seq, original, new, outcome = args
        answer = enchant(cursor, who, scroll_id, scroll_item, target_id, target_item, seq, original, new, STEEL, 10, garage, 3, outcome)
        need(answer == (0, 1, 0), f"SetEnchantItem did not refuse {label}: {answer}")
    need(fx.snapshot(x, y) == snapshot, "A refused SetEnchantItem changed rows")
    need(enchant(cursor, x, scroll, SCROLL, target, EQUIP, 1, 269, 270, 0, 0, garage, 3, 0)[1] == 0, "The valid call after the refusals failed")
    need(enchant(cursor, x, scroll, SCROLL, target, EQUIP, 1, 270, 271, 0, 0, garage, 3, 0)[1] == 1,
         "A scroll that was already consumed was accepted again")
    seen["refusals_leave_rows_unchanged"] = True

    # 7. invalid or unknown reward: the enchant itself still completes with @Result 0 and nothing is granted
    for label, reward_args in (("no reward item", (0, 0, garage)), ("unknown item", (999999999, 5, garage)),
                               ("inventory 0", (STEEL, 5, 0)), ("unknown inventory", (STEEL, 5, 2147000000)),
                               ("another racer's inventory", (STEEL, 5, other_garage)),
                               ("amount 0", (STEEL, 0, garage))):
        scroll, target = fx.put(x, garage, 2, SCROLL), fx.put(x, garage, 3, EQUIP, (269, 0, 0))
        before = flat(fx.cell_rows(x, garage))
        answer = enchant(cursor, x, scroll, SCROLL, target, EQUIP, 1, 269, 270, reward_args[0], reward_args[1], reward_args[2], 3, 1)
        need(answer == (0, 0, target) and fx.row(target)[1] == 0, f"A failed enchant with {label} did not park the target: {answer}")
        need(flat(fx.cell_rows(x, garage)).count(STEEL) == before.count(STEEL), f"A reward appeared for {label}")
        cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE InventoryItemIDX IN (?,?)", scroll, target)
    seen["unusable_reward_is_skipped_with_result_0"] = True
    return fx, x, y, garage, other_garage


def verify_recovery(cursor, fx, x, y, garage, other_garage, seen):
    cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID IN (?,?)", x, y)
    flat = lambda cells: sorted(item for items in cells.values() for item in items)

    def fail_enchant(item=EQUIP, cell=3, options=(269, 0, 0), reward=STEEL, amount=10):
        scroll, target = fx.put(x, garage, 4, SCROLL), fx.put(x, garage, cell, item, options)
        need(enchant(cursor, x, scroll, SCROLL, target, item, 1, options[0], 270, reward, amount, garage, cell, 1)[1] == 0,
             "The fixture enchant failed")
        return target

    # 1. recovery: the recovery item is spent and the parked target returns, options as before the enchant
    target = fail_enchant()
    ticket = fx.put(x, garage, 9, RECOVERY)
    others = fx.snapshot(y)
    idx = fx.row(target)[3]
    need(recover(cursor, x, ticket, RECOVERY, target, idx, 12) == (0, 0), "SetRecoveryItem did not restore the target")
    row = fx.row(target)
    need(row[1:3] == (garage, 12) and row[7:10] == (269, 0, 0) and row[3] == idx, f"The target was not restored: {row}")
    need(fx.row(ticket) is None and fx.cell_rows(x, garage).get(3) == [STEEL] * 10, "The recovery item was not spent or a reward moved")
    need(fx.snapshot(y) == others, "A recovery changed another racer")
    need(recover(cursor, x, ticket, RECOVERY, target, idx, 13)[1] == 1, "A repeated recovery succeeded")
    seen["recovery_restores_target_and_spends_item"] = True

    # 2. the recovery item's own cell may be used (it is emptied first); a stackable target joins a stack that has room
    target = fail_enchant(EQUIP, 5)
    ticket = fx.put(x, garage, 14, RECOVERY)
    need(recover(cursor, x, ticket, RECOVERY, target, fx.row(target)[3], 14)[1] == 0 and fx.row(target)[1:3] == (garage, 14),
         "The recovery item's own cell was refused")
    target = fail_enchant(STACKED, 6, (0, 0, 0), 0, 0)
    ticket = fx.put(x, garage, 15, RECOVERY)
    for _ in range(3):
        fx.put(x, garage, 16, STACKED)
    need(recover(cursor, x, ticket, RECOVERY, target, fx.row(target)[3], 16)[1] == 0 and len(fx.cell_rows(x, garage)[16]) == 4,
         "A stackable target did not join a stack with room")
    seen["recovery_cell_rules"] = True

    # 3. refusals leave both rows as they were: occupied or full cell, cell outside, wrong ids, wrong type, other racer
    target = fail_enchant(EQUIP, 21)
    ticket = fx.put(x, garage, 9, RECOVERY)
    idx = fx.row(target)[3]
    visible = fx.put(x, garage, 20, EQUIP, (269, 0, 0))
    foreign_ticket = fx.put(y, other_garage, 9, RECOVERY)
    for _ in range(5):
        fx.put(x, garage, 18, STACKED)
    snapshot = fx.snapshot(x, y)
    cases = (
        ("occupied cell", (x, ticket, RECOVERY, target, idx, 20, 1)),
        ("different item in the cell", (x, ticket, RECOVERY, target, idx, 18, 1)),
        ("cell outside the inventory", (x, ticket, RECOVERY, target, idx, 30, 1)),
        ("recovery type 0", (x, ticket, RECOVERY, target, idx, 12, 0)),
        ("recovery type 2", (x, ticket, RECOVERY, target, idx, 12, 2)),
        ("wrong recovery item id", (x, ticket, RECOVERY + 1, target, idx, 12, 1)),
        ("wrong target ItemIDX", (x, ticket, RECOVERY, target, idx + 1, 12, 1)),
        ("unknown recovery item", (x, 2147000000, RECOVERY, target, idx, 12, 1)),
        ("unknown target", (x, ticket, RECOVERY, 2147000000, idx, 12, 1)),
        ("another racer", (y, ticket, RECOVERY, target, idx, 12, 1)),
        ("recovery item of another racer", (x, foreign_ticket, RECOVERY, target, idx, 12, 1)),
        ("a target that is not parked", (x, ticket, RECOVERY, visible, visible, 12, 1)),
        ("NULL racer", (None, ticket, RECOVERY, target, idx, 12, 1)),
    )
    for label, (who, source, source_item, tgt, tgt_idx, cell, kind) in cases:
        answer = call(cursor, "dbo.SetRecoveryItem",
                      [who, source, source_idx(cursor, source), source_item, tgt, tgt_idx, cell, kind], [("tinyint", 9)])
        need(answer == (0, 1), f"SetRecoveryItem did not refuse {label}: {answer}")
    need(fx.snapshot(x, y) == snapshot and fx.row(target)[1] == 0 and fx.row(ticket) is not None,
         "A refused SetRecoveryItem changed rows")
    seen["recovery_refusals_leave_rows_unchanged"] = True

    # 4. AddRecoveryFailLog: only a declined recovery (@IsRecovery 1) makes the parked row go; it never throws
    def log(who, item, idx_, option, kind, ident):
        return call(cursor, "dbo.AddRecoveryFailLog", [who, item, idx_, option, 0, 0, kind, ident])

    snapshot = fx.snapshot(x, y)
    need(log(x, EQUIP, idx, 269, 0, target) == (0,) and fx.snapshot(x, y) == snapshot, "@IsRecovery 0 changed something")
    for label, args in (("wrong racer", (y, EQUIP, idx, 269, 1, target)), ("wrong item id", (x, EQUIP + 1, idx, 269, 1, target)),
                        ("wrong ItemIDX", (x, EQUIP, idx + 1, 269, 1, target)), ("ItemIDX 0", (x, EQUIP, 0, 269, 1, target)),
                        ("log id 0", (x, EQUIP, idx, 269, 1, 0)), ("log id of another row", (x, EQUIP, idx, 269, 1, ticket)),
                        ("a visible row", (x, EQUIP, visible, 269, 1, visible)), ("all NULL", (None, None, None, None, 1, None))):
        need(log(*args) == (0,) and fx.snapshot(x, y) == snapshot, f"AddRecoveryFailLog changed rows for {label}")
    need(log(x, EQUIP, idx, 269, 1, target) == (0,) and fx.row(target) is None, "A declined recovery did not remove the parked row")
    need(fx.snapshot(x, y)[0] == snapshot[0] - 1, "A declined recovery removed more than the parked row")
    need(log(x, EQUIP, idx, 269, 1, target) == (0,), "A repeated declined recovery was not harmless")
    need(result_sets(cursor, "SET NOCOUNT ON; EXEC dbo.AddRecoveryFailLog ?,?,?,?,?,?,?,?", x, EQUIP, idx, 0, 0, 0, 0, target) == [],
         "AddRecoveryFailLog returned a result set")
    seen["decline_removes_only_the_parked_row"] = True
    seen["add_recovery_fail_log_never_throws"] = True


def convert(cursor, who, outcome, kind, option, ma, x, rew=(44, 55, 66), endurance=(3600, 3600), reward=(0, 0, 0, 0)):
    """SetItemConversion in the 580 argument order; ma and x are (inventory, item id, cell, InventoryItemIDX, ItemIDX, options)."""
    args = [who, outcome, kind, option, ma[0], ma[1], ma[2], ma[3], ma[4], *ma[5], endurance[0], endurance[1], *rew,
            x[0], x[1], x[3], x[4], *x[5], *reward]
    need(len(args) == 28, "SetItemConversion fixture does not have 28 inputs")
    return call(cursor, "dbo.SetItemConversion", args, [("tinyint", 9)])


def conv_rows(fx, who, inventory, ma_item=EQUIP, x_item=DRILL, ma_cell=2, x_cell=3, ma_options=(11, 22, 33), x_options=(0, 0, 0)):
    ma_id = fx.put(who, inventory, ma_cell, ma_item, ma_options, (5000, 4000))
    x_id = fx.put(who, inventory, x_cell, x_item, x_options)
    return ((inventory, ma_item, ma_cell, ma_id, ma_id, ma_options), (inventory, x_item, x_cell, x_id, x_id, x_options))


def verify_conversion(cursor, fx, x, y, garage, other_garage, seen):
    cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID IN (?,?)", x, y)

    # success (@IsSuccess 0): MA takes the new options and endurance, the material is consumed, no reward
    ma, mat = conv_rows(fx, x, garage)
    need(convert(cursor, x, 0, 4, 1, ma, mat, reward=(SHARDS, 5, garage, 0)) == (0, 0), "A successful conversion failed")
    row = fx.row(ma[3])
    need(row[1:3] == (garage, 2) and row[5:10] == (3600, 3600, 44, 55, 66), f"MA did not take the new options: {row}")
    need(fx.row(mat[3]) is None and fx.cell_rows(x, garage) == {2: [EQUIP]}, "The material was not consumed or a reward appeared")
    seen["success_updates_main_item_and_consumes_material"] = True

    # failure with @ConversionOption 1 and 2: the material is consumed, the reward is granted, MA stays (default)
    for option in (1, 2):
        cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID=?", x)
        ma, mat = conv_rows(fx, x, garage)
        need(convert(cursor, x, 1, 2, option, ma, mat, reward=(SHARDS, 7, garage, 0)) == (0, 0), "A failed conversion returned non-zero")
        need(fx.row(ma[3])[1:3] == (garage, 2) and fx.row(ma[3])[7:10] == (11, 22, 33), f"MA changed or vanished on failure {option}")
        need(fx.row(mat[3]) is None, "The material survived a failed conversion")
        need(fx.cell_rows(x, garage) == {0: [SHARDS] * 7, 2: [EQUIP]}, f"The failure reward is wrong: {fx.cell_rows(x, garage)}")
    seen["failure_keeps_main_item_by_default"] = True

    # the constant: a copy of the procedure with @DestroyKeepItemOnFail = 1 destroys MA only for @ConversionOption 1
    text = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID('dbo.SetItemConversion'))").fetchval()
    need(text.count("DECLARE @DestroyKeepItemOnFail bit = 0;") == 1, "The constant is not declared once with the default 0")
    probe = text.replace("CREATE PROCEDURE dbo.SetItemConversion", "CREATE PROCEDURE dbo.RC627_ConversionProbe", 1).replace(
        "DECLARE @DestroyKeepItemOnFail bit = 0;", "DECLARE @DestroyKeepItemOnFail bit = 1;", 1)
    need("RC627_ConversionProbe" in probe and "@DestroyKeepItemOnFail bit = 1" in probe, "The probe copy was not built")
    cursor.execute(probe)
    for option, kept in ((1, False), (2, True)):
        cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID=?", x)
        ma, mat = conv_rows(fx, x, garage)
        args = [x, 1, 2, option, ma[0], ma[1], ma[2], ma[3], ma[4], *ma[5], 3600, 3600, 44, 55, 66,
                mat[0], mat[1], mat[3], mat[4], *mat[5], SHARDS, 3, garage, 0]
        need(call(cursor, "dbo.RC627_ConversionProbe", args, [("tinyint", 9)]) == (0, 0), "The probe call failed")
        need((fx.row(ma[3]) is not None) == kept and fx.row(mat[3]) is None and fx.cell_rows(x, garage).get(0) == [SHARDS] * 3,
             f"The destroy switch behaved wrongly for @ConversionOption {option}")
    seen["destroy_switch_works_when_set_to_1"] = True

    # refusals leave every row alone
    cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID IN (?,?)", x, y)
    ma, mat = conv_rows(fx, x, garage)
    foreign_ma, foreign_mat = conv_rows(fx, y, other_garage)
    pending_ma = fx.put(x, 0, 6, EQUIP, (11, 22, 33), (5000, 4000))
    snapshot = fx.snapshot(x, y)
    bad = lambda **change: {**dict(ma=ma, x=mat), **change}
    cases = (
        ("wrong MA option", dict(ma=ma[:5] + ((11, 22, 34),), x=mat)),
        ("wrong material option", dict(ma=ma, x=mat[:5] + ((0, 0, 1),))),
        ("wrong MA item id", dict(ma=(ma[0], EQUIP + 1) + ma[2:], x=mat)),
        ("wrong MA ItemIDX", dict(ma=ma[:4] + (ma[4] + 1,) + ma[5:], x=mat)),
        ("wrong MA inventory", dict(ma=(other_garage,) + ma[1:], x=mat)),
        ("MA and material the same row", dict(ma=ma, x=ma)),
        ("MA of another racer", dict(ma=foreign_ma, x=mat)),
        ("material of another racer", dict(ma=ma, x=foreign_mat)),
        ("MA is a parked row", dict(ma=(0, EQUIP, 6, pending_ma, pending_ma, (11, 22, 33)), x=mat)),
        ("unknown material", dict(ma=ma, x=(garage, DRILL, 3, 2147000000, 2147000000, (0, 0, 0)))),
    )
    for label, case in cases:
        need(convert(cursor, x, 0, 4, 1, case["ma"], case["x"], reward=(SHARDS, 5, garage, 0)) == (0, 1),
             f"SetItemConversion did not refuse {label}")
    need(call(cursor, "dbo.SetItemConversion", [x, 2, 1, 1, *([0] * 24)], [("tinyint", 9)]) == (0, 1), "Outcome flag 2 was accepted")
    need(fx.snapshot(x, y) == snapshot, "A refused SetItemConversion changed rows")
    need(convert(cursor, x, 0, 4, 1, ma, mat) == (0, 0) and convert(cursor, x, 0, 4, 1, ma, mat) == (0, 1),
         "A repeated conversion was accepted")
    seen["refusals_leave_rows_unchanged"] = True

    # rewards that cannot be placed are dropped without failing the call
    for label, reward in (("inventory 0", (SHARDS, 5, 0, 0)), ("another racer's inventory", (SHARDS, 5, other_garage, 0)),
                          ("unknown item", (999999999, 5, garage, 0)), ("amount 0", (SHARDS, 0, garage, 0))):
        cursor.execute("DELETE dbo.RC_GetInventoryItem WHERE CharacterID IN (?,?) AND CarInventoryIDX<>0", x, y)
        ma, mat = conv_rows(fx, x, garage)
        need(convert(cursor, x, 1, 2, 1, ma, mat, reward=reward) == (0, 0), f"A reward for {label} made the call fail")
        need(fx.cell_rows(x, garage) == {2: [EQUIP]} and not fx.cell_rows(y, other_garage), f"A reward appeared for {label}")
    seen["unusable_reward_is_skipped_with_result_0"] = True


def verify(cursor):
    seen = {}
    fingerprint = tuple(cursor.execute("""SELECT COUNT(*),CHECKSUM_AGG(BINARY_CHECKSUM(*)) FROM dbo.RC_GetInventoryItem
        WHERE CharacterID IN (?,?)""", *TESTUSER_RACERS).fetchone())
    fx, x, y, garage, other_garage = verify_enchant(cursor, seen)
    verify_recovery(cursor, fx, x, y, garage, other_garage, seen)
    verify_conversion(cursor, fx, x, y, garage, other_garage, seen)
    need(tuple(cursor.execute("""SELECT COUNT(*),CHECKSUM_AGG(BINARY_CHECKSUM(*)) FROM dbo.RC_GetInventoryItem
        WHERE CharacterID IN (?,?)""", *TESTUSER_RACERS).fetchone()) == fingerprint, "A fixture changed the test racers' items")
    seen["test_racers_unchanged"] = True
    seen["client_acceptance"] = "untested"
    return seen


def table_state():
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        cursor.execute("USE [GameDB00]")
        state = {t: tuple(cursor.execute(f"SELECT COUNT(*),CHECKSUM_AGG(BINARY_CHECKSUM(*)) FROM dbo.{t}").fetchone())
                 for t in TABLES}
        identity = {t: int(cursor.execute(f"SELECT ISNULL(IDENT_CURRENT('dbo.{t}'),0)").fetchval()) for t in TABLES[:2]}
        connection.rollback()
    return state, identity


def capture_before():
    DEFS.mkdir(parents=True, exist_ok=True)
    with closing(import_module("install-kr-region-catalog").local_connection()) as connection:
        cursor = connection.cursor()
        cursor.execute("USE [GameDB00]")
        for name in PROCEDURES:
            definition = cursor.execute("SELECT OBJECT_DEFINITION(OBJECT_ID(?,'P'))", "dbo." + name).fetchval()
            present, missing = DEFS / f"GameDB00.{name}.sql", DEFS / f"GameDB00.{name}.MISSING.txt"
            if present.exists() or missing.exists():
                continue      # the first capture is the state before any install
            if definition is None:
                missing.write_text(f"dbo.{name} did not exist in GameDB00.\n", encoding="utf-8")
            else:
                present.write_text(definition, encoding="utf-8")
        connection.rollback()


def main():
    if DRY_RUN:
        module = import_module("install-kr-region-catalog")
        original = module.local_connection

        class RollbackOnly:
            def __init__(self, connection): self._connection = connection
            def __getattr__(self, name): return getattr(self._connection, name)
            def commit(self): self._connection.rollback()

        module.local_connection = lambda: RollbackOnly(original())
    capture_before()
    before, identity_before = table_state()
    evidence = "enchant-conversion.dry-run.json" if DRY_RUN else "enchant-conversion.json"
    installer.install(SQL_FILE, "GameDB00", verify, evidence)
    after, identity_after = table_state()
    path = BATCHES / evidence
    report = json.loads(path.read_text(encoding="utf-8"))
    report.update({"dry_run": DRY_RUN, "row_state_before": {t: list(v) for t, v in before.items()},
                   "row_state_after": {t: list(v) for t, v in after.items()},
                   "no_fixture_rows_left": before == after,
                   "identity_before_after": {"before": identity_before, "after": identity_after},
                   "identity_note": "rolled-back fixture inserts consume identity values; no row remains",
                   "row_state_format": "[row count, CHECKSUM_AGG(BINARY_CHECKSUM(*)) over the whole table]"})
    path.write_text(json.dumps(report, indent=2, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    if before != after:
        raise RuntimeError(f"Fixture rows remain: {before} -> {after}")
    print("tables unchanged:", {t: v[0] for t, v in after.items()})


if __name__ == "__main__":
    main()
