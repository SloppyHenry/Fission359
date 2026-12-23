// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering on the outside of a cylinder or on the wall of a round hole (AP-4.4c). The face is
// unrolled into a plane: x runs round the axis, measured along the face, y along the axis. There
// the letters are laid out, and there it is decided whether they fit. Their outlines are then
// wound onto cylinders: a straight upright stroke gives a line, a level one an arc, everything
// else a curve within 1e-6 mm of the cylinder. The walls of a letter run straight to the axis.
//
// The skin of the body is changed directly: the round face is cut up along the outlines, and walls
// and tops are added. Only raised letters that touch something else (the handle of a cup) are
// joined by the kernel as whole bodies.

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

#include "emboss_letters.h"
#include "occt_build.h"
#include "round_walls.h"
#include "shell_edit.h"
#include <BOPAlgo_BuilderFace.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLib.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <BSplCLib.hxx>
#include <Bnd_Box.hxx>
#include <ElCLib.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <Geom2dConvert.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_Line.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <GeomAPI.hxx>
#include <GeomConvert.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BSplineSurface.hxx>
#include <Geom_Circle.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Geom_Surface.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_Array2.hxx>
#include <NCollection_List.hxx>
#include <Precision.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Dir2d.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kLift = 0.01; // mm: this near to the face nothing else is looked for

// --- a piece of a letter
// --------------------------------------------------------------------------

struct Corner {
    TopoDS_Vertex near;
    TopoDS_Vertex far;
    TopoDS_Edge between; // from near to far
};

// A piece of a letter between two heights. The walls look out of the letter when the far end is
// above the near one, and into it when it lies below: as raised letters and engraved ones need it.
struct Walls {
    std::vector<std::vector<TopoDS_Edge>> near; // per loop, all forward: the letter on their left
    std::vector<std::vector<TopoDS_Edge>> far;
    occ::handle<Geom_Surface> nearRound; // the edges have their curves on these very surfaces
    occ::handle<Geom_Surface> farRound;
    std::vector<TopoDS_Face> sides;
    std::vector<TopoDS_Vertex> onSeam; // near corners on the seam of the face
};

class Piece : private Winding {
public:
    Piece(const TopoDS_Face& drawn, const PlacedLetter& letter, const AreaLoops& outline,
          const Around& around, const std::optional<double>& seam)
        : Winding(around, middleOf(outline), seam) {
        const TopoDS_Wire outer = BRepTools::OuterWire(drawn);
        loops_.push_back(strokesOf(outer, drawn, letter, true));
        for (TopExp_Explorer it(drawn, TopAbs_WIRE); it.More(); it.Next()) {
            if (!it.Current().IsSame(outer)) {
                loops_.push_back(strokesOf(TopoDS::Wire(it.Current()), drawn, letter, false));
            }
        }
    }

    using Winding::grazesSeam;

    // `ground`: the near end lies on that face and gets its curves there.
    Walls walls(double near, double far, const Ground* ground) const {
        Walls made;
        BRep_Builder builder;
        made.nearRound = cylinder(near);
        made.farRound = cylinder(far);
        const double height = std::abs(far - near);
        for (const std::vector<Stroke>& loop : loops_) {
            std::vector<Corner> corners;
            for (const Stroke& stroke : loop) {
                Corner corner;
                const gp_Pnt a = around_.at(stroke.from, near);
                const gp_Pnt b = around_.at(stroke.from, far);
                builder.MakeVertex(corner.near, a, 2.0 * kEdgeTolerance);
                builder.MakeVertex(corner.far, b, 2.0 * kEdgeTolerance);
                builder.MakeEdge(corner.between, new Geom_Line(a, gp_Dir(gp_Vec(a, b))),
                                 Precision::Confusion());
                close(corner.between, corner.near, corner.far, 0.0, height);
                corners.push_back(corner);
                if (stroke.fromSeam) {
                    made.onSeam.push_back(corner.near);
                }
            }
            std::vector<TopoDS_Edge>& below = made.near.emplace_back();
            std::vector<TopoDS_Edge>& above = made.far.emplace_back();
            for (std::size_t i = 0; i < loop.size(); ++i) {
                const Stroke& stroke = loop[i];
                const Corner& a = corners[i];
                const Corner& b = corners[(i + 1) % loop.size()];
                below.push_back(edgeAt(stroke, near, a.near, b.near, made.nearRound));
                above.push_back(edgeAt(stroke, far, a.far, b.far, made.farRound));
                if (ground != nullptr) {
                    layOn(below.back(), stroke, *ground);
                }
                made.sides.push_back(sideOf(stroke, near, far, below.back(), above.back(), a, b));
            }
        }
        return made;
    }

