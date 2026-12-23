// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cutter_outline.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <utility>

#include "fission/geo/error.h"

namespace fission::features {

namespace {

using geo::Point2d;

constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kFineSag = 1e-4; // mm: the polygon whose offset says what is left
constexpr double kSmooth = 1e-5;  // radians: less is no corner
constexpr double kTiny = 2e-5;    // mm: shorter edges are left out
constexpr double kSpeck = 0.1;    // mm²: smaller pockets are filled

Point2d operator+(const Point2d& a, const Point2d& b) {
    return {a.x + b.x, a.y + b.y};
}
Point2d operator-(const Point2d& a, const Point2d& b) {
    return {a.x - b.x, a.y - b.y};
}
Point2d operator*(double s, const Point2d& a) {
    return {s * a.x, s * a.y};
}
double dot(const Point2d& a, const Point2d& b) {
    return a.x * b.x + a.y * b.y;
}
double cross(const Point2d& a, const Point2d& b) {
    return a.x * b.y - a.y * b.x;
}
double length(const Point2d& a) {
    return std::hypot(a.x, a.y);
}
double distance(const Point2d& a, const Point2d& b) {
    return length(b - a);
}
Point2d unit(const Point2d& a) {
    const double l = length(a);
    return l > 0.0 ? (1.0 / l) * a : Point2d{1.0, 0.0};
}
Point2d leftOf(const Point2d& a) {
    return {-a.y, a.x};
}
// The area lies on the left, so this is the way out.
Point2d outOf(const Point2d& tangent) {
    return {tangent.y, -tangent.x};
}
Point2d turned(const Point2d& a, double angle) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {c * a.x - s * a.y, s * a.x + c * a.y};
}
double angleBetween(const Point2d& a, const Point2d& b) {
    return std::atan2(cross(a, b), dot(a, b));
}

double signedArea(const std::vector<Point2d>& loop) {
    double sum = 0.0;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        sum += cross(loop[i], loop[(i + 1) % loop.size()]);
    }
    return 0.5 * sum;
}

bool contains(const std::vector<Point2d>& loop, const Point2d& p) {
    bool in = false;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const Point2d& a = loop[i];
        const Point2d& b = loop[(i + 1) % loop.size()];
        if ((a.y <= p.y) != (b.y <= p.y) && p.x < a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x)) {
            in = !in;
        }
    }
    return in;
}

// The angle an arc runs through from `a` to `b`, always positive.
double sweepOf(const Point2d& centre, const Point2d& a, const Point2d& b, bool counterClockwise) {
    double angle = angleBetween(a - centre, b - centre);
    if (!counterClockwise) {
        angle = -angle;
    }
    return angle < 0.0 ? angle + kTwoPi : angle;
}
double sweepOf(const ChainElement& e) {
    return sweepOf(e.centre, e.from, e.to, e.counterClockwise);
}

Point2d tangentAt(const ChainElement& e, const Point2d& p) {
    if (!e.arc) {
        return unit(e.to - e.from);
    }
    const Point2d t = unit(leftOf(p - e.centre));
    return e.counterClockwise ? t : -1.0 * t;
}

Point2d pointAt(const ChainElement& e, double part) {
    if (!e.arc) {
        return e.from + part * (e.to - e.from);
    }
    const double angle = part * sweepOf(e) * (e.counterClockwise ? 1.0 : -1.0);
    return e.centre + turned(e.from - e.centre, angle);
}

double lengthOf(const ChainElement& e) {
    return e.arc ? e.radius * sweepOf(e) : distance(e.from, e.to);
}

// --- a spline as arcs --------------------------------------------------------------------------

// The arc (or line) from `p` to `q` that leaves `p` along `t`; with `atEnd` it arrives in `q` along
// `t`.
ChainElement arcAlong(const Point2d& p, const Point2d& q, const Point2d& t, bool atEnd) {
    ChainElement e;
    e.from = p;
    e.to = q;
    const Point2d base = atEnd ? q : p;
    const Point2d way = atEnd ? p - q : q - p;
    const Point2d n = leftOf(t);
    const double off = dot(way, n);
    const double reach = dot(way, way);
    if (std::abs(off) * 1e6 <= reach) { // a radius over half a kilometre: a line
        return e;
    }
    const double s = reach / (2.0 * off);
    e.arc = true;
    e.centre = base + s * n;
    e.radius = std::abs(s);
    e.counterClockwise = s > 0.0;
    return e;
}

double distanceTo(const ChainElement& e, const Point2d& p) {
    if (!e.arc) {
        const Point2d way = e.to - e.from;
        const double t =
            std::clamp(dot(p - e.from, way) / std::max(dot(way, way), 1e-30), 0.0, 1.0);
        return distance(p, e.from + t * way);
    }
    const double along = sweepOf(e.centre, e.from, p, e.counterClockwise);
    if (along <= sweepOf(e)) {
        return std::abs(distance(p, e.centre) - e.radius);
    }
    return std::min(distance(p, e.from), distance(p, e.to));
}

