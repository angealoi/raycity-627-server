"""Behavior checks of money-types627.sql (run by install-recovery-wave3.py inside a rolled-back savepoint)."""
from wave3_common import call, need, new_car, new_racer, rows, scalar


def verify_gamedb(cursor):
    racer, _ = new_racer(cursor, money=1000)
    report = {}
    expected = 1000
    # every MoneyType the server sends changes the balance by the signed amount
    for money_type, delta in ((3, 500), (4, -200), (5, -100), (8, -50), (9, -25), (12, 10), (15, 1), (142, -300), (143, 300), (161, 7)):
        code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", money_type), ("int", delta), ("int", "OUT")])
        expected += delta
        need(code == 0 and out == [expected], f"MoneyType {money_type}: RETURN {code} out {out}, expected {expected}")
        need(scalar(cursor, "SELECT CharacterMoney FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer) == expected,
             f"MoneyType {money_type}: stored balance differs")
    report["types_applied"] = [3, 4, 5, 8, 9, 12, 15, 142, 143, 161]
    code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 5), ("int", -2000000000), ("int", "OUT")])
    need((code, out) == (0, [0]), f"balance floor: {code} {out}")
    cursor.execute("UPDATE dbo.RC_CharacterInfo SET CharacterMoney=2147483000 WHERE CharacterID=?", racer)
    code, out, _ = call(cursor, "SetCharacterMoney", [("int", racer), ("tinyint", 3), ("int", 2000000), ("int", "OUT")])
    need((code, out) == (0, [2147483647]), f"balance cap: {code} {out}")
    code, out, _ = call(cursor, "SetCharacterMoney", [("int", -1), ("tinyint", 3), ("int", 5), ("int", "OUT")])
    need((code, out) == (0, [0]), f"unknown racer: {code} {out}")
    report["floor_cap_unknown"] = "0 / 2147483647 / RETURN 0"

    code, out, _ = call(cursor, "SetCharacterMileage", [("int", racer), ("bigint", 5000000000), ("bigint", "OUT")])
    need((code, out) == (0, [5000000000]), f"character mileage bigint: {code} {out}")
    car = new_car(cursor, racer)
    code, out, _ = call(cursor, "SetCarMileage", [("int", car), ("bigint", 6000000000), ("bigint", "OUT")])
    need((code, out) == (0, [6000000000]), f"car mileage bigint: {code} {out}")
    need(call(cursor, "SetCharacterStartPos", [("int", racer), ("int", 7), ("real", 1234.5), ("real", -20.25), ("real", 3.75)])[0] == 0, "start pos")
    pos = rows(cursor, "SELECT StartPos_FieldCode,StartPos_X,StartPos_Y,StartPos_Z FROM dbo.RC_CharacterInfo WHERE CharacterID=?", racer)[0]
    need((pos[0], float(pos[1]), float(pos[2]), float(pos[3])) == (7, 1234.5, -20.25, 3.75), f"start pos stored {pos}")
    report["mileage_startpos"] = "bigint deltas, fractional coordinates"
    return report


VERIFIERS = {"GameDB00": verify_gamedb}
