// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Every opening is the set of points left by half planes: one for each neighbour (half the web
// away from the middle line) and one for each near piece of the edge (the margin away from it).
// Shifting them all inwards by the corner radius gives the core; so webs and margins hold by
// construction, not by a check afterwards.

#include "fission/geo/pattern2d.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>

namespace fission::geo {

namespace {

using Polygon = std::vector<Point2d>;

constexpr int kLloydSteps = 3;
constexpr double kStraight = 0.02; // a corner that stands out less than this (mm) is left out

Point2d minus(Point2d a, Point2d b) {
    return {a.x - b.x, a.y - b.y};
}
double dot(Point2d a, Point2d b) {
    return a.x * b.x + a.y * b.y;
}
double cross(Point2d a, Point2d b) {
    return a.x * b.y - a.y * b.x;
}
double length(Point2d a) {
    return std::hypot(a.x, a.y);
}

// SplitMix64: a few lines, the same numbers everywhere (the standard distributions are not).
class Dice {
public:
    explicit Dice(std::uint64_t seed) : state_(seed) {}
    double between(double low, double high) {
        state_ += 0x9E3779B97F4A7C15U;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9U;
        z = (z ^ (z >> 27U)) * 0x94D049BB133111EBU;
        z ^= z >> 31U;
        return low + (high - low) * (static_cast<double>(z >> 11U) * 0x1.0p-53);
    }

private:
    std::uint64_t state_;
};

struct Box {
    Point2d low{std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    Point2d high{std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
};

Box boxOf(const AreaLoops& area) {
    Box box;
    for (const Polygon& loop : area) {
        for (const Point2d& p : loop) {
            box.low = {std::min(box.low.x, p.x), std::min(box.low.y, p.y)};
            box.high = {std::max(box.high.x, p.x), std::max(box.high.y, p.y)};
        }
    }
    return box;
}

double signedArea(const Polygon& polygon) {
    double sum = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        sum += cross(polygon[i], polygon[(i + 1) % polygon.size()]);
    }
    return 0.5 * sum;
}

Point2d closestOn(Point2d a, Point2d b, Point2d to) {
    const Point2d way = minus(b, a);
    const double squared = dot(way, way);
    const double t = squared > 0.0 ? std::clamp(dot(minus(to, a), way) / squared, 0.0, 1.0) : 0.0;
    return {a.x + t * way.x, a.y + t * way.y};
}

double toSegment(Point2d a, Point2d b, Point2d from) {
    return length(minus(from, closestOn(a, b, from)));
}

// True when the ends of each segment lie on different sides of the other one, clearly so. Segments
// on one line (the sides of diamonds and honeycombs) have signs that are nothing but rounding, and
// not the same on every processor. A crossing with an end that close to the other segment is not
// missed by the callers: the distance of that end is as good as 0.
bool crossing(Point2d a, Point2d b, Point2d c, Point2d d) {
    constexpr double kClearly = 1e-9; // mm
    const auto apart = [](Point2d from, Point2d to, Point2d p, Point2d q) {
        const Point2d way = minus(to, from);
        const double noise = kClearly * length(way);
        const double one = cross(way, minus(p, from));
        const double other = cross(way, minus(q, from));
        return (one > noise && other < -noise) || (one < -noise && other > noise);
    };
    return apart(a, b, c, d) && apart(c, d, a, b);
}

double segmentToSegment(Point2d a, Point2d b, Point2d c, Point2d d) {
    if (crossing(a, b, c, d)) {
        return 0.0;
    }
    return std::min(
        {toSegment(a, b, c), toSegment(a, b, d), toSegment(c, d, a), toSegment(c, d, b)});
}

bool insideConvex(const Polygon& polygon, Point2d at) {
    if (polygon.size() < 3) {
        return false;
    }
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2d& a = polygon[i];
        if (cross(minus(polygon[(i + 1) % polygon.size()], a), minus(at, a)) < 0.0) {
            return false;
        }
    }
    return true;
}

// Distance of a segment from a filled convex polygon (also of one or two points).
double toConvex(const Polygon& polygon, Point2d a, Point2d b) {
    if (insideConvex(polygon, a) || insideConvex(polygon, b)) {
        return 0.0;
    }
    double least = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        least =
            std::min(least, segmentToSegment(polygon[i], polygon[(i + 1) % polygon.size()], a, b));
    }
    return least;
}

// Keeps the points with (p - from) · way >= least (`way` a unit vector).
void cut(Polygon& polygon, Point2d from, Point2d way, double least) {
    Polygon kept;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[(i + 1) % polygon.size()];
        const double da = dot(minus(a, from), way) - least;
        const double db = dot(minus(b, from), way) - least;
        if (da >= 0.0) {
            kept.push_back(a);
        }
        if ((da > 0.0 && db < 0.0) || (da < 0.0 && db > 0.0)) {
            const double t = da / (da - db);
            kept.push_back({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)});
        }
    }
    polygon = std::move(kept);
}