    // The part of the cylinder inside the letter at one end; `up`: seen from outside the body.
    TopoDS_Face cap(const std::vector<std::vector<TopoDS_Edge>>& loops,
                    const occ::handle<Geom_Surface>& round, bool up) const {
        BRep_Builder builder;
        TopoDS_Face face;
        builder.MakeFace(face, round, Precision::Confusion());
        if (up != around_.outside()) { // the cylinder itself looks away from the axis
            face.Orientation(TopAbs_REVERSED);
        }
        for (const std::vector<TopoDS_Edge>& loop : loops) {
            builder.Add(face, up ? wireOf(loop) : wireOf(loop).Reversed());
        }
        return face;
    }

    TopoDS_Solid body(double low, double high) const {
        const Walls made = walls(low, high, nullptr);
        BRep_Builder builder;
        TopoDS_Shell shell;
        builder.MakeShell(shell);
        builder.Add(shell, cap(made.far, made.farRound, true));
        builder.Add(shell, cap(made.near, made.nearRound, false));
        for (const TopoDS_Face& side : made.sides) {
            builder.Add(shell, side);
        }
        shell.Closed(true);
        TopoDS_Solid solid;
        builder.MakeSolid(solid);
        builder.Add(solid, shell);
        return solid;
    }

    static TopoDS_Wire wireOf(const std::vector<TopoDS_Edge>& loop) {
        BRep_Builder builder;
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        for (const TopoDS_Edge& edge : loop) {
            builder.Add(wire, edge);
        }
        wire.Closed(true);
        return wire;
    }

private:
    std::vector<Stroke> strokesOf(const TopoDS_Wire& wire, const TopoDS_Face& drawn,
                                  const PlacedLetter& letter, bool outer) {
        const auto onFace = [&](const gp_Pnt2d& p) {
            const Point2d q = turned({p.X(), p.Y()}, letter.degrees);
            return Point2d{q.x + letter.at.x, q.y + letter.at.y};
        };
        std::vector<Drawn> curves;
        for (BRepTools_WireExplorer it(wire, drawn); it.More(); it.Next()) {
            Drawn& stroke = curves.emplace_back(drawnOf(it.Current()));
            if (it.Orientation() == TopAbs_REVERSED) {
                stroke.curve->Reverse();
            }
        }
        if (curves.empty()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a broken letter");
        }
        if (curves.size() == 1) { // a closed curve becomes two, so that every wall is simple
            const auto whole = curves.front();
            const double first = whole.curve->FirstParameter();
            const double last = whole.curve->LastParameter();
            const double half = 0.5 * (first + last);
            curves.clear();
            for (const auto& [a, b] : {std::pair{first, half}, std::pair{half, last}}) {
                curves.push_back(
                    {Geom2dConvert::CurveToBSplineCurve(new Geom2d_TrimmedCurve(whole.curve, a, b)),
                     false});
            }
        }
        // The letter on the left: the outside runs anticlockwise, a hole clockwise.
        double twice = 0.0;
        for (const Drawn& stroke : curves) {
            constexpr int kParts = 16;
            const double first = stroke.curve->FirstParameter();
            const double step = (stroke.curve->LastParameter() - first) / kParts;
            for (int i = 0; i < kParts; ++i) {
                const gp_Pnt2d a = stroke.curve->Value(first + i * step);
                const gp_Pnt2d b = stroke.curve->Value(first + (i + 1) * step);
                twice += a.X() * b.Y() - a.Y() * b.X();
            }
        }
        if ((twice > 0.0) != outer) {
            std::ranges::reverse(curves);
            for (const Drawn& stroke : curves) {
                stroke.curve->Reverse();
            }
        }

        for (Drawn& stroke : curves) {
            for (int i = 1; i <= stroke.curve->NbPoles(); ++i) {
                const Point2d p = onFace(stroke.curve->Pole(i));
                stroke.curve->SetPole(i, {p.x, p.y});
            }
        }
        return strokes(curves);
    }

