// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// All outlines of a drawing cut a piece of the plane into cells. Each cell belongs to the topmost
// shape that covers it, and cells of ink that lie side by side become one area. So shapes may lie
// on each other, touch or cross as they like.

#include "logo_ink.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include "fission/geo/error.h"
#include "fission/geo/pattern2d.h"

#include "emboss_letters.h"
#include "sketch_curve_edge.h"
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_Curve.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <NCollection_List.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr int kSamples = 32;        // of a curve, to tell what is inside
constexpr double kLeastCell = 1e-5; // of a drawing 100 wide (mm²): less is rounding
constexpr double kCellDeflection = 1e-3;
constexpr double kSameLine = 1e-4; // of half the drawing: such lines are one

using Loop = std::vector<Point2d>;

struct Shape {
    std::vector<Loop> loops;
    bool evenOdd = false;
    bool ink = true;
};

gp_Pnt inSpace(const Point2d& p) {
    return {p.x, p.y, 0.0};
}

double distance(const Point2d& a, const Point2d& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// The curve through points; empty for a straight piece.
occ::handle<Geom_Curve> curveOf(const LogoSegment& segment) {
    if (segment.kind == LogoSegment::Kind::arc) {
        const GC_MakeArcOfCircle arc(inSpace(segment.points[0]), inSpace(segment.points[1]),
                                     inSpace(segment.points[2]));
        if (arc.IsDone()) {
            return occ::handle<Geom_Curve>(arc.Value());
        }
    }
    if (segment.kind == LogoSegment::Kind::cubic) {
        NCollection_Array1<gp_Pnt> poles(1, 4);
        for (int i = 0; i < 4; ++i) {
            poles(i + 1) = inSpace(segment.points[static_cast<std::size_t>(i)]);
        }
        return new Geom_BezierCurve(poles);
    }
    return {};
}

// Where a curve crosses itself, as the middle of the loop it makes: cut there, both halves are
// simple. The kernel only looks for crossings between two edges.
std::optional<double> loopOf(const occ::handle<Geom_Curve>& curve) {
    const double first = curve->FirstParameter();
    const double step = (curve->LastParameter() - first) / kSamples;
    std::vector<gp_Pnt> points;
    for (int i = 0; i <= kSamples; ++i) {
        points.push_back(curve->Value(first + i * step));
    }
    const auto side = [](const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& p) {
        return (b.X() - a.X()) * (p.Y() - a.Y()) - (b.Y() - a.Y()) * (p.X() - a.X());
    };
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        for (std::size_t k = i + 2; k + 1 < points.size(); ++k) {
            const auto& [a, b] = std::pair{points[i], points[i + 1]};
            const auto& [c, d] = std::pair{points[k], points[k + 1]};
            if (side(a, b, c) * side(a, b, d) < 0.0 && side(c, d, a) * side(c, d, b) < 0.0) {
                return first + 0.5 * static_cast<double>(i + k + 1) * step;
            }
        }
    }
    return std::nullopt;
}

int windingOf(const Loop& loop, const Point2d& at) {
    int winding = 0;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const Point2d& a = loop[i];
        const Point2d& b = loop[(i + 1) % loop.size()];
        if ((a.y <= at.y) == (b.y <= at.y)) {
            continue;
        }
        if (at.x < a.x + (at.y - a.y) / (b.y - a.y) * (b.x - a.x)) {
            winding += b.y > a.y ? 1 : -1;
        }
    }
    return winding;
}

bool covers(const Shape& shape, const Point2d& at) {
    int winding = 0;
    for (const Loop& loop : shape.loops) {
        winding += windingOf(loop, at);
    }
    return shape.evenOdd ? winding % 2 != 0 : winding != 0;
}

// The topmost shape that covers the point.
std::optional<std::size_t> topmostAt(const std::vector<Shape>& shapes, const Point2d& at) {
    for (std::size_t i = shapes.size(); i-- > 0;) {
        if (covers(shapes[i], at)) {
            return i;
        }
    }
    return std::nullopt;
}

