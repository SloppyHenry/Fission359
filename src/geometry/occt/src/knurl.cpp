// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Knurling (AP-4.7c): V-shaped grooves in the outside of a cylinder, along the axis or as two
// sets that wind round it in opposite directions and leave diamonds.
//
// The pattern is regular, so its faces are put together directly: flat flanks that meet at the
// bottom of the grooves, and pieces of the cylinder between them. (Cutting crossed grooves with
// the kernel takes most of a minute.) From crossing to crossing a groove is straight. When the
// round face is not a plain one, because a hole goes through it, say, the kernel cuts the grooves.

#include <algorithm>
#include <cmath>
#include <compare>
#include <functional>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

#include "occt_build.h"
#include "shell_edit.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ElCLib.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Plane.hxx>
#include <IntAna_QuadQuadGeo.hxx>
#include <Precision.hxx>
#include <ShapeFix_Edge.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Elips.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kSlant = kPi / 6.0;      // of a diamond groove to the axis
constexpr double kDeepest = 0.3;          // of the radius
constexpr double kFullest = 0.4;          // of the way from groove to groove: a crest stays
constexpr double kStep = 6.0 * kPi / 180; // from section to section of a winding groove

// One groove in the system of the cylinder (axis +Z, from z = 0 to `length`), its middle at angle 0
// for z = 0, winding by `turn` radians per millimetre.
TopoDS_Shape grooveOf(double radius, double length, double depth, double turn) {
    const double over = 0.5 * depth; // beyond the surface, so that nothing of it is left
    const double tip = radius - depth;
    const double outer = radius + over;
    const double half = depth + over; // a right angle at the tip
    const auto section = [&](double z) {
        const double angle = turn * z;
        const auto point = [&](double x, double y) {
            return gp_Pnt(x * std::cos(angle) - y * std::sin(angle),
                          x * std::sin(angle) + y * std::cos(angle), z);
        };
        BRepBuilderAPI_MakePolygon polygon(point(tip, 0.0), point(outer, -half), point(outer, half),
                                           true);
        return polygon.Wire();
    };
    const int parts =
        turn == 0.0 ? 1 : std::max(3, static_cast<int>(std::ceil(std::abs(turn) * length / kStep)));
    BRepOffsetAPI_ThruSections loft(/*isSolid=*/true, /*ruled=*/turn == 0.0, 1e-7);
    loft.CheckCompatibility(false); // the sections match corner by corner
    for (int i = 0; i <= parts; ++i) {
        loft.AddWire(section(length * i / parts));
    }
    loft.Build();
    if (!loft.IsDone()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: a groove failed");
    }
    return loft.Shape();
}

// --- the direct way
// -------------------------------------------------------------------------------

// One end of the round face: its whole circle, and the face on the other side of it.
struct End {
    TopoDS_Edge circle;
    int neighbour = 0;
    bool flat = false; // the neighbour is a flat face: it takes the outline of the grooves
};

