// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A drawing with a height for each layer (AP-5.9b). The drawing is cut into areas that share their
// lines; each area gets a face at its height, and each line a wall wherever the heights on its two
// sides differ. The skin of the body is changed directly with them. Only a relief that touches
// something besides its face is joined by the kernel as a whole body.

#include "fission/geo/relief.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/solids.h"

#include "emboss_letters.h"
#include "logo_ink.h"
#include "occt_build.h"
#include "round_walls.h"
#include <BOPAlgo_BuilderFace.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom2dConvert.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Line.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Geom_SurfaceOfLinearExtrusion.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <Precision.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Dir2d.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kFlatDeflection = 0.005;
constexpr double kNearFace = 0.01; // mm: this near to the face nothing else is looked for

[[noreturn]] void broken(const char* why) {
    throw GeometryError(GeometryErrorCode::kernelFailure, std::string("relief: ") + why);
}

// --- where the relief is put: on a plane or round an axis
// -----------------------------------------

class Place {
public:
    Place() = default;
    Place(const Place&) = delete;
    Place& operator=(const Place&) = delete;
    virtual ~Place() = default;

    // An edge of the drawing in pieces, forward. Two for a closed one.
    virtual std::vector<Stroke> strokesOf(const TopoDS_Edge& edge) = 0;
    virtual gp_Pnt at(Point2d p, double height) const = 0;
    virtual gp_Vec out(Point2d p) const = 0;
    // The face that lies `height` above, and whether it looks out of the body by itself.
    virtual occ::handle<Geom_Surface> level(double height) const = 0;
    virtual bool levelLooksOut() const = 0;
    virtual TopoDS_Edge edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
                               const TopoDS_Vertex& b,
                               const occ::handle<Geom_Surface>& level) const = 0;
    // The wall over a stroke. It looks to the right of the stroke, seen from outside, if it is
    // forward. `rise`: from U, V of the wall = a parameter of the stroke, 0 to the way up.
    struct Wall {
        occ::handle<Geom_Surface> surface;
        bool forward = true;
        bool needsCurves = false; // the edges need theirs in its parameters
        double rise = 1.0;        // V grows by this for each mm of height
    };
    virtual Wall wall(const Stroke& stroke, double low, double high) const = 0;
    // Gives an edge at height 0 what it needs to lie on the face of the body.
    virtual void layOn(const TopoDS_Edge& edge, const Stroke& stroke) const = 0;
};

class FlatPlace final : public Place {
public:
    explicit FlatPlace(const SketchFrame& frame)
        : origin_(frame.origin.x, frame.origin.y, frame.origin.z),
          u_(frame.u.x, frame.u.y, frame.u.z), v_(frame.v.x, frame.v.y, frame.v.z),
          normal_(u_.Crossed(v_)) {
        if (!isFinite(frame.origin) || !(std::abs(normal_.Magnitude() - 1.0) < 1e-6)) {
            refuseEmboss("the plane needs two square unit vectors");
        }
    }

    std::vector<Stroke> strokesOf(const TopoDS_Edge& edge) override {
        double first = 0.0;
        double last = 0.0;
        const occ::handle<Geom_Curve> curve = BRep_Tool::Curve(edge, first, last);
        if (curve.IsNull()) {
            broken("an edge without a curve");
        }
        std::vector<double> stops{first, last};
        if (BRep_Tool::IsClosed(edge)) {
            stops.insert(stops.begin() + 1, 0.5 * (first + last));
        }
        std::vector<Stroke> strokes;
        for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
            Stroke& stroke = strokes.emplace_back();
            stroke.first = stops[i];
            stroke.last = stops[i + 1];
            stroke.plane = curve;
            const gp_Pnt a = curve->Value(stroke.first);
            const gp_Pnt b = curve->Value(stroke.last);
            stroke.from = {a.X(), a.Y()};
            stroke.to = {b.X(), b.Y()};
        }
        return strokes;
    }
    gp_Pnt at(Point2d p, double height) const override {
        return origin_.Translated(u_ * p.x + v_ * p.y + normal_ * height);
    }
    gp_Vec out(Point2d) const override { return normal_; }
    occ::handle<Geom_Surface> level(double height) const override {
        return new Geom_Plane(gp_Ax3(at({}, height), gp_Dir(normal_), gp_Dir(u_)));
    }
    bool levelLooksOut() const override { return true; }
    TopoDS_Edge edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
                       const TopoDS_Vertex& b, const occ::handle<Geom_Surface>&) const override {
        TopoDS_Edge edge;
        BRep_Builder().MakeEdge(edge, curveAt(stroke, height), Precision::Confusion());
        Winding::close(edge, a, b, stroke.first, stroke.last);
        return edge;
    }
    Wall wall(const Stroke& stroke, double low, double) const override {
        occ::handle<Geom_Curve> curve = curveAt(stroke, low);
        while (const auto trimmed = occ::down_cast<Geom_TrimmedCurve>(curve)) {
            curve = trimmed->BasisCurve();
        }
        if (const auto line = occ::down_cast<Geom_Line>(curve); !line.IsNull()) {
            const gp_Vec way(line->Position().Direction());
            return {new Geom_Plane(line->Position().Location(), gp_Dir(way.Crossed(normal_)))};
        }
        if (const auto circle = occ::down_cast<Geom_Circle>(curve); !circle.IsNull()) {
            const double up =
                gp_Vec(circle->Position().Direction()).Dot(normal_) > 0.0 ? 1.0 : -1.0;
            return {new Geom_CylindricalSurface(gp_Ax3(circle->Position()), circle->Radius()),
                    up > 0.0, true, up};
        }
        return {new Geom_SurfaceOfLinearExtrusion(curve, gp_Dir(normal_)), true, true, 1.0};
    }
    void layOn(const TopoDS_Edge&, const Stroke&) const override {}

