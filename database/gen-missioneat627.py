"""Positions of the "eat item" mission spots (mission objective kind 30, missions 6200..6202) from the road data.

Writes (deterministic, no database, no server):
    native627\\dist\\gs\\MissionEatItem.txt      the definitions the DLL reads next to GameServer.exe
    native627\\src\\gs\\eatitem_builtin.inc     the same spots, compiled into rc627gs.dll (used when the file is missing)
--report prints the evidence (old positions against the road data, the new routes) and writes nothing.
--check  compares the two files with what would be generated (exit 1 on a difference).

Why the old built-in positions were out of reach (measured by --report):
  * They were LuckySpotList positions made by gen-luckyspot627.py, which took MRRoad obj1 (MRLineInst) of road_kr.bin for
    the centre line of the road. It is the OUTLINE of the road area (a closed polygon around carriageway + pavement):
    road 71172096 is 542 m long, its obj1 has a perimeter of 1,228 m and encloses 29,438 m2 (54 m wide). So every spot
    stood on the edge of the road area (kerb / pavement / building line), 11..25 m away from the nearest traffic lane.
  * The 40 spots were spread over four tiles (up to 1,142 m from the mission NPC) in no drivable order.
What the road file really offers: every MRRoad has its centre line in obj2 (MRDriveWay) and its traffic lanes in f1
(MRDriveWay, with the key of the road the lane comes from and of the road it leads to). The lanes are where the
client's traffic cars drive, so a point of a lane is on the carriageway.

Rules (all ARBITRARY, the 627 server's own spot lists are not known):
  * Start: the mission NPC position (GameDefinition.dbo.RC_GetRegenPosList 627100045..47). The route starts on a lane of
    a road section (MRRoad +4 == 1) within START_RADIUS m of it and follows the lane graph: lane -> the junction lane
    that begins where it ends -> the next road's lane, taking the straightest continuation, never a road twice.
  * Lane choice: of the lanes around the start, the one whose route gives all spots with the fewest moved spots; ties go
    to the lane nearest to the start.
  * A spot every SPACING m along the route, the first FIRST m after the start. A spot is moved on in STEP m steps (at
    most MAX_SLIDE m) while its place is bad: lane height and the height of the road outline next to it differ by more
    than Z_AGREE m (the two independent heights of the file), the outline is nearer than KERB_MIN m, the lane is steeper than MAX_GRADE, another road passes
    within OVERPASS_RADIUS m more than OVERPASS_DZ m higher or lower, the place is inside a junction, or its tile is
    not a field tile of the client.
  * z = lane height + SPOT_HEIGHT. The client does NOT put mission spots on the ground (kind 5, CL 0x00C95C6F): z is
    the absolute height of the centre of the pick-up sphere (radius 0.5 m).
  * Types by position in the list (0-based index i, specs-20261125 missioneat-item-kinds.md 4.3): bomb when i % 5 == 2
    (10 of 48), box at 4, 10, 19, 25, 34, 44 (6), the rest packages (32). The same rule is in wire_eatitem.h
    (eat_builtin_type). A bomb's points are its penalty: written as a size here, sent negative by the DLL (the client
    picks the penalty font by the sign), at most 99 (two digits on the client's number widget).
  * A bomb does not stand on the centre of its lane: it is moved BOMB_SIDE m (a quarter of the lane spacing of the
    file, 2.8..3.4 m, median 3.2 m) to the side, left and right of the driving direction in turn, so that a car has to
    give way by about half as much as for a bomb on the centre. The moved place must pass the same rules as any spot
    (KERB_MIN m from the road outline among them); else the other side is tried, else the bomb stays on the centre.
"""

import argparse
import collections
import csv
import math
import sys
from pathlib import Path

RUN = Path(__file__).resolve().parent
ROOT = RUN.parent
sys.path.insert(0, str(ROOT / "analysis-v2" / "_work" / "ra-data-files"))
import roadkr  # noqa: E402  (the road bin parser of the analysis)

SERVER_BIN = ROOT / "580server" / "RA" / "data" / "road_kr.bin"
CLIENT_BIN = ROOT / "627-original-analysis" / "resources" / "extracted" / "Data" / "etc" / "traffic.jmd" / "road_kr.bin"
PLACEMENTS = ROOT / "627-original-analysis" / "static-audit" / "field-db-projection" / "627-vehicle-placements.csv"
OUT_TXT = RUN / "native627" / "dist" / "gs" / "MissionEatItem.txt"
OUT_INC = RUN / "native627" / "src" / "gs" / "eatitem_builtin.inc"

