// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "fission/geo/mesh.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// Where a point goes. Deformations and surface structures are written as such functions.
using PointMap = std::function<Point3d(const Point3d&)>;
/// Asked now and then by long loops; true: give up.
using StopAsked = std::function<bool()>;

/// How fine a mesh has to be before its points are moved (AP-4.3, also for surface structures).
struct RefineSpec {
    /// Edges longer than this are split (mm).
    double length = 0.2;
    /// The way the points will go. With it an edge is only split where it matters: when it would
    /// run further than `tolerance` from its true, bent course. Without it every long edge is.
    PointMap map;
    double tolerance = 0.01; ///< mm
    /// Edges between `finest` and `length` are still split when they are off by more than
    /// `rough` (a strong deformation makes `length` too long to follow it).
    double finest = 0.2;
    double rough = 0.05;
    /// Edges longer than this are always split (0: no such limit), so that no wave hides between
    /// the places that are looked at.
    double coarsest = 0.0;
    /// Long narrow rectangles (the strips on the wall of a cylinder) are first cut across into
    /// nearly square pieces, no shorter than `finest`. Halving alone keeps their triangles narrow
    /// down to the smallest one: several times as many as needed.
    bool squareFirst = false;
    std::size_t maxTriangles = 2'000'000;
    /// One per triangle: only the edges of those with 1 are split (empty: of all). A neighbour
    /// is cut along with a shared edge, it stays where it is.
    std::vector<std::uint8_t> only;
};

struct RefinedMesh {
    TriangleSoup soup;    ///< Empty when `stop` asked to give up.
    bool coarser = false; ///< `maxTriangles` was reached before every edge was short enough.
    double longest = 0.0; ///< The longest edge that should still have been split (mm).
    std::vector<std::uint8_t> only; ///< `RefineSpec::only` for the triangles of the result.
};

/// Splits the long edges of a closed mesh in the middle, longest first, always for both triangles
/// at an edge: the surface stays closed and where it was, only with more points. The longest side
/// of a triangle is always split with it, so no triangle gets flat. The first points of the result
/// are those of `soup`.
RefinedMesh refineMesh(TriangleSoup soup, const RefineSpec& spec, const StopAsked& stop = {});

} // namespace fission::geo
