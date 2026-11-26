"""Mission reward rule (2026-11-25, ALL VALUES ARE ARBITRARY: no original 627 KR numbers exist; the 590 table is a placeholder).

Contract (GS 580, static reading, specs-20261125/sql-level-dest-reward.md):
  GetMissionRewardTable rows  (smallint x5)  =  (level, rain per km, car exp per km, exp per km, standard speed km/h)
      col1 = level 1..N, must be 1,2,3,... without gaps (GS 0x0050E740 fails the start otherwise); the GS clamps a lookup above N to row N
      col2 -> 0x004B1130 "1Km Rain", col3 -> 0x004B11F0 "1Km Car Exp", col4 -> 0x004B1190 "1Km Exp", col5 -> 0x004B10D0 speed (km/h)
  key = mission level = GetMissionList.MissionLevel (GS mission definition +668)
  money  = int(int(km * rain_per_km) * (MissionList.Int6 / 100) * grade * bonus)
  exp    = (int(km * exp_per_km * level_gap_ratio) + MissionList.Int4) * grade * bonus
  carexp = (int(km * car_exp_per_km) + MissionList.Int5) * grade * bonus
"""

REF_KM = 2.0            # a typical destination mission is about 2 km long (arbitrary)
RATIO_PCT = 20          # MissionList.Int6 of the original 590 missions
EXP_PCT = 0.03          # exp of one mission over REF_KM = 3 % of the exp of the level (arbitrary, 2..4 % asked)
BASE_SHARE = 0.5        # half of that comes from MissionList.Int4, half from the per-km part
CAR_EXP_RATIO = 0.6     # Int5 / Int4 of the original 590 missions (about 0.6)
SPEED_BASE_KMH = 60     # col5 = standard speed, divides the route length of a time mode 1 mission (GS 0x0066CA70 case 0); 2026-11-25 (ARBITRARY):
SPEED_TOP_KMH = 120     #   level 1 -> 60 km/h, level 50 -> 120 km/h, linear (specs-20261125/mission-time-limit.md S1)
MODE_DEST = 1           # time mode 1 (route / speed + 10 s, at least 60 s): NOT used for destination missions any more since 2026-11-25 (see the end of this file)
MODE_FIXED = 2          # Tinyint4 of the kind 30 missions: limit = Int3 seconds (must be > 0, the GS stops with a debug break otherwise)
FLAGS_GAUGE = 2         # MissionList.Smallint1 of the generated missions: gauge mission, NOT a party mission (590 placeholder 3 = both bits)
MAX_LEVEL = 50


def speed_kmh(level):
    level = max(1, min(level, MAX_LEVEL))
    return SPEED_BASE_KMH + int(round((SPEED_TOP_KMH - SPEED_BASE_KMH) * (level - 1) / (MAX_LEVEL - 1.0) + 1e-9))


def rnd(x):
    return int(x + 0.5)


def level_exp_need(level):
    """Exp the level asks for (GetUserLevelTable of the working DB: level L row = L*100; level 1 is 0).  The exp to leave `level`
    is the row of level+1, level 50 uses its own row."""
    return (min(level + 1, MAX_LEVEL)) * 100


def money_target(level):
    """Money of one 2 km mission = the quest money rule of the project (sql-dealquest-fix.md: round10(300 + 70 x level))."""
    return int(round((300 + 70 * level) / 10.0)) * 10


def exp_target(level):
    return max(1, rnd(EXP_PCT * level_exp_need(level)))


def table_row(level):
    t = exp_target(level)
    exp_km = max(1, rnd(t * (1 - BASE_SHARE) / REF_KM))
    car_km = max(1, rnd(exp_km * CAR_EXP_RATIO))
    rain_km = rnd(money_target(level) / (REF_KM * RATIO_PCT / 100.0))
    return (level, rain_km, car_km, exp_km, speed_kmh(level))


def table_rows():
    return [table_row(level) for level in range(1, MAX_LEVEL + 1)]


def mission_columns(level):
    """(Int4, Int5, Int6) of a placeholder mission of this level."""
    level = max(1, min(level, MAX_LEVEL))
    base = max(1, rnd(exp_target(level) * BASE_SHARE))
    return base, max(1, rnd(base * CAR_EXP_RATIO)), RATIO_PCT


def expected(level, km=REF_KM, grade=1.0, bonus=1.0):
    """(money, exp, car exp) the GS computes for a mission of this level and route length (grade/bonus 1, level gap ratio 1.0)."""
    level = max(1, min(level, MAX_LEVEL))
    _, rain_km, car_km, exp_km, _ = table_row(level)
    base, car_base, ratio = mission_columns(level)
    money = int(int(km * rain_km) * (ratio / 100.0) * grade * bonus)
    exp = int((int(km * exp_km) + base) * grade * bonus)
    car = int((int(km * car_km) + car_base) * grade * bonus)
    return money, exp, car


# ---------------------------------------------------------------------------------------------------------------------
# destination mission time limit, time mode 2 (2026-11-25, ALL VALUES ARBITRARY; specs-20261125/sql-mission-time2.md)
#   Why mode 2 and not mode 1: mode 1 (GS 0x0066CA70) is route / speed + 10 s with a floor of 60 s; the route is the client's own estimate
#   (MqAccept +40, about 550..650 m for the 240/241 missions) so the limit sat on the 60 s floor and routes of 520..620 m failed.
#   Mode 2 takes MissionList.Int3 seconds as the limit; it needs Int3 > 0 (the GS stops with a debug break in the success path otherwise).
#   The reward distance is NOT taken from the limit when the client sends a distance (GS 0x0067C540 only derives it from the limit
#   when MqAccept +40 is 0), so the limit does not change the reward.
# ---------------------------------------------------------------------------------------------------------------------
LIMIT_DETOUR = 1.5       # road length = straight line x 1.5
LIMIT_EXTRA_S = 30.0     # stopping inside the destination polygon, traffic
LIMIT_MIN_S = 120        # floor
LIMIT_STEP_S = 10        # round up to 10 s


def dest_limit_seconds(speed_kmh, straight_legs_m):
    """Limit in seconds of a destination mission: legs = straight distances NPC -> destination 1 -> destination 2 ... (metres)."""
    import math
    metres = sum(straight_legs_m) * LIMIT_DETOUR
    seconds = metres / (speed_kmh / 3.6) + LIMIT_EXTRA_S
    return max(LIMIT_MIN_S, int(math.ceil(seconds / LIMIT_STEP_S - 1e-9)) * LIMIT_STEP_S)