    TopoDS_Face sideOf(const Stroke& stroke, double near, double far, const TopoDS_Edge& below,
                       const TopoDS_Edge& above, const Corner& a, const Corner& b) const {
        BRep_Builder builder;
        TopoDS_Face face;
        const gp_Vec outwards =
            around_.out(stroke.from.x) * (far > near ? 1.0 : -1.0); // near to far
        const double height = std::abs(far - near);
        if (stroke.kind != Stroke::Kind::free) {
            const gp_Vec way =
                stroke.kind == Stroke::Kind::upright
                    ? around_.v() * (stroke.to.y > stroke.from.y ? 1.0 : -1.0)
                    : around_.along(stroke.from.x) * (stroke.to.x > stroke.from.x ? 1.0 : -1.0);
            builder.MakeFace(
                face, new Geom_Plane(around_.at(stroke.from, near), gp_Dir(way.Crossed(outwards))),
                Precision::Confusion());
        } else {
            const occ::handle<Geom_Surface> surface = ruled(stroke, near, far);
            builder.MakeFace(face, surface, Precision::Confusion());
            const auto line = [&](const TopoDS_Edge& edge, gp_Pnt2d from, gp_Dir2d way,
                                  double first, double last, double tolerance) {
                builder.UpdateEdge(edge, new Geom2d_Line(from, way), surface, TopLoc_Location(),
                                   tolerance);
                builder.Range(edge, first, last);
            };
            const gp_Dir2d along(1.0, 0.0);
            const gp_Dir2d up(0.0, 1.0);
            line(below, {0.0, 0.0}, along, stroke.first, stroke.last, kEdgeTolerance);
            line(above, {0.0, height}, along, stroke.first, stroke.last, kEdgeTolerance);
            line(a.between, {stroke.first, 0.0}, up, 0.0, height, kEdgeTolerance);
            line(b.between, {stroke.last, 0.0}, up, 0.0, height, kEdgeTolerance);
        }
        TopoDS_Wire wire;
        builder.MakeWire(wire);
        builder.Add(wire, below);
        builder.Add(wire, b.between);
        builder.Add(wire, above.Reversed());
        builder.Add(wire, a.between.Reversed());
        wire.Closed(true);
        builder.Add(face, wire);
        return face;
    }

    static double middleOf(const AreaLoops& outline) {
        const Span span = spanOf(outline);
        return 0.5 * (span.low.x + span.high.x);
    }

    std::vector<std::vector<Stroke>> loops_;
};

// ---------------------------------------------------------------------------

} // namespace