private:
    occ::handle<Geom_Curve> curveAt(const Stroke& stroke, double height) const {
        gp_Trsf place;
        place.SetDisplacement(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)),
                              gp_Ax3(at({}, height), gp_Dir(normal_), gp_Dir(u_)));
        return occ::down_cast<Geom_Curve>(stroke.plane->Transformed(place));
    }

    gp_Pnt origin_;
    gp_Vec u_;
    gp_Vec v_;
    gp_Vec normal_;
};

class RoundPlace final : public Place {
public:
    RoundPlace(const Around& around, double middle, const Ground& ground)
        : around_(around), ground_(ground), winding_(around, middle, ground.seam) {}

    bool grazesSeam() const { return winding_.grazesSeam(); }

    std::vector<Stroke> strokesOf(const TopoDS_Edge& edge) override {
        std::vector<Drawn> curves{drawnOf(edge)};
        if (BRep_Tool::IsClosed(edge)) {
            const occ::handle<Geom2d_BSplineCurve> whole = curves.front().curve;
            const double half = 0.5 * (whole->FirstParameter() + whole->LastParameter());
            curves = {{Geom2dConvert::CurveToBSplineCurve(
                           new Geom2d_TrimmedCurve(whole, whole->FirstParameter(), half)),
                       false},
                      {Geom2dConvert::CurveToBSplineCurve(
                           new Geom2d_TrimmedCurve(whole, half, whole->LastParameter())),
                       false}};
        }
        return winding_.strokes(curves);
    }
    gp_Pnt at(Point2d p, double height) const override { return around_.at(p, height); }
    gp_Vec out(Point2d p) const override { return around_.out(p.x); }
    occ::handle<Geom_Surface> level(double height) const override {
        return winding_.cylinder(height);
    }
    bool levelLooksOut() const override { return around_.outside(); }
    TopoDS_Edge edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
                       const TopoDS_Vertex& b,
                       const occ::handle<Geom_Surface>& level) const override {
        return winding_.edgeAt(stroke, height, a, b, level);
    }
    Wall wall(const Stroke& stroke, double low, double high) const override {
        if (stroke.kind == Stroke::Kind::free) {
            return {winding_.ruled(stroke, low, high), true, true, 1.0};
        }
        const gp_Vec way =
            stroke.kind == Stroke::Kind::upright
                ? around_.v() * (stroke.to.y > stroke.from.y ? 1.0 : -1.0)
                : around_.along(stroke.from.x) * (stroke.to.x > stroke.from.x ? 1.0 : -1.0);
        return {new Geom_Plane(at(stroke.from, low), gp_Dir(way.Crossed(out(stroke.from))))};
    }
    void layOn(const TopoDS_Edge& edge, const Stroke& stroke) const override {
        winding_.layOn(edge, stroke, ground_);
    }

private:
    const Around& around_;
    const Ground& ground_;
    Winding winding_;
};

// --- the faces and walls
// --------------------------------------------------------------------------

struct Cell {
    TopoDS_Face face; // in the plane of the drawing, where it is put
    std::size_t layer = 0;
    std::size_t number = 0; // in the layer, from 1
    double area = 0.0;
};

constexpr int kOutside = -1;

