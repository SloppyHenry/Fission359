// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <vector>

#include "fission/geo/outline.h"

namespace fission::geo {

/// A piece of the outline of a drawing. Each begins exactly where the one before it ends.
struct LogoSegment {
    enum class Kind { line, arc, cubic };
    Kind kind = Kind::line;
    /// line: start, end. arc: start, a point on it, end. cubic: the four points of a Bézier curve.
    std::array<Point2d, 4> points;

    const Point2d& start() const { return points[0]; }
    const Point2d& end() const {
        return points[kind == Kind::line ? 1 : kind == Kind::arc ? 2 : 3];
    }
};

/// Closed outlines filled together, as one shape of an SVG file.
struct LogoShape {
    std::vector<std::vector<LogoSegment>> loops;
    bool evenOdd = false; ///< The fill rule; otherwise every winding counts.
    bool ink = true;      ///< false: it is as light as the paper and covers what lies under it.
};

/// A drawing that is raised or engraved (AP-4.4e). The shapes lie on each other in this order, the
/// last one on top. The unit does not matter: the drawing is scaled to the wanted width.
struct LogoDrawing {
    std::vector<LogoShape> shapes;
};

} // namespace fission::geo