// Two arcs that leave `p` along `tp`, arrive in `q` along `tq` and meet without a corner.
std::vector<ChainElement> biarc(const Point2d& p, const Point2d& tp, const Point2d& q,
                                const Point2d& tq) {
    const Point2d v = q - p;
    const Point2d t = tp + tq;
    const double a = 2.0 * (1.0 - dot(tp, tq));
    const double b = dot(v, t);
    double d = 0.0;
    if (a > 1e-12) {
        d = (-b + std::sqrt(b * b + a * dot(v, v))) / a;
    } else if (std::abs(b) > 1e-12) {
        d = dot(v, v) / (2.0 * b);
    }
    if (!(d > 0.0) || !std::isfinite(d)) {
        return {};
    }
    const Point2d middle = 0.5 * (p + q + d * (tp - tq));
    if (distance(p, middle) < 1e-7 || distance(middle, q) < 1e-7) {
        return {};
    }
    return {arcAlong(p, middle, tp, false), arcAlong(middle, q, tq, true)};
}

struct Curve {
    std::vector<Point2d> points;   ///< on the curve
    std::vector<Point2d> tangents; ///< at the points
};

Curve curveThrough(std::vector<Point2d> points) {
    Curve out;
    for (const Point2d& p : points) {
        if (out.points.empty() || distance(out.points.back(), p) > 1e-6) {
            out.points.push_back(p);
        }
    }
    const std::vector<Point2d>& p = out.points;
    const std::size_t n = p.size();
    out.tangents.resize(n, {1.0, 0.0});
    if (n == 2) {
        out.tangents = {unit(p[1] - p[0]), unit(p[1] - p[0])};
        return out;
    }
    // The tangent of the circle through three neighbours.
    const auto through = [](const Point2d& a, const Point2d& b, const Point2d& c) {
        const double before = distance(a, b);
        const double after = distance(b, c);
        return unit(turned(b - a, angleBetween(b - a, c - b) * before / (before + after)));
    };
    for (std::size_t i = 1; i + 1 < n; ++i) {
        out.tangents[i] = through(p[i - 1], p[i], p[i + 1]);
    }
    const auto mirrored = [](const Point2d& t, const Point2d& chord) {
        const Point2d e = unit(chord);
        return 2.0 * dot(t, e) * e - t;
    };
    if (n >= 3) {
        out.tangents.front() = mirrored(out.tangents[1], p[1] - p[0]);
        out.tangents.back() = mirrored(out.tangents[n - 2], p[n - 1] - p[n - 2]);
    }
    if (n > 4 && distance(p.front(), p.back()) < 1e-6 &&
        std::abs(angleBetween(out.tangents.back(), out.tangents.front())) < 0.1) {
        out.tangents.front() = through(p[n - 2], p[0], p[1]);
        out.tangents.back() = out.tangents.front();
    }
    return out;
}

// The curve as few arcs as stay near it.
Chain arcsFor(const Curve& curve, const std::string& name) {
    const std::size_t last = curve.points.size() - 1;
    const auto fit = [&](std::size_t i, std::size_t k) {
        std::vector<ChainElement> two =
            biarc(curve.points[i], curve.tangents[i], curve.points[k], curve.tangents[k]);
        if (two.empty()) {
            return two;
        }
        if (sweepOf(two[0]) > 3.0 || sweepOf(two[1]) > 3.0) {
            two.clear();
            return two;
        }
        for (std::size_t m = i + 1; m < k; ++m) {
            if (std::min(distanceTo(two[0], curve.points[m]), distanceTo(two[1], curve.points[m])) >
                kChainDeviation) {
                two.clear();
                return two;
            }
        }
        return two;
    };
    Chain chain;
    std::size_t i = 0;
    while (i < last) {
        std::size_t good = i + 1;
        std::vector<ChainElement> best = fit(i, good);
        std::size_t step = 2;
        std::size_t bad = last + 1;
        while (i + step < bad) { // further and further, then halving
            std::vector<ChainElement> next = fit(i, i + step);
            if (next.empty()) {
                bad = i + step;
                break;
            }
            good = i + step;
            best = std::move(next);
            if (i + step == last) {
                break;
            }
            step = std::min(step * 2, last - i);
        }
        while (bad - good > 1 && bad <= last) {
            const std::size_t middle = (good + bad) / 2;
            std::vector<ChainElement> next = fit(i, middle);
            if (next.empty()) {
                bad = middle;
            } else {
                good = middle;
                best = std::move(next);
            }
        }
        if (best.empty()) { // neighbouring points of a very uneven curve
            ChainElement line;
            line.from = curve.points[i];
            line.to = curve.points[good];
            best = {line};
        }
        for (ChainElement& e : best) {
            e.name = name;
            chain.push_back(std::move(e));
        }
        i = good;
    }
    return chain;
}

// --- moving outwards ---------------------------------------------------------------------------

// A line or circle of the moved outline: that of an element, or the arc about an outer corner.
struct Piece {
    std::string name;
    bool arc = false;
    Point2d from; ///< where it would run if nothing was in its way
    Point2d to;
    Point2d centre;
    double radius = 0.0;
    bool counterClockwise = true;
    bool exists = false;
    std::size_t next = 0; ///< the piece that follows without a corner
    bool smoothNext = false;
};

ChainElement asElement(const Piece& p) {
    return {p.name, p.arc, p.from, p.to, p.centre, p.radius, p.counterClockwise};
}