class Relief {
public:
    Relief(const std::vector<Cell>& cells, Place& place, const std::string& prefix)
        : cells_(cells), place_(place), prefix_(prefix) {
        TopoDS_Compound all;
        BRep_Builder builder;
        builder.MakeCompound(all);
        for (const Cell& cell : cells) {
            builder.Add(all, cell.face);
        }
        ShapeMap edges;
        TopExp::MapShapes(all, TopAbs_EDGE, edges);
        ShapeMap corners;
        TopExp::MapShapes(all, TopAbs_VERTEX, corners);
        for (int i = 1; i <= corners.Extent(); ++i) {
            const TopoDS_Vertex corner = TopoDS::Vertex(corners(i));
            const gp_Pnt p = BRep_Tool::Pnt(corner);
            nodes_.push_back({{p.X(), p.Y()}, BRep_Tool::Tolerance(corner)});
        }
        std::vector<std::vector<int>> pieces;
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edges(i).Oriented(TopAbs_FORWARD));
            int from = corners.FindIndex(TopExp::FirstVertex(edge)) - 1;
            const int end = corners.FindIndex(TopExp::LastVertex(edge)) - 1;
            const std::vector<Stroke> strokes = place.strokesOf(edge);
            if (strokes.empty() || from < 0 || end < 0) {
                usable_ = false; // on the seam
                return;
            }
            std::vector<int>& own = pieces.emplace_back();
            for (std::size_t k = 0; k < strokes.size(); ++k) {
                int to = end;
                if (k + 1 < strokes.size()) {
                    to = static_cast<int>(nodes_.size());
                    nodes_.push_back({strokes[k].to, 0.0, strokes[k + 1].fromSeam});
                }
                own.push_back(static_cast<int>(lines_.size()));
                lines_.push_back({strokes[k], from, to});
                from = to;
            }
        }
        for (std::size_t i = 0; i < cells.size(); ++i) {
            addLoops(static_cast<int>(i), edges, pieces);
        }
        for (const Line& line : lines_) {
            for (const auto& [node, p] :
                 {std::pair{line.from, line.stroke.from}, std::pair{line.to, line.stroke.to}}) {
                Node& corner = nodes_[static_cast<std::size_t>(node)];
                corner.tolerance = std::max(
                    corner.tolerance, std::hypot(corner.at.x - p.x, corner.at.y - p.y) + 1e-6);
            }
        }
    }

    // False when a line only grazes the seam of the round face.
    bool usable() const { return usable_; }

    struct Skin {
        std::vector<std::pair<std::string, TopoDS_Face>> faces;
        std::vector<TopoDS_Edge> rim; // at the height of the outside, the drawing on its left
        std::vector<TopoDS_Vertex> onSeam;
        occ::handle<Geom_Surface> ground;
    };
    // `heights`: of each layer. `outside`: the height of what is around the drawing.
    Skin skin(const std::vector<double>& heights, double outside) {
        heights_ = &heights;
        outside_ = outside;
        spots_.clear();
        rises_.clear();
        edges_.clear();
        levels_.clear();
        for (Node& node : nodes_) {
            node.heights.clear();
        }
        for (const Line& line : lines_) {
            for (const int node : {line.from, line.to}) {
                for (const int cell : {line.left, line.right}) {
                    nodes_[static_cast<std::size_t>(node)].heights.push_back(heightOf(cell));
                }
            }
        }
        for (Node& node : nodes_) {
            std::ranges::sort(node.heights);
            const auto twice = std::ranges::unique(node.heights);
            node.heights.erase(twice.begin(), twice.end());
        }
        Skin made;
        made.ground = levelAt(outside);
        for (std::size_t i = 0; i < cells_.size(); ++i) {
            made.faces.emplace_back(
                nameOf(i) + (heightOf(static_cast<int>(i)) > outside ? "/top" : "/floor") +
                    std::to_string(cells_[i].number),
                top(i));
        }
        std::map<std::string, int> count;
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            const Line& line = lines_[i];
            if (line.left == kOutside || line.right == kOutside) {
                const TopoDS_Edge edge = edgeAt(i, outside);
                place_.layOn(edge, line.stroke);
                made.rim.push_back(line.right == kOutside ? edge : TopoDS::Edge(edge.Reversed()));
            }
            const double left = heightOf(line.left);
            const double right = heightOf(line.right);
            if (left == right) {
                continue;
            }
            const int upper = left > right ? line.left : line.right;
            // The wall round an engraving belongs to the body, every other one to its layer.
            const std::string name =
                (upper == kOutside ? prefix_ + "wall"
                                   : nameOf(static_cast<std::size_t>(upper)) + "/side");
            made.faces.emplace_back(name + std::to_string(++count[name]), wall(i));
        }
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            if (nodes_[i].onSeam && spots_.contains({static_cast<int>(i), outside})) {
                made.onSeam.push_back(spots_.at({static_cast<int>(i), outside}));
            }
        }
        return made;
    }

    // The relief as a body of its own that stands at `base`. When it lies below `base`, what would
    // be cut out of the body.
    NamedSolid solid(const std::vector<double>& heights, double base) {
        const Skin made = skin(heights, base);
        const bool above = heights.front() > base;
        BRep_Builder builder;
        // What closes it, looking to the other side.
        TopoDS_Face plain;
        builder.MakeFace(plain, made.ground, Precision::Confusion());
        BOPAlgo_BuilderFace sorter;
        sorter.SetFace(plain);
        NCollection_List<TopoDS_Shape> rim;
        for (const TopoDS_Edge& edge : made.rim) {
            rim.Append(place_.levelLooksOut() ? TopoDS_Shape(edge) : edge.Reversed());
        }
        sorter.SetShapes(rim);
        sorter.Perform();
        if (sorter.HasErrors() || sorter.Areas().IsEmpty()) {
            broken("its foot fell apart");
        }
        std::vector<std::pair<std::string, TopoDS_Face>> faces = made.faces;
        int number = 0;
        for (const TopoDS_Shape& area : sorter.Areas()) {
            // An area as the surface looks; the foot looks down.
            faces.emplace_back(prefix_ + "bottom" + std::to_string(++number),
                               TopoDS::Face(area.Oriented(
                                   place_.levelLooksOut() ? TopAbs_REVERSED : TopAbs_FORWARD)));
        }
        // Parts that do not touch become bodies of their own in one compound.
        std::vector<TopoDS_Solid> bodies;
        ShapeMap known;
        std::vector<int> group(faces.size());
        std::vector<int> owner; // of an edge: the first face with it
        for (std::size_t i = 0; i < faces.size(); ++i) {
            group[i] = static_cast<int>(i);
        }
        const auto rootOf = [&group](int i) {
            while (group[static_cast<std::size_t>(i)] != i) {
                i = group[static_cast<std::size_t>(i)];
            }
            return i;
        };
        for (std::size_t i = 0; i < faces.size(); ++i) {
            for (TopExp_Explorer it(faces[i].second, TopAbs_EDGE); it.More(); it.Next()) {
                const int index = known.Add(it.Current());
                if (static_cast<std::size_t>(index) > owner.size()) {
                    owner.push_back(static_cast<int>(i));
                } else {
                    group[static_cast<std::size_t>(rootOf(static_cast<int>(i)))] =
                        rootOf(owner[static_cast<std::size_t>(index - 1)]);
                }
            }
        }
        std::map<int, TopoDS_Shell> shells;
        for (std::size_t i = 0; i < faces.size(); ++i) {
            const int root = rootOf(static_cast<int>(i));
            if (!shells.contains(root)) {
                builder.MakeShell(shells[root]);
            }
            builder.Add(shells[root], above ? faces[i].second : faces[i].second.Reversed());
        }
        TopoDS_Compound all;
        builder.MakeCompound(all);
        TopoDS_Shape result;
        for (auto& [root, shell] : shells) {
            shell.Closed(BRep_Tool::IsClosed(shell));
            TopoDS_Solid body;
            builder.MakeSolid(body);
            builder.Add(body, shell);
            builder.Add(all, body);
            result = body;
        }
        if (shells.size() > 1) {
            result = all;
        }
        std::vector<std::pair<std::string, TopoDS_Shape>> roles(faces.begin(), faces.end());
        return withRoles(result, "relief", roles);
    }

