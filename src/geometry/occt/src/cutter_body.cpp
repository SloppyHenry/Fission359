// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A cookie cutter from its flat outlines (AP-4.5d, `CutterSpec`). The body is put together from its
// faces: every outline is pulled up as far as it reaches, and the flat faces between the outlines
// use the edges of those walls. Nothing is cut or joined, so an outline of many curves takes no
// longer than its faces. Only the bars are joined to the finished body.

#include "cutter_body.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/solids.h"

#include "occt_build.h"
#include "occt_solid.h"
#include "profile_body.h"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepFill.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

const TopoDS_Shape& shapeOf(const Solid& solid) {
    return static_cast<const OcctSolidData&>(*solid.data()).shape();
}

[[noreturn]] void refuse(const std::string& why) {
    throw GeometryError(GeometryErrorCode::invalidInput, "cutter: " + why);
}

[[noreturn]] void failed(const std::string& why) {
    throw GeometryError(GeometryErrorCode::kernelFailure, "cutter: " + why);
}

gp_Pnt at(const Point2d& p, double z) {
    return gp_Pnt(p.x, p.y, z);
}

// A closed line in space, its edges in order.
struct Ring {
    std::vector<TopoDS_Edge> edges;
    TopoDS_Wire wire;
};

TopoDS_Edge edgeBetween(const ProfileEdge& edge, double z, const TopoDS_Vertex& from,
                        const TopoDS_Vertex& to) {
    if (edge.kind == ProfileEdge::Kind::arc) {
        const GC_MakeArcOfCircle arc(at(edge.through.at(0), z), at(edge.through.at(1), z),
                                     at(edge.through.at(2), z));
        if (arc.IsDone()) {
            BRepBuilderAPI_MakeEdge made(arc.Value(), from, to, arc.Value()->FirstParameter(),
                                         arc.Value()->LastParameter());
            if (made.IsDone()) {
                return made.Edge();
            }
        }
    }
    BRepBuilderAPI_MakeEdge made(from, to);
    if (!made.IsDone()) {
        failed("an edge cannot be made");
    }
    return made.Edge();
}

Ring ringOf(const std::vector<const ProfileEdge*>& loop, double z) {
    std::vector<TopoDS_Vertex> corners;
    for (const ProfileEdge* edge : loop) {
        corners.push_back(BRepBuilderAPI_MakeVertex(at(edge->through.front(), z)));
    }
    Ring ring;
    BRepBuilderAPI_MakeWire wire;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        ring.edges.push_back(
            edgeBetween(*loop[i], z, corners[i], corners[(i + 1) % corners.size()]));
        wire.Add(ring.edges.back());
        if (!wire.IsDone()) {
            failed("the edges do not form a chain");
        }
    }
    ring.wire = wire.Wire();
    return ring;
}

std::vector<const ProfileEdge*> edgesOf(const FlatLoop& loop) {
    std::vector<const ProfileEdge*> all;
    for (const ProfileEdge& edge : loop) {
        all.push_back(&edge);
    }
    return all;
}

// A loop pulled up: its ring at the foot and at the end.
struct Wall {
    std::vector<Point2d> polygon; ///< rough, to see what lies in what
    double area = 0.0;            ///< counter-clockwise: positive
    TopoDS_Wire foot;
    TopoDS_Wire end;
    std::vector<TopoDS_Edge> endEdges;
};