// Two numbers for every element: its own piece and that of the corner behind it.
std::vector<Piece> piecesAt(const std::vector<Chain>& chains, double d) {
    std::vector<Piece> all;
    for (const Chain& chain : chains) {
        const std::size_t first = all.size();
        const std::size_t n = chain.size();
        all.resize(first + 2 * n);
        for (std::size_t i = 0; i < n; ++i) {
            const ChainElement& e = chain[i];
            const ChainElement& after = chain[(i + 1) % n];
            Piece& own = all[first + 2 * i];
            own.name = e.name;
            own.arc = e.arc;
            own.counterClockwise = e.counterClockwise;
            own.centre = e.centre;
            own.radius = e.counterClockwise ? e.radius + d : e.radius - d;
            own.from = e.from + d * outOf(tangentAt(e, e.from));
            own.to = e.to + d * outOf(tangentAt(e, e.to));
            own.exists = !e.arc || own.radius > 1e-6;

            const Point2d t1 = tangentAt(e, e.to);
            const Point2d t2 = tangentAt(after, after.from);
            const double turn = angleBetween(t1, t2);
            Piece& corner = all[first + 2 * i + 1];
            const std::size_t follower = first + 2 * ((i + 1) % n);
            if (std::abs(turn) <= kSmooth) {
                own.next = follower;
                own.smoothNext = true;
            } else if (turn > 0.0) {
                corner.name = e.name == after.name ? e.name + "~" : e.name + "+" + after.name;
                corner.arc = true;
                corner.centre = e.to;
                corner.radius = d;
                corner.from = own.to;
                corner.to = after.from + d * outOf(t2);
                corner.exists = true;
                corner.next = follower;
                corner.smoothNext = true;
                own.next = first + 2 * i + 1;
                own.smoothNext = true;
            }
        }
    }
    return all;
}

// The points where two pieces, taken as whole lines and circles, meet.
std::vector<Point2d> meetings(const Piece& a, const Piece& b) {
    if (!a.arc && !b.arc) {
        const Point2d u = a.to - a.from;
        const Point2d v = b.to - b.from;
        const double c = cross(u, v);
        if (std::abs(c) < 1e-12 * length(u) * length(v)) {
            return {};
        }
        return {a.from + (cross(b.from - a.from, v) / c) * u};
    }
    if (a.arc && b.arc) {
        const double d = distance(a.centre, b.centre);
        if (d < 1e-9) {
            return {};
        }
        const double along = (d * d + a.radius * a.radius - b.radius * b.radius) / (2.0 * d);
        const double square = a.radius * a.radius - along * along;
        if (square < 0.0) {
            return {};
        }
        const Point2d way = unit(b.centre - a.centre);
        const Point2d foot = a.centre + along * way;
        const Point2d side = std::sqrt(square) * leftOf(way);
        return {foot + side, foot - side};
    }
    const Piece& line = a.arc ? b : a;
    const Piece& circle = a.arc ? a : b;
    const Point2d way = unit(line.to - line.from);
    const Point2d foot = line.from + dot(circle.centre - line.from, way) * way;
    const double off = distance(foot, circle.centre);
    const double square = circle.radius * circle.radius - off * off;
    if (square < 0.0) {
        return {};
    }
    return {foot + std::sqrt(square) * way, foot - std::sqrt(square) * way};
}

geo::ProfileEdge edgeOf(const ChainElement& e) {
    geo::ProfileEdge edge;
    edge.name = e.name;
    if (e.arc) {
        edge.kind = geo::ProfileEdge::Kind::arc;
        // The middle of what is between the two ends, on the circle.
        const double sweep = sweepOf(e);
        const Point2d way =
            turned(unit(e.from - e.centre), 0.5 * sweep * (e.counterClockwise ? 1.0 : -1.0));
        const Point2d middle = e.centre + e.radius * way;
        const double chord = distance(e.from, e.to);
        const double sag = std::abs(cross(unit(e.to - e.from), middle - e.from));
        if (sag > 1e-7 && (chord > 1e-6 || sweep > 1.0)) {
            edge.through = {e.from, middle, e.to};
            return edge;
        }
        edge.kind = geo::ProfileEdge::Kind::line;
    }
    edge.through = {e.from, e.to};
    return edge;
}

using Polygon = std::vector<Point2d>;

