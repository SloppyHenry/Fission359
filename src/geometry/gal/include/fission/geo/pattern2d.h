// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Patterns of openings in a flat area (AP-4.7a): Voronoi cells, honeycombs, circles, diamonds.
// Pure calculation without a kernel: the same values give the same pattern on every computer.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fission/geo/outline.h"

namespace fission::geo {

enum class OpeningPattern { voronoi, honeycomb, circles, diamonds };

/// One opening: every point not farther than `radius` from the convex polygon `core` (counter-
/// clockwise). So its corners are true arcs; a core of one point is a circle, one of two points
/// a slot. `name` is unique in its pattern.
struct PatternCell {
    std::string name;
    std::vector<Point2d> core;
    double radius = 0.0;
};

/// The area to fill: closed polygons (the last point joins the first), the outside first, then the
/// holes in it.
using AreaLoops = std::vector<std::vector<Point2d>>;

struct OpeningSpec {
    OpeningPattern pattern = OpeningPattern::voronoi;
    double cellSize = 8.0;  ///< From the middle of one opening to the next (mm; Voronoi: about).
    double web = 1.6;       ///< Material left between two openings, at least (mm).
    double margin = 3.0;    ///< Material left to the edge of the area, at least (mm).
    std::uint32_t seed = 1; ///< Voronoi only: another number, another pattern.
};

/// The size a cell must have at least so that something is left open beside the web.
inline double smallestCellSize(double web) {
    return 2.0 * web + 0.4;
}

/// About how many openings the pattern will have; cheap.
std::size_t expectedOpenings(const AreaLoops& area, const OpeningSpec& spec);

/// The openings, whole or cut straight along the edge of the area. Empty when none fits, or when
/// `stop` says so. The caller has checked the numbers (all finite, `cellSize` at least
/// `smallestCellSize(web)`, web positive, margin not negative).
std::vector<PatternCell> patternOpenings(const AreaLoops& area, const OpeningSpec& spec,
                                         const std::function<bool()>& stop = {});

/// Whether a point lies in the area (not in one of its holes).
bool insideArea(const AreaLoops& area, Point2d at);

/// The material left between two openings, and between an opening and the edge of the area (mm).
double webBetween(const PatternCell& a, const PatternCell& b);
double webToEdge(const PatternCell& cell, const AreaLoops& area);

/// Whether a shape (its outside first, then its holes) lies in the area with at least `clearance`
/// (mm, positive) to its edge, and no hole of the area lies in the shape.
bool liesInArea(const AreaLoops& shape, const AreaLoops& area, double clearance);

/// Whether two shapes (outside first, then the holes) overlap or come closer than `clearance`.
/// One that lies in a hole of the other does not touch it.
bool areasTouch(const AreaLoops& a, const AreaLoops& b, double clearance);

/// The area of one opening (mm²).
double openingArea(const PatternCell& cell);

} // namespace fission::geo