double wallBehindRound(const TopoDS_Shape& shape, const Letters& letters, const Around& around,
                       double step, const std::function<bool()>& stop) {
    IntCurvesFace_ShapeIntersector body;
    body.Load(shape, 1e-7);
    double wall = around.outside() ? around.radius() : std::numeric_limits<double>::max();
    for (const PlacedLetter& letter : letters) {
        stopIfAsked(stop);
        for (const AreaLoops& outline : letter.outlines) {
            for (const std::vector<Point2d>& loop : outline) {
                std::optional<Point2d> last;
                for (const Point2d& p : loop) {
                    if (last && std::hypot(p.x - last->x, p.y - last->y) < step) {
                        continue;
                    }
                    last = p;
                    body.Perform(gp_Lin(around.at(p), gp_Dir(-around.out(p.x))), 1e-5, wall);
                    for (int i = 1; body.IsDone() && i <= body.NbPnt(); ++i) {
                        wall = std::min(wall, body.WParameter(i));
                    }
                }
            }
        }
    }
    return wall;
}

bool touchesOthers(const TopoDS_Shape& shape, const Ground& ground, const Around& around,
                   const TopoDS_Shape& body, const Span& span, double low, double high) {
    Bnd_Box own;
    BRepBndLib::Add(body, own);
    ShapeMap faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        if (i == ground.number) {
            continue;
        }
        const TopoDS_Face other = TopoDS::Face(faces(i));
        Bnd_Box box;
        BRepBndLib::Add(other, box);
        if (own.IsOut(box)) {
            continue;
        }
        const BRepAdaptor_Surface surface(other);
        if (surface.GetType() == GeomAbs_Plane) {
            const gp_Pln plane = surface.Plane();
            const gp_Vec normal(plane.Axis().Direction());
            if (std::abs(std::abs(normal.Dot(around.v())) - 1.0) < 1e-9) { // the end of the pin
                const double y = gp_Vec(around.axisPoint(), plane.Location()).Dot(around.v());
                if (y > span.high.y + 1e-4 || y < span.low.y - 1e-4) {
                    continue;
                }
            }
        } else if (surface.GetType() == GeomAbs_Cylinder) {
            const gp_Cylinder cylinder = surface.Cylinder();
            const gp_Vec apart(cylinder.Location(), around.axisPoint());
            const gp_Vec z(cylinder.Axis().Direction());
            if (std::abs(std::abs(z.Dot(around.v())) - 1.0) < 1e-9 &&
                (apart - z * apart.Dot(z)).Magnitude() < 1e-6) { // the other side of a pipe
                const double a = around.radiusAt(low);
                const double b = around.radiusAt(high);
                if (cylinder.Radius() < std::min(a, b) - 1e-4 ||
                    cylinder.Radius() > std::max(a, b) + 1e-4) {
                    continue;
                }
            }
        }
        const BRepExtrema_DistShapeShape distance(body, other);
        if (!distance.IsDone() || distance.Value() < 1e-4) {
            return true;
        }
    }
    return false;
}