// The plain round face: a circle at both ends, nothing else.
std::optional<std::pair<End, End>> plainEnds(const ShapeMap& faces, int number,
                                             const RoundFace& round) {
    std::vector<End> ends;
    double heights[2] = {0.0, 0.0};
    const gp_Dir axis(round.axis.x, round.axis.y, round.axis.z);
    const gp_Pnt base(round.base.x, round.base.y, round.base.z);
    for (TopExp_Explorer it(faces(number), TopAbs_EDGE); it.More(); it.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(it.Current());
        if (BRep_Tool::IsClosed(edge, TopoDS::Face(faces(number)))) {
            continue; // the seam
        }
        double first = 0.0;
        double last = 0.0;
        const auto curve = occ::down_cast<Geom_Circle>(BRep_Tool::Curve(edge, first, last));
        if (curve.IsNull() || last - first < 2.0 * kPi - 1e-9 || ends.size() == 2) {
            return std::nullopt;
        }
        heights[ends.size()] = gp_Vec(base, curve->Position().Location()).Dot(axis);
        ends.push_back({edge, 0, false});
    }
    if (ends.size() != 2) {
        return std::nullopt;
    }
    if (heights[0] > heights[1]) {
        std::swap(ends[0], ends[1]);
        std::swap(heights[0], heights[1]);
    }
    if (std::abs(heights[0]) > 1e-6 || std::abs(heights[1] - round.length) > 1e-6) {
        return std::nullopt;
    }
    for (int i = 1; i <= faces.Extent(); ++i) {
        for (TopExp_Explorer it(faces(i), TopAbs_EDGE); i != number && it.More(); it.Next()) {
            for (End& end : ends) {
                if (it.Current().IsSame(end.circle)) {
                    if (end.neighbour != 0) {
                        return std::nullopt;
                    }
                    end.neighbour = i;
                    end.flat = isFlat(TopoDS::Face(faces(i)));
                }
            }
        }
    }
    if (ends[0].neighbour == 0 || ends[1].neighbour == 0 ||
        ends[0].neighbour == ends[1].neighbour) {
        return std::nullopt;
    }
    return std::pair{ends[0], ends[1]};
}

// Puts the grooves together. Places are given by a row (height) and a number of half steps round
// the axis; half steps 0, 2, 4 ... are in the middle of a crest at both ends.
class Grooves {
public:
    Grooves(const RoundFace& face, const KnurlSpec& spec, const gp_Ax3& system, int rows)
        : face_(face), spec_(spec), system_(system), rows_(rows), round_(system, face.radius) {}

    SkinEdit build(const ShapeMap& faces, int number, const End& bottom, const End& top) {
        for (const End* end : {&bottom, &top}) {
            divideCircle(*end, end == &top);
        }
        SkinEdit edit;
        std::vector<TopoDS_Face>& crests = edit.divided[number];
        const int step = spec_.diamond ? 1 : rows_;
        for (int row = 0; row <= rows_; row += step) {
            for (int half = row % 2; half < 2 * spec_.count; half += 2) {
                if (spec_.stop && spec_.stop()) {
                    throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: asked to stop");
                }
                if (spec_.diamond) {
                    addDiamond(row, half, crests, edit);
                } else if (row == 0) {
                    addRidge(half, crests, edit);
                }
            }
        }
        for (const End* end : {&bottom, &top}) {
            const bool upper = end == &top;
            std::vector<TopoDS_Edge> chain;
            for (int half = 0; half < 2 * spec_.count; half += 2) {
                closeGroove(half, upper, end->flat, chain, edit);
            }
            if (!upper) { // the face below runs round against the pattern
                chain = turned(std::move(chain));
            }
            edit.replaced[end->neighbour] =
                neighbourOf(TopoDS::Face(faces(end->neighbour)), *end, chain);
        }
        return edit;
    }

private:
    // A point of the pattern: a crossing (side 0) or where the edge from that crossing towards the
    // crest `side` meets the surface (l, r, t, b as seen from that crest).
    struct Key {
        int row;
        int half;
        char side;
        auto operator<=>(const Key&) const = default;
    };

    int wrapped(int half) const {
        const int all = 2 * spec_.count;
        return ((half % all) + all) % all;
    }
    double heightOf(int row) const { return face_.length * row / rows_; }
    gp_Pnt local(double radius, int half, double z) const {
        const double angle = kPi * half / spec_.count;
        return {radius * std::cos(angle), radius * std::sin(angle), z};
    }
    gp_Pnt world(const gp_Pnt& p) const {
        return system_.Location().Translated(gp_Vec(system_.XDirection()) * p.X() +
                                             gp_Vec(system_.YDirection()) * p.Y() +
                                             gp_Vec(system_.Direction()) * p.Z());
    }
    gp_Pnt crossing(int row, int half) const {
        return local(face_.radius - spec_.depth, half, heightOf(row));
    }