// A point well inside: the middle of the widest stretch of a few level cuts.
Point2d insideOf(const AreaLoops& area) {
    double low = std::numeric_limits<double>::max();
    double high = -low;
    for (const Point2d& p : area.front()) {
        low = std::min(low, p.y);
        high = std::max(high, p.y);
    }
    Point2d best = area.front().front();
    double widest = -1.0;
    constexpr int kCuts = 16;
    for (int i = 0; i < kCuts; ++i) {
        const double y = low + (high - low) * (i + 0.5) / kCuts;
        std::vector<double> xs;
        for (const Loop& loop : area) {
            for (std::size_t k = 0; k < loop.size(); ++k) {
                const Point2d& a = loop[k];
                const Point2d& b = loop[(k + 1) % loop.size()];
                if ((a.y <= y) != (b.y <= y)) {
                    xs.push_back(a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x));
                }
            }
        }
        std::ranges::sort(xs);
        for (std::size_t k = 0; k + 1 < xs.size(); k += 2) {
            if (xs[k + 1] - xs[k] > widest) {
                widest = xs[k + 1] - xs[k];
                best = {0.5 * (xs[k] + xs[k + 1]), y};
            }
        }
    }
    return best;
}

[[noreturn]] void failed(const char* why) {
    throw GeometryError(GeometryErrorCode::kernelFailure, std::string("logo: ") + why);
}

bool allValid(const TopoDS_Shape& areas) {
    for (TopExp_Explorer it(areas, TopAbs_FACE); it.More(); it.Next()) {
        if (!BRepCheck_Analyzer(it.Current()).IsValid()) {
            return false;
        }
    }
    return true;
}

// The outlines of a drawing as edges and, for telling what is inside, as polygons.
struct Outlines {
    std::vector<Shape> shapes;
    std::vector<NCollection_List<TopoDS_Shape>> edges; // of each shape
    double reach = 1.0;
};

Outlines outlinesOf(const LogoDrawing& drawing, const std::function<bool()>& stop) {
    Outlines out;
    for (const LogoShape& given : drawing.shapes) {
        stopIfAsked(stop);
        Shape& shape = out.shapes.emplace_back();
        NCollection_List<TopoDS_Shape>& edges = out.edges.emplace_back();
        shape.evenOdd = given.evenOdd;
        shape.ink = given.ink;
        for (const std::vector<LogoSegment>& outline : given.loops) {
            Loop& loop = shape.loops.emplace_back();
            for (const LogoSegment& segment : outline) {
                loop.push_back(segment.start());
                out.reach =
                    std::max({out.reach, std::abs(segment.start().x), std::abs(segment.start().y)});
                const occ::handle<Geom_Curve> curve = curveOf(segment);
                if (curve.IsNull()) {
                    if (distance(segment.start(), segment.end()) > 1e-6) {
                        edges.Append(BRepBuilderAPI_MakeEdge(inSpace(segment.start()),
                                                             inSpace(segment.end()))
                                         .Edge());
                    }
                    continue;
                }
                const double first = curve->FirstParameter();
                const double last = curve->LastParameter();
                for (int i = 1; i < kSamples; ++i) {
                    const gp_Pnt p = curve->Value(first + (last - first) * i / kSamples);
                    loop.push_back({p.X(), p.Y()});
                    out.reach = std::max({out.reach, std::abs(p.X()), std::abs(p.Y())});
                }
                if (const auto middle = loopOf(curve)) {
                    edges.Append(BRepBuilderAPI_MakeEdge(curve, first, *middle).Edge());
                    edges.Append(BRepBuilderAPI_MakeEdge(curve, *middle, last).Edge());
                } else {
                    edges.Append(BRepBuilderAPI_MakeEdge(curve).Edge());
                }
            }
        }
    }
    if (std::ranges::all_of(out.edges, [](const auto& edges) { return edges.IsEmpty(); })) {
        refuseEmboss("the drawing is empty", "logoEmpty");
    }
    return out;
}

