"""Derive the LuckySpotList rows of bonus-capsule-luckyspot627.sql from the TRAFFIC LANES of road_kr.bin.

    python gen-luckyspot627.py                report (evidence and check numbers), writes nothing
    python gen-luckyspot627.py --sql          print the VALUES rows
    python gen-luckyspot627.py --write-sql    replace the rows of bonus-capsule-luckyspot627.sql (both batches: INSERT and 4b UPDATE)
Reads files only (no database, no server).  Also the library of install-mission-npc-pos627.py (class LaneMap).

What was wrong before (2026-11-25, specs-20261125/native-missioneat-positions.md, sql-luckyspot-lanes.md):
  The first version took MRRoad.obj1 for the centre line of a road.  obj1 is the OUTLINE of the road area (a closed polygon
  around carriageway + pavement); so every spot stood on a kerb / pavement / building line, 4.8..15.3 m from the nearest
  traffic lane.  What the file really holds: obj2 = centre line (MRDriveWay), f1 = the traffic LANES (MRDriveWay with the key
  of the road the lane leads from/to).  A lane point is on the carriageway where the client's own traffic cars drive.

What stays (so the GS groups and the spawn counts do not change):
  SpotID 6270101..6270346, tier, RegionCode, TileX/TileY and the row count of every tile.  Only the x y of the position changes.
  luckyspot-old-outline-rows627.csv is the frozen copy of the outline-based rows; its positions are the ANCHORS of this
  generator (each new spot is the valid lane point nearest to the anchor of the same id), so the file stays reproducible
  after the SQL file has been rewritten.

Facts used (all checked, see the older header of this file in specs-20261125/sql-luckyspot-height.md):
  * A LuckySpotList row is (SpotID, tier 0..2, RegionCode, TileX, TileY, "x y z"); the GS groups rows by
    (TileX-872) | (TileY-872)<<8 | RegionCode<<16 and spawns floor(rows * LuckySpotPercentage / 100) spots per group.
  * Tile of a position = floor(coordinate / 512) + 1000 on X and on Y.
  * z is the height ABOVE THE GROUND: the 627 client (CL 0x00642BF1) ray-casts the ground at (x, y) and ADDS the packet z.
    z = SPOT_HEIGHT = 1.00 m (ARBITRARY; pick-up sphere radius 0.5 m).  The server eat check uses x and y only (GS 0x006E3180);
    the DLL (native627\\src\\gs) holds no copy of these coordinates.

Rules (ARBITRARY; the original coordinates are in no dump).  A candidate lane point is dropped when (same rules as
gen-missioneat627.py bad_place, plus the tile margin):
  junction  its lane is not a plain road lane (kind 1)            -> inside a junction / ramp / special section
  tile      its tile is not a field tile ('kr') of the client
  margin    closer than MARGIN m to the border of its tile         (float rounding could move it into the next tile)
  grade     lane steeper than MAX_GRADE
  kerb      nearer than KERB_MIN m to the outline of its road
  height    lane height and outline height differ by more than Z_AGREE (the two independent heights of the file)
  level     another road passes within OVERPASS_RADIUS m more than OVERPASS_DZ m above or below (overpass / tunnel)
  server    the point is not within 0.5 m of a lane of the 580 RaceAgent copy of road_kr.bin as well
Choice: for the spots of one tile in id order, the valid candidate (lane point every STEP m) nearest to the anchor of the id
that keeps SPACING m from every spot already chosen.  When the tile has none, the nearest valid candidate of a neighbouring
tile is taken and the row moves to that tile (listed in the report; none was needed in the run documented); when the
neighbourhood has none either, the id is listed as excluded, the report says so and --write-sql refuses (a replacement
tile would have to be chosen by hand, which changes the group sizes).
"""

import argparse
import collections
import csv
import importlib.util
import math
import re
import sys
from pathlib import Path

RUN = Path(__file__).resolve().parent


def _load_module(name, filename):
    spec = importlib.util.spec_from_file_location(name, RUN / filename)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


gm = _load_module("gen_missioneat627", "gen-missioneat627.py")   # the road reader and the lane rules

ANCHORS = RUN / "luckyspot-old-outline-rows627.csv"
SQL_FILE = RUN / "bonus-capsule-luckyspot627.sql"