    // Out of the flank that rises from the groove `from` - `to` to the left of that way.
    static gp_Vec flankNormal(const gp_Pnt& from, const gp_Pnt& to) {
        const gp_Vec middle(from.X() + to.X(), from.Y() + to.Y(), 0.0);
        const gp_Vec out = middle.Normalized();
        const gp_Vec left = out.Crossed(gp_Vec(from, to).Normalized());
        return (out - left).Normalized();
    }

    // Where the line from a crossing along `way` (outwards) meets the surface.
    gp_Pnt onSurface(const gp_Pnt& from, gp_Vec way) const {
        if (way.X() * from.X() + way.Y() * from.Y() < 0.0) {
            way.Reverse();
        }
        const double a = way.X() * way.X() + way.Y() * way.Y();
        const double b = way.X() * from.X() + way.Y() * from.Y();
        const double c = from.X() * from.X() + from.Y() * from.Y() - face_.radius * face_.radius;
        const double t = (-b + std::sqrt(b * b - a * c)) / a;
        return from.Translated(way * t);
    }

    TopoDS_Vertex vertex(const Key& key, const gp_Pnt& at) {
        const auto found = vertices_.find(key);
        if (found != vertices_.end()) {
            return found->second;
        }
        const TopoDS_Vertex made = BRepBuilderAPI_MakeVertex(world(at)).Vertex();
        vertices_.emplace(key, made);
        return made;
    }
    TopoDS_Vertex crossingVertex(int row, int half) {
        return vertex({row, wrapped(half), 'x'}, crossing(row, half));
    }
    // `half` is that of the crest, `side` where the corner lies on it.
    TopoDS_Vertex cornerVertex(int row, int half, char side) {
        const Key key{row, wrapped(half), side};
        if (const auto found = vertices_.find(key); found != vertices_.end()) {
            return found->second;
        }
        const gp_Vec axis(0, 0, 1);
        gp_Pnt node;
        gp_Vec way;
        if (!spec_.diamond) {
            const int to = half + (side == 'r' ? 1 : -1);
            node = crossing(row, to);
            const gp_Pnt above = node.Translated(axis);
            way = (side == 'r' ? flankNormal(node, above) : flankNormal(above, node)).Crossed(axis);
        } else if (side == 'l' || side == 'r') {
            const int to = half + (side == 'r' ? 1 : -1);
            node = crossing(row, to);
            // The flank above (or the one below, its mirror image) cut by the level plane.
            const gp_Pnt next = local(face_.radius - spec_.depth, half, heightOf(row + 1));
            way = (side == 'r' ? flankNormal(node, next) : flankNormal(next, node)).Crossed(axis);
        } else {
            const int to = row + (side == 't' ? 1 : -1);
            node = crossing(to, half);
            const gp_Pnt right = crossing(row, half + 1);
            const gp_Pnt left = crossing(row, half - 1);
            way = side == 't' ? flankNormal(right, node).Crossed(flankNormal(node, left))
                              : flankNormal(node, right).Crossed(flankNormal(left, node));
        }
        return vertex(key, onSurface(node, way));
    }

