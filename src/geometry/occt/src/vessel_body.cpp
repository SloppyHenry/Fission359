// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A vessel whose outline changes its size and turns on the way up (AP-4.8, `VesselSpec`). The body
// is put together from its faces. Every corner of a polygon runs along one smooth curve; the side
// between two corners is the ruled surface between their curves, so at every height the outline is
// the exact polygon and neighbouring sides share one and the same edge. A round one is a surface of
// revolution. An outline that changes its shape (`VesselSpec::weights`) has a third curve in every
// side, the way of its bend: across, the side is then a conic at every height.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

#include "occt_build.h"
#include "profile_body.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_BezierCurve.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_Array2.hxx>
#include <NCollection_HArray1.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>

namespace fission::geo::occt {

namespace {

using Levels = std::vector<VesselSpec::Level>;

[[noreturn]] void refuse(const char* why) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("vessel: ") + why);
}

void check(const VesselSpec& spec, const Levels& levels) {
    if (levels.size() < 2) {
        refuse("needs two levels");
    }
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (!std::isfinite(levels[i].z) || !isPositiveFinite(levels[i].radius) ||
            !std::isfinite(levels[i].turn) || (i > 0 && levels[i].z <= levels[i - 1].z)) {
            refuse("the levels must rise and have a size");
        }
        if (!spec.weights.empty() && (levels[i].corners.size() != spec.corners.size() ||
                                      levels[i].bends.size() != spec.corners.size())) {
            refuse("every level needs its outline");
        }
    }
}

// Where the corner `at` (at radius 1) is on a level.
gp_Pnt placed(const Point2d& at, const VesselSpec::Level& level, const Point3d& base) {
    const double c = std::cos(level.turn) * level.radius;
    const double s = std::sin(level.turn) * level.radius;
    return gp_Pnt(base.x + c * at.x - s * at.y, base.y + s * at.x + c * at.y, base.z + level.z);
}

// The way of a corner (or of a bend) through all levels: `at` gives its place at radius 1. The same
// levels give the same knots for every way.
template <typename At>
occ::handle<Geom_BSplineCurve> wayOf(const At& at, const Levels& levels, const Point3d& base) {
    const int count = static_cast<int>(levels.size());
    occ::handle<NCollection_HArray1<gp_Pnt>> points = new NCollection_HArray1<gp_Pnt>(1, count);
    occ::handle<NCollection_HArray1<double>> heights = new NCollection_HArray1<double>(1, count);
    for (int i = 1; i <= count; ++i) {
        const VesselSpec::Level& level = levels[static_cast<std::size_t>(i - 1)];
        points->SetValue(i, placed(at(level), level, base));
        heights->SetValue(i, level.z);
    }
    GeomAPI_Interpolate curve(points, heights, /*PeriodicFlag=*/false, 1e-9);
    curve.Perform();
    if (!curve.IsDone()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "vessel: a side cannot be made");
    }
    return curve.Curve();
}

// The side from the way `a` to the way `b`: ruled, or with the way of the bend between them.
TopoDS_Face sideBetween(const occ::handle<Geom_BSplineCurve>& a,
                        const occ::handle<Geom_BSplineCurve>& b,
                        const occ::handle<Geom_BSplineCurve>& bend = {}, double weight = 1.0) {
    const int degree = bend.IsNull() ? 1 : 2;
    NCollection_Array2<gp_Pnt> poles(1, degree + 1, 1, a->NbPoles());
    NCollection_Array2<double> weights(1, degree + 1, 1, a->NbPoles());
    weights.Init(1.0);
    for (int i = 1; i <= a->NbPoles(); ++i) {
        poles.SetValue(1, i, a->Pole(i));
        poles.SetValue(degree + 1, i, b->Pole(i));
        if (!bend.IsNull()) {
            poles.SetValue(2, i, bend->Pole(i));
            weights.SetValue(2, i, weight);
        }
    }
    NCollection_Array1<double> across(1, 2);
    across.SetValue(1, 0.0);
    across.SetValue(2, 1.0);
    NCollection_Array1<int> ends(1, 2);
    ends.Init(degree + 1);
    NCollection_Array1<double> knots(1, a->NbKnots());
    NCollection_Array1<int> times(1, a->NbKnots());
    for (int i = 1; i <= a->NbKnots(); ++i) {
        knots.SetValue(i, a->Knot(i));
        times.SetValue(i, a->Multiplicity(i));
    }
    const occ::handle<Geom_BSplineSurface> surface =
        bend.IsNull()
            ? new Geom_BSplineSurface(poles, across, knots, ends, times, degree, a->Degree())
            : new Geom_BSplineSurface(poles, weights, across, knots, ends, times, degree,
                                      a->Degree());
    return BRepBuilderAPI_MakeFace(surface, 1e-7).Face();
}

