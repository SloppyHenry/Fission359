// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A vessel whose outline changes its size and turns on the way up (AP-4.8, `VesselSpec`). The body
// is put together from its faces. Every corner of a polygon runs along one smooth curve; the side
// between two corners is the ruled surface between their curves, so at every height the outline is
// the exact polygon and neighbouring sides share one and the same edge. A round one is a surface of
// revolution.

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

void check(const Levels& levels) {
    if (levels.size() < 2) {
        refuse("needs two levels");
    }
    for (std::size_t i = 0; i < levels.size(); ++i) {
        if (!std::isfinite(levels[i].z) || !isPositiveFinite(levels[i].radius) ||
            !std::isfinite(levels[i].turn) || (i > 0 && levels[i].z <= levels[i - 1].z)) {
            refuse("the levels must rise and have a size");
        }
    }
}

// Where the corner `at` (at radius 1) is on a level.
gp_Pnt placed(const Point2d& at, const VesselSpec::Level& level, const Point3d& base) {
    const double c = std::cos(level.turn) * level.radius;
    const double s = std::sin(level.turn) * level.radius;
    return gp_Pnt(base.x + c * at.x - s * at.y, base.y + s * at.x + c * at.y, base.z + level.z);
}

// The way of a corner through all levels. The same levels give the same knots for every corner.
occ::handle<Geom_BSplineCurve> wayOf(const Point2d& corner, const Levels& levels,
                                     const Point3d& base) {
    const int count = static_cast<int>(levels.size());
    occ::handle<NCollection_HArray1<gp_Pnt>> points = new NCollection_HArray1<gp_Pnt>(1, count);
    occ::handle<NCollection_HArray1<double>> heights = new NCollection_HArray1<double>(1, count);
    for (int i = 1; i <= count; ++i) {
        const VesselSpec::Level& level = levels[static_cast<std::size_t>(i - 1)];
        points->SetValue(i, placed(corner, level, base));
        heights->SetValue(i, level.z);
    }
    GeomAPI_Interpolate curve(points, heights, /*PeriodicFlag=*/false, 1e-9);
    curve.Perform();
    if (!curve.IsDone()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "vessel: a side cannot be made");
    }
    return curve.Curve();
}

TopoDS_Face sideBetween(const occ::handle<Geom_BSplineCurve>& a,
                        const occ::handle<Geom_BSplineCurve>& b) {
    NCollection_Array2<gp_Pnt> poles(1, 2, 1, a->NbPoles());
    for (int i = 1; i <= a->NbPoles(); ++i) {
        poles.SetValue(1, i, a->Pole(i));
        poles.SetValue(2, i, b->Pole(i));
    }
    NCollection_Array1<double> across(1, 2);
    across.SetValue(1, 0.0);
    across.SetValue(2, 1.0);
    NCollection_Array1<int> ends(1, 2);
    ends.Init(2);
    NCollection_Array1<double> knots(1, a->NbKnots());
    NCollection_Array1<int> times(1, a->NbKnots());
    for (int i = 1; i <= a->NbKnots(); ++i) {
        knots.SetValue(i, a->Knot(i));
        times.SetValue(i, a->Multiplicity(i));
    }
    const occ::handle<Geom_BSplineSurface> surface =
        new Geom_BSplineSurface(poles, across, knots, ends, times, 1, a->Degree());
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
    BRepBuilderAPI_MakePolygon ring;
    const std::size_t count = spec.corners.size();
    for (std::size_t i = 0; i < count; ++i) {
        ring.Add(placed(spec.corners[counterClockwise ? i : count - 1 - i], level, base));
    }
    ring.Close();
    return ring.Wire();
}

void addSides(FaceRoles& roles, const VesselSpec& spec, const Levels& levels, const Point3d& base,
              const std::string& name) {
    if (spec.corners.empty()) {
        const occ::handle<Geom_BSplineCurve> way = wayOf({1.0, 0.0}, levels, base);
        const gp_Ax1 axis(gp_Pnt(base.x, base.y, base.z), gp_Dir(0.0, 0.0, 1.0));
        BRepPrimAPI_MakeRevol turned(BRepBuilderAPI_MakeEdge(way).Edge(), axis);
        roles.emplace_back(name, turned.Shape());
        return;
    }
    std::vector<occ::handle<Geom_BSplineCurve>> ways;
    for (const Point2d& corner : spec.corners) {
        ways.push_back(wayOf(corner, levels, base));
    }
    for (std::size_t i = 0; i < ways.size(); ++i) {
        roles.emplace_back(name + std::to_string(i + 1),
                           sideBetween(ways[i], ways[(i + 1) % ways.size()]));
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
    check(spec.outside);
    FaceRoles roles;
    roles.emplace_back("bottom", flat(ringOf(spec, spec.outside.front(), base, false)));
    addSides(roles, spec, spec.outside, base, "side");
    BRepBuilderAPI_MakeFace top(ringOf(spec, spec.outside.back(), base, true), /*OnlyPlane=*/true);
    if (!spec.inside.empty()) {
        check(spec.inside);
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