struct InkCell {
    TopoDS_Face face;
    std::size_t shape = 0; // the topmost one there
};

// A way to cut the plane into cells. `fuzzy`: outlines this near lie on each other. `inTurn`: the
// shapes cut one after the other; slower, but no line gets lost that runs along another one.
struct Cut {
    double fuzzy = 0.0;
    bool inTurn = false;
};

// The cells of ink.
std::vector<InkCell> cellsOf(const Outlines& outlines, const Cut& cut,
                             const std::function<bool()>& stop) {
    const double border = 1.5 * outlines.reach + 1.0;
    TopoDS_Shape plane = BRepBuilderAPI_MakeFace(gp_Pln(), -border, border, -border, border).Face();
    const auto cutWith = [&](const NCollection_List<TopoDS_Shape>& edges) {
        NCollection_List<TopoDS_Shape> pieces;
        for (TopExp_Explorer it(plane, TopAbs_FACE); it.More(); it.Next()) {
            pieces.Append(it.Current());
        }
        BRepAlgoAPI_Splitter splitter;
        splitter.SetArguments(pieces);
        splitter.SetTools(edges);
        splitter.SetNonDestructive(true); // the edges may be needed again
        splitter.SetFuzzyValue(cut.fuzzy);
        splitter.Build();
        if (!splitter.IsDone() || splitter.HasErrors()) {
            failed("the outlines did not cut the plane");
        }
        plane = splitter.Shape();
    };
    NCollection_List<TopoDS_Shape> all;
    for (const NCollection_List<TopoDS_Shape>& edges : outlines.edges) {
        if (cut.inTurn && !edges.IsEmpty()) {
            stopIfAsked(stop);
            cutWith(edges);
        } else {
            for (const TopoDS_Shape& edge : edges) {
                all.Append(edge);
            }
        }
    }
    if (!cut.inTurn) {
        cutWith(all);
    }
    std::vector<InkCell> cells;
    for (TopExp_Explorer it(plane, TopAbs_FACE); it.More(); it.Next()) {
        stopIfAsked(stop);
        const TopoDS_Face cell = withoutLooseEnds(TopoDS::Face(it.Current()));
        const AreaLoops outline = outlineOf(cell, kCellDeflection);
        if (areaOf(outline) <= kLeastCell) {
            continue;
        }
        const auto top = topmostAt(outlines.shapes, insideOf(outline));
        if (top && outlines.shapes[*top].ink) {
            cells.push_back({cell, *top});
        }
    }
    return cells;
}

constexpr int kLook = 160;                  // rows and columns of points that are looked at
using Row = std::array<std::size_t, kLook>; // the number of the shape on top, from 1; 0: no ink

// Puts `number` where the points of a level row lie in the shape.
void fillRow(Row& row, const Shape& shape, std::size_t number, double y, double low, double step) {
    std::vector<std::pair<double, int>> crossings;
    for (const Loop& loop : shape.loops) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const Point2d& a = loop[i];
            const Point2d& b = loop[(i + 1) % loop.size()];
            if ((a.y <= y) != (b.y <= y)) {
                crossings.emplace_back(a.x + (y - a.y) / (b.y - a.y) * (b.x - a.x),
                                       b.y > a.y ? 1 : -1);
            }
        }
    }
    std::ranges::sort(crossings);
    std::size_t next = 0;
    int winding = 0;
    for (int i = 0; i < kLook; ++i) {
        for (; next < crossings.size() && crossings[next].first < low + i * step; ++next) {
            winding += shape.evenOdd ? 1 : crossings[next].second;
        }
        if (shape.evenOdd ? winding % 2 != 0 : winding != 0) {
            row[static_cast<std::size_t>(i)] = number;
        }
    }
}