// An arc from `a` through `m` to `b`, split until it is almost straight.
void walk(const Point2d& a, const Point2d& m, const Point2d& b, int depth,
          std::vector<Point2d>& out) {
    const double chord = std::hypot(b.x - a.x, b.y - a.y);
    const double bow = std::hypot(m.x - 0.5 * (a.x + b.x), m.y - 0.5 * (a.y + b.y));
    if (depth == 0 || bow < 1e-3 || chord < 1e-6) {
        out.push_back(a);
        out.push_back(m);
        return;
    }
    // Half of an arc bows out a little more than a quarter as far.
    const double radius = (0.25 * chord * chord + bow * bow) / (2.0 * bow);
    const auto middleOf = [&](const Point2d& p, const Point2d& q) {
        const Point2d half{0.5 * (p.x + q.x), 0.5 * (p.y + q.y)};
        const Point2d centre{m.x + (0.5 * (a.x + b.x) - m.x) / bow * radius,
                             m.y + (0.5 * (a.y + b.y) - m.y) / bow * radius};
        const double far = std::hypot(half.x - centre.x, half.y - centre.y);
        return Point2d{centre.x + (half.x - centre.x) / far * radius,
                       centre.y + (half.y - centre.y) / far * radius};
    };
    walk(a, middleOf(a, m), m, depth - 1, out);
    walk(m, middleOf(m, b), b, depth - 1, out);
}

std::vector<Point2d> roughly(const FlatLoop& loop) {
    std::vector<Point2d> points;
    for (const ProfileEdge& edge : loop) {
        if (edge.kind == ProfileEdge::Kind::arc) {
            walk(edge.through.at(0), edge.through.at(1), edge.through.at(2), 6, points);
        } else {
            points.push_back(edge.through.at(0));
        }
    }
    return points;
}

double signedArea(const std::vector<Point2d>& polygon) {
    double sum = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[(i + 1) % polygon.size()];
        sum += a.x * b.y - b.x * a.y;
    }
    return 0.5 * sum;
}

bool contains(const std::vector<Point2d>& polygon, const Point2d& p) {
    bool in = false;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2d& a = polygon[i];
        const Point2d& b = polygon[(i + 1) % polygon.size()];
        if ((a.y <= p.y) != (b.y <= p.y) && p.x < a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x)) {
            in = !in;
        }
    }
    return in;
}

class Builder {
public:
    explicit Builder(const CutterSpec& spec) : spec_(spec) {}

    // The walls round the holes stand alone until the bars join them.
    std::vector<NamedSolid> build() {
        const double shoulder = spec_.tips.empty() ? spec_.height : spec_.height - spec_.tipHeight;
        const std::vector<Wall> cookie = pulled(spec_.cookie, "in", 0.0, spec_.height);
        const std::vector<Wall> rim = pulled(spec_.rim, "rim", 0.0, spec_.rimHeight);
        std::vector<Wall> blade = pulled(spec_.blade, "blade", spec_.rimHeight, shoulder);
        flat("bottom", 0.0, rim, &Wall::foot, cookie, &Wall::foot);
        flat("shelf", spec_.rimHeight, rim, &Wall::end, blade, &Wall::foot);
        if (!spec_.tips.empty()) {
            lean(blade, shoulder);
        }
        flat("top", spec_.height, blade, &Wall::end, cookie, &Wall::end);
        return closedBodies(std::move(roles_), "cutter");
    }

private:
    void add(const std::string& name, const TopoDS_Shape& face) {
        const int count = ++seen_[name];
        roles_.emplace_back(count == 1 ? name : name + ":" + std::to_string(count), face);
    }

    std::vector<Wall> pulled(const std::vector<FlatLoop>& loops, const std::string& what,
                             double from, double to) {
        std::vector<Wall> walls;
        for (const FlatLoop& loop : loops) {
            const Ring ring = ringOf(edgesOf(loop), from);
            BRepPrimAPI_MakePrism prism(ring.wire, gp_Vec(0.0, 0.0, to - from));
            Wall wall;
            wall.polygon = roughly(loop);
            wall.area = signedArea(wall.polygon);
            wall.foot = ring.wire;
            wall.end = TopoDS::Wire(prism.LastShape());
            for (std::size_t i = 0; i < ring.edges.size(); ++i) {
                const auto& sides = prism.Generated(ring.edges[i]);
                if (sides.Extent() != 1) {
                    failed("a side could not be found");
                }
                add(what + "[" + loop[i].name + "]", sides.First());
                wall.endEdges.push_back(TopoDS::Edge(prism.LastShape(ring.edges[i])));
            }
            walls.push_back(std::move(wall));
        }
        return walls;
    }