private:
    struct Node {
        Point2d at;
        double tolerance = 0.0;
        bool onSeam = false;
        std::vector<double> heights{};
        // The areas that have a corner here, each with its two lines.
        struct Corner {
            int cell = 0;
            int in = 0;
            int out = 0;
        };
        std::vector<Corner> corners{};
    };
    struct Line {
        Stroke stroke;
        int from = 0;
        int to = 0;
        int left = kOutside; // the cells on its sides
        int right = kOutside;
    };
    struct Step { // along a loop
        int line = 0;
        bool forward = true;
    };

    void addLoops(int cell, const ShapeMap& edges, const std::vector<std::vector<int>>& pieces) {
        const TopoDS_Face face =
            TopoDS::Face(cells_[static_cast<std::size_t>(cell)].face.Oriented(TopAbs_FORWARD));
        const bool up = BRepAdaptor_Surface(face).Plane().Axis().Direction().Z() > 0.0;
        std::vector<std::vector<Step>>& loops = loops_.emplace_back();
        for (TopExp_Explorer wires(face, TopAbs_WIRE); wires.More(); wires.Next()) {
            std::vector<Step> loop;
            int count = 0;
            for (TopExp_Explorer it(wires.Current(), TopAbs_EDGE); it.More(); it.Next()) {
                ++count;
            }
            for (BRepTools_WireExplorer it(TopoDS::Wire(wires.Current()), face); it.More();
                 it.Next()) {
                --count;
                const int index = edges.FindIndex(it.Current());
                const std::vector<int>& own = pieces[static_cast<std::size_t>(index - 1)];
                // `it.Orientation()` is that of a corner: always forward for a closed edge.
                const bool along = it.Current().Orientation() != TopAbs_REVERSED;
                const bool forward = along == up;
                // The way of the wire: along the edge or against it, whichever way the face looks.
                std::vector<int> order = own;
                if (!along) {
                    std::ranges::reverse(order);
                }
                for (const int line : order) {
                    loop.push_back({line, forward});
                    int& side = forward ? lines_[static_cast<std::size_t>(line)].left
                                        : lines_[static_cast<std::size_t>(line)].right;
                    if (side != kOutside) {
                        broken("an area has a line twice");
                    }
                    side = cell;
                }
            }
            if (count != 0 || loop.empty()) {
                broken("an outline is not in one piece");
            }
            if (!up) { // then the loops run the other way round
                std::ranges::reverse(loop);
            }
            for (std::size_t i = 0; i < loop.size(); ++i) {
                const Step& in = loop[i];
                const Step& out = loop[(i + 1) % loop.size()];
                const Line& line = lines_[static_cast<std::size_t>(in.line)];
                nodes_[static_cast<std::size_t>(in.forward ? line.to : line.from)]
                    .corners.push_back({cell, in.line, out.line});
            }
            loops.push_back(std::move(loop));
        }
    }

    double heightOf(int cell) const {
        return cell == kOutside ? outside_
                                : (*heights_)[cells_[static_cast<std::size_t>(cell)].layer];
    }
    std::string nameOf(std::size_t cell) const {
        return prefix_ + "layer" + std::to_string(cells_[cell].layer + 1);
    }
    const occ::handle<Geom_Surface>& levelAt(double height) {
        occ::handle<Geom_Surface>& level = levels_[height];
        if (level.IsNull()) {
            level = place_.level(height);
        }
        return level;
    }
    const TopoDS_Vertex& spotAt(int node, double height) {
        TopoDS_Vertex& spot = spots_[{node, height}];
        if (spot.IsNull()) {
            const Node& corner = nodes_[static_cast<std::size_t>(node)];
            BRep_Builder().MakeVertex(spot, place_.at(corner.at, height),
                                      std::max(2.0 * kEdgeTolerance, 1.1 * corner.tolerance));
        }
        return spot;
    }
    const TopoDS_Edge& edgeAt(std::size_t line, double height) {
        TopoDS_Edge& edge = edges_[{line, height}];
        if (edge.IsNull()) {
            const Line& own = lines_[line];
            edge = place_.edgeAt(own.stroke, height, spotAt(own.from, height),
                                 spotAt(own.to, height), levelAt(height));
        }
        return edge;
    }
    // Where parts of the relief touch only in a corner, more than two walls meet in one upright
    // line. Each part has an edge of its own there: an edge joins two faces. The number tells the
    // parts apart: the least line at the corner that belongs to it.
    int partAt(const Node& corner, int line, double low) const {
        const bool sunk = outside_ > low; // then the hollows are told apart, the body is around
        std::vector<int> part{line};
        for (std::size_t i = 0; i < part.size(); ++i) {
            for (const Node::Corner& own : corner.corners) {
                if ((heightOf(own.cell) > low) == sunk) {
                    continue;
                }
                for (const auto& [a, b] :
                     {std::pair{own.in, own.out}, std::pair{own.out, own.in}}) {
                    if (a == part[i] && std::ranges::find(part, b) == part.end()) {
                        part.push_back(b);
                    }
                }
            }
        }
        return std::ranges::min(part);
    }
    const TopoDS_Edge& riseAt(int node, int line, double low, double high) {
        TopoDS_Edge& edge =
            rises_[{node, partAt(nodes_[static_cast<std::size_t>(node)], line, low), low}];
        if (edge.IsNull()) {
            const Point2d p = nodes_[static_cast<std::size_t>(node)].at;
            const occ::handle<Geom_Curve> upright =
                new Geom_Line(place_.at(p, low), gp_Dir(place_.out(p)));
            // The lines meet in the corner only this well, and the walls stand on the lines.
            BRep_Builder().MakeEdge(
                edge, upright,
                std::max(1.05 * nodes_[static_cast<std::size_t>(node)].tolerance,
                         Precision::Confusion()));
            Winding::close(edge, spotAt(node, low), spotAt(node, high), 0.0, high - low);
        }
        return edge;
    }

    TopoDS_Face top(std::size_t cell) {
        const double height = heightOf(static_cast<int>(cell));
        BRep_Builder builder;
        TopoDS_Face face;
        builder.MakeFace(face, levelAt(height), Precision::Confusion());
        if (!place_.levelLooksOut()) {
            face.Orientation(TopAbs_REVERSED);
        }
        for (const std::vector<Step>& loop : loops_[cell]) {
            TopoDS_Wire wire;
            builder.MakeWire(wire);
            for (const Step& step : loop) {
                const TopoDS_Edge& edge = edgeAt(static_cast<std::size_t>(step.line), height);
                builder.Add(wire, step.forward ? TopoDS_Shape(edge) : edge.Reversed());
            }
            wire.Closed(true);
            builder.Add(face, wire);
        }
        return face;
    }

    TopoDS_Face wall(std::size_t index) {
        const Line& line = lines_[index];
        const double left = heightOf(line.left);
        const double right = heightOf(line.right);
        const double low = std::min(left, right);
        const double high = std::max(left, right);
        const Place::Wall made = place_.wall(line.stroke, low, high);
        BRep_Builder builder;
        TopoDS_Face face;
        builder.MakeFace(face, made.surface, Precision::Confusion());
        if (!made.forward) {
            face.Orientation(TopAbs_REVERSED);
        }
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        const auto put = [&](const TopoDS_Edge& edge, bool forward, gp_Pnt2d from, gp_Dir2d way) {
            if (made.needsCurves) {
                double first = 0.0;
                double last = 0.0;
                BRep_Tool::Range(edge, first, last);
                builder.UpdateEdge(edge, new Geom2d_Line(from, way), made.surface,
                                   TopLoc_Location(), kEdgeTolerance);
                builder.Range(edge, first, last);
            }
            builder.Add(wire, forward ? TopoDS_Shape(edge) : edge.Reversed());
        };
        const double rise = made.rise;
        const gp_Dir2d along(1.0, 0.0);
        const gp_Dir2d upwards(0.0, rise);
        // Round the wall: along its foot, up, back at the top, down.
        put(edgeAt(index, low), true, {0.0, 0.0}, along);
        const auto risesAt = [&](int node) {
            const std::vector<double>& all = nodes_[static_cast<std::size_t>(node)].heights;
            std::vector<std::pair<double, double>> parts;
            for (std::size_t i = 0; i + 1 < all.size(); ++i) {
                if (all[i] >= low && all[i + 1] <= high) {
                    parts.emplace_back(all[i], all[i + 1]);
                }
            }
            return parts;
        };
        for (const auto& [a, b] : risesAt(line.to)) {
            put(riseAt(line.to, static_cast<int>(index), a, b), true,
                {line.stroke.last, rise * (a - low)}, upwards);
        }
        put(edgeAt(index, high), false, {0.0, rise * (high - low)}, along);
        std::vector<std::pair<double, double>> down = risesAt(line.from);
        std::ranges::reverse(down);
        for (const auto& [a, b] : down) {
            put(riseAt(line.from, static_cast<int>(index), a, b), false,
                {line.stroke.first, rise * (a - low)}, upwards);
        }
        wire.Closed(true);
        builder.Add(face, wire);
        // It was made as if the higher side were on the left.
        return left > right ? face : TopoDS::Face(face.Reversed());
    }

    const std::vector<Cell>& cells_;
    Place& place_;
    std::string prefix_;
    bool usable_ = true;
    std::vector<Node> nodes_;
    std::vector<Line> lines_;
    std::vector<std::vector<std::vector<Step>>> loops_; // of each cell

    const std::vector<double>* heights_ = nullptr;
    double outside_ = 0.0;
    std::map<double, occ::handle<Geom_Surface>> levels_;
    std::map<std::pair<int, double>, TopoDS_Vertex> spots_;
    std::map<std::tuple<int, int, double>, TopoDS_Edge> rises_; // node, part, low end
    std::map<std::pair<std::size_t, double>, TopoDS_Edge> edges_;
};

