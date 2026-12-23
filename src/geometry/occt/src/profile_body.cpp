// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A closed outline of lines and arcs pulled up, flat on top or running up to a
// point (AP-4.8, `ProfileSpec`).

#include "profile_body.h"

#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/solids.h"

#include "occt_build.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_Curve.hxx>
#include <Geom_Line.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kJoin = 1e-7; // mm: how exactly the edges must meet

[[noreturn]] void refuse(const char* why) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("profile: ") + why);
}

gp_Pnt placed(const Point2d& p, const Point3d& base, double z) {
    return gp_Pnt(base.x + p.x, base.y + p.y, z);
}

// The curve of an edge at the height `z`, running from its first to its last point.
occ::handle<Geom_Curve> curveOf(const ProfileEdge& edge, const Point3d& base, double z,
                                double& first, double& last) {
    const std::vector<Point2d>& p = edge.through;
    if (edge.kind == ProfileEdge::Kind::arc) {
        const GC_MakeArcOfCircle arc(placed(p[0], base, z), placed(p[1], base, z),
                                     placed(p[2], base, z));
        if (!arc.IsDone()) {
            refuse("an arc cannot be made");
        }
        first = arc.Value()->FirstParameter();
        last = arc.Value()->LastParameter();
        return occ::handle<Geom_Curve>(arc.Value());
    }
    const gp_Vec way(placed(p[0], base, z), placed(p[1], base, z));
    first = 0.0;
    last = way.Magnitude();
    return new Geom_Line(placed(p[0], base, z), gp_Dir(way));
}

void check(const ProfileSpec& spec) {
    if (spec.outline.size() < 2 || !isPositiveFinite(spec.height) || !std::isfinite(spec.rim) ||
        spec.rim < 0.0 || spec.rim >= spec.height || !std::isfinite(spec.bore) || spec.bore < 0.0 ||
        (spec.bore > 0.0 && spec.rim > 0.0)) {
        refuse("needs an outline and a height");
    }
    if (!std::isfinite(spec.hubHeight) || !std::isfinite(spec.hubRadius) || spec.hubHeight < 0.0 ||
        (spec.hubHeight > 0.0 && (spec.rim > 0.0 || spec.hubRadius <= spec.bore))) {
        refuse("the hub does not fit");
    }
    for (std::size_t i = 0; i < spec.outline.size(); ++i) {
        const ProfileEdge& edge = spec.outline[i];
        const std::size_t points = edge.through.size();
        const std::size_t needed = edge.kind == ProfileEdge::Kind::line ? 2 : 3;
        if (points != needed) {
            refuse("an edge has the wrong number of points");
        }
        for (const Point2d& p : edge.through) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
                refuse("a point is not finite");
            }
        }
        const Point2d& end = edge.through.back();
        const Point2d& next = spec.outline[(i + 1) % spec.outline.size()].through.front();
        if (std::hypot(end.x - next.x, end.y - next.y) > kJoin) {
            refuse("the edges do not meet");
        }
    }
}

using Roles = FaceRoles;

struct Line {
    const ProfileEdge* edge;
    Point2d from;
    Point2d way;
};

// Where the straight edges `a` and `b` would meet if nothing between them was rounded.
Point2d meeting(const Line& a, const Line& b) {
    const double cross = a.way.x * b.way.y - a.way.y * b.way.x;
    if (std::abs(cross) < 1e-9) {
        refuse("two neighbouring edges run side by side");
    }
    const double t = ((b.from.x - a.from.x) * b.way.y - (b.from.y - a.from.y) * b.way.x) / cross;
    return {a.from.x + t * a.way.x, a.from.y + t * a.way.y};
}