double reachOf(const Polygon& polygon, Point2d from) {
    double most = 0.0;
    for (const Point2d& p : polygon) {
        most = std::max(most, length(minus(p, from)));
    }
    return most;
}

// Cuts away what is nearer than `least` to the edge of the area, as seen from `middle`. A half
// plane square to the way to the nearest point of a segment keeps the whole segment away.
void cutAtEdge(Polygon& polygon, const AreaLoops& area, Point2d middle, double least) {
    struct Near {
        double distance;
        Point2d a;
        Point2d b;
    };
    std::vector<Near> near;
    const double reach = reachOf(polygon, middle) + least;
    for (const Polygon& loop : area) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d& a = loop[i];
            const Point2d& b = loop[(i + 1) % loop.size()];
            if (const double d = toSegment(a, b, middle); d < reach) {
                near.push_back({d, a, b});
            }
        }
    }
    std::ranges::stable_sort(near, {}, &Near::distance);
    for (const Near& piece : near) {
        if (polygon.empty()) {
            return;
        }
        if (toConvex(polygon, piece.a, piece.b) >= least - 1e-9) {
            continue;
        }
        const Point2d on = closestOn(piece.a, piece.b, middle);
        const Point2d way = minus(middle, on);
        const double far = length(way);
        if (!(far > 1e-9)) {
            polygon.clear();
            return;
        }
        cut(polygon, on, {way.x / far, way.y / far}, least);
    }
}

// Leaves out corners that hardly stand out: what stays is inside what was, so no web gets thinner.
void simplify(Polygon& polygon) {
    bool again = true;
    while (again && polygon.size() > 1) {
        again = false;
        for (std::size_t i = 0; i < polygon.size(); ++i) {
            const Point2d& before = polygon[(i + polygon.size() - 1) % polygon.size()];
            const Point2d& after = polygon[(i + 1) % polygon.size()];
            if (toSegment(before, after, polygon[i]) < kStraight) {
                polygon.erase(polygon.begin() + static_cast<std::ptrdiff_t>(i));
                again = true;
                break;
            }
        }
    }
}

Polygon boxPolygon(const Box& box) {
    return {box.low, {box.high.x, box.low.y}, box.high, {box.low.x, box.high.y}};
}

Polygon around(Point2d middle, const std::vector<Point2d>& corners) {
    Polygon polygon;
    for (const Point2d& corner : corners) {
        polygon.push_back({middle.x + corner.x, middle.y + corner.y});
    }
    return polygon;
}

// What belongs to site `index`: nearer to it than to any other, less `less` at each middle line.
Polygon voronoiCell(const std::vector<Point2d>& sites, std::size_t index, const Box& box,
                    double less) {
    const Point2d site = sites[index];
    Polygon polygon = boxPolygon(box);
    double reach = reachOf(polygon, site);
    for (std::size_t i = 0; i < sites.size() && !polygon.empty(); ++i) {
        const Point2d way = minus(site, sites[i]);
        const double far = length(way);
        if (i == index || 0.5 * far - less > reach || !(far > 1e-9)) {
            continue;
        }
        cut(polygon, sites[i], {way.x / far, way.y / far}, 0.5 * far + less);
        reach = reachOf(polygon, site);
    }
    return polygon;
}

Point2d centroidOf(const Polygon& polygon, Point2d otherwise) {
    const double area = signedArea(polygon);
    if (!(area > 1e-9)) {
        return otherwise;
    }
    Point2d sum;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[(i + 1) % polygon.size()];
        const double part = cross(a, b);
        sum.x += (a.x + b.x) * part;
        sum.y += (a.y + b.y) * part;
    }
    return {sum.x / (6.0 * area), sum.y / (6.0 * area)};
}

std::vector<Point2d> scattered(const AreaLoops& area, const Box& box, std::size_t count,
                               std::uint32_t seed) {
    constexpr int kChoices = 6; // the one farthest from the others is taken: no crowds, no gaps
    Dice dice(seed);
    std::vector<Point2d> sites;
    for (std::size_t tries = 0; sites.size() < count && tries < count * 100; ++tries) {
        std::optional<Point2d> best;
        double farthest = -1.0;
        for (int k = 0; k < kChoices; ++k) {
            const double x = dice.between(box.low.x, box.high.x);
            const double y = dice.between(box.low.y, box.high.y);
            if (!insideArea(area, {x, y})) {
                continue;
            }
            double nearest = std::numeric_limits<double>::max();
            for (const Point2d& site : sites) {
                nearest = std::min(nearest, length(minus(site, {x, y})));
            }
            if (nearest > farthest) {
                farthest = nearest;
                best = {x, y};
            }
        }
        if (best) {
            sites.push_back(*best);
        }
    }
    return sites;
}