// Whether the cells are what the drawing shows. The splitter may lose an area or a line without a
// word, so the drawing is looked at in a grid; what is wrong in a whole square of it is more than
// rounding. `apart`: it also matters which shape the ink belongs to.
bool faithful(const Outlines& outlines, const std::vector<InkCell>& cells, bool apart) {
    std::vector<Shape> made;
    made.reserve(cells.size());
    for (const InkCell& cell : cells) {
        made.push_back({outlineOf(cell.face, kCellDeflection), /*evenOdd=*/true, /*ink=*/true});
    }
    const double step = 2.0 * outlines.reach / kLook;
    const double low = -outlines.reach + 0.5003 * step;
    std::array<bool, kLook> before{};
    for (int k = 0; k < kLook; ++k) {
        const double y = low + k * step;
        Row wanted{};
        for (std::size_t i = 0; i < outlines.shapes.size(); ++i) { // the later shape lies on top
            const Shape& shape = outlines.shapes[i];
            fillRow(wanted, shape, shape.ink ? i + 1 : 0, y, low, step);
        }
        Row there{};
        for (std::size_t i = 0; i < made.size(); ++i) {
            fillRow(there, made[i], cells[i].shape + 1, y, low, step);
        }
        std::array<bool, kLook> wrong{};
        for (std::size_t i = 0; i < wrong.size(); ++i) {
            wrong[i] = apart ? wanted[i] != there[i] : (wanted[i] == 0) != (there[i] == 0);
            if (i > 0 && wrong[i] && wrong[i - 1] && before[i] && before[i - 1]) {
                return false;
            }
        }
        before = wrong;
    }
    return true;
}

TopoDS_Compound together(const std::vector<InkCell>& cells) {
    const BRep_Builder builder;
    TopoDS_Compound all;
    builder.MakeCompound(all);
    for (const InkCell& cell : cells) {
        builder.Add(all, cell.face);
    }
    return all;
}

// Cells side by side as one area.
TopoDS_Shape joined(const TopoDS_Shape& cells) {
    ShapeUpgrade_UnifySameDomain unify(cells, /*UnifyEdges=*/true, /*UnifyFaces=*/true,
                                       /*ConcatBSplines=*/false);
    unify.Build();
    return unify.Shape();
}

// Puts the middle of the ink at the origin and makes it `width` wide.
gp_Trsf toWidth(const TopoDS_Shape& ink, double width) {
    Bnd_Box box;
    BRepBndLib::AddOptimal(ink, box, /*useTriangulation=*/false,
                           /*useShapeTolerance=*/false);
    if (box.IsVoid()) {
        refuseEmboss("nothing in the drawing is ink", "logoEmpty");
    }
    const gp_Pnt low = box.CornerMin();
    const gp_Pnt high = box.CornerMax();
    gp_Trsf middle;
    middle.SetTranslation(gp_Vec(-0.5 * (low.X() + high.X()), -0.5 * (low.Y() + high.Y()), 0.0));
    gp_Trsf place;
    place.SetScale(gp_Pnt(0, 0, 0), width / (high.X() - low.X()));
    place.Multiply(middle);
    return place;
}

// The faces of `areas`, the largest first.
std::vector<TopoDS_Face> bySize(const TopoDS_Shape& areas, double width) {
    std::vector<std::pair<double, TopoDS_Face>> sorted;
    for (TopExp_Explorer it(areas, TopAbs_FACE); it.More(); it.Next()) {
        const TopoDS_Face face = TopoDS::Face(it.Current());
        if (!BRepCheck_Analyzer(face).IsValid()) {
            failed("an area is not valid");
        }
        sorted.emplace_back(-areaOf(outlineOf(face, 1e-3 * width)), face);
    }
    std::ranges::stable_sort(sorted, {}, [](const auto& entry) { return entry.first; });
    std::vector<TopoDS_Face> faces;
    faces.reserve(sorted.size());
    for (const auto& [area, face] : sorted) {
        faces.push_back(face);
    }
    return faces;
}

// Two shapes side by side share a line, but a file rounds it for each of them, and cuts it at
// other places: no sliver may be left between them. Where that much tolerance spoils an area,
// less may do.
std::array<Cut, 6> cutsFor(double reach) {
    const double most = kSameLine * reach;
    return {{{most, false},
             {0.1 * most, false},
             {0.0, false},
             {most, true},
             {0.1 * most, true},
             {0.0, true}}};
}

} // namespace