    // The straight or curved edge between two points, turned to run from `a` to `b`.
    TopoDS_Edge directed(const TopoDS_Vertex& a, const TopoDS_Vertex& b,
                         const std::function<TopoDS_Edge()>& make) {
        for (const auto& [from, to, turned] : {std::tuple{a, b, false}, std::tuple{b, a, true}}) {
            for (const auto& [end, edge] : edges_[from]) {
                if (end.IsSame(to)) {
                    return TopoDS::Edge(edge.Oriented(turned ? TopAbs_REVERSED : TopAbs_FORWARD));
                }
            }
        }
        const TopoDS_Edge edge = make();
        TopoDS_Vertex first;
        TopoDS_Vertex last;
        TopExp::Vertices(edge, first, last);
        const bool turned = !first.IsSame(a);
        edges_[first].emplace_back(last, edge);
        return TopoDS::Edge(edge.Oriented(turned ? TopAbs_REVERSED : TopAbs_FORWARD));
    }
    TopoDS_Edge straight(const TopoDS_Vertex& a, const TopoDS_Vertex& b) {
        return directed(a, b, [&] { return BRepBuilderAPI_MakeEdge(a, b).Edge(); });
    }
    // Where the plane of a flank cuts the cylinder.
    TopoDS_Edge crestEdge(const TopoDS_Vertex& a, const TopoDS_Vertex& b, const gp_Pln& flank) {
        return directed(a, b, [&] {
            const IntAna_QuadQuadGeo cut(flank, round_, 1e-9, 1e-9);
            if (!cut.IsDone() || cut.TypeInter() != IntAna_Ellipse) {
                throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: no crest");
            }
            const gp_Elips ellipse = cut.Ellipse(1);
            const double from = ElCLib::Parameter(ellipse, BRep_Tool::Pnt(a));
            const double to = ElCLib::Parameter(ellipse, BRep_Tool::Pnt(b));
            const double way = std::remainder(to - from, 2.0 * kPi);
            BRepBuilderAPI_MakeEdge edge = way > 0.0 ? BRepBuilderAPI_MakeEdge(ellipse, a, b)
                                                     : BRepBuilderAPI_MakeEdge(ellipse, b, a);
            if (!edge.IsDone()) {
                throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: no crest edge");
            }
            return edge.Edge();
        });
    }

    static gp_Pln planeThrough(const TopoDS_Vertex& a, const TopoDS_Vertex& b,
                               const TopoDS_Vertex& c) {
        const gp_Pnt p = BRep_Tool::Pnt(a);
        const gp_Vec normal = gp_Vec(p, BRep_Tool::Pnt(b)).Crossed(gp_Vec(p, BRep_Tool::Pnt(c)));
        return {p, gp_Dir(normal)};
    }

    static TopoDS_Face flatFace(const gp_Pln& plane, const std::vector<TopoDS_Edge>& loop) {
        BRep_Builder builder;
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        for (const TopoDS_Edge& edge : loop) {
            builder.Add(wire, edge);
        }
        wire.Closed(true);
        TopoDS_Face face;
        builder.MakeFace(face, new Geom_Plane(plane), Precision::Confusion());
        builder.Add(face, wire);
        return face;
    }

    // A piece of the cylinder; its seam lies on the far side.
    TopoDS_Face crestFace(int half, const std::vector<TopoDS_Edge>& loop) const {
        gp_Ax3 system = system_;
        system.Rotate(system_.Axis(), kPi * half / spec_.count + kPi);
        BRep_Builder builder;
        TopoDS_Face face;
        builder.MakeFace(face, new Geom_CylindricalSurface(system, face_.radius),
                         Precision::Confusion());
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        ShapeFix_Edge fix;
        for (const TopoDS_Edge& edge : loop) {
            fix.FixAddPCurve(edge, face, /*isSeam=*/false, Precision::Confusion());
            builder.Add(wire, edge);
        }
        wire.Closed(true);
        builder.Add(face, wire);
        for (const TopoDS_Edge& edge : loop) {
            fix.FixSameParameter(edge);
        }
        return face;
    }

    std::string grooveName(int row, int half) const {
        return spec_.prefix + "groove[" +
               (spec_.diamond ? std::to_string(row) + "_" : std::string()) +
               std::to_string(wrapped(half) / 2 + 1) + "]/";
    }

    // The flank from the groove `a` - `b` up to the crest between the corners `ca` and `cb`.
    TopoDS_Edge addFlank(const TopoDS_Vertex& a, const TopoDS_Vertex& b, const TopoDS_Vertex& cb,
                         const TopoDS_Vertex& ca, const std::string& name, SkinEdit& edit) {
        const gp_Pln plane = planeThrough(a, b, cb);
        const TopoDS_Edge crest = spec_.diamond ? crestEdge(ca, cb, plane) : straight(ca, cb);
        edit.added.emplace_back(name,
                                flatFace(plane, {straight(a, b), straight(b, cb),
                                                 TopoDS::Edge(crest.Reversed()), straight(ca, a)}));
        return crest;
    }