# mission definition id -> (NPC slot, start position): RC_GetRegenPosList.PositionStand of the slot (checked by SELECT)
MISSIONS = [
    (6200, 627100045, (-61.08, -50.25, 21.95)),
    (6201, 627100046, (27.15, 46.27, 21.17)),
    (6202, 627100047, (461.16, 209.27, 19.93)),
]
DEFAULT_MISSION = 6200       # its route is also the definition of every other mission (definition 0)
TARGET = 300                 # as before (kEatDefaultTarget)
STYLE = 0
BASE_POINTS, BOMB_POINTS = 10, 20   # wire_eatitem.h kEatBasePoints / kEatBombPoints (the bomb's is a penalty)
BOX_INDEXES = (4, 10, 19, 25, 34, 44)   # wire_eatitem.h kEatBuiltinBoxes
BOMB_SIDE = 0.80             # a bomb stands this far beside the centre of its lane (m), left / right in turn
assert 0 < BOMB_POINTS <= 99

SPOTS = 48
SPACING = 40.0
FIRST = 30.0
STEP = 5.0
MAX_SLIDE = 25.0
SPOT_HEIGHT = 0.90
START_RADIUS = 60.0
Z_AGREE = 0.35
KERB_MIN = 2.5               # a spot keeps this far from the outline of its road (kerb, or the end line of the section)
MAX_GRADE = 0.06
OVERPASS_RADIUS = 12.0
OVERPASS_DZ = 3.0
JOIN = 1.0                   # two lanes continue each other when end and start are this close (m)
TILE = 512.0

# the 40 positions rc627gs.dll had built in up to 0.13.0-round10 (evidence for --report only)
OLD_POSITIONS = [
    (-487.29, -218.59, 33.39), (-368.30, -114.97, 27.10), (-226.55, -60.33, 24.38), (-67.08, -56.25, 23.25),
    (-489.95, -422.25, 35.40), (-486.63, -317.24, 35.06), (-278.58, -133.11, 25.19), (-425.80, -481.17, 37.59),
    (-150.02, -25.76, 23.67), (-452.62, -143.94, 30.46), (-27.08, 21.66, 22.73), (-305.81, 365.19, 27.47),
    (-176.32, 270.24, 23.77), (-411.29, 484.79, 34.30), (-50.39, 173.56, 22.63), (-227.38, 341.25, 25.16),
    (-100.37, 239.80, 23.27), (-50.19, 97.66, 22.41), (-351.11, 444.29, 30.32), (-316.07, 409.97, 28.08),
    (66.83, -491.26, 24.85), (20.26, -89.32, 27.66), (75.88, -232.74, 29.31), (152.69, -363.67, 25.40),
    (199.03, -487.19, 21.74), (132.50, -442.32, 22.38), (74.73, -155.38, 30.52), (125.97, -292.92, 27.44),
    (25.32, -28.28, 23.51), (173.66, -419.20, 22.55), (21.15, 40.27, 22.47), (167.89, 93.69, 21.70),
    (313.19, 147.83, 21.53), (455.16, 203.27, 21.23), (262.63, 75.84, 21.67), (407.12, 130.71, 21.29),
    (129.78, 20.81, 21.84), (79.43, 62.74, 22.10), (364.22, 168.07, 21.45), (219.18, 112.80, 21.68),
]


# ---- road file --------------------------------------------------------------------------------------------------------
class Reader(roadkr.R):
    """roadkr.R keeps only the class name of the lane objects of a road; this keeps the objects."""

    def mrroad(s):
        d = {"a": s.u32(), "b": s.u32()}
        d["obj1"] = s.obj()
        d["obj2"] = s.obj()
        d["m8d40"] = [(s.u32(), [(s.u32(), s.u32(), s.u32(), s.u32()) for _ in range(s.u32())]) for _ in range(s.u32())]
        for name in ("f1", "f2"):
            d[name] = [(s.obj(), s.u32(), s.u32()) for _ in range(s.u32())]
        d["b20"] = [(s.u32(), s.u32(), s.u8()) for _ in range(s.u32())]
        d["name"] = s.string()
        d["v67d"] = [s.vec3list() for _ in range(s.u32())]
        d["ids"] = [s.u32() for _ in range(s.u32())]
        return ("MRRoad", d)