namespace {

// --- putting the letters on
// -----------------------------------------------------------------------

struct Placed {
    std::string name;
    Piece piece;
    AreaLoops outline;
    bool touches = false; // something else than the face
};

// The seam of the face without the parts of it that lie under letters.
void addSeam(const Ground& ground, const Around& around, const SkinPatch& patch,
             NCollection_List<TopoDS_Shape>& edges) {
    BRep_Builder builder;
    const TopoDS_Shape forward = ground.face.Oriented(TopAbs_FORWARD);
    ShapeMap seams;
    for (TopExp_Explorer it(forward, TopAbs_EDGE); it.More(); it.Next()) {
        if (BRep_Tool::IsClosed(TopoDS::Edge(it.Current()), ground.face)) {
            seams.Add(it.Current().Oriented(TopAbs_FORWARD));
        }
    }
    for (int i = 1; i <= seams.Extent(); ++i) {
        const TopoDS_Edge seam = TopoDS::Edge(seams(i));
        const BRepAdaptor_Curve curve(seam);
        if (curve.GetType() != GeomAbs_Line) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a bent seam");
        }
        std::vector<std::pair<double, TopoDS_Vertex>> stops{
            {curve.FirstParameter(), TopExp::FirstVertex(seam)},
            {curve.LastParameter(), TopExp::LastVertex(seam)}};
        for (const TopoDS_Vertex& corner : patch.onSeam) {
            const double at = ElCLib::Parameter(curve.Line(), BRep_Tool::Pnt(corner));
            if (at > curve.FirstParameter() && at < curve.LastParameter()) {
                stops.emplace_back(at, corner);
            }
        }
        std::ranges::sort(stops, {}, [](const auto& stop) { return stop.first; });
        for (std::size_t k = 0; k + 1 < stops.size(); ++k) {
            const gp_Pnt middle = curve.Value(0.5 * (stops[k].first + stops[k + 1].first));
            const double y = gp_Vec(around.axisPoint(), middle).Dot(around.v());
            const bool covered = std::ranges::any_of(patch.outlines, [&](const AreaLoops& outline) {
                const Span span = spanOf(outline);
                const double turns = std::ceil((span.low.x - *ground.seam) / around.period());
                return insideArea(outline, {*ground.seam + turns * around.period(), y});
            });
            if (covered) {
                continue;
            }
            TopoDS_Edge part = seam;
            if (stops.size() > 2) {
                part = TopoDS::Edge(seam.EmptyCopied());
                builder.Add(part, stops[k].second.Oriented(TopAbs_FORWARD));
                builder.Add(part, stops[k + 1].second.Oriented(TopAbs_REVERSED));
                builder.Range(part, stops[k].first, stops[k + 1].first);
            }
            edges.Append(part.Oriented(TopAbs_FORWARD)); // the face has it on both its ends
            edges.Append(part.Oriented(TopAbs_REVERSED));
        }
    }
}

} // namespace

std::optional<NamedSolid> patchRound(const NamedSolid& solid, const Ground& ground,
                                     const Around& around, const SkinPatch& patch) {
    if (patch.faces.empty()) {
        return std::nullopt;
    }
    NCollection_List<TopoDS_Shape> seam;
    if (ground.seam) {
        addSeam(ground, around, patch, seam);
    }
    return patchFace(solid, ground.number, ground.face, patch, seam);
}

std::optional<NamedSolid> patchFace(const NamedSolid& solid, int number, const TopoDS_Face& face,
                                    const SkinPatch& patch,
                                    const NCollection_List<TopoDS_Shape>& seam) {
    // All edges of the new face, as the face itself has them when it looks forward. The kernel
    // sorts them into faces: the face with its openings, and what is left inside an O.
    const bool forward = face.Orientation() != TopAbs_REVERSED;
    NCollection_List<TopoDS_Shape> edges;
    for (TopExp_Explorer it(face.Oriented(TopAbs_FORWARD), TopAbs_EDGE); it.More(); it.Next()) {
        if (!BRep_Tool::IsClosed(TopoDS::Edge(it.Current()), face)) {
            edges.Append(it.Current());
        }
    }
    for (const TopoDS_Edge& edge : patch.rim) { // the ink is on its left, the face on its right
        edges.Append(edge.Oriented(
            (edge.Orientation() == TopAbs_FORWARD) == forward ? TopAbs_REVERSED : TopAbs_FORWARD));
    }
    for (const TopoDS_Shape& edge : seam) {
        edges.Append(edge);
    }
    SkinEdit edit;
    edit.added = patch.faces;
    BOPAlgo_BuilderFace sorter;
    sorter.SetFace(TopoDS::Face(face.Oriented(TopAbs_FORWARD)));
    sorter.SetShapes(edges);
    sorter.Perform();
    if (sorter.HasErrors() || sorter.Areas().IsEmpty()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the face fell apart");
    }
    std::vector<std::pair<double, TopoDS_Face>> parts;
    for (const TopoDS_Shape& part : sorter.Areas()) {
        GProp_GProps properties;
        BRepGProp::SurfaceProperties(part, properties);
        parts.emplace_back(-std::abs(properties.Mass()),
                           TopoDS::Face(part.Oriented(face.Orientation())));
    }
    std::ranges::stable_sort(parts, {}, [](const auto& part) { return part.first; });
    if (parts.size() == 1) {
        edit.replaced[number] = parts.front().second;
    } else {
        for (const auto& [size, part] : parts) { // the face itself, then what lies in letters
            edit.divided[number].push_back(part);
        }
    }
    return withSkinEdit(solid, edit, "emboss");
}

