"""Move the mission NPC slots that stand away from the traffic lanes onto the road (2026-11-25).

Which rows: GameDefinition.dbo.RC_GetRegenPosList.PositionId 627100001..627100047 that are mission NPC slots
(MissionNpcSlotList.MissionRegenPort).  001..044 come from quest-mission-full627.sql (field NPC position + (6, 6)), 045..047 from
quest-mission-extra627.sql (the eat item missions 6200..6202).  The ports 1, 3, 100 and 627000002.. of MissionNpcSlotList belong
to older data and are NOT touched.

Why: gen-luckyspot627.py / gen-missioneat627.py showed that road_kr.bin has the traffic lanes in MRRoad.f1 (the centre line is obj2,
obj1 is the outline of the road area).  The NPC positions were never checked against them; most stand 5..15 m from the nearest lane,
many outside the road area, so a car cannot get next to them.

Rules (ARBITRARY thresholds):
  * a slot needs moving when the distance from its PositionStand to the nearest traffic lane centre line, minus LANE_HALF (1.75 m,
    half a lane), is more than MAX_EDGE (6.0 m), OR its point is outside the outline of that lane's road;
  * it moves to the nearest valid plain-lane point (same rules as the lucky spots: no junction, field tile, slope <= 6 %, 2.5 m
    from the outline, no other road above/below, point also on the 580 RaceAgent road file) within SEARCH (150 m), then 1.5 m back
    towards the old position (so it stands at the edge of the lane, inside the lane width), z = lane height;
  * a slot with no valid point within SEARCH stays and is reported;
  * PositionMove and PositionStand get the same new text (they were equal in every row); unknow3/unknow4 (tile) are recomputed from it
    (floor(coordinate / 512) + 1000), RegionId stays.
Re-runnable: a moved slot passes the test, so a second run changes 0 rows.
NOTE: quest-mission-full627.sql / quest-mission-extra627.sql MERGE the OLD positions back when they are installed again; run this
installer after them.

    python install-mission-npc-pos627.py            # READ-ONLY comparison (SELECT only, no UPDATE, no transaction work)
    python install-mission-npc-pos627.py --apply    # refuses while server processes run
Backup of the rows before the update: verify-20261125/pre-install-mission-npc-pos/<stamp>/RC_GetRegenPosList.csv
"""
import argparse
import csv
import datetime
import importlib.util
import math
import re
import subprocess
import sys
from pathlib import Path

import pyodbc

RUN = Path(__file__).resolve().parent
INSTANCE = "RC627H231127"
DATABASE = "GameDefinition"
FIRST, LAST = 627100001, 627100047
LANE_HALF = 1.75
MAX_EDGE = 6.0
SEARCH = 150.0
OFFSET = 1.5
SERVER_NAMES = ("gameserver", "centerserver", "rc627server", "agent.exe")


def load_lanes():
    spec = importlib.util.spec_from_file_location("gen_luckyspot627", RUN / "gen-luckyspot627.py")
    module = importlib.util.module_from_spec(spec)
    sys.modules["gen_luckyspot627"] = module
    spec.loader.exec_module(module)
    return module


def servers_running():
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [n for n in SERVER_NAMES if n in out]


def connect(instance):
    subprocess.run(["sqllocaldb", "start", instance], capture_output=True)
    info = subprocess.run(["sqllocaldb", "info", instance], capture_output=True, text=True, errors="replace").stdout
    found = re.search(r"np:.*?query", info)
    if found is None:
        raise SystemExit(f"LocalDB instance {instance} is not running")
    return pyodbc.connect(f"DRIVER={{SQL Server}};SERVER={found.group(0)};DATABASE={DATABASE};Trusted_Connection=Yes;", autocommit=False, timeout=8)


def judge(gl, lm, x, y):
    """(edge distance to the nearest lane, inside the outline of that lane's road) of (x, y)."""
    d, lane, _ = lm.all_index.nearest(x, y, rings=3)
    if lane is None:
        return 1e9, False
    return max(0.0, d - LANE_HALF), gl.inside(lm.world.roads[lane.road].outline, x, y)


def needs_move(gl, lm, x, y):
    edge, inside = judge(gl, lm, x, y)
    return edge > MAX_EDGE or not inside


def target(gl, lm, x, y):
    """(nx, ny, nz) of the new place, or None."""
    for d, p in lm.points_near(x, y, SEARCH):
        if lm.why_bad(p) is None:
            back = min(d, OFFSET)
            nx = p[0] + (x - p[0]) / d * back if d > 0 else p[0]
            ny = p[1] + (y - p[1]) / d * back if d > 0 else p[1]
            text = f"{nx:.2f} {ny:.2f} {p[2]:.2f}"
            nx, ny, nz = (float(v) for v in text.split())
            if not needs_move(gl, lm, nx, ny):
                return nx, ny, nz
    return None


