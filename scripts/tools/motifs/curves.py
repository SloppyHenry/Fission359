# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Flat areas with curved outlines: shapes, strokes, and joining and cutting them.

Points are complex numbers, x to the right and y up. An `Area` is a list of closed loops of cubic
Bezier curves (p0, p1, p2, p3); what lies inside is to the left. Joining and cutting keeps the
curves: they are divided where they cross, and the pieces with the inside on one side only stay.
"""

import cmath
import math

EPS = 1e-7
SAME = 5e-4     # points nearer than this are one
ASIDE = 2e-4    # how far beside a curve is looked for the inside


def lerp(a, b, t):
    return a + (b - a) * t


def line_seg(a, b):
    return (a, lerp(a, b, 1 / 3), lerp(a, b, 2 / 3), b)


def is_line(s):
    d = s[3] - s[0]
    n = abs(d)
    if n < EPS:
        return True
    return all(abs(((p - s[0]) * d.conjugate()).imag) / n < 1e-6 for p in s[1:3])


def at(s, t):
    u = 1 - t
    return u * u * u * s[0] + 3 * u * u * t * s[1] + 3 * u * t * t * s[2] + t * t * t * s[3]


def slope(s, t):
    u = 1 - t
    d = 3 * (u * u * (s[1] - s[0]) + 2 * u * t * (s[2] - s[1]) + t * t * (s[3] - s[2]))
    if abs(d) < 1e-9:
        d = s[3] - s[0]
    return d


def split(s, t):
    a, b, c = lerp(s[0], s[1], t), lerp(s[1], s[2], t), lerp(s[2], s[3], t)
    d, e = lerp(a, b, t), lerp(b, c, t)
    f = lerp(d, e, t)
    return (s[0], a, d, f), (f, e, c, s[3])


def part(s, t0, t1):
    if t0 > 0:
        s = split(s, t0)[1]
        t1 = (t1 - t0) / (1 - t0)
    return split(s, t1)[0] if t1 < 1 else s


def box(s):
    xs, ys = [p.real for p in s], [p.imag for p in s]
    return min(xs), min(ys), max(xs), max(ys)


def _steps(s):
    """How many straight pieces come within about 0.005 of the curve."""
    if is_line(s):
        return 1
    bow = max(abs(s[0] - 2 * s[1] + s[2]), abs(s[1] - 2 * s[2] + s[3]))
    return min(3 + math.ceil(math.sqrt(0.75 * bow / 0.005)), 60)


def _crossings(a, b, fa, fb):
    """Parameters (t, u) where two curves cross; fa and fb are their points at even steps."""
    found = []
    na, nb = len(fa) - 1, len(fb) - 1
    for i in range(na):
        p, r = fa[i], fa[i + 1] - fa[i]
        x0, x1 = sorted((p.real, fa[i + 1].real))
        y0, y1 = sorted((p.imag, fa[i + 1].imag))
        for k in range(nb):
            q, e = fb[k], fb[k + 1]
            if (max(q.real, e.real) < x0 - 0.05 or min(q.real, e.real) > x1 + 0.05
                    or max(q.imag, e.imag) < y0 - 0.05 or min(q.imag, e.imag) > y1 + 0.05):
                continue
            w = e - q
            cross = (r.conjugate() * w).imag
            if abs(cross) < 1e-12:
                continue
            t = ((q - p).conjugate() * w).imag / cross
            u = ((q - p).conjugate() * r).imag / cross
            if not (-0.2 <= t <= 1.2 and -0.2 <= u <= 1.2):
                continue
            t, u = (i + t) / na, (k + u) / nb
            for _ in range(20):
                gap = at(b, u) - at(a, t)
                if abs(gap) < 1e-12:
                    break
                da, db = slope(a, t), slope(b, u)
                cross = (da.conjugate() * db).imag
                if abs(cross) < 1e-9:
                    break
                t += (gap.conjugate() * db).imag / cross
                u += (gap.conjugate() * da).imag / cross
                if not (-0.5 < t < 1.5 and -0.5 < u < 1.5):
                    break
            da, db = slope(a, min(max(t, 0), 1)), slope(b, min(max(u, 0), 1))
            if abs((da.conjugate() * db).imag) < 2e-3 * abs(da) * abs(db):
                continue  # they only touch
            if (-EPS <= t <= 1 + EPS and -EPS <= u <= 1 + EPS
                    and abs(at(a, min(max(t, 0), 1)) - at(b, min(max(u, 0), 1))) < 1e-6
                    and all(abs(t - o[0]) + abs(u - o[1]) > 1e-6 for o in found)):
                found.append((min(max(t, 0.0), 1.0), min(max(u, 0.0), 1.0)))
    return found


def _nearest(s, p, points):
    """The parameter of a point that lies on the curve, or None."""
    n = len(points) - 1
    best = min(range(n), key=lambda i: abs(points[i] - p) + abs(points[i + 1] - p))
    t = (best + 0.5) / n
    for _ in range(12):
        d = slope(s, t)
        step = ((p - at(s, t)) * d.conjugate()).real / (abs(d) ** 2 + 1e-18)
        t = min(max(t + step, 0.0), 1.0)
        if abs(step) < 1e-12:
            break
    return t if abs(at(s, t) - p) < SAME else None


class _Rows:
    """Counts how often loops wind round a point, exactly along the curves."""

    def __init__(self, loops):
        self.pieces = []
        for loop in loops:
            for s in loop:
                if is_line(s):
                    self._add(s, True)
                    continue
                a = -s[0].imag + 3 * s[1].imag - 3 * s[2].imag + s[3].imag
                b = 2 * (s[0].imag - 2 * s[1].imag + s[2].imag)
                c = s[1].imag - s[0].imag
                roots = []
                if abs(a) > 1e-12:
                    d = b * b - 4 * a * c
                    if d > 0:
                        d = math.sqrt(d)
                        roots = [(-b - d) / (2 * a), (-b + d) / (2 * a)]
                elif abs(b) > 1e-12:
                    roots = [-c / b]
                cuts = [0.0] + sorted(t for t in roots if 1e-6 < t < 1 - 1e-6) + [1.0]
                for t0, t1 in zip(cuts, cuts[1:]):
                    self._add(part(s, t0, t1), False)

    def _add(self, s, straight):
        x0, _, x1, _ = box(s)
        self.pieces.append((s[0].imag, s[3].imag, x0, x1, s, straight))

    def winding(self, p):
        x, y, total = p.real, p.imag, 0
        for ya, yb, x0, x1, s, straight in self.pieces:
            if (ya <= y) == (yb <= y) or x > x1:
                continue
            if x >= x0:
                if straight:
                    cut = s[0].real + (y - ya) / (yb - ya) * (s[3].real - s[0].real)
                else:
                    low, high = 0.0, 1.0
                    for _ in range(40):
                        mid = (low + high) / 2
                        if (at(s, mid).imag <= y) == (ya <= y):
                            low = mid
                        else:
                            high = mid
                    cut = at(s, low).real
                if x >= cut:
                    continue
            total += 1 if yb > ya else -1
        return total


def combine(areas, inside):
    """The area of all points for which inside([is it in the first area, ...]) holds."""
    last = None
    for attempt in range(8):
        # Outlines that lie on each other for a part of their way may not be told apart. Then each
        # area is moved by a hair (up to 0.02 of a drawing 100 wide), always the same way.
        moved = [a.map(lambda p, d=cmath.rect(0.003 * attempt, 1.3 + 2.4 * i): p + d) if attempt else a
                 for i, a in enumerate(areas)]
        try:
            return _combine(moved, inside)
        except Gap as gap:
            last = gap
    raise last


class Gap(ValueError):
    pass


def _combine(areas, inside):
    segs = [s for a in areas for loop in a.loops for s in loop if abs(s[3] - s[0]) > EPS
            or not is_line(s)]
    points = [[at(s, i / _steps(s)) for i in range(_steps(s) + 1)] for s in segs]
    boxes = [box(s) for s in segs]
    cuts = [[] for _ in segs]
    order = sorted(range(len(segs)), key=lambda i: boxes[i][0])
    for n, i in enumerate(order):
        for k in order[n + 1:]:
            if boxes[k][0] > boxes[i][2] + SAME:
                break
            if boxes[k][1] > boxes[i][3] + SAME or boxes[k][3] < boxes[i][1] - SAME:
                continue
            for t, u in _crossings(segs[i], segs[k], points[i], points[k]):
                cuts[i].append(t)
                cuts[k].append(u)
            for x, y in ((i, k), (k, i)):  # an end of one on the other: outlines that share a way
                for p in (segs[y][0], segs[y][3]):
                    if (boxes[x][0] - SAME < p.real < boxes[x][2] + SAME
                            and boxes[x][1] - SAME < p.imag < boxes[x][3] + SAME):
                        t = _nearest(segs[x], p, points[x])
                        if t is not None:
                            cuts[x].append(t)
    rows = [_Rows(a.loops) for a in areas]

    def holds(p):
        return inside([r.winding(p) != 0 for r in rows])

    kept, seen = [], {}
    for s, ts in zip(segs, cuts):
        ts = sorted([0.0, 1.0] + ts)
        clean = [0.0]
        for t in ts[1:]:
            if abs(at(s, t) - at(s, clean[-1])) > 1e-3 or (t == 1.0 and clean == [0.0]):
                clean.append(t)
        clean[-1] = 1.0  # a crossing right beside an end is that end
        for t0, t1 in zip(clean, clean[1:]):
            piece = part(s, t0, t1)
            if t0 == 0.0 and t1 == 1.0:
                piece = s
            middle, way = at(piece, 0.5), slope(piece, 0.5)
            aside = way / abs(way) * 1j * ASIDE
            left, right = holds(middle + aside), holds(middle - aside)
            if left == right:
                continue
            if right:
                piece = piece[::-1]
            spot = (int(middle.real // 1), int(middle.imag // 1))
            if any(abs(middle - m) + abs(piece[0] - p) + abs(piece[3] - q) < 4e-3
                   for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                   for p, m, q in seen.get((spot[0] + dx, spot[1] + dy), [])):
                continue  # two outlines that share a way
            seen.setdefault(spot, []).append((piece[0], middle, piece[3]))
            kept.append(piece)
    return Area(_chain(kept))


def _chain(pieces):
    cell = 0.002
    starts = {}
    for i, s in enumerate(pieces):
        starts.setdefault((round(s[0].real / cell), round(s[0].imag / cell)), []).append(i)
    used = [False] * len(pieces)
    loops = []

    def following(p, way):
        x, y = round(p.real / cell), round(p.imag / cell)
        best, turn = None, None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for i in starts.get((x + dx, y + dy), []):
                    if used[i] or abs(pieces[i][0] - p) > cell:
                        continue
                    a = cmath.phase(slope(pieces[i], 0.001) / way)  # the sharpest turn to the left
                    if best is None or a > turn:
                        best, turn = i, a
        return best

    for first in range(len(pieces)):
        if used[first]:
            continue
        used[first] = True
        loop = [pieces[first]]
        while abs(loop[-1][3] - loop[0][0]) > cell:
            i = following(loop[-1][3], slope(loop[-1], 0.999))
            if i is None:
                raise Gap("an outline has a gap at %.4f, %.4f" % (loop[-1][3].real, loop[-1][3].imag))
            used[i] = True
            s = pieces[i]
            loop.append((loop[-1][3], s[1], s[2], s[3]))
        s = loop[-1]
        loop[-1] = (s[0], s[1], s[2], loop[0][0])
        if abs(loop_area(loop)) > 1e-3:
            loops.append(_joined(loop))
    return loops


def _joined(loop):
    """Straight pieces on one line become one again."""
    out = []
    for s in loop:
        if (out and is_line(s) and is_line(out[-1]) and is_line((out[-1][0], s[0], s[0], s[3]))
                and ((s[3] - s[0]) * (out[-1][3] - out[-1][0]).conjugate()).real > 0):
            out[-1] = line_seg(out[-1][0], s[3])
        else:
            out.append(s)
    return out


def loop_area(loop):
    total = 0.0
    for s in loop:
        n = _steps(s)
        previous = s[0]
        for i in range(1, n + 1):
            p = at(s, i / n)
            total += (previous.conjugate() * p).imag / 2
            previous = p
    return total


class Area:
    def __init__(self, loops=()):
        # Each curve begins exactly where the one before it ends: no ray slips through.
        self.loops = [[(loop[i - 1][3], *s[1:]) for i, s in enumerate(loop)] for loop in loops if loop]

    def __or__(self, other):
        return combine([self, other], any)

    def __sub__(self, other):
        return combine([self, other], lambda i: i[0] and not i[1])

    def __and__(self, other):
        return combine([self, other], all)

    def pieces(self):
        """The parts that do not touch each other, each with its holes."""
        outer = sorted((l for l in self.loops if loop_area(l) > 0), key=loop_area)
        found = [[l] for l in outer]
        for hole in (l for l in self.loops if loop_area(l) <= 0):
            way = slope(hole[0], 0.5)
            spot = at(hole[0], 0.5) - way / abs(way) * 1j * ASIDE  # inside the hole, off its edge
            for one in found:  # the smallest around it
                if _Rows([one[0]]).winding(spot) != 0:
                    one.append(hole)
                    break
        return [Area(one) for one in found]

    def map(self, change, mirrored=False):
        loops = [[tuple(change(p) for p in s) for s in loop] for loop in self.loops]
        if mirrored:
            loops = [[s[::-1] for s in reversed(loop)] for loop in loops]
        return Area(loops)

    def move(self, x, y=0.0):
        return self.map(lambda p: p + complex(x, y))

    def scale(self, k):
        return self.map(lambda p: p * k)

    def turn(self, degrees, x=0.0, y=0.0):
        c, w = complex(x, y), cmath.rect(1, math.radians(degrees))
        return self.map(lambda p: c + (p - c) * w)

    def flip(self, x=0.0):
        """Mirrored left to right at the line x."""
        return self.map(lambda p: complex(2 * x - p.real, p.imag), True)

    def flip_y(self, y=0.0):
        return self.map(lambda p: complex(p.real, 2 * y - p.imag), True)

    def box(self):
        xs, ys = [], []
        for loop in self.loops:
            for s in loop:
                for i in range(33):
                    p = at(s, i / 32)
                    xs.append(p.real)
                    ys.append(p.imag)
        return min(xs), min(ys), max(xs), max(ys)

    def size(self):
        return sum(loop_area(loop) for loop in self.loops)


def join(*areas):
    def flat(given):
        return [a for one in given for a in (flat(one) if isinstance(one, (list, tuple)) else [one])]
    return combine(flat(areas), any)


def around(area, count, start=0.0, x=0.0, y=0.0):
    """The same area again and again round a point, as one area."""
    return join([area.turn(start + 360.0 * i / count, x, y) for i in range(count)])


def both(area, x=0.0):
    return join(area, area.flip(x))


# --- shapes ------------------------------------------------------------------------------------

def _arc(c, r, a0, a1):
    """Curves along a circle, degrees, either way round."""
    # Eighths of a circle: their error is 4e-6 of the radius, that of quarters 3e-4.
    n = max(1, math.ceil(abs(a1 - a0) / 45 - 1e-9))
    step = math.radians((a1 - a0) / n)
    k = 4 / 3 * math.tan(step / 4)
    out = []
    for i in range(n):
        a = math.radians(a0) + i * step
        w0, w1 = cmath.rect(1, a), cmath.rect(1, a + step)
        out.append((c + r * w0, c + r * w0 * (1 + 1j * k), c + r * w1 * (1 - 1j * k), c + r * w1))
    return out


def circle(x, y, r):
    return Area([_arc(complex(x, y), r, 0, 360)])


def ellipse(x, y, rx, ry, degrees=0.0):
    w, c = cmath.rect(1, math.radians(degrees)), complex(x, y)
    return circle(0, 0, 1).map(lambda p: c + complex(p.real * rx, p.imag * ry) * w)


def ring(x, y, outer, inner):
    return Area([_arc(complex(x, y), outer, 0, 360), _arc(complex(x, y), inner, 360, 0)])


def sector(x, y, outer, inner, a0, a1):
    """A piece of a ring from a0 to a1 (degrees); inner 0: a piece of cake."""
    c = complex(x, y)
    out = _arc(c, outer, a0, a1)
    back = _arc(c, inner, a1, a0) if inner > 0 else []
    corner = back[0][0] if back else c
    out.append(line_seg(out[-1][3], corner))
    out += back
    out.append(line_seg(out[-1][3], out[0][0]))
    return Area([out])


def _closed(points, radii):
    n = len(points)
    if sum((points[i - 1].conjugate() * points[i]).imag for i in range(n)) < 0:
        points, radii = points[::-1], radii[::-1]
    ends = []
    for i, p in enumerate(points):
        a, b, r = points[i - 1], points[(i + 1) % n], radii[i]
        u, v = (a - p) / abs(a - p), (b - p) / abs(b - p)
        half = abs(cmath.phase(v / u)) / 2
        if r <= 0 or half > math.pi / 2 - 1e-3:
            ends.append((p, p, None))
            continue
        reach = min(r / math.tan(half), 0.499 * abs(a - p), 0.499 * abs(b - p))
        k = 4 / 3 * math.tan((math.pi - 2 * half) / 4) * reach * math.tan(half)
        p0, p3 = p + u * reach, p + v * reach
        ends.append((p0, p3, (p0, p0 - u * k, p3 - v * k, p3)))
    loop = []
    for i in range(n):
        if ends[i][2]:
            loop.append(ends[i][2])
        a, b = ends[i][1], ends[(i + 1) % n][0]
        if abs(a - b) > EPS:
            loop.append(line_seg(a, b))
    return Area([loop])


def _points(given):
    """Points from "x,y x,y! x,y" or pairs; `!` marks a corner."""
    if isinstance(given, str):
        out = []
        for word in given.split():
            corner = word.endswith("!")
            x, y = word.rstrip("!").split(",")
            out.append((complex(float(x), float(y)), corner))
        return out
    return [(p if isinstance(p, complex) else complex(p[0], p[1]),
             not isinstance(p, complex) and len(p) > 2 and bool(p[2])) for p in given]


def poly(points, r=0.0):
    """Straight sides, corners rounded with r (one number or one for each corner)."""
    points = [p for p, _ in _points(points)]
    return _closed(points, list(r) if isinstance(r, (list, tuple)) else [r] * len(points))


def rect(x0, y0, x1, y1, r=0.0):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], r)


def regular(x, y, n, radius, degrees=90.0, r=0.0):
    c = complex(x, y)
    return _closed([c + cmath.rect(radius, math.radians(degrees + 360 * i / n)) for i in range(n)], [r] * n)


def star(x, y, n, outer, inner, degrees=90.0, tip=0.0, notch=0.0):
    c = complex(x, y)
    return _closed([c + cmath.rect(inner if i % 2 else outer, math.radians(degrees + 180 * i / n))
                    for i in range(2 * n)], [notch if i % 2 else tip for i in range(2 * n)])


def _smooth(points, closed):
    """Curves through the points; at a corner two of them meet at an angle."""
    n = len(points)
    ways = []
    for i, (p, corner) in enumerate(points):
        end = not closed and i in (0, n - 1)
        if corner or end:
            ways.append(None)
            continue
        a, b = points[i - 1][0], points[(i + 1) % n][0]
        # The tangent of the circle through the three: even where the points are not.
        u, v = p - a, b - p
        w = u / abs(u) ** 2 + v / abs(v) ** 2
        ways.append(w / abs(w) if abs(w) > EPS else (b - a) / abs(b - a))
    out = []
    for i in range(n if closed else n - 1):
        k = (i + 1) % n
        a, b, u, v = points[i][0], points[k][0], ways[i], ways[k]
        d = abs(b - a)
        chord = (b - a) / d

        def reach(way):  # as long as on a circle
            half = min(abs(cmath.phase(way / chord)), 1.9)
            return d * 2 / 3 / (1 + math.cos(half))
        if u is None and v is None:
            out.append(line_seg(a, b))
        elif u is None:
            q = b - v * reach(v)
            out.append((a, lerp(a, q, 0.55), q, b))
        elif v is None:
            q = a + u * reach(u)
            out.append((a, q, lerp(b, q, 0.55), b))
        else:
            out.append((a, a + u * reach(u), b - v * reach(v), b))
    return out


def blob(points):
    """A smooth closed outline through the points; `!` marks corners."""
    loop = _smooth(_points(points), True)
    if loop_area(loop) < 0:
        loop = [s[::-1] for s in reversed(loop)]
    return Area([loop])


def sym(points):
    """Like `blob`, but only the right half is given, from the top to the bottom."""
    half = _points(points)
    left = [(complex(-p.real, p.imag), c) for p, c in reversed(half) if abs(p.real) > 1e-6]
    return blob([(p.real, p.imag, c) for p, c in half + left])


def stroke(points, width, caps="round", closed=False):
    """A line of a width (one number, or some along the way) through the points, as an area."""
    middle = _smooth(_points(points), closed)
    widths = list(width) if isinstance(width, (list, tuple)) else [width, width]
    spots = []
    for number, s in enumerate(middle):
        steps = 2 if is_line(s) else 4
        for i in range(steps + (1 if number == len(middle) - 1 else 0)):
            t = i / steps
            along = (number + t) / len(middle) * (len(widths) - 1)
            k = min(int(along), len(widths) - 2)
            half = lerp(widths[k], widths[k + 1], along - k) / 2
            way = slope(s, t)
            spots.append((at(s, t), way / abs(way), half))

    def side(sign, turned):
        line = [(p + sign * 1j * w * h, w) for p, w, h in spots]
        given = [(q.real, q.imag) for q, _ in line]
        curves = []
        for i in range(len(given) - 1):
            a, b = line[i], line[i + 1]
            gap = abs(b[0] - a[0])
            if gap < EPS:
                continue
            chord = (b[0] - a[0]) / gap
            lean = chord / ((a[1] + b[1]) / abs(a[1] + b[1]))  # how much wider it gets
            lean = lean if lean.real > 0 else 1.0
            u, v = a[1] * lean, b[1] * lean
            ru = gap * 2 / 3 / (1 + max((u / chord).real, 0.0))
            rv = gap * 2 / 3 / (1 + max((v / chord).real, 0.0))
            curves.append((a[0], a[0] + u * ru, b[0] - v * rv, b[0]))
        return [s[::-1] for s in reversed(curves)] if turned else curves

    right, left = side(-1, False), side(1, True)
    if closed:
        return combine([Area([right]), Area([left])], lambda i: i[0] != i[1])

    def cap(spot, sign):
        p, w, h = spot
        a = math.degrees(cmath.phase(w * sign)) - 90
        if caps == "flat" or h < 1e-3:
            return [line_seg(p - sign * 1j * w * h, p + sign * 1j * w * h)] if h > EPS else []
        return _arc(p, h, a, a + 180)
    return Area([right + cap(spots[-1], 1) + left + cap(spots[0], -1)])


def line(points, width, caps="round", closed=False):
    """A line with straight pieces and round corners."""
    points = [p for p, _ in _points(points)]
    if closed:
        points = points + [points[0]]
    parts = []
    for i, (a, b) in enumerate(zip(points, points[1:])):
        way = (b - a) / abs(b - a) * width / 2
        parts.append(Area([[line_seg(p, q) for p, q in (
            (a - 1j * way, b - 1j * way), (b - 1j * way, b + 1j * way),
            (b + 1j * way, a + 1j * way), (a + 1j * way, a - 1j * way))]]))
        if i or closed or caps == "round":
            parts.append(circle(a.real, a.imag, width / 2))
    if caps == "round" and not closed:
        parts.append(circle(points[-1].real, points[-1].imag, width / 2))
    return join(parts)


def arc_line(x, y, r, a0, a1, width, caps="round"):
    """A line along a circle."""
    c = complex(x, y)
    outer, inner = r + width / 2, r - width / 2
    if a1 < a0:
        a0, a1 = a1, a0
    e0, e1 = c + cmath.rect(r, math.radians(a0)), c + cmath.rect(r, math.radians(a1))
    end = _arc(e1, width / 2, a1, a1 + 180)
    begin = _arc(e0, width / 2, a0 + 180, a0 + 360)
    if caps == "flat":
        end, begin = [line_seg(end[0][0], end[-1][3])], [line_seg(begin[0][0], begin[-1][3])]
    return Area([_arc(c, outer, a0, a1) + end + _arc(c, inner, a1, a0) + begin])


# --- small pieces that many motifs need ----------------------------------------------------------

def heart(x, y, width):
    """A heart, its middle at the point."""
    k = width / 100.0
    return sym("0,24! 22,42 46,30 47,2 25,-24 0,-46!").scale(k).move(x, y)


def drop(x, y, length, width, degrees=0.0):
    """A drop with its tip upwards."""
    r = width / 2
    return blob([(0, length - r, 1), (r * 0.98, r * 0.32), (0, -r), (-r * 0.98, r * 0.32)]).turn(degrees).move(x, y)


def leaf(x, y, length, width, degrees=0.0):
    """A leaf from the point on, pointed at both ends; 0 degrees: upwards."""
    return blob([(0, 0, 1), (width / 2, length * 0.45), (0, length, 1), (-width / 2, length * 0.45)]
                ).turn(degrees).move(x, y)


def petal(x, y, length, width, degrees=0.0):
    """Like a leaf with a round end."""
    return blob([(0, 0, 1), (width * 0.36, length * 0.35), (width * 0.5, length * 0.68), (0, length),
                 (-width * 0.5, length * 0.68), (-width * 0.36, length * 0.35)]).turn(degrees).move(x, y)