std::vector<TopoDS_Face> logoInk(const LogoDrawing& drawing, double width,
                                 const std::function<bool()>& stop) {
    const Outlines outlines = outlinesOf(drawing, stop);
    TopoDS_Shape ink;
    for (const Cut& cut : cutsFor(outlines.reach)) {
        const std::vector<InkCell> cells = cellsOf(outlines, cut, stop);
        if (faithful(outlines, cells, /*apart=*/false)) {
            ink = joined(together(cells));
            if (allValid(ink)) {
                break;
            }
        }
    }
    if (ink.IsNull()) {
        failed("a part of the drawing got lost");
    }
    return bySize(BRepBuilderAPI_Transform(ink, toWidth(ink, width), /*copy=*/true).Shape(), width);
}

LayeredInk layeredInk(const LogoDrawing& drawing, double width, const std::function<bool()>& stop) {
    const Outlines outlines = outlinesOf(drawing, stop);
    std::vector<InkCell> cells;
    TopoDS_Shape whole;
    for (const Cut& cut : cutsFor(outlines.reach)) {
        std::vector<InkCell> found = cellsOf(outlines, cut, stop);
        if (!faithful(outlines, found, /*apart=*/true)) {
            continue;
        }
        cells = std::move(found);
        whole = joined(together(cells));
        if (allValid(whole) &&
            std::ranges::all_of(cells, [](const InkCell& c) { return allValid(c.face); })) {
            break;
        }
    }
    if (whole.IsNull()) {
        failed("a part of the drawing got lost");
    }
    const gp_Trsf place = toWidth(whole, width);
    LayeredInk ink;
    ink.silhouette = bySize(BRepBuilderAPI_Transform(whole, place, /*copy=*/true).Shape(), width);

    // Cells of one layer side by side become one, and the lines between layers stay shared.
    const TopoDS_Compound all = together(cells);
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>,
                               TopTools_ShapeMapHasher>
        neighbours;
    TopExp::MapShapesAndAncestors(all, TopAbs_EDGE, TopAbs_FACE, neighbours);
    const auto layerOf = [&cells](const TopoDS_Shape& face) {
        return std::ranges::find_if(cells,
                                    [&](const InkCell& cell) { return cell.face.IsSame(face); })
            ->shape;
    };
    ShapeUpgrade_UnifySameDomain unify(all, /*UnifyEdges=*/true, /*UnifyFaces=*/true,
                                       /*ConcatBSplines=*/false);
    for (int i = 1; i <= neighbours.Extent(); ++i) {
        const NCollection_List<TopoDS_Shape>& faces = neighbours(i);
        if (faces.Extent() == 2 && layerOf(faces.First()) != layerOf(faces.Last())) {
            unify.KeepShape(neighbours.FindKey(i));
        }
    }
    unify.Build();
    BRepBuilderAPI_Transform put(unify.Shape(), place, /*copy=*/true);
    ink.cells.resize(drawing.shapes.size());
    std::vector<std::pair<double, std::pair<std::size_t, TopoDS_Face>>> sorted;
    for (TopExp_Explorer it(unify.Shape(), TopAbs_FACE); it.More(); it.Next()) {
        const AreaLoops outline = outlineOf(TopoDS::Face(it.Current()), kCellDeflection);
        const auto layer = topmostAt(outlines.shapes, insideOf(outline));
        const TopoDS_Face face = TopoDS::Face(put.ModifiedShape(it.Current()));
        if (!layer || !BRepCheck_Analyzer(face).IsValid()) {
            failed("an area of a layer is not valid");
        }
        sorted.push_back({-areaOf(outline), {*layer, face}});
    }
    std::ranges::stable_sort(sorted, {}, [](const auto& entry) { return entry.first; });
    for (const auto& [area, cell] : sorted) {
        ink.cells[cell.first].push_back(cell.second);
    }
    return ink;
}

} // namespace fission::geo::occt