    void addDiamond(int row, int half, std::vector<TopoDS_Face>& crests, SkinEdit& edit) {
        const TopoDS_Vertex left = crossingVertex(row, half - 1);
        const TopoDS_Vertex right = crossingVertex(row, half + 1);
        const TopoDS_Vertex cLeft = cornerVertex(row, half, 'l');
        const TopoDS_Vertex cRight = cornerVertex(row, half, 'r');
        const std::string name = grooveName(row, half);
        std::vector<TopoDS_Edge> loop;
        if (row > 0) {
            const TopoDS_Vertex below = crossingVertex(row - 1, half);
            const TopoDS_Vertex corner = cornerVertex(row, half, 'b');
            loop.push_back(addFlank(left, below, corner, cLeft, name + "side[1]", edit));
            loop.push_back(addFlank(below, right, cRight, corner, name + "side[2]", edit));
        } else {
            append(loop, crestArc(half, false));
        }
        if (row < rows_) {
            const TopoDS_Vertex above = crossingVertex(row + 1, half);
            const TopoDS_Vertex corner = cornerVertex(row, half, 't');
            loop.push_back(addFlank(right, above, corner, cRight, name + "side[3]", edit));
            loop.push_back(addFlank(above, left, cLeft, corner, name + "side[4]", edit));
        } else {
            append(loop, crestArc(half, true));
        }
        crests.push_back(crestFace(half, loop));
    }

    // A crest along the axis with its two flanks.
    void addRidge(int half, std::vector<TopoDS_Face>& crests, SkinEdit& edit) {
        const std::string name = grooveName(0, half);
        std::vector<TopoDS_Edge> loop = crestArc(half, false);
        loop.push_back(addFlank(crossingVertex(0, half + 1), crossingVertex(rows_, half + 1),
                                cornerVertex(rows_, half, 'r'), cornerVertex(0, half, 'r'),
                                name + "side[1]", edit));
        append(loop, crestArc(half, true));
        loop.push_back(addFlank(crossingVertex(rows_, half - 1), crossingVertex(0, half - 1),
                                cornerVertex(0, half, 'l'), cornerVertex(rows_, half, 'l'),
                                name + "side[2]", edit));
        crests.push_back(crestFace(half, loop));
    }

    static void append(std::vector<TopoDS_Edge>& loop, const std::vector<TopoDS_Edge>& more) {
        loop.insert(loop.end(), more.begin(), more.end());
    }