namespace {

// The pieces that touch nothing else.
SkinPatch patchOf(const std::vector<Placed>& pieces, const Ground& ground, double height,
                  const std::function<bool()>& stop) {
    SkinPatch patch;
    for (const Placed& placed : pieces) {
        if (placed.touches) {
            continue;
        }
        stopIfAsked(stop);
        const Walls walls = placed.piece.walls(0.0, height, &ground);
        patch.onSeam.insert(patch.onSeam.end(), walls.onSeam.begin(), walls.onSeam.end());
        for (const std::vector<TopoDS_Edge>& loop : walls.near) {
            patch.rim.insert(patch.rim.end(), loop.begin(), loop.end());
        }
        patch.outlines.push_back(placed.outline);
        patch.faces.emplace_back(placed.name + (height > 0.0 ? "Top" : "Floor"),
                                 placed.piece.cap(walls.far, walls.farRound, true));
        int count = 0;
        for (const TopoDS_Face& side : walls.sides) {
            patch.faces.emplace_back(placed.name + "Side" + std::to_string(++count), side);
        }
    }
    return patch;
}

NamedSolid toolOf(const Placed& placed, double low, double high) {
    const TopoDS_Solid body = placed.piece.body(low, high);
    std::vector<std::pair<std::string, TopoDS_Shape>> roles;
    for (TopExp_Explorer it(body, TopAbs_FACE); it.More(); it.Next()) {
        // As `Piece::body` puts them together: the upper end, the lower one, the walls.
        const std::size_t i = roles.size();
        roles.emplace_back(placed.name + (i == 0   ? "Top"
                                          : i == 1 ? "Bottom"
                                                   : "Side" + std::to_string(i - 1)),
                           it.Current());
    }
    return withRoles(body, "emboss", roles);
}

} // namespace

Room roomOnRound(const Solid& solid, std::uint32_t faceId, const EmbossSpec& spec) {
    const Around around(spec);
    Ground ground = groundOf(shapeOfBody(solid), faceId, around);
    Span all;
    for (const std::vector<Point2d>& rim : ground.rims) {
        for (const Point2d& p : rim) {
            all.add(p);
        }
    }
    const double period = around.period();
    return {[ground = std::move(ground), period](const Letters& letters, double clearance) {
                return fitsRound(letters, ground, period, clearance);
            },
            all.low, all.high};
}

