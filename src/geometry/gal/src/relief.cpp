// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/relief.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace fission::geo {

namespace {

constexpr int kParts = 24;     // of a curve
constexpr int kRows = 300;     // level lines through the drawing
constexpr double kLies = 0.02; // of a layer: less than this on another one is rounding

using Loop = std::vector<Point2d>;

struct Polygons {
    std::vector<Loop> loops;
    bool evenOdd = false;
};

void addArc(Loop& loop, const Point2d& a, const Point2d& m, const Point2d& b) {
    const double mx = m.x - a.x;
    const double my = m.y - a.y;
    const double bx = b.x - a.x;
    const double by = b.y - a.y;
    const double cross = 2.0 * (mx * by - my * bx);
    if (std::abs(cross) < 1e-12) {
        loop.push_back(a);
        return;
    }
    const double mm = mx * mx + my * my;
    const double bb = bx * bx + by * by;
    const Point2d c{a.x + (by * mm - my * bb) / cross, a.y + (mx * bb - bx * mm) / cross};
    const double from = std::atan2(a.y - c.y, a.x - c.x);
    constexpr double kTurn = 2.0 * std::numbers::pi;
    double sweep = std::atan2(b.y - c.y, b.x - c.x) - from;
    sweep -= kTurn * std::floor(sweep / kTurn);
    if (cross < 0.0) {
        sweep -= kTurn;
    }
    const double r = std::hypot(a.x - c.x, a.y - c.y);
    for (int i = 0; i < kParts; ++i) {
        const double angle = from + sweep * i / kParts;
        loop.push_back({c.x + r * std::cos(angle), c.y + r * std::sin(angle)});
    }
}

Polygons polygonsOf(const LogoShape& shape) {
    Polygons made;
    made.evenOdd = shape.evenOdd;
    for (const std::vector<LogoSegment>& outline : shape.loops) {
        Loop& loop = made.loops.emplace_back();
        for (const LogoSegment& segment : outline) {
            const auto& p = segment.points;
            if (segment.kind == LogoSegment::Kind::line) {
                loop.push_back(p[0]);
            } else if (segment.kind == LogoSegment::Kind::arc) {
                addArc(loop, p[0], p[1], p[2]);
            } else {
                for (int i = 0; i < kParts; ++i) {
                    const double t = static_cast<double>(i) / kParts;
                    const double u = 1.0 - t;
                    const double a = u * u * u;
                    const double b = 3.0 * u * u * t;
                    const double c = 3.0 * u * t * t;
                    const double d = t * t * t;
                    loop.push_back({a * p[0].x + b * p[1].x + c * p[2].x + d * p[3].x,
                                    a * p[0].y + b * p[1].y + c * p[2].y + d * p[3].y});
                }
            }
        }
    }
    return made;
}

using Stretches = std::vector<std::pair<double, double>>;

// Where the level line at `y` runs through the shape.
Stretches across(const Polygons& shape, double y) {
    std::vector<std::pair<double, int>> cuts;
    for (const Loop& loop : shape.loops) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d& a = loop[i];
            const Point2d& b = loop[(i + 1) % loop.size()];
            if ((a.y <= y) != (b.y <= y)) {
                cuts.emplace_back(a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x), b.y > a.y ? 1 : -1);
            }
        }
    }
    std::ranges::sort(cuts);
    Stretches stretches;
    int winding = 0;
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
        winding += shape.evenOdd ? 1 : cuts[i].second;
        if (shape.evenOdd ? winding % 2 != 0 : winding != 0) {
            stretches.emplace_back(cuts[i].first, cuts[i + 1].first);
        }
    }
    return stretches;
}

double shared(const Stretches& a, const Stretches& b) {
    double sum = 0.0;
    for (const auto& [from, to] : a) {
        for (const auto& [low, high] : b) {
            sum += std::max(0.0, std::min(to, high) - std::max(from, low));
        }
    }
    return sum;
}

} // namespace

std::vector<int> layerLevels(const std::vector<LogoShape>& layers) {
    std::vector<Polygons> shapes;
    double low = std::numeric_limits<double>::max();
    double high = std::numeric_limits<double>::lowest();
    for (const LogoShape& layer : layers) {
        for (const Loop& loop : shapes.emplace_back(polygonsOf(layer)).loops) {
            for (const Point2d& p : loop) {
                low = std::min(low, p.y);
                high = std::max(high, p.y);
            }
        }
    }
    const std::size_t count = layers.size();
    std::vector<double> own(count, 0.0);
    std::vector<std::vector<double>> on(count, std::vector<double>(count, 0.0));
    for (int row = 0; row < kRows; ++row) {
        const double y = low + (high - low) * (row + 0.5) / kRows;
        std::vector<Stretches> stretches;
        stretches.reserve(count);
        for (const Polygons& shape : shapes) {
            stretches.push_back(across(shape, y));
        }
        for (std::size_t i = 0; i < count; ++i) {
            own[i] += shared(stretches[i], {{std::numeric_limits<double>::lowest(),
                                             std::numeric_limits<double>::max()}});
            for (std::size_t k = 0; k < i; ++k) {
                on[i][k] += shared(stretches[i], stretches[k]);
            }
        }
    }
    std::vector<int> levels(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t k = 0; k < i; ++k) {
            if (on[i][k] > kLies * own[i]) {
                levels[i] = std::max(levels[i], levels[k] + 1);
            }
        }
    }
    return levels;
}

} // namespace fission::geo
