#!/usr/bin/env python3
"""Generate the scoring reference dataset with exact rational arithmetic.

This is an independent implementation of ISSF decimal scoring used to check the C++
engine. It does not read the C++ rule-set files: ring diameters are typed in here
from the ISSF Technical Rules 2023 (rules 6.3.4.3 and 6.3.4.6), so a typo in either
place makes the tests fail.

Definition used (rule 6.3.3.1, "each full ring divided into ten equal rings"):
  * scoring radius of ring k: E_k = ring diameter / 2 + pellet radius
  * integer score: largest k with r <= E_k (touching scores higher), 0 if none
  * decimal: inside ring k the zone from E_{k+1} (or 0 for the 10 ring) to E_k is
    split into ten equal zones; the zone index counted from the outside is the tenth
  * maximum decimal 10.9
  * a point within 1e-9 mm of a line counts as on the line

All comparisons are made on squared distances with Fractions, so they are exact.

Usage: python3 generate_scoring_reference.py OUTPUT.csv
"""
import csv
import sys
from fractions import Fraction as F

TOL = F(1, 10**9)
PELLET_R = F("4.5") / 2

TARGETS = {
    "ISSF_10M_AIR_PISTOL": {
        "rings": {10: "11.5", 9: "27.5", 8: "43.5", 7: "59.5", 6: "75.5",
                  5: "91.5", 4: "107.5", 3: "123.5", 2: "139.5", 1: "155.5"},
        "inner_ten": ("touch_ring", F("5.0")),
    },
    "ISSF_10M_AIR_RIFLE": {
        "rings": {10: "0.5", 9: "5.5", 8: "10.5", 7: "15.5", 6: "20.5",
                  5: "25.5", 4: "30.5", 3: "35.5", 2: "40.5", 1: "45.5"},
        "inner_ten": ("cover_dot", F("0.5")),
    },
}


def within(r2, radius):
    """r <= radius + TOL, compared exactly on squares (radius >= 0)."""
    limit = radius + TOL
    return r2 <= limit * limit


def score(target, x, y):
    r2 = x * x + y * y
    edges = {k: F(d) / 2 + PELLET_R for k, d in target["rings"].items()}
    ring = next((k for k in range(10, 0, -1) if within(r2, edges[k])), 0)
    if ring == 0:
        return 0, 0, 0
    outer = edges[ring]
    inner = F(0) if ring == 10 else edges[ring + 1]
    width = (outer - inner) / 10
    # Largest tenth t (0..10) whose zone line outer - t*width the shot reaches.
    tenth = max(t for t in range(0, 11) if within(r2, outer - t * width))
    decimal = min(ring * 10 + tenth, 109 if ring == 10 else ring * 10 + 9)
    method, diameter = target["inner_ten"]
    if method == "touch_ring":
        inner_ten = within(r2, diameter / 2 + PELLET_R)
    else:  # cover_dot: r + dot_radius <= pellet_radius
        reach = PELLET_R - diameter / 2
        inner_ten = reach >= 0 and within(r2, reach)
    return decimal, ring, int(inner_ten)


def fmt(value):
    """Exact decimal text with up to 12 places (inputs below are chosen to fit)."""
    text = f"{float(value):.12f}"
    assert abs(F(text) - value) <= F(1, 10**12), value
    return text


def cases_for(target):
    edges = {k: F(d) / 2 + PELLET_R for k, d in target["rings"].items()}
    lines = set()
    for k in range(10, 0, -1):
        outer = edges[k]
        inner = F(0) if k == 10 else edges[k + 1]
        for t in range(0, 11):
            lines.add(outer - t * (outer - inner) / 10)
    lines.add(target["inner_ten"][1] / 2 + PELLET_R)
    lines.add(PELLET_R - target["inner_ten"][1] / 2)
    offsets = [F(0), F(1, 1000), F(-1, 1000), F(1, 10**6), F(-1, 10**6)]
    # Directions with exact unit vectors: axes and the 3-4-5 triangle in all quadrants.
    directions = [(F(1), F(0)), (F(0), F(1)), (F(-1), F(0)), (F(0), F(-1)),
                  (F(3, 5), F(4, 5)), (F(-4, 5), F(3, 5)), (F(-3, 5), F(-4, 5)), (F(4, 5), F(-3, 5))]
    seen = set()
    for i, line in enumerate(sorted(lines)):
        for off in offsets:
            r = line + off
            if r < 0:
                continue
            dx, dy = directions[i % len(directions)]
            for ux, uy in ((dx, dy), (-dy, dx)):
                point = (r * ux, r * uy)
                if point not in seen:
                    seen.add(point)
                    yield point, f"line {float(line):.6f} offset {float(off):+.6f}"
    yield (F(0), F(0)), "centre"


def main():
    out = sys.argv[1]
    rows = 0
    with open(out, "w", newline="") as handle:
        writer = csv.writer(handle, lineterminator="\n")
        writer.writerow(["rule_set", "x_mm", "y_mm", "decimal_tenths", "integer_score",
                         "inner_ten", "note"])
        for code, target in TARGETS.items():
            for (x, y), note in cases_for(target):
                sx, sy = fmt(x), fmt(y)
                # Score the exact values written to the file, not the unrounded ones.
                decimal, ring, inner = score(target, F(sx), F(sy))
                writer.writerow([code, sx, sy, decimal, ring, inner, note])
                rows += 1
    print(f"wrote {rows} cases to {out}")


if __name__ == "__main__":
    main()