NamedSolid embossRound(const NamedSolid& solid, std::uint32_t faceId, const EmbossSpec& spec,
                       const Ink& ink) {
    const Around around(spec);
    const TopoDS_Shape& shape = shapeOfBody(solid.solid);
    const Ground ground = groundOf(shape, faceId, around);
    const Letters letters = ink.placed(spec.lettering.size, spec.at, spec.degrees);
    const Fits fits = [&](const Letters& placed, double clearance) {
        return fitsRound(placed, ground, around.period(), clearance);
    };
    if (!fits(letters, kEmbossToEdge)) {
        refuseRoom(ink, fits, spec);
    }
    const bool raised = spec.height > 0.0;
    double wall = std::numeric_limits<double>::max();
    if (!raised) {
        wall = wallBehindRound(shape, letters, around, std::max(spec.lettering.size / 10.0, 0.2),
                               spec.stop);
        if (-spec.height > wall - 1e-3) {
            refuseDepth(wall);
        }
    } else if (!around.outside() && spec.height > kFullestInside * around.radius()) {
        GeometryError error(GeometryErrorCode::invalidInput, "emboss: higher than the hole is wide",
                            "height");
        error.withNumber("maxValue", kFullestInside * around.radius());
        throw error;
    }

    // Letters that lie on each other are made one shape first, in the plane.
    const std::vector<InkPiece> ink2d = inkPieces(letters, spec);
    double covered = 0.0;
    for (const InkPiece& piece : ink2d) {
        covered += areaOf(piece.outline);
    }
    std::vector<Placed> pieces;
    // A corner exactly on the seam cannot be put on one side: the text moves by a hundredth of a
    // millimetre then.
    constexpr int kTries = 8;
    for (int turn = 0; turn < kTries; ++turn) {
        pieces.clear();
        const double aside = 0.01 * turn; // mm
        for (const InkPiece& piece : ink2d) {
            stopIfAsked(spec.stop);
            PlacedLetter place;
            place.at = {aside, 0.0};
            AreaLoops outline = piece.outline;
            for (std::vector<Point2d>& loop : outline) {
                for (Point2d& p : loop) {
                    p.x += aside;
                }
            }
            Piece wound(piece.face, place, outline, around, ground.seam);
            pieces.push_back({piece.name, std::move(wound), std::move(outline)});
        }
        if (std::ranges::none_of(pieces, [](const Placed& p) { return p.piece.grazesSeam(); })) {
            break;
        }
        if (turn + 1 == kTries) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: always on the seam");
        }
    }

    double shared = 0.0; // what the body has already where letters are joined by the kernel
    std::vector<NamedSolid> tools;
    for (Placed& placed : pieces) {
        stopIfAsked(spec.stop);
        const double lift = std::min(kLift, 0.5 * std::abs(spec.height));
        const double low = raised ? lift : spec.height;
        const double high = raised ? spec.height : -lift;
        placed.touches = touchesOthers(shape, ground, around, placed.piece.body(low, high),
                                       spanOf(placed.outline), low, high);
        if (!placed.touches) {
            continue;
        }
        if (!raised) {
            refuseDepth(0.0); // a hollow the rays along the outlines did not meet
        }
        tools.push_back(toolOf(placed, -kEmbossOverlap, spec.height));
        BRepAlgoAPI_Common common(placed.piece.body(low, high), shape);
        if (!common.IsDone()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: the kernel failed");
        }
        GProp_GProps properties;
        BRepGProp::VolumeProperties(common.Shape(), properties);
        shared += std::abs(properties.Mass());
    }

    NamedSolid result = solid;
    ElementHistory history;
    const auto keep = [&history](NamedSolid made) { // the names of both ways, one after the other
        history.modified.insert(history.modified.end(), made.history.modified.begin(),
                                made.history.modified.end());
        history.deleted.insert(history.deleted.end(), made.history.deleted.begin(),
                               made.history.deleted.end());
        return made;
    };
    if (auto made =
            patchRound(solid, ground, around, patchOf(pieces, ground, spec.height, spec.stop))) {
        result = keep(*std::move(made));
    }
    if (!tools.empty()) {
        result = keep(booleanNamed(BooleanOp::merge, result, tools));
    }
    result.history = std::move(history);

    // The kernel is not trusted blindly: what has to come out is known.
    const double bend = (around.outside() ? 0.5 : -0.5) * spec.height / around.radius();
    const double expected = covered * spec.height * (1.0 + bend) - shared;
    const double change = measure(result.solid).volume - measure(solid.solid).volume;
    if (std::abs(change - expected) >
        0.01 * covered * std::abs(spec.height) + covered * kLift * (tools.empty() ? 0.0 : 1.0)) {
        throw GeometryError(GeometryErrorCode::invalidResult,
                            "emboss: a letter got lost, " + std::to_string(change) +
                                " mm3 instead of " + std::to_string(expected));
    }
    return result;
}

} // namespace fission::geo::occt