// One closed polygon of the offset as pieces; empty when it does not work out.
std::pair<geo::FlatLoop, std::vector<std::size_t>> exactLoop(const Polygon& polygon,
                                                             const std::vector<Piece>& pieces) {
    struct Run {
        std::size_t piece;
        Point2d start; ///< the corner of the polygon where it begins
        double size;
    };
    std::vector<ChainElement> elements;
    elements.reserve(pieces.size());
    for (const Piece& piece : pieces) {
        elements.push_back(asElement(piece));
    }
    // The box round each piece, so that only those nearby are looked at.
    struct Box {
        Point2d low;
        Point2d high;
    };
    constexpr double kNear = 5e-3;
    std::vector<Box> boxes;
    boxes.reserve(elements.size());
    for (const ChainElement& e : elements) {
        Box box{{std::min(e.from.x, e.to.x), std::min(e.from.y, e.to.y)},
                {std::max(e.from.x, e.to.x), std::max(e.from.y, e.to.y)}};
        // An arc bows out by its whole length at most.
        const double more = kNear + (e.arc ? lengthOf(e) : 0.0);
        box.low = box.low - Point2d{more, more};
        box.high = box.high + Point2d{more, more};
        boxes.push_back(box);
    }
    std::vector<Run> runs;
    const std::size_t n = polygon.size();
    for (std::size_t i = 0; i < n; ++i) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[(i + 1) % n];
        const double size = distance(a, b);
        if (size < 1e-6) {
            continue;
        }
        const Point2d middle = 0.5 * (a + b);
        std::size_t best = 0;
        double least = std::numeric_limits<double>::max();
        for (std::size_t k = 0; k < pieces.size(); ++k) {
            const Box& box = boxes[k];
            if (!pieces[k].exists || middle.x < box.low.x || middle.y < box.low.y ||
                middle.x > box.high.x || middle.y > box.high.y) {
                continue;
            }
            const double off = distanceTo(elements[k], middle);
            if (off < least) {
                least = off;
                best = k;
            }
        }
        if (least > kNear) {
            return {};
        }
        if (runs.empty() || runs.back().piece != best) {
            runs.push_back({best, a, size});
        } else {
            runs.back().size += size;
        }
    }
    if (runs.size() > 1 && runs.front().piece == runs.back().piece) {
        runs.front().start = runs.back().start;
        runs.front().size += runs.back().size;
        runs.pop_back();
    }
    if (runs.size() < 2) {
        return {};
    }
    // Where one piece goes over into the next.
    std::vector<Point2d> joints; // joint i: where run i begins
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const std::size_t before = runs[(i + runs.size() - 1) % runs.size()].piece;
        const Piece& a = pieces[before];
        const Piece& b = pieces[runs[i].piece];
        const Point2d& near = runs[i].start;
        if (a.smoothNext && a.next == runs[i].piece && distance(a.to, near) < 0.05) {
            joints.push_back(a.to);
            continue;
        }
        Point2d best = near;
        double least = 0.05;
        for (const Point2d& p : meetings(a, b)) {
            if (distance(p, near) < least) {
                least = distance(p, near);
                best = p;
            }
        }
        joints.push_back(best);
    }
    geo::FlatLoop loop;
    std::vector<std::size_t> numbers;
    Point2d at = joints.front();
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const bool closing = i + 1 == runs.size();
        const Point2d end = closing ? joints.front() : joints[i + 1];
        if (distance(at, end) < kTiny && !(runs[i].size > 1.0)) {
            if (closing && !loop.empty()) {
                loop.back().through.back() = joints.front();
            }
            continue;
        }
        ChainElement e = asElement(pieces[runs[i].piece]);
        e.from = at;
        e.to = end;
        if (e.arc && std::abs(lengthOf(e) - runs[i].size) > 0.05 + 0.02 * runs[i].size) {
            return {}; // the wrong way round
        }
        loop.push_back(edgeOf(e));
        numbers.push_back(runs[i].piece);
        at = end;
    }
    if (loop.size() < 2) {
        return {};
    }
    return {std::move(loop), std::move(numbers)};
}

// Points that lie within `tolerance` of the line past them are left out.
Polygon thinned(const Polygon& polygon, double tolerance) {
    const std::size_t n = polygon.size();
    std::size_t far = 0;
    for (std::size_t i = 1; i < n; ++i) {
        if (distance(polygon[0], polygon[i]) > distance(polygon[0], polygon[far])) {
            far = i;
        }
    }
    std::vector<bool> keep(n, false);
    keep[0] = keep[far] = true;
    std::vector<std::pair<std::size_t, std::size_t>> open{{0, far}, {far, n}};
    while (!open.empty()) {
        const auto [a, b] = open.back();
        open.pop_back();
        ChainElement line;
        line.from = polygon[a];
        line.to = polygon[b % n];
        double most = tolerance;
        std::size_t at = 0;
        for (std::size_t i = a + 1; i < b; ++i) {
            const double off = distanceTo(line, polygon[i]);
            if (off > most) {
                most = off;
                at = i;
            }
        }
        if (at != 0) {
            keep[at] = true;
            open.push_back({a, at});
            open.push_back({at, b});
        }
    }
    Polygon out;
    for (std::size_t i = 0; i < n; ++i) {
        if (keep[i]) {
            out.push_back(polygon[i]);
        }
    }
    return out;
}

geo::FlatLoop straightLoop(const Polygon& polygon) {
    const Polygon corners = thinned(polygon, 0.004);
    geo::FlatLoop loop;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        geo::ProfileEdge edge;
        edge.name = "line" + std::to_string(i + 1);
        edge.through = {corners[i], corners[(i + 1) % corners.size()]};
        loop.push_back(std::move(edge));
    }
    return loop;
}

} // namespace