// A pyramid with one flat face for every straight edge of the outline: the face goes through the
// edge at the height of the rim and through the tip. It reaches below the body on all sides, so
// that cutting it with the pulled up outline never meets two faces in one plane.
NamedSolid roofPyramid(const ProfileSpec& spec, const Point3d& base) {
    std::vector<Line> lines;
    for (const ProfileEdge& edge : spec.outline) {
        if (edge.kind == ProfileEdge::Kind::line) {
            const Point2d& p = edge.through[0];
            const Point2d& q = edge.through[1];
            const double length = std::hypot(q.x - p.x, q.y - p.y);
            lines.push_back({&edge, p, {(q.x - p.x) / length, (q.y - p.y) / length}});
        }
    }
    if (lines.size() < 3) {
        refuse("a pointed body needs three straight edges");
    }
    const double below = 1.0; // mm
    const double scale = (spec.height + below) / (spec.height - spec.rim);
    std::vector<gp_Pnt> feet; // foot i: where line i begins
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Point2d at = meeting(lines[(i + lines.size() - 1) % lines.size()], lines[i]);
        feet.push_back(placed({at.x * scale, at.y * scale}, base, base.z - below));
    }
    const gp_Pnt tip(base.x, base.y, base.z + spec.height);
    Roles roles;
    BRepBuilderAPI_MakePolygon ground;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ground.Add(feet[i]);
        BRepBuilderAPI_MakePolygon triangle(feet[i], feet[(i + 1) % lines.size()], tip,
                                            /*Close=*/true);
        roles.emplace_back(lines[i].edge->name + "Roof",
                           BRepBuilderAPI_MakeFace(triangle.Wire(), /*OnlyPlane=*/true).Face());
    }
    ground.Close();
    roles.emplace_back("ground", BRepBuilderAPI_MakeFace(ground.Wire(), /*OnlyPlane=*/true).Face());
    return closedBody(std::move(roles), "profile");
}

gp_Circ circle(const Point3d& base, double z, double radius, bool counterClockwise) {
    return gp_Circ(
        gp_Ax2(gp_Pnt(base.x, base.y, z), gp_Dir(0.0, 0.0, counterClockwise ? 1.0 : -1.0)), radius);
}

TopoDS_Wire ringOf(const TopoDS_Shape& edge) {
    return BRepBuilderAPI_MakeWire(TopoDS::Edge(edge)).Wire();
}

// A wheel with a hub on top. Put together from its faces: merging a cylinder with a wheel of many
// teeth takes seconds.
NamedSolid wheelWithHub(const ProfileSpec& spec, const Point3d& base, const TopoDS_Wire& outline,
                        const std::vector<TopoDS_Edge>& edges) {
    Roles roles;
    const double top = base.z + spec.height;
    // The sides and the top, with the hole the hub stands in.
    BRepBuilderAPI_MakeFace open(outline, /*OnlyPlane=*/true);
    const TopoDS_Edge foot =
        BRepBuilderAPI_MakeEdge(circle(base, base.z, spec.hubRadius, false)).Edge();
    open.Add(ringOf(foot));
    BRepPrimAPI_MakePrism wheel(open.Face(), gp_Vec(0.0, 0.0, spec.height));
    for (std::size_t i = 0; i < edges.size(); ++i) {
        roles.emplace_back(spec.outline[i].name, wheel.Generated(edges[i]).First());
    }
    roles.emplace_back("top", wheel.LastShape());
    BRepPrimAPI_MakePrism hub(
        BRepBuilderAPI_MakeEdge(circle(base, top, spec.hubRadius, true)).Edge(),
        gp_Vec(0.0, 0.0, spec.hubHeight));
    roles.emplace_back("hub", hub.Shape());
    BRepBuilderAPI_MakeFace bottom(outline, /*OnlyPlane=*/true);
    BRepBuilderAPI_MakeFace lid(ringOf(hub.LastShape()), /*OnlyPlane=*/true);
    if (spec.bore > 0.0) {
        const TopoDS_Edge ring =
            BRepBuilderAPI_MakeEdge(circle(base, base.z, spec.bore, false)).Edge();
        BRepPrimAPI_MakePrism bore(ring, gp_Vec(0.0, 0.0, spec.height + spec.hubHeight));
        bottom.Add(ringOf(ring));
        lid.Add(ringOf(bore.LastShape()));
        roles.emplace_back("bore", bore.Shape());
    }
    roles.emplace_back("bottom", bottom.Face());
    roles.emplace_back("hubTop", lid.Face());
    return closedBody(std::move(roles), "profile");
}

} // namespace