    // The flat faces at one height: what lies in the loops of `outer` and not in those of `inner`.
    void flat(const std::string& name, double z, const std::vector<Wall>& outer,
              TopoDS_Wire Wall::* outerWire, const std::vector<Wall>& inner,
              TopoDS_Wire Wall::* innerWire) {
        struct Border {
            const Wall* wall;
            TopoDS_Wire wire;
            bool outside;
        };
        std::vector<Border> borders;
        for (const Wall& wall : outer) {
            borders.push_back({&wall, wall.*outerWire, wall.area > 0.0});
        }
        for (const Wall& wall : inner) {
            borders.push_back({&wall, TopoDS::Wire((wall.*innerWire).Reversed()), wall.area < 0.0});
        }
        std::vector<std::vector<const Border*>> holes(borders.size());
        for (const Border& hole : borders) {
            if (hole.outside) {
                continue;
            }
            std::size_t best = borders.size();
            for (std::size_t i = 0; i < borders.size(); ++i) {
                const Border& other = borders[i];
                if (other.outside && std::abs(other.wall->area) > std::abs(hole.wall->area) &&
                    contains(other.wall->polygon, hole.wall->polygon.front()) &&
                    (best == borders.size() ||
                     std::abs(other.wall->area) < std::abs(borders[best].wall->area))) {
                    best = i;
                }
            }
            if (best == borders.size()) {
                failed("an outline lies outside");
            }
            holes[best].push_back(&hole);
        }
        const gp_Pln plane(gp_Pnt(0.0, 0.0, z), gp_Dir(0.0, 0.0, 1.0));
        for (std::size_t i = 0; i < borders.size(); ++i) {
            if (!borders[i].outside) {
                continue;
            }
            BRepBuilderAPI_MakeFace face(plane, borders[i].wire, /*Inside=*/false);
            for (const Border* hole : holes[i]) {
                face.Add(hole->wire);
            }
            if (!face.IsDone()) {
                failed("a flat face cannot be made");
            }
            add(name, face.Face());
        }
    }

    // The sharpened end: from the outline of the wall in to the narrower one.
    void lean(std::vector<Wall>& blade, double shoulder) {
        if (spec_.tips.size() != blade.size()) {
            refuse("the tips do not go with the wall");
        }
        for (std::size_t l = 0; l < blade.size(); ++l) {
            const std::vector<CutterSpec::TipEdge>& tip = spec_.tips[l];
            std::vector<const ProfileEdge*> edges;
            for (const CutterSpec::TipEdge& edge : tip) {
                edges.push_back(&edge.edge);
            }
            const Ring ring = ringOf(edges, spec_.height);
            for (std::size_t i = 0; i < tip.size(); ++i) {
                const std::string name = "tip[" + tip[i].edge.name + "]";
                const ProfileEdge& below = spec_.blade[l].at(tip[i].below);
                if (tip[i].collapsed) {
                    BRepBuilderAPI_MakePolygon triangle(
                        at(below.through.front(), shoulder),
                        at(tip[i].edge.through.front(), spec_.height),
                        at(tip[i].edge.through.back(), spec_.height), /*Close=*/true);
                    BRepBuilderAPI_MakeFace face(triangle.Wire(), /*OnlyPlane=*/true);
                    if (!face.IsDone()) {
                        failed("a sharpened corner cannot be made");
                    }
                    add(name, face.Face());
                    continue;
                }
                const TopoDS_Face face =
                    BRepFill::Face(blade[l].endEdges.at(tip[i].below), ring.edges[i]);
                if (face.IsNull()) {
                    failed("a sharpened side cannot be made");
                }
                add(name, face);
            }
            blade[l].end = ring.wire;
        }
    }