std::vector<Chain> chainsOf(const geo::SketchRegion& region,
                            const std::vector<geo::SketchCurve>& curves,
                            const std::vector<std::string>& ids, bool holes) {
    const auto chainOf = [&](const geo::SketchRegionLoop& loop) {
        struct Part {
            std::string name;
            const geo::SketchCurve* round = nullptr; ///< an arc or circle
            bool straight = false;
            bool forwards = true;
            Curve curve;
        };
        std::vector<Part> parts;
        for (const geo::SketchRegionPiece& piece : loop.pieces) {
            Part part;
            for (const geo::SketchRegionSide& side : piece.sides) {
                const geo::SketchCurve& curve = curves.at(side.curve);
                if (part.name.empty() || curve.kind != geo::SketchCurveKind::spline) {
                    part.name = ids.at(side.curve);
                    part.forwards = side.left;
                    part.straight = curve.kind == geo::SketchCurveKind::line;
                    part.round = curve.kind == geo::SketchCurveKind::circle ||
                                         curve.kind == geo::SketchCurveKind::arc
                                     ? &curve
                                     : nullptr;
                }
            }
            part.curve = curveThrough(
                {loop.polygon.begin() + static_cast<std::ptrdiff_t>(piece.firstPoint),
                 loop.polygon.begin() + static_cast<std::ptrdiff_t>(piece.lastPoint) + 1});
            if (part.curve.points.size() < 2) {
                continue;
            }
            if (part.straight) {
                part.curve = curveThrough({part.curve.points.front(), part.curve.points.back()});
            } else if (part.round != nullptr) {
                for (std::size_t i = 0; i < part.curve.points.size(); ++i) {
                    const Point2d t = unit(leftOf(part.curve.points[i] - part.round->points.at(0)));
                    part.curve.tangents[i] = part.forwards ? t : -1.0 * t;
                }
            }
            parts.push_back(std::move(part));
        }
        // Where curves go over into each other smoothly, the arcs do so exactly.
        for (std::size_t i = 0; i < parts.size() && parts.size() > 1; ++i) {
            Part& a = parts[i];
            Part& b = parts[(i + 1) % parts.size()];
            Point2d& ta = a.curve.tangents.back();
            Point2d& tb = b.curve.tangents.front();
            if (std::abs(angleBetween(ta, tb)) > 0.02) {
                continue;
            }
            const bool exactA = a.straight || a.round != nullptr;
            const bool exactB = b.straight || b.round != nullptr;
            if (exactA && !exactB) {
                tb = ta;
            } else if (exactB && !exactA) {
                ta = tb;
            } else if (!exactA && !exactB) {
                ta = tb = unit(ta + tb);
            }
        }
        Chain chain;
        for (const Part& part : parts) {
            const Point2d from = part.curve.points.front();
            const Point2d to = part.curve.points.back();
            if (part.straight) {
                ChainElement line;
                line.name = part.name;
                line.from = from;
                line.to = to;
                chain.push_back(std::move(line));
            } else if (part.round != nullptr) {
                ChainElement arc;
                arc.name = part.name;
                arc.arc = true;
                arc.centre = part.round->points.at(0);
                arc.radius = distance(arc.centre, part.round->points.at(1));
                arc.counterClockwise = part.forwards;
                arc.from = from;
                arc.to = to;
                double sweep = sweepOf(arc);
                if (distance(from, to) < 1e-6 && sweep < 1.0) {
                    sweep = kTwoPi;
                }
                if (sweep > 0.9 * std::numbers::pi) { // two halves: a whole circle has no ends
                    ChainElement half = arc;
                    half.to = arc.centre + turned(from - arc.centre,
                                                  0.5 * sweep * (arc.counterClockwise ? 1 : -1));
                    arc.from = half.to;
                    chain.push_back(std::move(half));
                }
                chain.push_back(std::move(arc));
            } else {
                for (ChainElement& e : arcsFor(part.curve, part.name)) {
                    chain.push_back(std::move(e));
                }
            }
        }
        // The ends are one point.
        for (std::size_t i = 0; i < chain.size(); ++i) {
            chain[(i + 1) % chain.size()].from = chain[i].to;
        }
        // Several pieces of one curve: the second and later get a number.
        std::map<std::string, int> seen;
        for (ChainElement& e : chain) {
            const int count = ++seen[e.name];
            if (count > 1) {
                e.name += ":" + std::to_string(count);
            }
        }
        return chain;
    };
    std::vector<Chain> chains{chainOf(region.outer)};
    if (holes) {
        for (const geo::SketchRegionLoop& hole : region.holes) {
            if (!hole.pieces.empty()) {
                chains.push_back(chainOf(hole));
            }
        }
    }
    for (const Chain& chain : chains) {
        if (chain.size() < 2) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "cookieCutter: the outline is not closed", "region");
        }
    }
    return chains;
}

std::vector<geo::FlatLoop> loopsOf(const std::vector<Chain>& chains) {
    std::vector<geo::FlatLoop> loops;
    for (const Chain& chain : chains) {
        geo::FlatLoop loop;
        for (const ChainElement& e : chain) {
            loop.push_back(edgeOf(e));
        }
        loops.push_back(std::move(loop));
    }
    return loops;
}

std::vector<Point2d> polygonOf(const Chain& chain, double sag) {
    Polygon out;
    for (const ChainElement& e : chain) {
        int steps = 1;
        if (e.arc) {
            const double each = 2.0 * std::acos(std::max(0.5, 1.0 - sag / e.radius));
            steps = std::max(1, static_cast<int>(std::ceil(sweepOf(e) / each)));
        }
        for (int i = 0; i < steps; ++i) {
            out.push_back(i == 0 ? e.from : pointAt(e, static_cast<double>(i) / steps));
        }
    }
    return out;
}

MovedOutline movedOutwards(const std::vector<Chain>& chains, double d,
                           const geo::MeshKernel& kernel, bool exact) {
    std::vector<Polygon> outline;
    for (const Chain& chain : chains) {
        outline.push_back(polygonOf(chain, kFineSag));
    }
    std::vector<Polygon> moved = kernel.offsetLoops(outline, d, kFineSag);
    std::erase_if(moved, [](const Polygon& loop) {
        return loop.size() < 3 || (signedArea(loop) < 0.0 && -signedArea(loop) < kSpeck);
    });
    if (moved.empty()) {
        throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                 "cookieCutter: the outline could not be moved");
    }
    MovedOutline out;
    if (exact) {
        const std::vector<Piece> pieces = piecesAt(chains, d);
        for (const Polygon& loop : moved) {
            auto [edges, numbers] = exactLoop(loop, pieces);
            if (edges.empty()) {
                return movedOutwards(chains, d, kernel, false);
            }
            out.loops.push_back(std::move(edges));
            out.pieces.push_back(std::move(numbers));
        }
        return out;
    }
    for (const Polygon& loop : moved) {
        out.loops.push_back(straightLoop(loop));
    }
    return out;
}

