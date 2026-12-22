// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

#include "fission/geo/mesh.h"
#include "fission/geo/refine.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// The straight line a deformation works along, with the reach of the body around it.
struct DeformFrame {
    Point3d point;           ///< On the line.
    Point3d axis{0, 0, 1};   ///< Unit vector along the line.
    Point3d side{1, 0, 0};   ///< Unit vector across: where a bend goes to.
    double low = 0.0;        ///< The body begins here along `axis`, seen from `point` (mm) ...
    double high = 0.0;       ///< ... and ends here.
    double reach = 0.0;      ///< Largest distance of the body from the line.
    double sideReach = 0.0;  ///< How far the body reaches along `side` (0 when not at all).
    double sideBehind = 0.0; ///< The same against `side`.
    Point3d boxMin;
    Point3d boxMax;
};

/// `axis` and `side` need not have length 1; `side` is made square to `axis`.
DeformFrame deformFrame(const TriangleSoup& soup, const Point3d& point, const Point3d& axis,
                        const Point3d& side);

/// Turns every slice across the axis, evenly from nothing at the low end to `degrees` at the high
/// end. The volume stays.
PointMap twistMap(const DeformFrame& frame, double degrees);

/// Bends the part between the fractions `from` and `to` (0 to 1 along the axis) round a circle, by
/// `degrees` towards `side`; what lies beyond goes on straight. The place `fixed` (a fraction)
/// stays where it is. The length of the axis stays.
PointMap bendMap(const DeformFrame& frame, double degrees, double from, double to, double fixed);
/// The largest angle `bendMap` can take before the inner side is folded over.
double largestBend(const DeformFrame& frame, double from, double to, bool towardsSide);

/// Makes the high end `factor` times as wide as it was, evenly from 1 at the low end.
PointMap taperMap(const DeformFrame& frame, double factor);

/// Even waves along the axis: the body gets wider and narrower by up to `height` at its widest.
PointMap waveMap(const DeformFrame& frame, double height, double length);

/// Irregular bumps up to about `height`, with `length` between them; `seed` picks the pattern.
PointMap noiseMap(const DeformFrame& frame, double height, double length, std::uint32_t seed);

/// Moves every point part of the way (`amount` 0 to 1) onto a ball round the middle of the box.
PointMap spherizeMap(const DeformFrame& frame, double amount);

/// Uneven scaling about `fixed`: the only one there is, for the tool "Distort" (rule 11).
PointMap distortMap(const Point3d& fixed, const Point3d& factors);

/// The largest way a point of the mesh goes (mm).
double largestWay(const TriangleSoup& soup, const PointMap& map);

/// The mesh made fine enough for `spec.map` and then moved. Empty when `stop` asked to give up.
RefinedMesh deformMesh(TriangleSoup soup, const RefineSpec& spec, const StopAsked& stop = {});

/// Whether a triangle of `soup` runs through another one: the surface cuts itself. With `before`
/// (the same triangles as they were), places that did so already do not count. Touching is no cut.
bool cutsItself(const TriangleSoup& soup, const TriangleSoup* before = nullptr,
                const StopAsked& stop = {});

} // namespace fission::geo