struct Seat {
    std::string name;
    Point2d middle;
    Polygon core;
};

// The places of a regular pattern, named after row and column, from the middle of the area.
std::vector<Seat> regularSeats(const Box& box, const OpeningSpec& spec, double radius) {
    const double size = spec.cellSize;
    const double half = 0.5 * (size - spec.web) - radius; // middle to side, for the core
    double stepX = size;
    double stepY = size * std::sqrt(3.0) / 2.0;
    Polygon shape{{0.0, 0.0}};
    if (spec.pattern == OpeningPattern::honeycomb) {
        shape.clear();
        for (int k = 0; k < 6; ++k) { // flat sides left and right, a corner on top
            const double angle = (30.0 + 60.0 * k) * std::numbers::pi / 180.0;
            const double corner = half / std::cos(std::numbers::pi / 6.0);
            shape.push_back({corner * std::cos(angle), corner * std::sin(angle)});
        }
    } else if (spec.pattern == OpeningPattern::diamonds) {
        // Half as high again as wide; `size` is the distance of two parallel sides.
        const double wide = std::hypot(1.0, 1.5) / (2.0 * 1.5);
        stepX = 2.0 * wide * size;
        stepY = 1.5 * wide * size;
        const double w = 2.0 * half * wide;
        shape = {{w, 0.0}, {0.0, 1.5 * w}, {-w, 0.0}, {0.0, -1.5 * w}};
    }
    const Point2d middle{0.5 * (box.low.x + box.high.x), 0.5 * (box.low.y + box.high.y)};
    const int rows = static_cast<int>(std::ceil((box.high.y - box.low.y) / (2.0 * stepY))) + 1;
    const int columns = static_cast<int>(std::ceil((box.high.x - box.low.x) / (2.0 * stepX))) + 1;
    std::vector<Seat> seats;
    for (int row = -rows; row <= rows; ++row) {
        for (int column = -columns; column <= columns; ++column) {
            const double shift = row % 2 != 0 ? 0.5 : 0.0;
            const Point2d at{middle.x + (column + shift) * stepX, middle.y + row * stepY};
            seats.push_back(
                {std::to_string(row) + "_" + std::to_string(column), at, around(at, shape)});
        }
    }
    return seats;
}

} // namespace

bool insideArea(const AreaLoops& area, Point2d at) {
    bool inside = false;
    for (const Polygon& loop : area) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d& a = loop[i];
            const Point2d& b = loop[(i + 1) % loop.size()];
            if ((a.y <= at.y) != (b.y <= at.y) &&
                at.x < a.x + (at.y - a.y) / (b.y - a.y) * (b.x - a.x)) {
                inside = !inside;
            }
        }
    }
    return inside;
}

std::size_t expectedOpenings(const AreaLoops& area, const OpeningSpec& spec) {
    double size = 0.0;
    for (std::size_t i = 0; i < area.size(); ++i) {
        size += (i == 0 ? 1.0 : -1.0) * std::abs(signedArea(area[i]));
    }
    const double each =
        spec.cellSize * spec.cellSize *
        (spec.pattern == OpeningPattern::diamonds ? 13.0 / 12.0 : std::sqrt(3.0) / 2.0);
    const double count = std::max(0.0, size) / each;
    return count < 1e9 ? static_cast<std::size_t>(std::ceil(count)) : std::size_t{1000000000};
}