def first_spots():
    """First spot of the routes of the eat item missions (dist\\gs\\MissionEatItem.txt) for the report."""
    path = RUN / "native627" / "dist" / "gs" / "MissionEatItem.txt"
    spots, mission = {}, None
    if not path.exists():
        return spots
    for line in path.read_text(encoding="ascii", errors="replace").splitlines():
        parts = line.split()
        if parts[:1] == ["mission"]:
            mission = int(parts[1])
        elif parts[:1] == ["spot"] and mission not in spots:
            spots[mission] = (float(parts[2]), float(parts[3]))
    return spots


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--instance", default=INSTANCE)
    args = parser.parse_args()
    running = servers_running()
    if args.apply and running:
        raise SystemExit(f"refusing to install while server processes run: {running}")
    if running:
        print("note: server processes running (the comparison is read-only):", running)
    gl = load_lanes()
    lm = gl.LaneMap()
    conn = connect(args.instance)
    cur = conn.cursor()
    try:
        slots = {r[0] for r in cur.execute("SELECT DISTINCT MissionRegenPort FROM dbo.MissionNpcSlotList WHERE MissionRegenPort BETWEEN ? AND ?", FIRST, LAST)}
        rows = cur.execute("SELECT PositionId,RegionId,unknow3,unknow4,PositionMove,PositionStand FROM dbo.RC_GetRegenPosList "
                           "WHERE PositionId BETWEEN ? AND ? ORDER BY PositionId", FIRST, LAST).fetchall()
        rows = [r for r in rows if r[0] in slots]
        if len(rows) != LAST - FIRST + 1:
            raise SystemExit(f"expected {LAST - FIRST + 1} mission NPC slot positions, found {len(rows)} (run quest-mission-full627 / extra627 first)")
        missions = {r[0]: r[1] for r in cur.execute("SELECT MissionRegenPort,MIN(MissionID) FROM dbo.MissionNpcSlotList WHERE MissionRegenPort BETWEEN ? AND ? GROUP BY MissionRegenPort", FIRST, LAST)}
        eat_first = first_spots()
        plan, stay, unreachable = [], 0, []
        print("slot        mission  old position (stand)             edge  in  ->  new position                   edge  moved  tile")
        for pid, region, u3, u4, move, stand in rows:
            x, y, z = (float(v) for v in stand.split())
            edge, inside = judge(gl, lm, x, y)
            if not (edge > MAX_EDGE or not inside):
                stay += 1
                print(f"{pid}  {missions.get(pid, '-'):>6}  {stand:<32} {edge:5.1f}  {'y' if inside else 'n'}   stays")
                continue
            new = target(gl, lm, x, y)
            if new is None:
                unreachable.append(pid)
                print(f"{pid}  {missions.get(pid, '-'):>6}  {stand:<32} {edge:5.1f}  {'y' if inside else 'n'}   NO VALID POINT within {SEARCH:.0f} m, stays")
                continue
            text = f"{new[0]:.2f} {new[1]:.2f} {new[2]:.2f}"
            nedge, ninside = judge(gl, lm, new[0], new[1])
            moved = math.hypot(new[0] - x, new[1] - y)
            tile_change = (gl.tile_of(x), gl.tile_of(y)) != (gl.tile_of(new[0]), gl.tile_of(new[1]))
            extra = ""
            if missions.get(pid) in eat_first and pid >= 627100045:
                fx, fy = eat_first[missions[pid]]
                extra = f"  first eat spot {math.hypot(fx - x, fy - y):.0f} m -> {math.hypot(fx - new[0], fy - new[1]):.0f} m"
            print(f"{pid}  {missions.get(pid, '-'):>6}  {stand:<32} {edge:5.1f}  {'y' if inside else 'n'}  ->  {text:<32} {nedge:5.1f}  {moved:5.1f} m  {'CHANGES TILE' if tile_change else 'same'}{extra}")
            plan.append((pid, move, stand, text))
        print(f"\n{len(plan)} slots to move, {stay} stay, {len(unreachable)} without a valid point {unreachable}")
        if not args.apply:
            print("read-only comparison: nothing written")
            conn.rollback()
            return
        if plan:
            backup = RUN / "verify-20261125" / "pre-install-mission-npc-pos" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            backup.mkdir(parents=True, exist_ok=False)
            with open(backup / "RC_GetRegenPosList.csv", "w", newline="", encoding="utf-8-sig") as f:
                w = csv.writer(f)
                w.writerow(["PositionId", "RegionId", "unknow3", "unknow4", "PositionMove", "PositionStand"])
                w.writerows([list(r) for r in rows])
            print("backup:", backup)
            for pid, move, stand, text in plan:
                nx, ny = (float(v) for v in text.split()[:2])
                # tile columns follow the new place (2026-11-25: the GS keys NPCs by tile = floor(coordinate / 512) + 1000)
                n = cur.execute("UPDATE dbo.RC_GetRegenPosList SET PositionMove=?, PositionStand=?, unknow3=?, unknow4=? "
                                "WHERE PositionId=? AND PositionMove=? AND PositionStand=?",
                                text, text, gl.tile_of(nx), gl.tile_of(ny), pid, move, stand).rowcount
                if n != 1:
                    raise RuntimeError(f"PositionId {pid}: {n} rows updated, expected 1 (changed by someone else?)")
        after = cur.execute("SELECT PositionId,PositionMove,PositionStand FROM dbo.RC_GetRegenPosList WHERE PositionId BETWEEN ? AND ?", FIRST, LAST).fetchall()
        still = [r[0] for r in after if r[0] in slots and r[0] not in unreachable and needs_move(gl, lm, *(float(v) for v in r[2].split()[:2]))]
        if still:
            raise RuntimeError(f"slots still off the lanes after the update: {still}")
        changed_ids = {p[0] for p in plan}
        old = {r[0]: (r[4], r[5]) for r in rows}
        wrong = [r[0] for r in after if r[0] not in changed_ids and (r[1], r[2]) != old.get(r[0], (r[1], r[2]))]
        if wrong:
            raise RuntimeError(f"rows changed that were not planned: {wrong}")
        conn.commit()
        print(f"committed {len(plan)} rows; restart GameServer / CenterServer-side loaders (the GS reads positions at start-up)")
    except BaseException:
        conn.rollback()
        raise


if __name__ == "__main__":
    main()