Lane = collections.namedtuple("Lane", "id road kind frm to pts")
Road = collections.namedtuple("Road", "key kind outline centre lanes")


def load(path):
    r = Reader(str(path))

    def resolve(o):
        while isinstance(o, tuple) and o[0] == "ref":
            o = r.refs[o[1]]
        return o

    roads = {}
    for _ in range(r.u32()):
        key = r.u32()
        o = r.obj()
        if o[0] != "MRRoad" or o[1]["obj1"][0] != "MRLineInst":
            continue
        d = o[1]
        centre = resolve(d["obj2"])
        lanes, seen = [], set()
        for lane, frm, to in d["f1"]:
            lane = resolve(lane)
            if lane[0] != "MRDriveWay" or len(lane[1]) < 2:
                continue
            shape = (frm, to, tuple(round(v, 2) for p in (lane[1][0], lane[1][-1]) for v in p[:2]), len(lane[1]))
            if shape in seen:   # the file lists some lanes twice
                continue
            seen.add(shape)
            lanes.append(Lane(lane[2], key, d["b"], frm, to, lane[1]))
        roads[key] = Road(key, d["b"], d["obj1"][1], centre[1] if centre[0] == "MRDriveWay" else [], lanes)
    return roads


def xy(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def length(points):
    return sum(xy(a, b) for a, b in zip(points, points[1:]))


def project(points, x, y, closed=False):
    """(distance, height at the nearest point, distance along the line) of (x, y) against a polyline."""
    best, along = (1e18, 0.0, 0.0), 0.0
    pairs = list(zip(points, points[1:])) + ([(points[-1], points[0])] if closed and len(points) > 2 else [])
    for a, b in pairs:
        dx, dy = b[0] - a[0], b[1] - a[1]
        span = dx * dx + dy * dy
        t = 0.0 if span == 0 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / span))
        d = math.hypot(x - (a[0] + t * dx), y - (a[1] + t * dy))
        if d < best[0]:
            best = (d, a[2] + (b[2] - a[2]) * t, along + t * math.sqrt(span))
        along += math.sqrt(span)
    return best


def tile_of(value):
    return int(math.floor(value / TILE)) + 1000