std::vector<Chain> withoutSlivers(const std::vector<Chain>& chains, double width,
                                  const geo::MeshKernel& kernel) {
    // A disc as wide as the narrowest wall rolls along the outside. Where it touches both sides of
    // a cut at once it gets no deeper: there the outline goes round the disc.
    constexpr double kDepth = 0.2; // mm: less is just the roundness of a corner
    const double r = 0.5 * width;
    std::vector<Polygon> outline;
    std::vector<std::size_t> firstPiece;
    std::size_t pieceCount = 0;
    for (const Chain& chain : chains) {
        outline.push_back(polygonOf(chain, kFineSag));
        firstPiece.push_back(pieceCount);
        pieceCount += 2 * chain.size();
    }
    const std::vector<Piece> pieces = piecesAt(chains, r);
    const std::vector<Polygon> moved = kernel.offsetLoops(outline, r, kFineSag);
    std::vector<Chain> out;
    for (std::size_t c = 0; c < chains.size(); ++c) {
        const Chain& chain = chains[c];
        const std::size_t first = firstPiece[c];
        const std::size_t count = chain.size();
        // The loop that belongs to this outline: the largest one with the same way round. The room
        // behind a cut that is too narrow is a loop of its own and is left out.
        const bool outer = signedArea(outline[c]) > 0.0;
        geo::FlatLoop loop;
        std::vector<std::size_t> numbers;
        double most = 0.0;
        for (const Polygon& polygon : moved) {
            const double area = signedArea(polygon);
            if ((area > 0.0) != outer || std::abs(area) <= most) {
                continue;
            }
            auto [edges, own] = exactLoop(polygon, pieces);
            if (edges.empty() || std::ranges::any_of(own, [&](std::size_t k) {
                    return k < first || k >= first + 2 * count;
                })) {
                continue;
            }
            most = std::abs(area);
            loop = std::move(edges);
            numbers = std::move(own);
        }
        struct Bridge {
            std::size_t last;  ///< the element the disc touches going in
            std::size_t after; ///< and the one coming out
            Point2d from;
            Point2d to;
            Point2d centre;
        };
        std::vector<Bridge> bridges;
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            const std::size_t a = numbers[i];
            const std::size_t b = numbers[(i + 1) % numbers.size()];
            if (a == b || (pieces[a].smoothNext && pieces[a].next == b)) {
                continue;
            }
            const Point2d centre = loop[i].through.back();
            // An even number is an element, an odd one the corner behind it.
            const auto touching = [&](std::size_t piece) {
                const ChainElement& e = chain[(piece - first) / 2];
                if ((piece - first) % 2 == 1) {
                    return e.to;
                }
                if (e.arc) {
                    return e.centre + e.radius * unit(centre - e.centre);
                }
                const Point2d way = unit(e.to - e.from);
                return e.from + dot(centre - e.from, way) * way;
            };
            const std::size_t last = (a - first) / 2;
            const std::size_t after = ((b - first) / 2 + (b - first) % 2) % count;
            const Bridge bridge{last, after, touching(a), touching(b), centre};
            if (std::abs(distance(bridge.from, centre) - r) > 5e-3 ||
                std::abs(distance(bridge.to, centre) - r) > 5e-3) {
                continue;
            }
            double depth = 0.0;
            for (std::size_t k = last; k != after; k = (k + 1) % count) {
                depth = std::max(depth, distance(chain[k].to, centre) - r);
                if (k != last) {
                    depth = std::max(depth, distance(pointAt(chain[k], 0.5), centre) - r);
                }
            }
            if (depth > kDepth) {
                bridges.push_back(bridge);
            }
        }
        // Element by element, over the bridges.
        Chain result;
        if (!bridges.empty()) {
            std::size_t k = bridges.front().after;
            Point2d at = bridges.front().to;
            for (std::size_t i = 1; i <= bridges.size(); ++i) {
                const Bridge& bridge = bridges[i % bridges.size()];
                for (std::size_t steps = 0; steps <= count; ++steps) {
                    ChainElement e = chain[k];
                    e.from = at;
                    const bool there =
                        k == bridge.last &&
                        (steps > 0 || !e.arc ||
                         sweepOf(e.centre, at, bridge.from, e.counterClockwise) <= sweepOf(e));
                    e.to = there ? bridge.from : e.to;
                    at = e.to;
                    if (distance(e.from, e.to) > kTiny) {
                        result.push_back(std::move(e));
                    }
                    if (there) {
                        break;
                    }
                    k = (k + 1) % count;
                }
                ChainElement disc;
                disc.name = "narrow" + std::to_string(i);
                disc.arc = true;
                disc.centre = bridge.centre;
                disc.radius = r;
                disc.counterClockwise = false;
                disc.from = at;
                disc.to = bridge.to;
                at = disc.to;
                result.push_back(std::move(disc));
                k = bridge.after;
            }
            const double before = std::abs(signedArea(outline[c]));
            const double now = std::abs(signedArea(polygonOf(result, kFineSag)));
            if (result.size() < 2 || std::abs(now - before) > 0.2 * before) {
                result.clear(); // not a sliver but half of the drawing
            }
        }
        out.push_back(result.empty() ? chain : std::move(result));
    }
    return out;
}