    const CutterSpec& spec_;
    FaceRoles roles_;
    std::map<std::string, int> seen_;
};

NamedSolid barBody(const CutterSpec::Bar& bar, double height, std::size_t number) {
    const double dx = bar.to.x - bar.from.x;
    const double dy = bar.to.y - bar.from.y;
    const double length = std::hypot(dx, dy);
    if (!(length > 0.0) || !(bar.width > 0.0)) {
        refuse("a bar needs a length and a width");
    }
    const double sx = -dy / length * bar.width / 2.0;
    const double sy = dx / length * bar.width / 2.0;
    const Point2d corners[4] = {{bar.from.x - sx, bar.from.y - sy},
                                {bar.to.x - sx, bar.to.y - sy},
                                {bar.to.x + sx, bar.to.y + sy},
                                {bar.from.x + sx, bar.from.y + sy}};
    FlatLoop loop;
    for (int i = 0; i < 4; ++i) {
        ProfileEdge edge;
        edge.name = std::to_string(i + 1);
        edge.through = {corners[i], corners[(i + 1) % 4]};
        loop.push_back(std::move(edge));
    }
    ProfileSpec spec;
    spec.outline = std::move(loop);
    spec.height = height;
    NamedSolid body = makeProfileBody(spec, {0.0, 0.0, 0.0});
    for (NamedFace& face : body.faces) {
        face.role = "bar" + std::to_string(number) + "[" + face.role + "]";
    }
    return body;
}

} // namespace

NamedSolid makeCutterBody(const CutterSpec& spec, const SketchFrame& frame) {
    if (spec.cookie.empty() || spec.blade.empty() || spec.rim.empty() ||
        !isPositiveFinite(spec.rimHeight) || !isPositiveFinite(spec.height) ||
        !(spec.height > spec.rimHeight) ||
        (!spec.tips.empty() &&
         !(isPositiveFinite(spec.tipHeight) && spec.height - spec.tipHeight > spec.rimHeight))) {
        refuse("the sizes do not go together");
    }
    try {
        std::vector<NamedSolid> parts = Builder(spec).build();
        NamedSolid body = std::move(parts.front());
        parts.erase(parts.begin());
        if (!parts.empty() && spec.bars.empty()) {
            failed("the walls do not hang together");
        }
        if (!spec.bars.empty()) {
            for (std::size_t i = 0; i < spec.bars.size(); ++i) {
                parts.push_back(barBody(spec.bars[i], spec.rimHeight, i + 1));
            }
            body = booleanNamed(BooleanOp::merge, body, parts, 0.0);
        }
        GProp_GProps material;
        BRepGProp::VolumeProperties(shapeOf(body.solid), material);
        if (!(material.Mass() >= spec.leastVolume && material.Mass() <= spec.mostVolume)) {
            throw GeometryError(GeometryErrorCode::invalidResult,
                                "cutter: the body has " + std::to_string(material.Mass()) +
                                    " mm3 instead of " + std::to_string(spec.leastVolume) + " to " +
                                    std::to_string(spec.mostVolume));
        }
        const gp_Vec u(frame.u.x, frame.u.y, frame.u.z);
        const gp_Vec v(frame.v.x, frame.v.y, frame.v.z);
        const gp_Ax3 target(gp_Pnt(frame.origin.x, frame.origin.y, frame.origin.z),
                            gp_Dir(u.Crossed(v)), gp_Dir(u));
        gp_Trsf place;
        place.SetDisplacement(gp_Ax3(), target);
        // Turned and moved as a whole: the faces keep their order and with it their numbers.
        body.solid =
            wrap(BRepBuilderAPI_Transform(shapeOf(body.solid), place, /*Copy=*/true).Shape());
        return body;
    } catch (const Standard_Failure& failure) {
        const char* text = failure.what();
        failed(text != nullptr && *text != '\0' ? text : "the kernel gave up");
    }
}

} // namespace fission::geo::occt
