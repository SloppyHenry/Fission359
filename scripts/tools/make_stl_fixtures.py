#!/usr/bin/env python3
# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the 20 STL files of the import catalogue and what is expected of each (AP-4.1c).

All shapes are calculated here, nothing comes from elsewhere. The broken files are made from
clean shapes in the ways real files are broken. The expected volumes are worked out here from the
clean shape, not by the program under test.
Usage: make_stl_fixtures.py [folder]   (default: tests/fixtures/stl)
"""

import json
import math
import struct
import sys
from pathlib import Path

TAU = 2.0 * math.pi


def f32(value):
    """The nearest number an STL file can hold."""
    return struct.unpack("<f", struct.pack("<f", value))[0]


def ring(count, make):
    return [make(TAU * i / count) for i in range(count)]


def quad(a, b, c, d):
    return [(a, b, c), (a, c, d)]


def box(size, at=(0.0, 0.0, 0.0)):
    x0, y0, z0 = at
    x1, y1, z1 = x0 + size[0], y0 + size[1], z0 + size[2]
    p = [(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
    return (quad(p[0], p[2], p[3], p[1]) + quad(p[4], p[5], p[7], p[6]) + quad(p[0], p[1], p[5], p[4])
            + quad(p[2], p[6], p[7], p[3]) + quad(p[0], p[4], p[6], p[2]) + quad(p[1], p[3], p[7], p[5]))


def skin(rings, closed):
    """The surface between rings of points; `closed`: the last ring meets the first."""
    out = []
    n = len(rings[0])
    for k in range(len(rings) if closed else len(rings) - 1):
        low, high = rings[k], rings[(k + 1) % len(rings)]
        for i in range(n):
            j = (i + 1) % n
            out += quad(low[i], low[j], high[j], high[i])
    return out


def cap(points, middle, up):
    n = len(points)
    return [(middle, points[i], points[(i + 1) % n]) if up else (middle, points[(i + 1) % n], points[i])
            for i in range(n)]


def column(rings, bottom, top):
    return cap(rings[0], bottom, False) + skin(rings, False) + cap(rings[-1], top, True)


def sphere(radius, around, along):
    rings = []
    for k in range(1, along):
        angle = math.pi * k / along
        z, r = -radius * math.cos(angle), radius * math.sin(angle)
        rings.append(ring(around, lambda a, r=r, z=z: (r * math.cos(a), r * math.sin(a), z)))
    return column(rings, (0.0, 0.0, -radius), (0.0, 0.0, radius))


def torus(radius, thickness, around, across):
    # Around the ring against the clock, across it so that the skin faces outwards.
    rings = [[((radius + thickness * math.cos(b)) * math.cos(a), (radius + thickness * math.cos(b)) * math.sin(a),
               thickness * math.sin(b)) for a in (TAU * i / around for i in range(around))]
             for b in (TAU * k / across for k in range(across))]
    return skin(rings, True)


def gear_outline(teeth, inner, outer):
    out = []
    for i in range(teeth * 4):
        r = outer if i % 4 in (1, 2) else inner
        a = TAU * i / (teeth * 4)
        out.append((r * math.cos(a), r * math.sin(a)))
    return out


def gear(teeth, inner, outer, height, layers=1, twist=0.0):
    rings = []
    for k in range(layers + 1):
        turn = twist * k / layers
        c, s = math.cos(turn), math.sin(turn)
        rings.append([(x * c - y * s, x * s + y * c, height * k / layers) for x, y in gear_outline(teeth, inner, outer)])
    return column(rings, (0.0, 0.0, 0.0), (0.0, 0.0, height))


def pipe(inner, outer, height, around):
    def at(r, z):
        return ring(around, lambda a: (r * math.cos(a), r * math.sin(a), z))
    return skin([at(outer, 0.0), at(outer, height), at(inner, height), at(inner, 0.0)], True)


def vase(around, layers):
    def at(r, z):
        return ring(around, lambda a: (r * math.cos(a), r * math.sin(a), z))
    outside = [(20 + 8 * math.sin(3.0 * k / layers), 60.0 * k / layers) for k in range(layers + 1)]
    inside = [(r - 2.0, max(z, 2.0)) for r, z in reversed(outside) if z == 0.0 or z > 2.0]
    return (cap(at(*outside[0]), (0.0, 0.0, 0.0), False) + skin([at(r, z) for r, z in outside + inside], False)
            + cap(at(*inside[-1]), (0.0, 0.0, 2.0), True))


def sweep(path, radius, across, closed):
    """A round wire along a path of points."""
    rings = []
    n = len(path)
    normal = (0.0, 0.0, 1.0)
    for i in range(n):
        a = path[(i - 1) % n if closed else max(i - 1, 0)]
        b = path[(i + 1) % n if closed else min(i + 1, n - 1)]
        t = [b[k] - a[k] for k in range(3)]
        length = math.sqrt(sum(v * v for v in t))
        t = [v / length for v in t]
        side = (t[1] * normal[2] - t[2] * normal[1], t[2] * normal[0] - t[0] * normal[2],
                t[0] * normal[1] - t[1] * normal[0])
        length = math.sqrt(sum(v * v for v in side))
        side = [v / length for v in side]
        up = (side[1] * t[2] - side[2] * t[1], side[2] * t[0] - side[0] * t[2], side[0] * t[1] - side[1] * t[0])
        rings.append([tuple(path[i][k] + radius * (math.cos(w) * side[k] + math.sin(w) * up[k]) for k in range(3))
                      for w in (TAU * j / across for j in range(across))])
    out = skin(rings, closed)
    if not closed:
        out += cap(rings[0], path[0], False) + cap(rings[-1], path[-1], True)
    return out if volume(out) > 0 else flipped(out)


def knot(steps):
    def at(a):
        r = 12.0 + 4.0 * math.cos(3 * a)
        return (r * math.cos(2 * a), r * math.sin(2 * a), 4.0 * math.sin(3 * a))
    return [at(TAU * i / steps) for i in range(steps)]


def helix(turns, steps):
    return [(10 * math.cos(TAU * turns * i / steps), 10 * math.sin(TAU * turns * i / steps), 6.0 * turns * i / steps)
            for i in range(steps + 1)]


def relief(cells, size):
    def height(i, j):
        return 4.0 + 1.5 * math.sin(i * 0.35) * math.cos(j * 0.27) + 0.8 * math.sin(i * 0.11 + j * 0.19)
    step = size / cells
    top = [[(i * step, j * step, height(i, j)) for j in range(cells + 1)] for i in range(cells + 1)]
    low = [[(i * step, j * step, 0.0) for j in range(cells + 1)] for i in range(cells + 1)]
    out = []
    for i in range(cells):
        for j in range(cells):
            out += quad(top[i][j], top[i + 1][j], top[i + 1][j + 1], top[i][j + 1])
            out += quad(low[i][j], low[i][j + 1], low[i + 1][j + 1], low[i + 1][j])
        out += quad(low[i][0], low[i + 1][0], top[i + 1][0], top[i][0])
        out += quad(low[i + 1][cells], low[i][cells], top[i][cells], top[i + 1][cells])
        out += quad(low[0][i + 1], low[0][i], top[0][i], top[0][i + 1])
        out += quad(low[cells][i], low[cells][i + 1], top[cells][i + 1], top[cells][i])
    return out


def flipped(triangles):
    return [(a, c, b) for a, b, c in triangles]


def volume(triangles):
    total = 0.0
    for a, b, c in triangles:
        a, b, c = (tuple(f32(v) for v in p) for p in (a, b, c))
        total += (a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2])
                  + a[2] * (b[0] * c[1] - b[1] * c[0]))
    return total / 6.0


def normal(a, b, c):
    u = [b[k] - a[k] for k in range(3)]
    v = [c[k] - a[k] for k in range(3)]
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    length = math.sqrt(sum(x * x for x in n)) or 1.0
    return tuple(x / length for x in n)


def binary(triangles):
    out = bytearray(b"Fission359 test shape".ljust(80, b" "))
    out += struct.pack("<I", len(triangles))
    for a, b, c in triangles:
        out += struct.pack("<12fH", *normal(a, b, c), *a, *b, *c, 0)
    return bytes(out)


def text(solids):
    lines = []
    for name, triangles in solids:
        lines.append(f"solid {name}")
        for triangle in triangles:
            lines.append("  facet normal {:.6e} {:.6e} {:.6e}".format(*normal(*triangle)))
            lines.append("    outer loop")
            lines += ["      vertex {:.8e} {:.8e} {:.8e}".format(*(f32(v) for v in p)) for p in triangle]
            lines += ["    endloop", "  endfacet"]
        lines.append(f"endsolid {name}")
    return ("\n".join(lines) + "\n").encode("ascii")


def catalogue():
    """name -> (bytes, expected)"""
    files = {}

    def good(name, triangles, data=None, bodies=1):
        files[name] = (data or binary(triangles), {"result": "imported", "bodies": bodies, "volume": volume(triangles)})

    def repaired(name, triangles, expected_volume, **counts):
        files[name] = (binary(triangles),
                       {"result": "repaired", "bodies": 1, "volume": expected_volume, "repairs": counts})

    def refused(name, data, code, count=0):
        files[name] = (data, {"result": "refused", "code": code, "count": count})

    ball = sphere(15.0, 48, 24)
    wheel = gear(18, 16.0, 20.0, 8.0)
    donut = torus(20.0, 5.0, 64, 24)
    good("01_cube.stl", box((20.0, 20.0, 20.0)))
    good("02_ball.stl", ball)
    good("03_ring.stl", donut)
    good("04_gear.stl", wheel)
    tube = pipe(6.0, 10.0, 30.0, 40)
    good("05_pipe_text.stl", tube, text([("pipe", tube)]))
    good("06_vase.stl", vase(60, 30))
    good("07_twisted_column.stl", gear(6, 9.0, 12.0, 60.0, 40, 2.0))
    good("08_knot.stl", sweep(knot(240), 1.5, 16, True))
    good("09_spring.stl", sweep(helix(5, 300), 1.2, 14, False))
    good("10_hollow_cube.stl", box((20.0, 20.0, 20.0)) + flipped(box((12.0, 12.0, 12.0), (4.0, 4.0, 4.0))))
    lid, pot = box((30.0, 30.0, 3.0), (40.0, 0.0, 0.0)), box((30.0, 30.0, 20.0))
    good("11_two_solids_text.stl", lid + pot, text([("lid", lid), ("pot", pot)]), 2)
    good("12_relief.stl", relief(48, 60.0))

    # Broken on purpose, each in one of the ways real files are.
    holes = [t for i, t in enumerate(wheel) if i not in (72 + 20, 72 + 60, 72 + 61)]
    repaired("13_gear_with_gaps.stl", holes, volume(wheel), closedGaps=2)
    turned = [flipped([t])[0] if i % 7 == 3 else t for i, t in enumerate(ball)]
    repaired("14_ball_turned_triangles.stl", turned, volume(ball), turned=sum(i % 7 == 3 for i in range(len(ball))))
    repaired("15_ring_doubled_triangles.stl", donut + donut[::10], volume(donut), removed=len(donut[::10]))
    long, wide = box((40.0, 10.0, 10.0)), box((10.0, 40.0, 6.0), (15.0, -15.0, 2.0))
    repaired("16_crossing_bars.stl", long + wide, 4000.0 + 2400.0 - 600.0, merged=1)
    loose = [tuple((p[0] + (1e-5 if i in (0, 1) and p[2] == 20.0 else 0.0), p[1], p[2]) if p[0] == 20.0 else p for p in t)
             for i, t in enumerate(box((20.0, 20.0, 20.0))[2:4] + box((20.0, 20.0, 20.0))[:2]
                                   + box((20.0, 20.0, 20.0))[4:])]
    repaired("17_cube_loose_points.stl", loose, 8000.0, joinedPoints=2)
    fin = [((0.0, 0.0, 0.0), (20.0, 0.0, 0.0), (10.0, -10.0, -10.0))]
    refused("18_cube_with_fin.stl", binary(box((20.0, 20.0, 20.0)) + fin), "tangled", 1)
    shell = [ring(120, lambda a, z=z: (15 * math.cos(a), 15 * math.sin(a), z)) for z in (0.0, 10.0, 20.0)]
    refused("19_open_tube.stl", binary(skin(shell, False)), "open", 2)
    refused("20_cut_off.stl", binary(ball)[:-1234], "unreadable")
    return files


def main():
    root = Path(__file__).resolve().parents[2]
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "tests/fixtures/stl"
    expected = {}
    for name, (data, result) in sorted(catalogue().items()):
        if result.get("volume", 1.0) <= 0.0:
            sys.exit(f"{name}: the shape is inside out")
        (folder / name).write_bytes(data)
        expected[name] = result
    (folder / "expected.json").write_text(json.dumps(expected, indent=2) + "\n", encoding="utf-8")
    print(f"{len(expected)} files in {folder}")


if __name__ == "__main__":
    main()
