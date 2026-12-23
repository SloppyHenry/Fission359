// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering on any surface of a mesh (AP-4.4d). The ink lies in a plane that touches the surface.
// It is projected along the normal of that plane; from there its height counts square to the
// surface. Pure calculation: the caller lays out the ink and joins the result with the body.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "fission/geo/mesh.h"
#include "fission/geo/pattern2d.h"
#include "fission/geo/refine.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/solid.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// Where the surface leans away from the plane by more than this (degrees), ink would be drawn out
/// too long: it takes none there.
inline constexpr double kSteepestInk = 60.0;

struct SurfaceSpot {
    Point3d at;
    Point3d out; ///< Unit normal, out of the body; even across the small facets of a round surface.
};

/// The surface of a closed mesh that may take ink.
class InkSurface {
public:
    /// `soup`: equal points merged. `on`: one per triangle, 1 where ink may go; empty: everywhere.
    InkSurface(TriangleSoup soup, std::vector<std::uint8_t> on);
    ~InkSurface();
    InkSurface(InkSurface&&) noexcept;
    InkSurface& operator=(InkSurface&&) noexcept;
    InkSurface(const InkSurface&) = delete;
    InkSurface& operator=(const InkSurface&) = delete;

    const TriangleSoup& soup() const;
    /// The box round the part that takes ink, seen in axes turned by `turn` (rows of a rotation).
    Bounds box(const std::array<Point3d, 3>& axes) const;

    /// The place nearest to `point`; nothing only when no triangle takes ink.
    std::optional<SurfaceSpot> nearest(const Point3d& point) const;
    /// The place nearest to `point` on the line through it along `way` whose surface looks that
    /// way.
    std::optional<SurfaceSpot> along(const Point3d& point, const Point3d& way) const;

    /// What can be reached from the origin of `frame` (on the surface, u x v out of the body)
    /// without a step over an edge of the part, over a sharp edge (more than 40 degrees) or over a
    /// place that is too steep.
    class Patch;
    std::shared_ptr<const Patch> patch(const SketchFrame& frame) const;

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

/// A part of an `InkSurface`, seen from above in the plane of its frame.
class InkSurface::Patch {
public:
    virtual ~Patch() = default;
    /// Its outline in the plane, the outside first. Empty when there is nothing.
    virtual const AreaLoops& area() const = 0;
    /// The place above or below a point of the plane.
    virtual std::optional<SurfaceSpot> at(Point2d p) const = 0;
};

struct InkResult {
    TriangleSoup tool;   ///< To be joined with the body or cut out of it; empty: see below.
    bool missed = false; ///< Part of the ink has no surface below it.
    std::optional<double> largest; ///< The height is too large; this one works (0: none does).
    bool stopped = false;
};

/// Bends a flat body made of ink (`slab`, in the coordinates of the plane, any thickness: z above 0
/// becomes the outside, below 0 the inside) onto the patch. `height` as in `EmbossSpec`: positive
/// stands up from the surface, negative goes into it.
InkResult inkOnSurface(const InkSurface& surface, const InkSurface::Patch& patch,
                       const TriangleSoup& slab, double height, const StopAsked& stop = {});

} // namespace fission::geo