std::vector<std::vector<geo::CutterSpec::TipEdge>> tipsFor(const MovedOutline& blade,
                                                           const MovedOutline& tip) {
    using TipEdge = geo::CutterSpec::TipEdge;
    if (blade.pieces.size() != blade.loops.size() || tip.pieces.size() != tip.loops.size() ||
        tip.loops.size() != blade.loops.size()) {
        return {};
    }
    std::vector<std::vector<TipEdge>> all;
    std::vector<bool> used(tip.loops.size(), false);
    for (std::size_t b = 0; b < blade.loops.size(); ++b) {
        const std::vector<std::size_t>& foot = blade.pieces[b];
        std::vector<TipEdge> made;
        for (std::size_t t = 0; t < tip.loops.size() && made.empty(); ++t) {
            const std::vector<std::size_t>& top = tip.pieces[t];
            const auto start = std::ranges::find(top, foot.front());
            if (used[t] || start == top.end() || std::ranges::count(top, foot.front()) != 1) {
                continue;
            }
            const auto first = static_cast<std::size_t>(start - top.begin());
            std::size_t below = 0; // the next edge of the foot to be found
            for (std::size_t i = 0; i < top.size(); ++i) {
                const std::size_t k = (first + i) % top.size();
                const geo::ProfileEdge& edge = tip.loops[t][k];
                if (below < foot.size() && top[k] == foot[below]) {
                    made.push_back({edge, below, false});
                    ++below;
                    continue;
                }
                // Only up here: it leans down to one point, as flat triangles.
                const std::size_t corner = below % foot.size();
                if (edge.kind == geo::ProfileEdge::Kind::line) {
                    made.push_back({edge, corner, true});
                    continue;
                }
                const Point2d& p = edge.through[0];
                const Point2d& m = edge.through[1];
                const Point2d& q = edge.through[2];
                const double turn = 2.0 * std::abs(angleBetween(m - p, q - m));
                const double radius =
                    distance(p, q) / std::max(1e-9, 2.0 * std::abs(std::sin(0.5 * turn)));
                const Point2d side = leftOf(unit(q - p));
                const double bow = dot(m - p, side) > 0.0 ? 1.0 : -1.0;
                const Point2d centre = 0.5 * (p + q) - (bow * radius * std::cos(0.5 * turn)) * side;
                const double each = 2.0 * std::acos(std::max(0.5, 1.0 - 0.005 / radius));
                const int steps = std::max(1, static_cast<int>(std::ceil(turn / each)));
                Point2d at = p;
                for (int s = 1; s <= steps; ++s) {
                    const Point2d next =
                        s == steps ? q : centre + turned(p - centre, -bow * turn * s / steps);
                    geo::ProfileEdge line;
                    line.name = edge.name + "/" + std::to_string(s);
                    line.through = {at, next};
                    made.push_back({std::move(line), corner, true});
                    at = next;
                }
            }
            if (below != foot.size()) {
                made.clear();
                continue;
            }
            used[t] = true;
        }
        if (made.empty()) {
            return {};
        }
        all.push_back(std::move(made));
    }
    return all;
}

std::optional<NarrowPlace> narrowestCut(const std::vector<Chain>& chains, double width) {
    struct Wall {
        Point2d a;
        Point2d b;
        Point2d out;
    };
    std::vector<std::vector<Wall>> loops;
    for (const Chain& chain : chains) {
        std::vector<Wall> walls;
        const Polygon polygon = polygonOf(chain, 0.02);
        for (std::size_t i = 0; i < polygon.size(); ++i) {
            const Point2d& a = polygon[i];
            const Point2d& b = polygon[(i + 1) % polygon.size()];
            const double size = distance(a, b);
            const int steps = std::max(1, static_cast<int>(std::ceil(size / 0.5)));
            const Point2d out = outOf(unit(b - a));
            for (int s = 0; s < steps && size > 1e-9; ++s) {
                walls.push_back({a + (static_cast<double>(s) / steps) * (b - a),
                                 a + (static_cast<double>(s + 1) / steps) * (b - a), out});
            }
        }
        loops.push_back(std::move(walls));
    }
    // How far it is from the middle of a stretch straight out to a wall that looks back at it.
    const auto gapAt = [&](const Wall& from) {
        const Point2d p = 0.5 * (from.a + from.b);
        double least = width;
        for (const std::vector<Wall>& walls : loops) {
            for (const Wall& to : walls) {
                if (dot(from.out, to.out) > -0.5) {
                    continue;
                }
                const Point2d edge = to.b - to.a;
                const double c = cross(from.out, edge);
                if (std::abs(c) < 1e-12) {
                    continue;
                }
                const double t = cross(to.a - p, edge) / c;
                const double s = cross(to.a - p, from.out) / c;
                if (t > 1e-6 && t < least && s >= -1e-9 && s <= 1.0 + 1e-9) {
                    least = t;
                }
            }
        }
        return least;
    };
    std::optional<NarrowPlace> worst;
    for (const std::vector<Wall>& walls : loops) {
        std::vector<double> gaps;
        for (const Wall& wall : walls) {
            gaps.push_back(gapAt(wall));
        }
        const std::size_t n = walls.size();
        std::size_t start = 0;
        while (start < n && gaps[start] < width) {
            ++start; // begin where nothing is narrow
        }
        if (start == n) {
            start = 0;
        }
        for (std::size_t i = 0; i < n;) {
            std::vector<double> run;
            double reach = 0.0;
            std::size_t tightest = (start + i) % n;
            while (i < n && gaps[(start + i) % n] < width) {
                const std::size_t k = (start + i) % n;
                run.push_back(gaps[k]);
                reach += distance(walls[k].a, walls[k].b);
                if (gaps[k] < gaps[tightest]) {
                    tightest = k;
                }
                ++i;
            }
            if (run.empty()) {
                ++i;
                continue;
            }
            const double least = gaps[tightest];
            std::ranges::sort(run);
            const double usual = run[run.size() / 2];
            // It gets clearly narrower to its end; a traced one ends blunt, some tenths of a mm
            // wide. The edge of the cookie is as drawn there. Measured square to the slanting
            // walls, in pieces of 0.5 mm, the end looks wider than it is: hence not half, but 0.7.
            const bool pointed = least < 0.7 * usual;
            const double gap = pointed ? usual : least;
            if ((!pointed || reach > 4.0 * width) && (!worst || gap < worst->gap)) {
                const Wall& wall = walls[tightest];
                worst = NarrowPlace{0.5 * (wall.a + wall.b) + (0.5 * least) * wall.out, gap};
            }
        }
    }
    return worst;
}