    // Divides the circle at an end at the corners of the crests there. The pieces keep the curve of
    // the circle, on the face beyond it too, so that face stays as exact as it was.
    void divideCircle(const End& end, bool upper) {
        double first = 0.0;
        double last = 0.0;
        const auto curve = occ::down_cast<Geom_Circle>(BRep_Tool::Curve(end.circle, first, last));
        const gp_Circ circle = curve->Circ();
        const int row = upper ? rows_ : 0;
        std::vector<std::pair<double, TopoDS_Vertex>> stops;
        for (int half = 0; half < 2 * spec_.count; half += 2) {
            for (const char side : {'l', 'r'}) {
                const TopoDS_Vertex corner = cornerVertex(row, half, side);
                stops.emplace_back(first +
                                       std::fmod(ElCLib::Parameter(circle, BRep_Tool::Pnt(corner)) -
                                                     first + 4.0 * kPi,
                                                 2.0 * kPi),
                                   corner);
            }
        }
        const TopoDS_Vertex seam = TopExp::FirstVertex(end.circle);
        stops.emplace_back(first, seam);
        stops.emplace_back(last, seam);
        std::ranges::stable_sort(stops, {}, &std::pair<double, TopoDS_Vertex>::first);
        BRep_Builder builder;
        // Along the pattern (against the clock, seen from the end of the axis) or against it.
        const bool with = circle.Axis().Direction().Dot(system_.Direction()) > 0.0;
        std::vector<TopoDS_Edge>& arcs = arcs_[upper ? 1 : 0];
        for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
            TopoDS_Edge arc;
            builder.MakeEdge(arc, curve, BRep_Tool::Tolerance(end.circle));
            builder.Add(arc, stops[i].second.Oriented(TopAbs_FORWARD));
            builder.Add(arc, stops[i + 1].second.Oriented(TopAbs_REVERSED));
            builder.Range(arc, stops[i].first, stops[i + 1].first);
            arcs.push_back(TopoDS::Edge(arc.Oriented(with ? TopAbs_FORWARD : TopAbs_REVERSED)));
        }
        if (!with) {
            std::ranges::reverse(arcs);
        }
    }

    // The arcs between two corners, in the direction of the pattern.
    std::vector<TopoDS_Edge> arcsBetween(const TopoDS_Vertex& from, const TopoDS_Vertex& to,
                                         bool upper) const {
        const std::vector<TopoDS_Edge>& arcs = arcs_[upper ? 1 : 0];
        std::vector<TopoDS_Edge> found;
        std::size_t at = 0;
        while (at < arcs.size() && !TopExp::FirstVertex(arcs[at], true).IsSame(from)) {
            ++at;
        }
        for (std::size_t k = 0; k < arcs.size(); ++k) {
            const TopoDS_Edge& arc = arcs[(at + k) % arcs.size()];
            found.push_back(arc);
            if (TopExp::LastVertex(arc, true).IsSame(to)) {
                return found;
            }
        }
        throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: an end does not close");
    }
    static std::vector<TopoDS_Edge> turned(std::vector<TopoDS_Edge> edges) {
        std::ranges::reverse(edges);
        for (TopoDS_Edge& edge : edges) {
            edge.Reverse();
        }
        return edges;
    }

    // The end of a crest on the circle, as the crest runs round it.
    std::vector<TopoDS_Edge> crestArc(int half, bool upper) {
        const int row = upper ? rows_ : 0;
        std::vector<TopoDS_Edge> arcs =
            arcsBetween(cornerVertex(row, half, 'l'), cornerVertex(row, half, 'r'), upper);
        return upper ? turned(std::move(arcs)) : arcs;
    }

    // The end of the groove after the crest `half`. A flat neighbour takes its outline (`chain`);
    // else a small flat face closes it and the neighbour keeps its circle, in pieces.
    void closeGroove(int half, bool upper, bool flat, std::vector<TopoDS_Edge>& chain,
                     SkinEdit& edit) {
        const int row = upper ? rows_ : 0;
        const TopoDS_Vertex from = cornerVertex(row, half, 'r');
        const TopoDS_Vertex bottom = crossingVertex(row, half + 1);
        const TopoDS_Vertex to = cornerVertex(row, half + 2, 'l');
        const std::vector<TopoDS_Edge> crest =
            arcsBetween(cornerVertex(row, half, 'l'), from, upper);
        const std::vector<TopoDS_Edge> gap = arcsBetween(from, to, upper);
        append(chain, crest);
        if (flat) {
            append(chain, {straight(from, bottom), straight(bottom, to)});
            return;
        }
        append(chain, gap);
        std::vector<TopoDS_Edge> loop{straight(bottom, from)};
        append(loop, gap);
        loop.push_back(straight(to, bottom));
        gp_Dir normal = system_.Direction();
        if (upper) {
            loop = turned(std::move(loop));
            normal.Reverse();
        }
        edit.added.emplace_back(grooveName(row, half) + (upper ? "end[2]" : "end[1]"),
                                flatFace(gp_Pln(BRep_Tool::Pnt(bottom), normal), loop));
    }

    // The face beyond an end, with `chain` in the place of its circle.
    static TopoDS_Face neighbourOf(const TopoDS_Face& face, const End& end,
                                   const std::vector<TopoDS_Edge>& chain) {
        BRep_Builder builder;
        TopoDS_Face made = TopoDS::Face(face.EmptyCopied());
        if (!end.flat) {
            double first = 0.0;
            double last = 0.0;
            const auto onFace = BRep_Tool::CurveOnSurface(end.circle, face, first, last);
            for (const TopoDS_Edge& piece : chain) {
                const TopoDS_Edge& edge = piece;
                double from = 0.0;
                double to = 0.0;
                BRep_Tool::Range(edge, from, to);
                builder.UpdateEdge(edge, onFace, face, BRep_Tool::Tolerance(edge));
                builder.Range(edge, face, from, to);
            }
        }
        for (TopExp_Explorer it(face, TopAbs_WIRE); it.More(); it.Next()) {
            bool here = false;
            for (TopExp_Explorer edge(it.Current(), TopAbs_EDGE); edge.More(); edge.Next()) {
                here = here || edge.Current().IsSame(end.circle);
            }
            if (!here) {
                builder.Add(made, it.Current());
                continue;
            }
            TopoDS_Wire wire;
            builder.MakeWire(wire);
            for (TopExp_Explorer edge(it.Current(), TopAbs_EDGE); edge.More(); edge.Next()) {
                if (!edge.Current().IsSame(end.circle)) {
                    builder.Add(wire, edge.Current());
                    continue;
                }
                for (const TopoDS_Edge& piece : chain) {
                    builder.Add(wire, piece);
                }
            }
            wire.Closed(true);
            builder.Add(made, wire);
        }
        return made;
    }

    struct ByShape {
        bool operator()(const TopoDS_Vertex& a, const TopoDS_Vertex& b) const {
            return a.TShape().get() < b.TShape().get();
        }
    };

    const RoundFace& face_;
    const KnurlSpec& spec_;
    gp_Ax3 system_;
    int rows_;
    gp_Cylinder round_;
    std::map<Key, TopoDS_Vertex> vertices_;
    std::map<TopoDS_Vertex, std::vector<std::pair<TopoDS_Vertex, TopoDS_Edge>>, ByShape> edges_;
    std::vector<TopoDS_Edge> arcs_[2]; // the circles at the ends in pieces, along the pattern
};