// The outline on one level as a closed wire.
TopoDS_Wire ringOf(const VesselSpec& spec, const VesselSpec::Level& level, const Point3d& base,
                   bool counterClockwise) {
    if (spec.corners.empty()) {
        const gp_Ax2 axis(gp_Pnt(base.x, base.y, base.z + level.z),
                          gp_Dir(0.0, 0.0, counterClockwise ? 1.0 : -1.0));
        return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(axis, level.radius)).Edge())
            .Wire();
    }
    const std::size_t count = spec.corners.size();
    if (!spec.weights.empty()) {
        BRepBuilderAPI_MakeWire bent;
        for (std::size_t k = 0; k < count; ++k) {
            const std::size_t i = counterClockwise ? k : count - 1 - k;
            const std::size_t next = (i + 1) % count;
            NCollection_Array1<gp_Pnt> poles(1, 3);
            poles.SetValue(1, placed(level.corners[counterClockwise ? i : next], level, base));
            poles.SetValue(2, placed(level.bends[i], level, base));
            poles.SetValue(3, placed(level.corners[counterClockwise ? next : i], level, base));
            NCollection_Array1<double> weights(1, 3);
            weights.Init(1.0);
            weights.SetValue(2, spec.weights[i]);
            const occ::handle<Geom_BezierCurve> arc = new Geom_BezierCurve(poles, weights);
            bent.Add(BRepBuilderAPI_MakeEdge(arc).Edge());
            if (!bent.IsDone()) {
                refuse("the outline does not form a ring");
            }
        }
        return bent.Wire();
    }
    BRepBuilderAPI_MakePolygon ring;
    for (std::size_t i = 0; i < count; ++i) {
        ring.Add(placed(spec.corners[counterClockwise ? i : count - 1 - i], level, base));
    }
    ring.Close();
    return ring.Wire();
}

void addSides(FaceRoles& roles, const VesselSpec& spec, const Levels& levels, const Point3d& base,
              const std::string& name) {
    if (spec.corners.empty()) {
        const occ::handle<Geom_BSplineCurve> way =
            wayOf([](const auto&) { return Point2d{1.0, 0.0}; }, levels, base);
        const gp_Ax1 axis(gp_Pnt(base.x, base.y, base.z), gp_Dir(0.0, 0.0, 1.0));
        BRepPrimAPI_MakeRevol turned(BRepBuilderAPI_MakeEdge(way).Edge(), axis);
        roles.emplace_back(name, turned.Shape());
        return;
    }
    const std::size_t count = spec.corners.size();
    const bool bent = !spec.weights.empty();
    std::vector<occ::handle<Geom_BSplineCurve>> ways;
    std::vector<occ::handle<Geom_BSplineCurve>> bends(count);
    for (std::size_t i = 0; i < count; ++i) {
        ways.push_back(wayOf(
            [&](const VesselSpec::Level& level) {
                return bent ? level.corners[i] : spec.corners[i];
            },
            levels, base));
        if (bent) {
            bends[i] =
                wayOf([i](const VesselSpec::Level& level) { return level.bends[i]; }, levels, base);
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        roles.emplace_back(
            name + std::to_string(i + 1),
            sideBetween(ways[i], ways[(i + 1) % count], bends[i], bent ? spec.weights[i] : 1.0));
    }
}

TopoDS_Face flat(const TopoDS_Wire& ring) {
    return BRepBuilderAPI_MakeFace(ring, /*OnlyPlane=*/true).Face();
}

} // namespace

NamedSolid makeVessel(const VesselSpec& spec, const Point3d& base) {
    if (!spec.corners.empty() && spec.corners.size() < 3) {
        refuse("an outline needs three corners");
    }
    if (!spec.weights.empty() &&
        (spec.weights.size() != spec.corners.size() ||
         !std::all_of(spec.weights.begin(), spec.weights.end(), isPositiveFinite))) {
        refuse("every side needs a weight");
    }
    check(spec, spec.outside);
    FaceRoles roles;
    roles.emplace_back("bottom", flat(ringOf(spec, spec.outside.front(), base, false)));
    addSides(roles, spec, spec.outside, base, "side");
    BRepBuilderAPI_MakeFace top(ringOf(spec, spec.outside.back(), base, true), /*OnlyPlane=*/true);
    if (!spec.inside.empty()) {
        check(spec, spec.inside);
        if (std::abs(spec.inside.back().z - spec.outside.back().z) > 1e-9 ||
            spec.inside.front().z <= spec.outside.front().z) {
            refuse("the inside must reach from above the underside to the top");
        }
        top.Add(ringOf(spec, spec.inside.back(), base, false));
        addSides(roles, spec, spec.inside, base, "inside");
        roles.emplace_back("floor", flat(ringOf(spec, spec.inside.front(), base, true)));
    }
    roles.emplace_back("top", top.Face());
    return closedBody(std::move(roles), "vessel");
}

} // namespace fission::geo::occt