FIRST_ID, EXPECTED = 6270101, 246
SPOT_HEIGHT = 1.00         # metres above the ground (ARBITRARY)
MARGIN = 20.0              # m from the tile border
SPACING = 25.0             # m between two spots (ARBITRARY)
STEP = 3.0                 # m between candidate points along a lane
SERVER_TOLERANCE = 0.5     # m to a lane of the RaceAgent copy
LANE_HALF = 1.75           # m, half width of a lane (ARBITRARY, only used to talk about "lane edge")
TILE = gm.TILE
ROW = re.compile(r"\((\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*N'([^']*)'\)")


def tile_of(value):
    return int(math.floor(value / TILE)) + 1000


def inside(polygon, x, y):
    """Ray casting: is (x, y) inside the closed polygon (points with x, y, ...)."""
    hit, n = False, len(polygon)
    for i in range(n):
        a, b = polygon[i], polygon[(i + 1) % n]
        if (a[1] > y) != (b[1] > y) and x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]:
            hit = not hit
    return hit


class SegmentIndex:
    """Nearest-point search over the segments of lanes (cells of 100 m)."""

    def __init__(self, lanes):
        self.cells = collections.defaultdict(list)
        for lane in lanes:
            for a, b in zip(lane.pts, lane.pts[1:]):
                for cx in range(int(min(a[0], b[0]) // 100), int(max(a[0], b[0]) // 100) + 1):
                    for cy in range(int(min(a[1], b[1]) // 100), int(max(a[1], b[1]) // 100) + 1):
                        self.cells[(cx, cy)].append((lane, a, b))

    def nearest(self, x, y, rings=2):
        """(distance, lane, (qx, qy, qz)) of the lane point nearest to (x, y); distance 1e9 when none within the cells."""
        best, cx, cy = (1e9, None, None), int(x // 100), int(y // 100)
        for i in range(-rings, rings + 1):
            for j in range(-rings, rings + 1):
                for lane, a, b in self.cells.get((cx + i, cy + j), ()):
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    span = dx * dx + dy * dy
                    t = 0.0 if span == 0 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / span))
                    q = (a[0] + t * dx, a[1] + t * dy, a[2] + t * (b[2] - a[2]))
                    d = math.hypot(x - q[0], y - q[1])
                    if d < best[0]:
                        best = (d, lane, q)
        return best


class LaneMap:
    """The lanes of the 627 client's road_kr.bin with the placement rules of gen-missioneat627.py."""

    def __init__(self, world=None):
        self.world = world or gm.World()
        w = self.world
        self.plain = [l for l in w.lanes if l.kind == 1]
        self.plain_index = SegmentIndex(self.plain)
        self.all_index = SegmentIndex(w.lanes)
        server_lanes = [l for r in w.server_roads.values() for l in r.lanes]
        self.server_index = SegmentIndex(server_lanes)
        self.points = collections.defaultdict(list)    # 100 m cell -> [(x, y, z, lane, grade)] of plain lanes
        for lane in self.plain:
            for a, b in zip(lane.pts, lane.pts[1:]):
                span = gm.xy(a, b)
                if span == 0:
                    continue
                grade = abs(b[2] - a[2]) / span
                count = max(1, int(span // STEP))
                for i in range(count + (1 if lane.pts[-1] is b else 0)):
                    t = i / count
                    x, y, z = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
                    self.points[(int(x // 100), int(y // 100))].append((x, y, z, lane, grade))

    def points_near(self, x, y, radius):
        reach, cx, cy = int(radius // 100) + 1, int(x // 100), int(y // 100)
        out = []
        for i in range(-reach, reach + 1):
            for j in range(-reach, reach + 1):
                for p in self.points.get((cx + i, cy + j), ()):
                    d = math.hypot(p[0] - x, p[1] - y)
                    if d <= radius:
                        out.append((d, p))
        out.sort(key=lambda dp: (dp[0], dp[1][0], dp[1][1]))
        return out

    def why_bad(self, p, margin=False):
        """None when the lane point p = (x, y, z, lane, grade) is a good place, else the reason (see the module header)."""
        if margin:
            x, y = p[0], p[1]
            tx, ty = tile_of(x), tile_of(y)
            if min(x - (tx - 1000) * TILE, (tx - 999) * TILE - x, y - (ty - 1000) * TILE, (ty - 999) * TILE - y) < MARGIN:
                return "margin"
        why = gm.bad_place(self.world, p)
        if why is not None:
            return why
        if self.server_index.nearest(p[0], p[1], rings=1)[0] > SERVER_TOLERANCE:
            return "server"
        return None

    def lane_distance(self, x, y):
        """Distance to the nearest plain-lane centre line, the nearest lane of any kind, the nearest lane of the 580 copy."""
        return (self.plain_index.nearest(x, y, rings=3)[0], self.all_index.nearest(x, y, rings=3)[0],
                self.server_index.nearest(x, y, rings=3)[0])


def read_anchors():
    rows = []
    for r in csv.DictReader(open(ANCHORS, encoding="utf-8")):
        x, y, _ = (float(v) for v in r["Position"].split())
        rows.append({"id": int(r["SpotID"]), "tier": int(r["Tier"]), "region": int(r["RegionCode"]),
                     "tile": (int(r["TileX"]), int(r["TileY"])), "x": x, "y": y})
    if len(rows) != EXPECTED or rows[0]["id"] != FIRST_ID:
        raise SystemExit(f"{ANCHORS.name}: expected {EXPECTED} rows from {FIRST_ID}")
    return rows


def build(lanemap=None):
    lm = lanemap or LaneMap()
    anchors = read_anchors()
    picked, rows = [], []
    rejected, unused = collections.Counter(), []
    verdict = {}          # (x, y) -> reason cache per candidate point

    def check(p):
        key = (round(p[0], 3), round(p[1], 3), p[3].id)
        if key not in verdict:
            verdict[key] = lm.why_bad(p, margin=True)
            if verdict[key]:
                rejected[verdict[key]] += 1
        return verdict[key]

    def choose(anchor, tiles):
        for d, p in lm.points_near(anchor["x"], anchor["y"], 400.0):
            if (tile_of(p[0]), tile_of(p[1])) not in tiles:
                continue
            if any(math.hypot(p[0] - q[0], p[1] - q[1]) < SPACING for q in picked):
                rejected["spacing"] += 1
                continue
            if check(p) is None:
                return d, p
        return None

    for a in anchors:
        tx, ty = a["tile"]
        found = choose(a, {a["tile"]})
        moved_tile = None
        if found is None:
            neighbours = {(tx + i, ty + j) for i in (-1, 0, 1) for j in (-1, 0, 1)} - {a["tile"]}
            found = choose(a, neighbours)
            if found is not None:
                moved_tile = (tile_of(found[1][0]), tile_of(found[1][1]))
        if found is None:
            unused.append(a["id"])
            continue
        d, p = found
        picked.append(p)
        tile = moved_tile or a["tile"]
        text = f"{p[0]:.2f} {p[1]:.2f} {SPOT_HEIGHT:.2f}"
        x, y = (float(v) for v in text.split()[:2])
        plain, anyk, server = lm.lane_distance(x, y)
        rows.append({"id": a["id"], "tier": a["tier"], "region": a["region"], "tile": tile, "pos": text, "x": x, "y": y,
                     "anchor": (a["x"], a["y"]), "shift": d, "lane": p[3].id, "road": p[3].road, "ground": p[2],
                     "plain_d": plain, "any_d": anyk, "server_d": server, "moved_tile": moved_tile,
                     "old_lane_d": lm.lane_distance(a["x"], a["y"])[1]})
    # the same candidates rated in full for the report: every plain-lane point of the used tiles, by reason
    tiles = {r["tile"] for r in rows} | {a["tile"] for a in anchors}
    total, bad = collections.Counter(), collections.Counter()
    for key, pts in lm.points.items():
        for p in pts:
            t = (tile_of(p[0]), tile_of(p[1]))
            if t not in tiles:
                continue
            total[t] += 1
            why = lm.why_bad(p, margin=True)
            if why:
                bad[(t, why)] += 1
    return rows, {"rejected_on_the_way": rejected, "unused": unused, "tile_total": total, "tile_bad": bad,
                  "anchors": anchors}


def sql_rows(rows):
    return [f"        ({r['id']}, {r['tier']}, {r['region']}, {r['tile'][0]}, {r['tile'][1]}, N'{r['pos']}')" for r in rows]


def write_sql(rows):
    text = SQL_FILE.read_bytes().decode("utf-8")
    new = {r["id"]: line for r, line in zip(rows, sql_rows(rows))}
    seen = set()

    def swap(match):
        sid = int(match.group(1))
        if sid not in new:
            raise SystemExit(f"{SQL_FILE.name}: row {sid} has no new position")
        seen.add(sid)
        return new[sid].strip()

    out = ROW.sub(lambda m: swap(m) if FIRST_ID <= int(m.group(1)) < FIRST_ID + EXPECTED else m.group(0), text)
    counts = collections.Counter(int(m.group(1)) for m in ROW.finditer(text) if FIRST_ID <= int(m.group(1)) < FIRST_ID + EXPECTED)
    if seen != set(new) or set(counts.values()) != {2}:
        raise SystemExit(f"{SQL_FILE.name}: every row must appear exactly twice (INSERT + UPDATE batch): {sorted(set(counts.values()))}")
    SQL_FILE.write_bytes(out.encode("utf-8"))
    print(f"rewrote {len(seen)} rows x 2 batches in {SQL_FILE}")


def report(rows, info):
    print("rows", len(rows), "of", EXPECTED, "; excluded ids (no valid point in tile or neighbours):", info["unused"] or "none")
    print("rows moved to another tile:", [(r["id"], r["tile"]) for r in rows if r["moved_tile"]] or "none")
    tiles = collections.Counter(r["tile"] for r in rows)
    anchor_tiles = collections.Counter(a["tile"] for a in info["anchors"])
    print("tiles", len(tiles), "; same row count per tile as before:", tiles == anchor_tiles)
    print("\ndistance to the nearest traffic lane centre line (any kind), new rows: max %.3f m, median %.3f m"
          % (max(r["any_d"] for r in rows), sorted(r["any_d"] for r in rows)[len(rows) // 2]))
    print("distance to the nearest PLAIN lane (kind 1): max %.3f m ; to the 580 RaceAgent copy lanes: max %.3f m"
          % (max(r["plain_d"] for r in rows), max(r["server_d"] for r in rows)))
    old = sorted(r["old_lane_d"] for r in rows)
    print("OLD (outline) rows, distance to the nearest lane: min %.1f median %.1f max %.1f m" % (old[0], old[len(old) // 2], old[-1]))
    shift = sorted(r["shift"] for r in rows)
    print("shift from the old position: min %.1f median %.1f max %.1f m" % (shift[0], shift[len(shift) // 2], shift[-1]))
    print("height: lane ground z %.2f .. %.2f ; packet z = %.2f" % (min(r["ground"] for r in rows), max(r["ground"] for r in rows), SPOT_HEIGHT))
    gaps = [math.hypot(a["x"] - b["x"], a["y"] - b["y"]) for i, a in enumerate(rows) for b in rows[i + 1:]]
    print("minimum distance between any two spots: %.1f m (SPACING %.0f)" % (min(gaps), SPACING))
    wrong_tile = [r["id"] for r in rows if (tile_of(r["x"]), tile_of(r["y"])) != r["tile"]]
    print("rows whose position is not in the tile of the row:", wrong_tile or "none")
    print("\ncandidates dropped on the way to the 246 choices:", dict(info["rejected_on_the_way"]))
    print("all plain-lane candidate points (every %.0f m) of the used tiles: %d, valid %d" %
          (STEP, sum(info["tile_total"].values()), sum(info["tile_total"].values()) - sum(info["tile_bad"].values())))
    reasons = collections.Counter()
    for (t, why), n in info["tile_bad"].items():
        reasons[why] += n
    print("  dropped by reason:", dict(reasons))
    print("\ntile: rows / candidates / valid")
    for tile in sorted(tiles):
        bad = sum(n for (t, _), n in info["tile_bad"].items() if t == tile)
        print(" ", tile, tiles[tile], info["tile_total"][tile], info["tile_total"][tile] - bad)
    print("\ntiers", dict(collections.Counter(r["tier"] for r in rows)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sql", action="store_true", help="print the VALUES rows")
    parser.add_argument("--write-sql", action="store_true", help="rewrite the rows in bonus-capsule-luckyspot627.sql")
    args = parser.parse_args()
    rows, info = build()
    if info["unused"] or any(r["moved_tile"] for r in rows):
        print("WARNING: not every row stayed in its tile, see the report", file=sys.stderr)
    if args.sql:
        print(",\n".join(sql_rows(rows)))
    elif args.write_sql:
        if info["unused"]:
            raise SystemExit(f"ids without a valid point: {info['unused']}")
        write_sql(rows)
    else:
        report(rows, info)


if __name__ == "__main__":
    main()