std::optional<NamedSolid> knurledDirectly(const NamedSolid& solid, const ShapeMap& faces,
                                          int number, const RoundFace& face,
                                          const KnurlSpec& spec) {
    const auto ends = plainEnds(faces, number, face);
    if (!ends) {
        return std::nullopt;
    }
    // The seam of the circles lies in the middle of a crest.
    const gp_Pnt seam = BRep_Tool::Pnt(TopExp::FirstVertex(ends->first.circle));
    const gp_Pnt other = BRep_Tool::Pnt(TopExp::FirstVertex(ends->second.circle));
    const gp_Pnt base(face.base.x, face.base.y, face.base.z);
    const gp_Dir axis(face.axis.x, face.axis.y, face.axis.z);
    if (gp_Vec(seam, other).Crossed(gp_Vec(axis)).Magnitude() > 1e-6) {
        return std::nullopt;
    }
    const gp_Ax3 system(base, axis, gp_Dir(gp_Vec(base, seam)));
    // An even number of rows of crossings, so that both ends look the same.
    int rows = 1;
    if (spec.diamond) {
        const double row = kPi * face.radius / (spec.count * std::tan(kSlant));
        rows = 2 * std::max(1, static_cast<int>(std::lround(0.5 * face.length / row)));
    }
    Grooves grooves(face, spec, system, rows);
    return withSkinEdit(solid, grooves.build(faces, number, ends->first, ends->second), "knurl");
}

