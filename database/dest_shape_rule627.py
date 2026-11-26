"""Destination shape rule (2026-11-25, ARBITRARY sizes: no original 627 KR destination data exists).

The 627 client reports a kind 1 destination only while the car STANDS STILL inside the 4 point polygon of the shape
(specs-20261125/mission-dest-arrival.md section 2.2).  The generated shapes were 12 m across the road x 8 m along it; the new ones are
ACROSS = +-8 m (width 16 m) and ALONG = +-10 m (length 20 m) around the same centre, same corner order, same z.

Corner order of tools-quest/gen_extra.py (and of the installed rows): P0 = (+p,+t) P1 = (-p,+t) P2 = (-p,-t) P3 = (+p,-t)
with t = road direction and p = across the road.  So the edge P0->P1 runs ACROSS the road (the LONG 12 m edge of the old shape) and
P0->P3 runs ALONG it (the SHORT 8 m edge).  The road direction is therefore the short side of the old shape, not the long one.
"""
import math

ACROSS = 8.0
ALONG = 10.0
OLD_SIZE = (12.0, 8.0)      # |P0P1|, |P0P3| of the generated shapes
NEW_SIZE = (2 * ACROSS, 2 * ALONG)
TOLERANCE = 0.02            # m; the points are stored with 2 decimals, a second run must change nothing


def parse(text):
    return tuple(float(v) for v in text.split())


def fmt(x, y, z):
    return f"{x:.2f} {y:.2f} {z:.2f}"


def new_corners(points):
    """points: 4 (x, y, z) in ring order P0..P3.  Returns (list of 4 new (x, y, z), problem or None)."""
    if len(points) != 4:
        return None, f"{len(points)} points"
    p0, p1, p2, p3 = points
    a = math.dist(p0[:2], p1[:2])
    b = math.dist(p0[:2], p3[:2])
    if not (any(abs(a - s[0]) < 0.1 and abs(b - s[1]) < 0.1 for s in (OLD_SIZE, NEW_SIZE))):
        return None, f"edge lengths {a:.2f} x {b:.2f}"
    ux, uy = (p1[0] - p0[0]) / a, (p1[1] - p0[1]) / a      # across the road (P0 -> P1)
    wx, wy = (p3[0] - p0[0]) / b, (p3[1] - p0[1]) / b      # along the road (P0 -> P3)
    if abs(ux * wx + uy * wy) > 0.02:
        return None, "not a right angle"
    if math.dist((p2[0], p2[1]), (p1[0] + p3[0] - p0[0], p1[1] + p3[1] - p0[1])) > 0.1:
        return None, "not a parallelogram"
    cx = sum(p[0] for p in points) / 4
    cy = sum(p[1] for p in points) / 4
    out = []
    for (su, sw), p in zip(((-1, -1), (1, -1), (1, 1), (-1, 1)), points):
        out.append((cx + su * ACROSS * ux + sw * ALONG * wx, cy + su * ACROSS * uy + sw * ALONG * wy, p[2]))
    return out, None


def same(old, new):
    return all(abs(o[0] - n[0]) <= TOLERANCE and abs(o[1] - n[1]) <= TOLERANCE for o, n in zip(old, new))
