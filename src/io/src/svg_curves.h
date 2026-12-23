// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/io: the curves of an SVG file, and which of them are straight or a piece of a
// circle. Shared by the import as a sketch (svg_import.cpp) and as a logo (svg_logo.cpp).

#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "fission/core/sketch.h"

namespace fission::io::svg {

using core::SketchPoint;

inline constexpr double kPxToMm = 25.4 / 96.0;
inline constexpr double kPi = std::numbers::pi;

struct Cubic {
    SketchPoint p0, p1, p2, p3;
};

inline SketchPoint at(const Cubic& c, double t) {
    const double s = 1.0 - t;
    const double a = s * s * s;
    const double b = 3 * s * s * t;
    const double d = 3 * s * t * t;
    const double e = t * t * t;
    return {a * c.p0.u + b * c.p1.u + d * c.p2.u + e * c.p3.u,
            a * c.p0.v + b * c.p1.v + d * c.p2.v + e * c.p3.v};
}

inline double dist(const SketchPoint& a, const SketchPoint& b) {
    return std::hypot(a.u - b.u, a.v - b.v);
}

inline double distToLine(const SketchPoint& p, const SketchPoint& a, const SketchPoint& b) {
    const double length = dist(a, b);
    if (length < 1e-12) {
        return dist(p, a);
    }
    return std::abs((b.u - a.u) * (a.v - p.v) - (a.u - p.u) * (b.v - a.v)) / length;
}

struct Arc {
    SketchPoint centre;
    double radius = 0.0;
    bool ccw = true;
    double sweep = 0.0; ///< radians, positive
};

// Does this cubic follow a circle (within `tol`)? Circle through start, middle and end, then the
// other samples are checked against it.
inline std::optional<Arc> asArc(const Cubic& c, double tol) {
    const SketchPoint m = at(c, 0.5);
    const double ax = c.p3.u - c.p0.u;
    const double ay = c.p3.v - c.p0.v;
    const double bx = m.u - c.p0.u;
    const double by = m.v - c.p0.v;
    const double cross = ax * by - ay * bx;
    if (std::abs(cross) < 1e-9) {
        return std::nullopt;
    }
    const double a2 = ax * ax + ay * ay;
    const double b2 = bx * bx + by * by;
    const double d = 2.0 * cross;
    Arc arc;
    arc.centre = {c.p0.u + (by * a2 - ay * b2) / d, c.p0.v + (ax * b2 - bx * a2) / d};
    arc.radius = dist(arc.centre, c.p0);
    tol = std::max(tol, 0.001 * arc.radius); // a Bézier circle is off by 0.03 % of the radius
    if (arc.radius > 1e5 || std::abs(dist(arc.centre, c.p3) - arc.radius) > tol) {
        return std::nullopt;
    }
    for (const double t : {0.125, 0.25, 0.5, 0.75, 0.875}) {
        if (std::abs(dist(arc.centre, at(c, t)) - arc.radius) > tol) {
            return std::nullopt;
        }
    }
    arc.ccw = (c.p0.u - arc.centre.u) * (m.v - arc.centre.v) -
                  (c.p0.v - arc.centre.v) * (m.u - arc.centre.u) >
              0.0;
    const double a0 = std::atan2(c.p0.v - arc.centre.v, c.p0.u - arc.centre.u);
    const double a1 = std::atan2(c.p3.v - arc.centre.v, c.p3.u - arc.centre.u);
    double sweep = arc.ccw ? a1 - a0 : a0 - a1;
    while (sweep <= 0.0) {
        sweep += 2.0 * kPi;
    }
    while (sweep > 2.0 * kPi) {
        sweep -= 2.0 * kPi;
    }
    arc.sweep = sweep;
    return arc;
}

inline bool isLine(const Cubic& c, double tol) {
    return distToLine(c.p1, c.p0, c.p3) <= tol && distToLine(c.p2, c.p0, c.p3) <= tol;
}

} // namespace fission::io::svg