// --- with the kernel
// ------------------------------------------------------------------------------

std::vector<NamedSolid> groovesAround(const TopoDS_Shape& groove, int count, const gp_Trsf& place,
                                      const std::string& set) {
    std::vector<NamedSolid> tools;
    for (int k = 0; k < count; ++k) {
        gp_Trsf turn;
        // Half a step on: the seam of the cylinder lies on a crest.
        turn.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 2.0 * kPi * (k + 0.5) / count);
        const TopoDS_Shape placed =
            BRepBuilderAPI_Transform(groove, place * turn, /*Copy=*/true).Shape();
        int number = 0;
        const std::string name = set + std::to_string(k + 1) + "]/side[";
        tools.push_back(nameFaces(placed, "knurl", [&](const TopoDS_Face&) {
            return name + std::to_string(++number) + "]";
        }));
    }
    return tools;
}

} // namespace

NamedSolid knurlNamed(const NamedSolid& solid, std::uint32_t faceId, const KnurlSpec& spec) {
    const RoundFace face = roundFaceOf(solid.solid, faceId);
    if (!face.outside || !face.full) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "knurl: only the full outside of a cylinder", "round");
    }
    if (spec.count < 3 || spec.count > 500) {
        throw GeometryError(GeometryErrorCode::invalidInput, "knurl: number of grooves", "count");
    }
    const double pitch = 2.0 * kPi * face.radius / spec.count;
    const double deepest = std::min(kDeepest * face.radius, kFullest * pitch);
    if (!isPositiveFinite(spec.depth) || spec.depth > deepest * (1.0 + 1e-9)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "knurl: the grooves do not fit",
                            "depth")
            .withNumber("maxValue", deepest);
    }
    try {
        const auto* data = dynamic_cast<const OcctSolidData*>(solid.solid.data());
        ShapeMap faces;
        TopExp::MapShapes(data->shape(), TopAbs_FACE, faces);
        if (auto made = knurledDirectly(solid, faces, static_cast<int>(faceId), face, spec)) {
            return *made;
        }
        const gp_Cylinder round =
            BRepAdaptor_Surface(TopoDS::Face(faces(static_cast<int>(faceId)))).Cylinder();
        gp_Trsf place;
        place.SetTransformation(gp_Ax3(gp_Pnt(face.base.x, face.base.y, face.base.z),
                                       gp_Dir(face.axis.x, face.axis.y, face.axis.z),
                                       round.XAxis().Direction()),
                                gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)));
        if (!spec.diamond) {
            const TopoDS_Shape groove = grooveOf(face.radius, face.length, spec.depth, 0.0);
            return subtractMany(solid,
                                groovesAround(groove, spec.count, place, spec.prefix + "groove["),
                                spec.stop);
        }
        // One set after the other: the grooves of a set do not touch each other.
        const double turn = std::tan(kSlant) / face.radius;
        const NamedSolid half =
            subtractMany(solid,
                         groovesAround(grooveOf(face.radius, face.length, spec.depth, turn),
                                       spec.count, place, "r"),
                         spec.stop);
        NamedSolid whole =
            subtractMany(half,
                         groovesAround(grooveOf(face.radius, face.length, spec.depth, -turn),
                                       spec.count, place, "l"),
                         spec.stop);
        // What became of the names of the body, across both cuts.
        whole.history = {};
        for (const NamedFace& old : solid.faces) {
            std::vector<std::string> became;
            for (const NamedFace& made : whole.faces) {
                if (made.role == old.role || made.role.starts_with(old.role + "#")) {
                    became.push_back(made.role);
                }
            }
            if (became.empty()) {
                whole.history.deleted.push_back(old.role);
            } else if (became.size() != 1 || became.front() != old.role) {
                whole.history.modified.emplace_back(old.role, std::move(became));
            }
        }
        return whole;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "knurl: the kernel failed");
    }
}

} // namespace fission::geo::occt