std::vector<NamedSolid> closedBodies(FaceRoles roles, const char* what) {
    BRepBuilderAPI_Sewing sewing(1e-5);
    for (const auto& [role, face] : roles) {
        sewing.Add(face);
    }
    sewing.Perform();
    const TopoDS_Shape skin = sewing.SewedShape();
    if (skin.IsNull() || sewing.NbFreeEdges() != 0) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string(what) + ": the faces do not close");
    }
    for (auto& [role, face] : roles) {
        face = sewing.ModifiedSubShape(face);
    }
    std::vector<NamedSolid> bodies;
    std::size_t named = 0;
    for (TopExp_Explorer shell(skin, TopAbs_SHELL); shell.More(); shell.Next()) {
        TopoDS_Solid solid = BRepBuilderAPI_MakeSolid(TopoDS::Shell(shell.Current())).Solid();
        BRepLib::OrientClosedSolid(solid);
        ShapeMap faces;
        TopExp::MapShapes(solid, TopAbs_FACE, faces);
        FaceRoles own;
        for (const auto& role : roles) {
            if (faces.Contains(role.second)) {
                own.push_back(role);
            }
        }
        named += own.size();
        bodies.push_back(withRoles(solid, what, own, /*parallel=*/own.size() > 100));
    }
    if (bodies.empty() || named != roles.size()) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string(what) + ": the faces do not close");
    }
    return bodies;
}

NamedSolid closedBody(FaceRoles roles, const char* what) {
    std::vector<NamedSolid> bodies = closedBodies(std::move(roles), what);
    if (bodies.size() != 1) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string(what) + ": the faces do not close");
    }
    return std::move(bodies.front());
}

NamedSolid makeProfileBody(const ProfileSpec& spec, const Point3d& base) {
    check(spec);
    const std::size_t count = spec.outline.size();
    std::vector<TopoDS_Vertex> corners;
    for (const ProfileEdge& edge : spec.outline) {
        corners.push_back(BRepBuilderAPI_MakeVertex(placed(edge.through.front(), base, base.z)));
    }
    std::vector<TopoDS_Edge> edges;
    BRepBuilderAPI_MakeWire wire;
    for (std::size_t i = 0; i < count; ++i) {
        double first = 0.0;
        double last = 0.0;
        const occ::handle<Geom_Curve> curve = curveOf(spec.outline[i], base, base.z, first, last);
        BRepBuilderAPI_MakeEdge made(curve, corners[i], corners[(i + 1) % count], first, last);
        if (!made.IsDone()) {
            refuse("an edge cannot be made");
        }
        edges.push_back(made.Edge());
        wire.Add(edges.back());
        if (!wire.IsDone()) {
            refuse("the edges do not form a chain");
        }
    }
    if (spec.hubHeight > 0.0) {
        return wheelWithHub(spec, base, wire.Wire(), edges);
    }
    BRepBuilderAPI_MakeFace floor(wire.Wire(), /*OnlyPlane=*/true);
    TopoDS_Edge ring;
    if (spec.bore > 0.0) {
        // The other way round than the outline: a hole.
        ring = BRepBuilderAPI_MakeEdge(circle(base, base.z, spec.bore, false)).Edge();
        floor.Add(ringOf(ring));
    }
    const TopoDS_Face bottom = floor.Face();
    const bool pointed = spec.rim > 0.0;
    // With a point the sides are longer than needed: the pyramid cuts them.
    BRepPrimAPI_MakePrism prism(bottom,
                                gp_Vec(0.0, 0.0, pointed ? spec.height + 1.0 : spec.height));
    Roles roles;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& sides = prism.Generated(edges[i]);
        if (sides.Extent() != 1) {
            throw GeometryError(GeometryErrorCode::kernelFailure,
                                "profile: a side face could not be found");
        }
        roles.emplace_back(spec.outline[i].name, sides.First());
    }
    if (!ring.IsNull()) {
        roles.emplace_back("bore", prism.Generated(ring).First());
    }
    roles.emplace_back("bottom", prism.FirstShape());
    roles.emplace_back("top", prism.LastShape());
    NamedSolid pulled = withRoles(prism.Shape(), "profile", roles);
    return pointed ? booleanNamed(BooleanOp::intersect, pulled, {roofPyramid(spec, base)}, 0.0)
                   : pulled;
}

} // namespace fission::geo::occt