class World:
    def __init__(self):
        self.roads = load(CLIENT_BIN)
        self.server_roads = load(SERVER_BIN)
        self.field_tiles = {(int(r["tile_x"]), int(r["tile_y"]))
                            for r in csv.DictReader(open(PLACEMENTS, encoding="utf-8-sig")) if r["region"] == "kr"}
        self.placements = [(float(r["x"]), float(r["y"]), float(r["z"]))
                           for r in csv.DictReader(open(PLACEMENTS, encoding="utf-8-sig")) if r["region"] == "kr"]
        self.lanes = [lane for road in self.roads.values() for lane in road.lanes]
        self.by_road_from = collections.defaultdict(list)
        for lane in self.lanes:
            self.by_road_from[(lane.road, lane.frm)].append(lane)
        self.cells = collections.defaultdict(list)   # lane segments of all roads, for the overpass rule
        for lane in self.lanes:
            for a, b in zip(lane.pts, lane.pts[1:]):
                for cx in range(int(min(a[0], b[0]) // 100), int(max(a[0], b[0]) // 100) + 1):
                    for cy in range(int(min(a[1], b[1]) // 100), int(max(a[1], b[1]) // 100) + 1):
                        self.cells[(cx, cy)].append((lane.road, a, b))

    def same_geometry_as_server(self):
        """Number of lanes of the client file that the 580 RaceAgent file does not hold with the same end points and
        point count (the road keys of the two files differ, the geometry is compared)."""
        def keys(roads):
            return {(len(l.pts), round(l.pts[0][0], 1), round(l.pts[0][1], 1), round(l.pts[0][2], 1),
                     round(l.pts[-1][0], 1), round(l.pts[-1][1], 1), round(l.pts[-1][2], 1))
                    for r in roads.values() for l in r.lanes}
        return len(keys(self.roads) - keys(self.server_roads))

    def successors(self, lane):
        return [s for s in self.by_road_from.get((lane.to, lane.road), ()) if xy(s.pts[0], lane.pts[-1]) <= JOIN]

    def other_level(self, road_key, x, y, z):
        """Largest |height difference| of a lane of ANOTHER road within OVERPASS_RADIUS; junction lanes that meet this
        road at the same level do not count because their difference stays below OVERPASS_DZ."""
        worst, cx, cy = 0.0, int(x // 100), int(y // 100)
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for key, a, b in self.cells.get((cx + i, cy + j), ()):
                    if key == road_key:
                        continue
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    span = dx * dx + dy * dy
                    t = 0.0 if span == 0 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / span))
                    if math.hypot(x - (a[0] + t * dx), y - (a[1] + t * dy)) <= OVERPASS_RADIUS:
                        worst = max(worst, abs(a[2] + (b[2] - a[2]) * t - z))
        return worst


def heading(a, b):
    return math.atan2(b[1] - a[1], b[0] - a[0])


def turn(h1, h2):
    return abs((h2 - h1 + math.pi) % (2 * math.pi) - math.pi)


def build_route(world, first, start_along):
    """Lanes of the route that begins on `first` and the polyline as [(x, y, z, lane, grade)] from `start_along` on."""
    chain, visited, lane = [first], {first.road}, first
    wanted = FIRST + SPACING * SPOTS + MAX_SLIDE + 200.0
    total = length(first.pts) - start_along
    while total < wanted:
        options = [s for s in world.successors(lane) if s.road not in visited and s.kind in (1, 8)]
        if not options:
            break
        h = heading(lane.pts[-2], lane.pts[-1])
        # the straightest continuation; a junction lane is judged by where it leaves the junction
        lane = min(options, key=lambda s: (round(turn(h, heading(s.pts[0], s.pts[-1])), 3), s.id))
        chain.append(lane)
        visited.add(lane.road)
        total += length(lane.pts)
    line, skip = [], start_along
    for lane in chain:
        for a, b in zip(lane.pts, lane.pts[1:]):
            span = xy(a, b)
            if span == 0:
                continue
            if skip >= span:
                skip -= span
                continue
            grade = abs(b[2] - a[2]) / span
            if skip > 0:
                t = skip / span
                a = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)
                skip = 0.0
            if not line:
                line.append((a[0], a[1], a[2], lane, grade))
            line.append((b[0], b[1], b[2], lane, grade))
    return chain, line


def point_at(line, distance):
    """(x, y, z, lane, grade of the segment) at `distance` along the route polyline; None beyond its end."""
    for a, b in zip(line, line[1:]):
        span = xy(a, b)
        if distance <= span and span > 0:
            t = distance / span
            return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t, b[3], b[4])
        distance -= span
    return None


def bad_place(world, p):
    x, y, z, lane, grade = p
    if lane.kind != 1:
        return "junction"
    if (tile_of(x), tile_of(y)) not in world.field_tiles:
        return "tile"
    if grade > MAX_GRADE:
        return "grade"
    kerb = project(world.roads[lane.road].outline, x, y, closed=True)
    if kerb[0] < KERB_MIN:
        return "kerb"
    if abs(z - kerb[1]) > Z_AGREE:
        return "height"
    if world.other_level(lane.road, x, y, z) > OVERPASS_DZ:
        return "level"
    return None


def place_spots(world, line):
    spots, moved, reasons = [], 0, collections.Counter()
    at = FIRST
    while len(spots) < SPOTS:
        slide, placed = 0.0, False
        while slide <= MAX_SLIDE:
            p = point_at(line, at + slide)
            if p is None:
                return spots, moved, reasons, False
            why = bad_place(world, p)
            if why is None:
                kerb = project(world.roads[p[3].road].outline, p[0], p[1], closed=True)
                spots.append({"x": p[0], "y": p[1], "ground": p[2], "z": p[2] + SPOT_HEIGHT, "along": at + slide,
                              "side": 0.0,
                              "road": p[3].road, "lane": p[3].id, "kerb_distance": kerb[0], "kerb_dz": p[2] - kerb[1],
                              "grade": p[4]})
                moved += slide > 0
                placed = True
                break
            reasons[why] += 1
            slide += STEP
        # a place that stays bad is left out; the next one is a full spacing after the last tried place
        at += SPACING if placed and slide == 0 else slide + SPACING if placed else MAX_SLIDE + STEP
    return spots, moved, reasons, True


def spot_type(index):
    return 2 if index % 5 == 2 else 1 if index in BOX_INDEXES else 0


def shift_bombs(world, line, spots):
    """Moves every bomb BOMB_SIDE m beside its lane (left of the driving direction for the 1st, 3rd, ... bomb, right
    for the others; the other side when that place is bad; not at all when both are). Returns the number moved."""
    moved, ordinal = 0, 0
    for i, s in enumerate(spots):
        if spot_type(i) != 2:
            continue
        ordinal += 1
        here = point_at(line, s["along"])
        ahead = point_at(line, s["along"] + 1.0)
        back = point_at(line, max(0.0, s["along"] - 1.0))
        a, b = (here, ahead) if ahead is not None else (back, here)
        span = xy(a, b)
        if span == 0:
            continue
        nx, ny = -(b[1] - a[1]) / span, (b[0] - a[0]) / span   # unit vector to the left of the driving direction
        first = 1.0 if ordinal % 2 == 1 else -1.0
        for sign in (first, -first):
            x, y = here[0] + sign * BOMB_SIDE * nx, here[1] + sign * BOMB_SIDE * ny
            if bad_place(world, (x, y, here[2], here[3], here[4])) is None:
                kerb = project(world.roads[here[3].road].outline, x, y, closed=True)
                s.update({"x": x, "y": y, "side": sign * BOMB_SIDE, "kerb_distance": kerb[0],
                          "kerb_dz": here[2] - kerb[1]})
                moved += 1
                break
    return moved


def plan(world, mission, start):
    candidates = []
    for lane in world.lanes:
        if lane.kind != 1:
            continue
        d, _, along = project(lane.pts, start[0], start[1])
        if d <= START_RADIUS:
            candidates.append((d, lane, along))
    results = []
    for d, lane, along in sorted(candidates, key=lambda c: (c[0], c[1].id)):
        chain, line = build_route(world, lane, along)
        spots, moved, reasons, complete = place_spots(world, line)
        results.append({"lane": lane, "start_distance": d, "chain": chain, "line": line, "spots": spots, "moved": moved,
                        "reasons": reasons, "complete": complete})
    complete = [r for r in results if r["complete"]]
    if not complete:
        raise SystemExit(f"mission {mission}: no lane within {START_RADIUS} m of the start gives {SPOTS} spots")
    best = min(complete, key=lambda r: (r["moved"], round(r["start_distance"], 2), r["lane"].id))
    best["bombs_shifted"] = shift_bombs(world, best["line"], best["spots"])
    best["candidates"] = len(results)
    best["complete_candidates"] = len(complete)
    return best


def plans(world):
    return [(mission, slot, start, plan(world, mission, start)) for mission, slot, start in MISSIONS]


# ---- output --------------------------------------------------------------------------------------------------------------
def fmt(v):
    return f"{v:.2f}"


def text_file(all_plans):
    out = ["# MissionEatItem.txt - spots of the \"eat item\" mission objective (kind 30). Generated by gen-missioneat627.py;",
           "# do not edit by hand, run the generator. Read by rc627gs.dll from the folder of GameServer.exe.",
           "# Every spot is on a traffic lane of road_kr.bin; z = lane height + %.2f (absolute height, the client does not"
           % SPOT_HEIGHT,
           "# put mission spots on the ground). ARBITRARY positions: the 627 server's own lists are not known.",
           "#   mission <definition id> <objective index> [target <n>] [style <0..3>]",
           "#   spot <type 0 package|1 box|2 bomb> <x> <y> <z> [grade 0..2] [points]",
           "# bomb: points is the penalty, sent negative (the client draws a negative number in its penalty font); a bomb",
           "# stands %.2f m beside the centre of its lane, left and right in turn." % BOMB_SIDE, ""]
    blocks = [(0, next(p for m, _, _, p in all_plans if m == DEFAULT_MISSION),
               f"every mission without a block of its own: the route of mission {DEFAULT_MISSION}")]
    blocks += [(m, p, f"mission {m}, NPC slot {slot} at {fmt(start[0])} {fmt(start[1])} {fmt(start[2])}")
               for m, slot, start, p in all_plans]
    for mission, p, note in blocks:
        out.append(f"# {note}")
        out.append(f"mission {mission} 0 target {TARGET} style {STYLE}")
        for i, s in enumerate(p["spots"]):
            kind = spot_type(i)
            out.append(f"spot {kind} {fmt(s['x'])} {fmt(s['y'])} {fmt(s['z'])} 0 {BOMB_POINTS if kind == 2 else BASE_POINTS}")
        out.append("")
    return "\n".join(out)


def inc_file(all_plans):
    out = ["// GENERATED by gen-missioneat627.py - do not edit. Built-in spots of the eat item missions: the same positions as",
           "// dist\\gs\\MissionEatItem.txt, used when that file is missing or cannot be read. Every position is on a traffic",
           "// lane of road_kr.bin; z = lane height + %.2f (absolute). ARBITRARY positions." % SPOT_HEIGHT,
           "// Included by wire_eatitem.h inside namespace rc627::gs."]
    for mission, _, _, p in all_plans:
        out.append(f"const EatPosition kEatRoute{mission}[] = {{")
        row = []
        for s in p["spots"]:
            row.append(f"{{{fmt(s['x'])}f, {fmt(s['y'])}f, {fmt(s['z'])}f}}")
            if len(row) == 3:
                out.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            out.append("    " + ", ".join(row) + ",")
        out.append("};")
    out.append("struct EatBuiltinRoute { uint32_t mission; const EatPosition* positions; int count; };")
    out.append("const EatBuiltinRoute kEatBuiltinRoutes[] = {")
    for mission, _, _, p in all_plans:
        out.append(f"    {{{mission}, kEatRoute{mission}, {len(p['spots'])}}},")
    out.append("};")
    out.append(f"const uint32_t kEatDefaultRouteMission = {DEFAULT_MISSION};  // its route is the default definition")
    return "\n".join(out) + "\n"


def report(world, all_plans):
    print("lanes: %d in the client file; of these not in the 580 RaceAgent file (same ends, same point count): %d" % (len(world.lanes), world.same_geometry_as_server()))
    road = world.roads[71172096]
    area = abs(0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(road.outline, road.outline[1:] + road.outline[:1])))
    print("road 71172096: obj2 centre line %.0f m, obj1 perimeter %.0f m, obj1 area %.0f m2 (%.0f m wide), lanes %d" % (
        length(road.centre), length(road.outline + road.outline[:1]), area, area / length(road.centre), len(road.lanes)))
    print("\nOLD built-in positions (0.13.0-round10): distance to the road OUTLINE, to the nearest lane, to the centre line")
    rows = []
    for i, (x, y, z) in enumerate(OLD_POSITIONS):
        outline = min(project(r.outline, x, y, closed=True) for r in world.roads.values())
        lane = min((project(l.pts, x, y) for l in world.lanes if l.kind == 1), default=(0, 0, 0))
        centre = min(project(r.centre, x, y) for r in world.roads.values() if r.kind == 1 and len(r.centre) > 1)
        starts = [xy((x, y), s) for _, _, s in MISSIONS]
        rows.append((outline[0], lane[0], centre[0], z - outline[1], starts))
        print("  %2d (%8.2f %8.2f %6.2f) outline %.2f m (dz %+.2f)  lane %5.1f m (dz %+.2f)  centre %5.1f m  start 6200/1/2 %4.0f %4.0f %4.0f"
              % (i, x, y, z, outline[0], z - outline[1], lane[0], z - lane[1], centre[0], *starts))
    lane_d = sorted(r[1] for r in rows)
    print("  on the outline (<= 0.05 m): %d of %d; nearest lane: min %.1f median %.1f max %.1f m; within 2 m of a lane: %d"
          % (sum(r[0] <= 0.05 for r in rows), len(rows), lane_d[0], lane_d[len(lane_d) // 2], lane_d[-1],
             sum(d <= 2 for d in lane_d)))
    print("  distance from the mission start: 6200 max %.0f m, 6201 max %.0f m, 6202 max %.0f m; straight tour in list order %.0f m"
          % (max(r[4][0] for r in rows), max(r[4][1] for r in rows), max(r[4][2] for r in rows),
             sum(xy(a, b) for a, b in zip(OLD_POSITIONS, OLD_POSITIONS[1:]))))
    print("\nNEW routes")
    for mission, slot, start, p in all_plans:
        s = p["spots"]
        gaps = [xy(a, b) for a, b in zip([(x["x"], x["y"]) for x in s], [(x["x"], x["y"]) for x in s[1:]])]
        types = collections.Counter(spot_type(i) for i in range(len(s)))
        worst = sum((BOMB_POINTS * -1 if spot_type(i) == 2 else BASE_POINTS) for i in range(len(s)))
        print(f"mission {mission} slot {slot} start {start}: lane {p['lane'].id} of road {p['lane'].road}, "
              f"{p['start_distance']:.1f} m from the start; {p['complete_candidates']} of {p['candidates']} lanes gave all spots")
        print("  spots %d (package %d, box %d, bomb %d); route to the last spot %.0f m; first spot %.0f m (straight) from the start, last %.0f m"
              % (len(s), types[0], types[1], types[2], s[-1]["along"], xy((s[0]["x"], s[0]["y"]), start),
                 xy((s[-1]["x"], s[-1]["y"]), start)))
        print("  straight gap between neighbours: min %.1f median %.1f max %.1f m; moved spots %d (%s)"
              % (min(gaps), sorted(gaps)[len(gaps) // 2], max(gaps), p["moved"], dict(p["reasons"])))
        print("  distance to the road outline: min %.1f m; lane height - outline height: %+.2f .. %+.2f m; steepest %.1f %%; z %.2f .. %.2f"
              % (min(x["kerb_distance"] for x in s), min(x["kerb_dz"] for x in s), max(x["kerb_dz"] for x in s),
                 100 * max(x["grade"] for x in s), min(x["z"] for x in s), max(x["z"] for x in s)))
        near = []
        for x in s:
            d, pz = min((xy((x["x"], x["y"]), q), q[2]) for q in world.placements)
            if d <= 30.0:
                near.append(x["ground"] - pz)
        if near:
            print("  independent check, client vehicle placement point within 30 m of a spot (%d spots): lane height - its height %+.2f .. %+.2f m, median %+.2f"
                  % (len(near), min(near), max(near), sorted(near)[len(near) // 2]))
        sides = [x["side"] for i, x in enumerate(s) if spot_type(i) == 2]
        lane_gaps = []
        for i, x in enumerate(s):
            if spot_type(i) != 2:
                continue
            here = point_at(p["line"], x["along"])
            others = sorted(project(l.pts, here[0], here[1])[0] for l in world.roads[x["road"]].lanes if l.id != x["lane"])
            lane_gaps += [d for d in others if d > 0.5][:1]
        print("  bombs beside the lane centre: %d of %d moved (left %d, right %d, %.2f m); distance to the road outline after "
              "the move: min %.2f m; nearest other lane of the same road from the lane centre: %.2f .. %.2f m, median %.2f"
              % (p["bombs_shifted"], len(sides), sum(v > 0 for v in sides), sum(v < 0 for v in sides), BOMB_SIDE,
                 min(x["kerb_distance"] for i, x in enumerate(s) if spot_type(i) == 2),
                 min(lane_gaps), max(lane_gaps), sorted(lane_gaps)[len(lane_gaps) // 2]))
        print("  bomb indexes:", [i for i in range(len(s)) if spot_type(i) == 2], "box indexes:",
              [i for i in range(len(s)) if spot_type(i) == 1])
        print("  roads in order:", " -> ".join(str(k) for k in dict.fromkeys(l.road for l in p["chain"]
                                                                              if l.road in {x["road"] for x in s})))
        good = sum(BASE_POINTS for i in range(len(s)) if spot_type(i) != 2)
        print("  points without any combo: every good item, no bomb %d; every spot, bombs included %d (target %d)"
              % (good, worst, TARGET))
        reach = next(i for i in range(len(s)) if sum(BASE_POINTS for j in range(i + 1) if spot_type(j) != 2) >= TARGET)
        straight = sum(xy((a["x"], a["y"]), (b["x"], b["y"])) for a, b in zip(s[:reach], s[1:reach + 1]))
        print("  route length to reach the target without combo, bombs avoided: %.0f m along the lanes from the start "
              "(spot index %d, the %dth good item, %d bombs passed; %.0f m from the first spot, spot to spot); "
              "GS wants >= 300 m driven"
              % (s[reach]["along"], reach, sum(spot_type(j) != 2 for j in range(reach + 1)),
                 sum(spot_type(j) == 2 for j in range(reach + 1)), straight))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    world = World()
    all_plans = plans(world)
    if args.report:
        report(world, all_plans)
        return 0
    outputs = [(OUT_TXT, text_file(all_plans)), (OUT_INC, inc_file(all_plans))]
    if args.check:
        different = [str(path) for path, text in outputs
                     if not path.exists() or path.read_text(encoding="ascii").replace("\r\n", "\n") != text]
        print("different:" if different else "up to date", *different)
        return 1 if different else 0
    for path, text in outputs:
        path.write_bytes(text.replace("\n", "\r\n").encode("ascii"))
        print("wrote", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