std::vector<geo::CutterSpec::Bar> barsFor(const std::vector<Chain>& chains, double width,
                                          double overlap) {
    std::vector<Polygon> loops;
    for (const Chain& chain : chains) {
        loops.push_back(polygonOf(chain, 0.02));
    }
    struct Way {
        std::size_t hole;
        std::size_t to;
        Point2d from;
        Point2d end;
        double size;
    };
    std::vector<Way> ways;
    constexpr int kWays = 24;
    for (std::size_t h = 1; h < loops.size(); ++h) {
        Point2d middle{};
        for (const Point2d& p : loops[h]) {
            middle = middle + (1.0 / static_cast<double>(loops[h].size())) * p;
        }
        for (int k = 0; k < kWays; ++k) {
            const Point2d way = turned({1.0, 0.0}, kTwoPi * k / kWays);
            // Everything the ray meets, in order.
            std::vector<std::pair<double, std::size_t>> hits;
            for (std::size_t l = 0; l < loops.size(); ++l) {
                for (std::size_t i = 0; i < loops[l].size(); ++i) {
                    const Point2d& a = loops[l][i];
                    const Point2d edge = loops[l][(i + 1) % loops[l].size()] - a;
                    const double c = cross(way, edge);
                    if (std::abs(c) < 1e-12) {
                        continue;
                    }
                    const double t = cross(a - middle, edge) / c;
                    const double s = cross(a - middle, way) / c;
                    if (t > 0.0 && s >= 0.0 && s < 1.0) {
                        hits.emplace_back(t, l);
                    }
                }
            }
            std::ranges::sort(hits);
            for (std::size_t i = 0; i + 1 < hits.size(); ++i) {
                // From the hole into the cookie: what comes next is another edge of the cookie.
                if (hits[i].second != h || hits[i + 1].second == h) {
                    continue;
                }
                const Point2d between = middle + (0.5 * (hits[i].first + hits[i + 1].first)) * way;
                if (contains(loops[h], between)) {
                    continue;
                }
                ways.push_back({h, hits[i + 1].second, middle + (hits[i].first - overlap) * way,
                                middle + (hits[i + 1].first + overlap) * way,
                                hits[i + 1].first - hits[i].first});
                break;
            }
        }
    }
    std::ranges::stable_sort(ways, {}, &Way::size);
    std::vector<std::size_t> group(loops.size());
    for (std::size_t i = 0; i < group.size(); ++i) {
        group[i] = i;
    }
    std::vector<const Way*> chosen;
    for (const Way& way : ways) { // the shortest first, until everything hangs together
        if (group[way.hole] != group[way.to]) {
            const std::size_t old = group[way.hole];
            const std::size_t now = group[way.to];
            std::ranges::replace(group, old, now);
            chosen.push_back(&way);
        }
    }
    if (std::ranges::any_of(group, [&](std::size_t g) { return g != group.front(); })) {
        throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                 "cookieCutter: a hole could not be joined");
    }
    // A second bar on the far side holds the inner wall straight.
    for (std::size_t h = 1; h < loops.size(); ++h) {
        std::vector<Point2d> have;
        for (const Way* way : chosen) {
            if (way->hole == h) {
                have.push_back(unit(way->end - way->from));
            }
        }
        if (have.size() != 1) {
            continue;
        }
        for (const Way& way : ways) {
            if (way.hole == h && dot(unit(way.end - way.from), have.front()) < -0.5) {
                chosen.push_back(&way);
                break;
            }
        }
    }
    std::vector<geo::CutterSpec::Bar> bars;
    for (const Way* way : chosen) {
        bars.push_back({way->from, way->end, width});
    }
    return bars;
}

} // namespace fission::features
