"""Accept gift state 2 (627 client sends it for a state-3 gift in the list) and keep state-2 gifts visible and acceptable.

Re-runnable: every procedure is rebuilt from its live definition (or the SQL source for SetGiftState), so a second run changes nothing.
Backs up the live definitions to verify-20261125\\pre-install-giftstate-fix\\<timestamp>\\ before altering. Target: GameDB00 only.
Usage: python install-giftstate-fix627.py [--apply]   (default is a dry run that only tests inside a rolled-back transaction)
"""
import datetime
import pathlib
import re
import subprocess
import sys

import pyodbc

HERE = pathlib.Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
DATABASE = "GameDB00"
TEXT_RULES = {  # procedure -> [(regex, replacement)] applied to the live definition
    "GetGift": [(r"GiftState\s+IN\(1,3\)", "GiftState IN(1,2,3)")],
    "ChkExistGiftStockID": [(r"GiftState\s+IN\(1,3\)", "GiftState IN(1,2,3)")],
    "AcceptGiftItem": [(r"GiftState=3\b", "GiftState IN(2,3)")],
    "AcceptGiftInventory": [(r"GiftState=3\b", "GiftState IN(2,3)")],
    "AcceptGiftPersonalShop": [(r"GiftState=3\b", "GiftState IN(2,3)")],
    "AcceptGiftCashCar": [(r"GiftState=3\b", "GiftState IN(2,3)")],
}


def connect():
    subprocess.run(["sqllocaldb", "start", INSTANCE], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", INSTANCE], capture_output=True, text=True, errors="replace").stdout
    pipe = re.search(r"np:\\\\\.\\pipe\\LOCALDB#[0-9A-Fa-f]+\\tsql\\query", info).group(0)
    return pyodbc.connect("DRIVER={SQL Server};SERVER=%s;DATABASE=%s;Trusted_Connection=yes" % (pipe, DATABASE), autocommit=False)


def source_set_gift_state():
    text = (HERE / "mail-gift-states627.sql").read_text(encoding="utf-8")
    for batch in re.split(r"^\s*GO\s*$", text, flags=re.M):
        if "CREATE PROCEDURE dbo.SetGiftState" in batch:
            return batch.strip()
    raise RuntimeError("SetGiftState batch not found in mail-gift-states627.sql")


def to_alter(definition):
    return re.sub(r"\bCREATE\s+PROC(EDURE)?\b", "ALTER PROCEDURE", definition, count=1, flags=re.I)


def plan(cur):
    """Returns {name: new ALTER text} for procedures that need changing, plus the live definitions for the backup."""
    live = {n: d for n, d in cur.execute(
        "SELECT o.name,m.definition FROM sys.sql_modules m JOIN sys.objects o ON o.object_id=m.object_id WHERE o.name IN (%s)"
        % ",".join("?" * (len(TEXT_RULES) + 1)), ["SetGiftState", *TEXT_RULES]).fetchall()}
    changes = {}
    new = to_alter(source_set_gift_state())
    if re.sub(r"\s+", "", to_alter(live["SetGiftState"])) != re.sub(r"\s+", "", new):
        changes["SetGiftState"] = new
    for name, rules in TEXT_RULES.items():
        text = live[name]
        for pattern, repl in rules:
            text = re.sub(pattern, repl, text)
        if text != live[name]:
            changes[name] = to_alter(text)
    return live, changes


def check(cur):
    """Behaviour test; the caller rolls the transaction back."""
    cur.execute("""INSERT dbo.RC627_StockGift(CharacterID,FromCharacterID,SenderName,StockID,GiftMessage,GiftValue,GiftType,GiftState,CreateDate)
                   OUTPUT INSERTED.GiftIDX VALUES(-999,0,N'x',1404,N'x',1245791051,4,3,GETDATE())""")
    gift = cur.fetchone()[0]

    def state():
        return cur.execute("SELECT GiftState FROM dbo.RC627_StockGift WHERE GiftIDX=?", gift).fetchval()

    def exec_state(value):
        try:
            cur.execute("EXEC dbo.SetGiftState ?,?", gift, value)
            while cur.nextset():
                pass
            return "ok"
        except pyodbc.Error as error:
            return "error %s" % re.search(r"\b(5\d{4})\b", str(error)).group(1)

    result = {}
    result["3->2"] = (exec_state(2), state())
    listed = [tuple(r) for r in cur.execute("EXEC dbo.GetGift -999")]
    result["GetGift lists state 2"] = [(r[0], r[6]) for r in listed] == [(gift, 2)]
    result["2->2"] = (exec_state(2), state())
    cur.execute("DECLARE @r tinyint; EXEC dbo.ChkExistGiftStockID -999,1404,@r OUTPUT; SELECT @r")
    result["ChkExistGiftStockID sees state 2"] = cur.fetchval() == 1
    result["2->1"] = (exec_state(1), state())
    result["1->2 (no downgrade)"] = (exec_state(2), state())
    result["1->3"] = (exec_state(3), state())
    result["3->4 invalid"] = (exec_state(4), state())
    result["3->0"] = (exec_state(0), state())
    result["0->2 unavailable"] = (exec_state(2), state())
    try:
        cur.execute("EXEC dbo.SetGiftState -1,2")
        result["unknown id"] = "ok(unexpected)"
    except pyodbc.Error as error:
        result["unknown id"] = "error %s" % re.search(r"\b(5\d{4})\b", str(error)).group(1)
    expected = {"3->2": ("ok", 2), "2->2": ("ok", 2), "2->1": ("ok", 1), "1->2 (no downgrade)": ("ok", 1), "1->3": ("ok", 3),
                "3->4 invalid": ("error 50673", 3), "3->0": ("ok", 0), "0->2 unavailable": ("error 50674", 0)}
    for key, value in expected.items():
        if result[key] != value:
            raise RuntimeError("giftstate check failed at %s: %r != %r" % (key, result[key], value))
    if not (result["GetGift lists state 2"] and result["ChkExistGiftStockID sees state 2"] and result["unknown id"] == "error 50674"):
        raise RuntimeError("giftstate check failed: %r" % result)
    return result


def main():
    apply = "--apply" in sys.argv
    connection = connect()
    cur = connection.cursor()
    live, changes = plan(cur)
    print("procedures to change:", sorted(changes) or "none (already installed)")
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    if apply and changes:
        backup = HERE / "verify-20261125" / "pre-install-giftstate-fix" / stamp
        backup.mkdir(parents=True, exist_ok=False)
        for name in changes:
            (backup / ("%s.sql" % name)).write_text(live[name], encoding="utf-8")
        print("backup:", backup)
    savepoint = "giftstate_fix"
    try:
        for name, text in changes.items():
            cur.execute(text)
        if not changes:
            print("no change needed")
        cur.execute("SAVE TRANSACTION %s" % savepoint)
        print("check:", check(cur))
        cur.execute("ROLLBACK TRANSACTION %s" % savepoint)
        _, again = plan(cur)
        if again:
            raise RuntimeError("second pass would still change %s" % sorted(again))
        print("second pass changes: 0")
        if apply:
            connection.commit()
            print("committed")
        else:
            connection.rollback()
            print("dry run, rolled back")
    except Exception:
        connection.rollback()
        raise


if __name__ == "__main__":
    main()