// --- the drawing where it is put
// ------------------------------------------------------------------

void check(const ReliefSpec& spec) {
    if (!isPositiveFinite(spec.width) || spec.width > kEmbossMostSize) {
        refuseEmboss("the width must be positive", "width");
    }
    if (spec.layers.empty() || spec.heights.size() != spec.layers.size() ||
        !std::isfinite(spec.at.x) || !std::isfinite(spec.at.y) || !std::isfinite(spec.degrees) ||
        !std::isfinite(spec.round)) {
        refuseEmboss("not a relief");
    }
    const bool raised = spec.heights.front() > 0.0;
    for (std::size_t i = 0; i < spec.heights.size(); ++i) {
        if (!std::isfinite(spec.heights[i]) || !(std::abs(spec.heights[i]) > 1e-3) ||
            (spec.heights[i] > 0.0) != raised) {
            refuseEmboss("a layer without a height", "layer");
        }
    }
}

LayeredInk inkOf(const ReliefSpec& spec) {
    LogoDrawing drawing{spec.layers};
    for (LogoShape& shape : drawing.shapes) {
        shape.ink = true;
        if (spec.mirrored) {
            for (std::vector<LogoSegment>& loop : shape.loops) {
                for (LogoSegment& segment : loop) {
                    for (Point2d& p : segment.points) {
                        p.x = -p.x;
                    }
                }
            }
        }
    }
    return layeredInk(drawing, spec.width, spec.stop);
}

