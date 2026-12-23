// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// An outline of lines and arcs turned about the vertical axis (AP-4.8, `TurnedSpec`).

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
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kJoin = 1e-7; // mm

[[noreturn]] void refuse(const char* why) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("turned body: ") + why);
}

void check(const TurnedSpec& spec) {
    if (spec.outline.size() < 2) {
        refuse("needs an outline");
    }
    for (std::size_t i = 0; i < spec.outline.size(); ++i) {
        const ProfileEdge& edge = spec.outline[i];
        if (edge.through.size() != (edge.kind == ProfileEdge::Kind::line ? 2U : 3U)) {
            refuse("a piece has the wrong number of points");
        }
        for (const Point2d& p : edge.through) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.x < 0.0) {
                refuse("a point is not finite or behind the axis");
            }
        }
        const Point2d& end = edge.through.back();
        const Point2d& next = spec.outline[(i + 1) % spec.outline.size()].through.front();
        if (std::hypot(end.x - next.x, end.y - next.y) > kJoin) {
            refuse("the pieces do not meet");
        }
    }
}

} // namespace

NamedSolid makeTurnedBody(const TurnedSpec& spec, const Point3d& base) {
    check(spec);
    const auto placed = [&base](const Point2d& p) {
        return gp_Pnt(base.x + p.x, base.y, base.z + p.y);
    };
    const std::size_t count = spec.outline.size();
    std::vector<TopoDS_Vertex> corners;
    for (const ProfileEdge& edge : spec.outline) {
        corners.push_back(BRepBuilderAPI_MakeVertex(placed(edge.through.front())));
    }
    BRepBuilderAPI_MakeWire wire;
    for (std::size_t i = 0; i < count; ++i) {
        const std::vector<Point2d>& p = spec.outline[i].through;
        const TopoDS_Vertex& from = corners[i];
        const TopoDS_Vertex& to = corners[(i + 1) % count];
        if (spec.outline[i].kind == ProfileEdge::Kind::line) {
            BRepBuilderAPI_MakeEdge made(from, to);
            if (!made.IsDone()) {
                refuse("a line cannot be made");
            }
            wire.Add(made.Edge());
        } else {
            const GC_MakeArcOfCircle arc(placed(p[0]), placed(p[1]), placed(p[2]));
            if (!arc.IsDone()) {
                refuse("an arc cannot be made");
            }
            BRepBuilderAPI_MakeEdge made(arc.Value(), from, to);
            if (!made.IsDone()) {
                refuse("an arc cannot be made");
            }
            wire.Add(made.Edge());
        }
        if (!wire.IsDone()) {
            refuse("the pieces do not form a chain");
        }
    }
    BRepBuilderAPI_MakeFace face(wire.Wire(), /*OnlyPlane=*/true);
    if (!face.IsDone()) {
        refuse("the outline is not closed");
    }
    const gp_Ax1 axis(gp_Pnt(base.x, base.y, base.z), gp_Dir(0.0, 0.0, 1.0));
    BRepPrimAPI_MakeRevol turned(face.Face(), axis);
    if (!turned.IsDone() || turned.Shape().ShapeType() != TopAbs_SOLID) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "turned body: the kernel failed");
    }
    FaceRoles roles;
    for (std::size_t i = 0; i < count; ++i) {
        const std::vector<Point2d>& p = spec.outline[i].through;
        if (p.front().x < kJoin && p.back().x < kJoin &&
            spec.outline[i].kind == ProfileEdge::Kind::line) {
            continue; // on the axis
        }
        // The face that goes through the middle of the piece. (The history of the kernel does not
        // name a face for every piece.)
        const Point2d middle = spec.outline[i].kind == ProfileEdge::Kind::line
                                   ? Point2d{(p[0].x + p[1].x) / 2.0, (p[0].y + p[1].y) / 2.0}
                                   : p[1];
        const TopoDS_Vertex on = BRepBuilderAPI_MakeVertex(placed(middle));
        std::vector<TopoDS_Shape> found;
        for (TopExp_Explorer it(turned.Shape(), TopAbs_FACE); it.More(); it.Next()) {
            const BRepExtrema_DistShapeShape distance(on, it.Current());
            if (distance.IsDone() && distance.Value() < 1e-6) {
                found.push_back(it.Current());
            }
        }
        if (found.size() != 1) {
            throw GeometryError(GeometryErrorCode::kernelFailure,
                                "turned body: a face could not be found");
        }
        roles.emplace_back(spec.outline[i].name, found.front());
    }
    TopoDS_Solid solid = TopoDS::Solid(turned.Shape());
    BRepLib::OrientClosedSolid(solid);
    return withRoles(solid, "turned body", roles);
}

} // namespace fission::geo::occt