std::vector<PatternCell> patternOpenings(const AreaLoops& area, const OpeningSpec& spec,
                                         const std::function<bool()>& stop) {
    const auto stopped = [&stop] { return stop && stop(); };
    if (area.empty() || area.front().size() < 3) {
        return {};
    }
    const Box box = boxOf(area);
    const bool circles = spec.pattern == OpeningPattern::circles;
    const double radius = circles ? 0.5 * (spec.cellSize - spec.web) : 0.5 * spec.web;
    std::vector<Seat> seats;
    if (spec.pattern == OpeningPattern::voronoi) {
        std::vector<Point2d> sites = scattered(area, box, expectedOpenings(area, spec), spec.seed);
        for (int step = 0; step < kLloydSteps; ++step) {
            std::vector<Point2d> moved = sites;
            for (std::size_t i = 0; i < sites.size(); ++i) {
                if (stopped()) {
                    return {};
                }
                Polygon cell = voronoiCell(sites, i, box, 0.0);
                cutAtEdge(cell, area, sites[i], spec.margin);
                const Point2d centre = centroidOf(cell, sites[i]);
                if (insideArea(area, centre)) {
                    moved[i] = centre;
                }
            }
            sites = std::move(moved);
        }
        for (std::size_t i = 0; i < sites.size(); ++i) {
            if (stopped()) {
                return {};
            }
            seats.push_back({std::to_string(i + 1), sites[i],
                             voronoiCell(sites, i, box, 0.5 * spec.web + radius)});
        }
    } else {
        seats = regularSeats(box, spec, radius);
    }

    std::vector<PatternCell> cells;
    for (Seat& seat : seats) {
        if (stopped()) {
            return {};
        }
        if (seat.core.empty() || !insideArea(area, seat.middle)) {
            continue;
        }
        if (circles) { // a circle stays a whole circle or is left out
            if (webToEdge({"", seat.core, radius}, area) < spec.margin - 1e-9) {
                continue;
            }
        } else {
            cutAtEdge(seat.core, area, seat.middle, spec.margin + radius);
            simplify(seat.core);
        }
        if (seat.core.empty() || !insideArea(area, seat.core.front())) {
            continue;
        }
        cells.push_back({std::move(seat.name), std::move(seat.core), radius});
    }
    return cells;
}

double webBetween(const PatternCell& a, const PatternCell& b) {
    double least = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < a.core.size(); ++i) {
        least = std::min(least, toConvex(b.core, a.core[i], a.core[(i + 1) % a.core.size()]));
    }
    return least - a.radius - b.radius;
}

double webToEdge(const PatternCell& cell, const AreaLoops& area) {
    double least = std::numeric_limits<double>::max();
    for (const Polygon& loop : area) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            least = std::min(least, toConvex(cell.core, loop[i], loop[(i + 1) % loop.size()]));
        }
    }
    return least - cell.radius;
}

namespace {

// Whether an edge of one shape crosses an edge of the other or comes closer than `clearance`.
bool edgesMeet(const AreaLoops& shape, const AreaLoops& other, double clearance) {
    const auto toSide = [](Point2d p, Point2d a, Point2d b) {
        const double x = b.x - a.x;
        const double y = b.y - a.y;
        const double square = x * x + y * y;
        const double t =
            square > 0.0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / square, 0.0, 1.0) : 0.0;
        return std::hypot(p.x - a.x - t * x, p.y - a.y - t * y);
    };
    for (const std::vector<Point2d>& loop : shape) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d a = loop[i];
            const Point2d b = loop[(i + 1) % loop.size()];
            for (const std::vector<Point2d>& edge : other) {
                for (std::size_t k = 0; k < edge.size(); ++k) {
                    const Point2d c = edge[k];
                    const Point2d d = edge[(k + 1) % edge.size()];
                    if (std::min(c.x, d.x) > std::max(a.x, b.x) + clearance ||
                        std::max(c.x, d.x) < std::min(a.x, b.x) - clearance ||
                        std::min(c.y, d.y) > std::max(a.y, b.y) + clearance ||
                        std::max(c.y, d.y) < std::min(a.y, b.y) - clearance) {
                        continue;
                    }
                    if (crossing(a, b, c, d) ||
                        std::min({toSide(a, c, d), toSide(b, c, d), toSide(c, a, b),
                                  toSide(d, a, b)}) < clearance) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

} // namespace

bool liesInArea(const AreaLoops& shape, const AreaLoops& area, double clearance) {
    for (const std::vector<Point2d>& loop : shape) {
        if (!std::ranges::all_of(loop, [&](Point2d p) { return insideArea(area, p); })) {
            return false;
        }
    }
    if (edgesMeet(shape, area, clearance)) {
        return false;
    }
    for (std::size_t k = 1; k < area.size(); ++k) {
        if (!area[k].empty() && insideArea(shape, area[k].front())) {
            return false;
        }
    }
    return true;
}

bool areasTouch(const AreaLoops& a, const AreaLoops& b, double clearance) {
    return edgesMeet(a, b, clearance) || insideArea(a, b.front().front()) ||
           insideArea(b, a.front().front());
}

double openingArea(const PatternCell& cell) {
    double around = 0.0;
    for (std::size_t i = 0; i < cell.core.size(); ++i) {
        around += length(minus(cell.core[(i + 1) % cell.core.size()], cell.core[i]));
    }
    return std::abs(signedArea(cell.core)) + around * cell.radius +
           std::numbers::pi * cell.radius * cell.radius;
}

} // namespace fission::geo