// The areas of the layers, moved to their place (`aside` mm farther along x).
std::vector<Cell> cellsAt(const LayeredInk& ink, const ReliefSpec& spec, double aside) {
    gp_Trsf turn;
    turn.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), spec.degrees * kPi / 180.0);
    gp_Trsf place;
    place.SetTranslation(gp_Vec(spec.at.x + aside, spec.at.y, 0.0));
    place.Multiply(turn);
    TopoDS_Compound all;
    BRep_Builder builder;
    builder.MakeCompound(all);
    for (const std::vector<TopoDS_Face>& layer : ink.cells) {
        for (const TopoDS_Face& face : layer) {
            builder.Add(all, face);
        }
    }
    BRepBuilderAPI_Transform put(all, place, /*copy=*/true);
    std::vector<Cell> cells;
    for (std::size_t layer = 0; layer < ink.cells.size(); ++layer) {
        for (std::size_t i = 0; i < ink.cells[layer].size(); ++i) {
            Cell& cell = cells.emplace_back();
            cell.face = TopoDS::Face(put.ModifiedShape(ink.cells[layer][i]));
            cell.layer = layer;
            cell.number = i + 1;
            cell.area = areaOf(outlineOf(cell.face, 2e-4 * spec.width));
        }
    }
    return cells;
}

EmbossSpec asLettering(const ReliefSpec& spec) {
    EmbossSpec flat;
    flat.lettering.size = spec.width;
    flat.frame = spec.frame;
    flat.round = spec.round;
    flat.at = spec.at;
    flat.degrees = spec.degrees;
    flat.height = spec.heights.front();
    flat.stop = spec.stop;
    return flat;
}

bool fitsIn(const Letters& letters, const AreaLoops& area, double clearance) {
    return std::ranges::all_of(letters.front().outlines, [&](const AreaLoops& outline) {
        return liesInArea(outline, area, clearance);
    });
}

// Whether the relief touches a face other than the one it stands on.
bool touches(const TopoDS_Shape& shape, int ground, const TopoDS_Shape& body) {
    Bnd_Box own;
    BRepBndLib::Add(body, own);
    ShapeMap faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        Bnd_Box box;
        BRepBndLib::Add(faces(i), box);
        if (i == ground || own.IsOut(box)) {
            continue;
        }
        const BRepExtrema_DistShapeShape distance(body, faces(i));
        if (!distance.IsDone() || distance.Value() < 1e-4) {
            return true;
        }
    }
    return false;
}

const TopoDS_Shape& shapeIn(const NamedSolid& solid) {
    return shapeOfBody(solid.solid);
}

double volumeShared(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    BRepAlgoAPI_Common common(a, b);
    if (!common.IsDone()) {
        broken("the kernel failed");
    }
    GProp_GProps properties;
    BRepGProp::VolumeProperties(common.Shape(), properties);
    return std::abs(properties.Mass());
}

// The least way from the outlines of a cell through the material.
double wallBehind(IntCurvesFace_ShapeIntersector& body, const AreaLoops& outline,
                  const Place& place, double step, double most) {
    double wall = most;
    for (const std::vector<Point2d>& loop : outline) {
        std::optional<Point2d> last;
        for (const Point2d& p : loop) {
            if (last && std::hypot(p.x - last->x, p.y - last->y) < step) {
                continue;
            }
            last = p;
            body.Perform(gp_Lin(place.at(p, 0.0), gp_Dir(-place.out(p))), 1e-5, wall);
            for (int i = 1; body.IsDone() && i <= body.NbPnt(); ++i) {
                wall = std::min(wall, body.WParameter(i));
            }
        }
    }
    return wall;
}

[[noreturn]] void refuseLayer(std::size_t layer, double most) {
    GeometryError error(GeometryErrorCode::invalidInput, "relief: too high or too deep here",
                        "layer" + std::to_string(layer + 1));
    if (most > 0.02) {
        error.withNumber("maxValue", most);
    }
    throw error;
}

// Around a face, in one shape for both kinds of it.
struct Seat {
    std::unique_ptr<Around> around;
    Ground ground; // of a round face
    int number = 0;
    TopoDS_Face face;
    AreaLoops area; // of a flat one

    Seat(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec) {
        const TopoDS_Shape& shape = shapeIn(solid);
        number = static_cast<int>(faceId);
        if (spec.round != 0.0) {
            around = std::make_unique<Around>(asLettering(spec));
            ground = groundOf(shape, faceId, *around);
            face = ground.face;
            return;
        }
        area = faceLoopsOf(solid.solid, faceId, spec.frame, kFlatDeflection);
        ShapeMap faces;
        TopExp::MapShapes(shape, TopAbs_FACE, faces);
        face = TopoDS::Face(faces(number));
    }
    Fits fits() const {
        return [this](const Letters& letters, double clearance) {
            return around ? fitsRound(letters, ground, around->period(), clearance)
                          : fitsIn(letters, area, clearance);
        };
    }
};

template <class Work> auto guarded(const Work& work) {
    try {
        return work();
    } catch (const Standard_Failure& failure) {
        throw GeometryError(GeometryErrorCode::kernelFailure,
                            std::string("relief: the kernel failed: ") + failure.what());
    }
}

void refuseIfOut(const Ink& ink, const Fits& fits, const ReliefSpec& spec) {
    if (!fits(ink.placed(spec.width, spec.at, spec.degrees), kEmbossToEdge)) {
        refuseRoom(ink, fits, asLettering(spec));
    }
}

NamedSolid reliefOn(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec) {
    const TopoDS_Shape& shape = shapeIn(solid);
    const Seat seat(solid, faceId, spec);
    const LayeredInk drawn = inkOf(spec);
    const Ink ink(drawn.silhouette, spec.width);
    refuseIfOut(ink, seat.fits(), spec);
    const bool raised = spec.heights.front() > 0.0;
    const auto [least, most] = std::ranges::minmax(spec.heights);
    const double farthest = raised ? most : least;
    if (raised && seat.around && !seat.around->outside() &&
        most > kFullestInside * seat.around->radius()) {
        refuseLayer(
            static_cast<std::size_t>(std::ranges::max_element(spec.heights) - spec.heights.begin()),
            kFullestInside * seat.around->radius());
    }

    // A corner exactly on the seam cannot be put on one side: the drawing moves by a hundredth of
    // a millimetre then.
    std::vector<Cell> cells;
    std::unique_ptr<Place> place;
    std::optional<Relief> relief;
    constexpr int kTries = 8;
    double aside = 0.0;
    for (int turn = 0;; ++turn) {
        stopIfAsked(spec.stop);
        if (turn == kTries) {
            broken("always on the seam");
        }
        aside = 0.01 * turn;
        cells = cellsAt(drawn, spec, aside);
        if (seat.around) {
            place = std::make_unique<RoundPlace>(*seat.around, spec.at.x + aside, seat.ground);
        } else {
            place = std::make_unique<FlatPlace>(spec.frame);
        }
        relief.emplace(cells, *place, spec.prefix);
        if (relief->usable()) {
            break;
        }
    }

    stopIfAsked(spec.stop);
    if (!raised) {
        IntCurvesFace_ShapeIntersector body;
        body.Load(shape, 1e-7);
        const double end = seat.around && seat.around->outside()
                               ? seat.around->radius()
                               : std::numeric_limits<double>::max();
        std::optional<std::pair<std::size_t, double>> worst;
        for (const Cell& cell : cells) {
            stopIfAsked(spec.stop);
            const double depth = -spec.heights[cell.layer];
            const double wall = wallBehind(body, outlineOf(cell.face, 2e-3 * spec.width), *place,
                                           std::max(spec.width / 100.0, 0.2), end);
            if (depth > wall - 1e-3 && (!worst || depth > -spec.heights[worst->first])) {
                worst = {cell.layer, wall};
            }
        }
        if (worst) {
            refuseLayer(worst->first, worst->second > 0.02
                                          ? std::max(worst->second - 0.4, worst->second / 2.0)
                                          : 0.0);
        }
    }

    // First only its box of one height, which has few faces.
    const double lift =
        (raised ? 1.0 : -1.0) * std::min(kNearFace, 0.5 * std::abs(raised ? least : most));
    const std::vector<double> even(spec.heights.size(), farthest);
    const auto meets = [&](const std::vector<double>& heights) {
        return touches(shape, seat.number, shapeIn(relief->solid(heights, lift)));
    };
    const bool touching = meets(even) && meets(spec.heights);
    if (touching && !raised) {
        refuseLayer(
            static_cast<std::size_t>(std::ranges::min_element(spec.heights) - spec.heights.begin()),
            0.0); // a hollow the rays along the outlines did not meet
    }

    double expected = 0.0;
    double covered = 0.0;
    for (const Cell& cell : cells) {
        const double height = spec.heights[cell.layer];
        const double bend =
            seat.around ? (seat.around->outside() ? 0.5 : -0.5) * height / seat.around->radius()
                        : 0.0;
        expected += cell.area * height * (1.0 + bend);
        covered += cell.area;
    }
    stopIfAsked(spec.stop);
    std::optional<NamedSolid> made;
    double slack = 0.01 * std::abs(expected);
    if (touching) {
        expected -= volumeShared(shapeIn(relief->solid(spec.heights, lift)), shape);
        slack += covered * kNearFace;
        made =
            booleanNamed(BooleanOp::merge, solid, {relief->solid(spec.heights, -kEmbossOverlap)});
    } else {
        SkinPatch patch;
        Relief::Skin skin = relief->skin(spec.heights, 0.0);
        patch.rim = std::move(skin.rim);
        patch.faces = std::move(skin.faces);
        patch.onSeam = std::move(skin.onSeam);
        if (seat.around) {
            Letters letters = ink.placed(spec.width, {spec.at.x + aside, spec.at.y}, spec.degrees);
            patch.outlines = std::move(letters.front().outlines);
            made = patchRound(solid, seat.ground, *seat.around, patch);
        } else {
            made = patchFace(solid, seat.number, seat.face, patch, {});
        }
        if (!made) {
            broken("the body has several parts here");
        }
    }
    // The kernel is not trusted blindly: what has to come out is known.
    const double change = exactVolume(made->solid) - exactVolume(solid.solid);
    if (std::abs(change - expected) > slack) {
        throw GeometryError(GeometryErrorCode::invalidResult,
                            "relief: a part got lost, " + std::to_string(change) +
                                " mm3 instead of " + std::to_string(expected));
    }
    return *std::move(made);
}

} // namespace

NamedSolid reliefNamed(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec) {
    check(spec);
    return guarded([&] { return reliefOn(solid, faceId, spec); });
}

NamedSolid reliefBodyNamed(const ReliefSpec& spec) {
    check(spec);
    if (spec.heights.front() < 0.0 || spec.round != 0.0) {
        refuseEmboss("a body of its own stands on a plane");
    }
    return guarded([&] {
        const LayeredInk ink = inkOf(spec);
        const std::vector<Cell> cells = cellsAt(ink, spec, 0.0);
        FlatPlace place(spec.frame);
        NamedSolid made = Relief(cells, place, spec.prefix).solid(spec.heights, 0.0);
        double expected = 0.0;
        for (const Cell& cell : cells) {
            expected += cell.area * spec.heights[cell.layer];
        }
        const double volume = measure(made.solid).volume;
        if (std::abs(volume - expected) > 0.01 * expected) {
            throw GeometryError(GeometryErrorCode::invalidResult,
                                "relief: " + std::to_string(volume) + " mm3 instead of " +
                                    std::to_string(expected));
        }
        return made;
    });
}

NamedSolid cutThroughNamed(const NamedSolid& solid, std::uint32_t faceId, const ReliefSpec& spec) {
    check(spec);
    return guarded([&] {
        const TopoDS_Shape& shape = shapeIn(solid);
        const Seat seat(solid, faceId, spec);
        const LayeredInk drawn = inkOf(spec);
        const Ink ink(drawn.silhouette, spec.width);
        const FlatPlace place(spec.frame);
        // Straight through, also from a round face: there the drawing has to stay well on the side
        // that is seen.
        constexpr double kSeen = 0.8; // of the radius
        const Fits onFace = seat.fits();
        const Fits fits = [&](const Letters& letters, double clearance) {
            if (seat.around) {
                for (const AreaLoops& outline : letters.front().outlines) {
                    for (const Point2d& p : outline.front()) {
                        if (std::abs(p.x) > kSeen * seat.around->radius()) {
                            return false;
                        }
                    }
                }
            }
            return onFace(letters, clearance);
        };
        refuseIfOut(ink, fits, spec);
        const Letters letters = ink.placed(spec.width, spec.at, spec.degrees);

        // Through the wall behind the face. When something else already begins before the thickest
        // place of that wall ends, through everything.
        const double radius = seat.around ? seat.around->radius() : 0.0;
        const double above = seat.around && !seat.around->outside() ? radius : 0.0;
        IntCurvesFace_ShapeIntersector body;
        body.Load(shape, 1e-7);
        double wall = 0.0;
        double next = std::numeric_limits<double>::max();
        double last = 0.0;
        const auto look = [&](Point2d p) {
            // From the face itself, wherever it is under the point.
            double start = 0.0;
            if (seat.around) {
                const double sag = radius - std::sqrt(std::max(0.0, radius * radius - p.x * p.x));
                start = seat.around->outside() ? sag : -sag;
            }
            body.Perform(gp_Lin(place.at(p, -start), gp_Dir(-place.out(p))), 1e-4,
                         std::numeric_limits<double>::max());
            std::vector<double> hits;
            for (int i = 1; body.IsDone() && i <= body.NbPnt(); ++i) {
                hits.push_back(start + body.WParameter(i));
            }
            std::ranges::sort(hits);
            if (hits.empty()) {
                return;
            }
            wall = std::max(wall, hits.front());
            last = std::max(last, hits.back());
            for (const double hit : hits) {
                if (hit > hits.front() + 1e-3) {
                    next = std::min(next, hit);
                    break;
                }
            }
        };
        for (const AreaLoops& outline : letters.front().outlines) {
            stopIfAsked(spec.stop);
            Span span = spanOf(outline);
            for (const std::vector<Point2d>& loop : outline) {
                const std::size_t step = std::max<std::size_t>(1, loop.size() / 60);
                for (std::size_t i = 0; i < loop.size(); i += step) {
                    look(loop[i]);
                }
            }
            constexpr int kGrid = 10;
            for (int i = 1; i < kGrid; ++i) {
                for (int k = 1; k < kGrid; ++k) {
                    const Point2d p{span.low.x + (span.high.x - span.low.x) * i / kGrid,
                                    span.low.y + (span.high.y - span.low.y) * k / kGrid};
                    if (insideArea(outline, p)) {
                        look(p);
                    }
                }
            }
        }
        if (!(wall > 0.0)) {
            refuseEmboss("nothing to cut", "outside");
        }
        const double depth =
            next > wall + 2e-3 ? std::min(wall + 1.0, 0.5 * (wall + next)) : last + 1.0;

        gp_Trsf put;
        put.SetDisplacement(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)),
                            gp_Ax3(place.at({}, above + kEmbossOverlap), gp_Dir(place.out({})),
                                   gp_Dir(spec.frame.u.x, spec.frame.u.y, spec.frame.u.z)));
        std::vector<NamedSolid> tools;
        EmbossSpec named = asLettering(spec);
        named.prefix = spec.prefix;
        for (const InkPiece& piece : inkPieces(letters, named)) {
            const TopoDS_Shape flat =
                BRepBuilderAPI_Transform(piece.face, put, /*copy=*/true).Shape();
            const TopoDS_Shape prism =
                BRepPrimAPI_MakePrism(flat, place.out({}) * -(depth + above + kEmbossOverlap))
                    .Shape();
            int side = 0;
            const std::string name =
                spec.prefix + "cut" + std::to_string(tools.size() + 1) + "/side";
            tools.push_back(nameFaces(prism, "relief", [&](const TopoDS_Face&) {
                return name + std::to_string(++side);
            }));
        }
        return subtractMany(solid, tools, spec.stop);
    });
}

std::vector<ReliefStep> reliefStepsIn(const AreaLoops& area, const ReliefSpec& spec) {
    check(spec);
    if (area.empty()) {
        refuseEmboss("no room here", "outside");
    }
    return guarded([&] {
        const LayeredInk drawn = inkOf(spec);
        const Ink ink(drawn.silhouette, spec.width);
        refuseIfOut(
            ink,
            [&area](const Letters& letters, double clearance) {
                return fitsIn(letters, area, clearance);
            },
            spec);
        const std::vector<Cell> cells = cellsAt(drawn, spec, 0.0);
        std::vector<double> levels = spec.heights;
        std::ranges::sort(levels, {}, [](double h) { return std::abs(h); });
        const auto twice = std::ranges::unique(levels);
        levels.erase(twice.begin(), twice.end());
        std::vector<ReliefStep> steps;
        for (const double level : levels) {
            stopIfAsked(spec.stop);
            TopoDS_Compound all;
            BRep_Builder builder;
            builder.MakeCompound(all);
            bool any = false;
            for (const Cell& cell : cells) {
                if (std::abs(spec.heights[cell.layer]) >= std::abs(level)) {
                    builder.Add(all, cell.face);
                    any = true;
                }
            }
            if (!any) { // a layer that is hidden everywhere
                continue;
            }
            ShapeUpgrade_UnifySameDomain unify(all, /*UnifyEdges=*/true, /*UnifyFaces=*/true,
                                               /*ConcatBSplines=*/false);
            unify.Build();
            ReliefStep& step = steps.emplace_back();
            step.height = level;
            for (TopExp_Explorer it(unify.Shape(), TopAbs_FACE); it.More(); it.Next()) {
                step.areas.push_back(outlineOf(TopoDS::Face(it.Current()), 2e-4 * spec.width));
            }
        }
        return steps;
    });
}

} // namespace fission::geo::occt
