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

constexpr double kPi = std::numbers::pi;
constexpr double kSameLine = 1e-7;      // mm: a stroke this upright (or level) is upright (level)
constexpr double kCurve = 1e-6;         // mm: how near a wound curve stays to the cylinder
constexpr double kEdgeTolerance = 5e-6; // mm, for the edges on wound curves
constexpr double kLift = 0.01;          // mm: this near to the face nothing else is looked for
constexpr double kFullest = 0.8;        // of the radius: how far letters may stand into a hole

const TopoDS_Shape& shapeOf(const Solid& solid) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.data());
    if (data == nullptr) {
        refuseEmboss("not a body of this kernel");
    }
    return data->shape();
}

// The round face as a place: from the unrolled plane to the space around the cylinder.
class Around {
public:
    explicit Around(const EmbossSpec& spec)
        : radius_(std::abs(spec.round)), outside_(spec.round > 0.0),
          u_(spec.frame.u.x, spec.frame.u.y, spec.frame.u.z),
          v_(spec.frame.v.x, spec.frame.v.y, spec.frame.v.z) {
        const gp_Vec out = u_.Crossed(v_);
        if (!isFinite(spec.frame.origin) || !(std::abs(out.Magnitude() - 1.0) < 1e-6) ||
            !(radius_ > 1e-3)) {
            refuseEmboss("the plane needs two square unit vectors");
        }
        zero_ = outside_ ? out : -out;
        axis_ = gp_Pnt(spec.frame.origin.x, spec.frame.origin.y, spec.frame.origin.z)
                    .Translated(zero_ * -radius_);
    }

    double radius() const { return radius_; }
    bool outside() const { return outside_; }
    double period() const { return 2.0 * kPi * radius_; }
    const gp_Vec& u() const { return u_; }
    const gp_Vec& v() const { return v_; }
    const gp_Vec& zero() const { return zero_; }
    const gp_Pnt& axisPoint() const { return axis_; }

    // `height` above the face (mm), out of the body.
    double radiusAt(double height) const { return outside_ ? radius_ + height : radius_ - height; }
    gp_Vec radial(double x) const {
        return zero_ * std::cos(x / radius_) + u_ * std::sin(x / radius_);
    }
    // Along the face, square to the axis, the way x grows.
    gp_Vec along(double x) const {
        return u_ * std::cos(x / radius_) - zero_ * std::sin(x / radius_);
    }
    gp_Vec out(double x) const { return outside_ ? radial(x) : -radial(x); }
    gp_Pnt at(Point2d p, double height = 0.0) const {
        return axis_.Translated(radial(p.x) * radiusAt(height) + v_ * p.y);
    }

private:
    double radius_;
    bool outside_;
    gp_Vec u_;
    gp_Vec v_;
    gp_Vec zero_; // from the axis to where x is 0
    gp_Pnt axis_; // where y is 0
};

// --- the face that takes the letters
// --------------------------------------------------------------

struct Ground {
    int number = 0;
    TopoDS_Face face;
    occ::handle<Geom_Surface> surface;
    TopLoc_Location place;
    // From the unrolled plane to the parameters of the surface: U = turn * x / radius + from,
    // V = lift * y + base.
    double turn = 1.0;
    double from = 0.0;
    double lift = 1.0;
    double base = 0.0;
    double first = 0.0; // the face lies between these U
    double last = 0.0;
    std::vector<std::vector<Point2d>> rims; // its edges, unrolled; without the seam
    std::optional<double> seam;             // x of the line where the surface begins and ends
};

Ground groundOf(const TopoDS_Shape& shape, std::uint32_t faceId, const Around& around) {
    ShapeMap faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    if (faceId < 1 || static_cast<int>(faceId) > faces.Extent()) {
        refuseEmboss("the face is not there", "round");
    }
    Ground ground;
    ground.number = static_cast<int>(faceId);
    ground.face = TopoDS::Face(faces(ground.number));
    const BRepAdaptor_Surface adaptor(ground.face);
    if (adaptor.GetType() != GeomAbs_Cylinder) {
        refuseEmboss("the face is not a cylinder", "round");
    }
    const gp_Cylinder cylinder = adaptor.Cylinder();
    const gp_Ax3& system = cylinder.Position();
    const gp_Vec x(system.XDirection());
    const gp_Vec y(system.YDirection());
    const gp_Vec z(system.Direction());
    const gp_Vec apart(system.Location(), around.axisPoint());
    if (std::abs(cylinder.Radius() - around.radius()) > 1e-6 ||
        std::abs(std::abs(z.Dot(around.v())) - 1.0) > 1e-9 ||
        (apart - z * apart.Dot(z)).Magnitude() > 1e-6) {
        refuseEmboss("the plane does not touch the round face");
    }
    ground.surface = BRep_Tool::Surface(ground.face, ground.place);
    ground.turn = x.Crossed(y).Dot(around.zero().Crossed(around.u())) > 0.0 ? 1.0 : -1.0;
    ground.from = std::atan2(around.zero().Dot(y), around.zero().Dot(x));
    ground.lift = z.Dot(around.v()) > 0.0 ? 1.0 : -1.0;
    ground.base = apart.Dot(z);
    double low = 0.0;
    double high = 0.0;
    BRepTools::UVBounds(ground.face, ground.first, ground.last, low, high);

    for (TopExp_Explorer it(ground.face, TopAbs_EDGE); it.More(); it.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(it.Current());
        if (BRep_Tool::IsClosed(edge, ground.face)) {
            ground.seam = (ground.first - ground.from) * ground.turn * around.radius();
            continue; // it is no edge of the face
        }
        double start = 0.0;
        double end = 0.0;
        const occ::handle<Geom2d_Curve> flat =
            BRep_Tool::CurveOnSurface(edge, ground.face, start, end);
        const BRepAdaptor_Curve curve(edge);
        const GCPnts_QuasiUniformDeflection sampler(curve, 0.005);
        if (flat.IsNull() || !sampler.IsDone() || sampler.NbPoints() < 2) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a broken edge");
        }
        std::vector<Point2d> rim;
        for (int i = 1; i <= sampler.NbPoints(); ++i) {
            const gp_Pnt2d uv = flat->Value(sampler.Parameter(i));
            const Point2d p{(uv.X() - ground.from) * ground.turn * around.radius(),
                            (uv.Y() - ground.base) * ground.lift};
            // A straight rim, as most are, needs only its ends.
            if (rim.size() >= 2) {
                const Point2d a = rim[rim.size() - 2];
                const Point2d b = rim.back();
                const double cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
                if (std::abs(cross) < 1e-7 * std::hypot(p.x - a.x, p.y - a.y)) {
                    rim.back() = p;
                    continue;
                }
            }
            rim.push_back(p);
        }
        ground.rims.push_back(std::move(rim));
    }
    return ground;
}

// Whether the point lies on the face: a line from it along the axis leaves the face an odd number
// of times. The rims count wherever they come round again.
bool onFace(const Ground& ground, double period, Point2d p) {
    int above = 0;
    for (const std::vector<Point2d>& rim : ground.rims) {
        for (std::size_t i = 0; i + 1 < rim.size(); ++i) {
            const Point2d a = rim[i].x < rim[i + 1].x ? rim[i] : rim[i + 1];
            const Point2d b = rim[i].x < rim[i + 1].x ? rim[i + 1] : rim[i];
            // a.x <= x < b.x for x = p.x + k * period
            for (double x = p.x + std::ceil((a.x - p.x) / period) * period; x < b.x; x += period) {
                const double y = a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x);
                above += y > p.y ? 1 : 0;
            }
        }
    }
    return above % 2 == 1;
}

struct Span {
    Point2d low{std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    Point2d high{std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
    void add(Point2d p) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
};

Span spanOf(const AreaLoops& loops) {
    Span span;
    for (const Point2d& p : loops.front()) {
        span.add(p);
    }
    return span;
}

// The rims near `span`, moved round to it, as shapes of two or more points that run there and
// back (what the checks of plane shapes take).
std::vector<std::vector<Point2d>> rimsNear(const Ground& ground, double period, const Span& span,
                                           double clearance) {
    std::vector<std::vector<Point2d>> near;
    for (const std::vector<Point2d>& rim : ground.rims) {
        Span own;
        for (const Point2d& p : rim) {
            own.add(p);
        }
        if (own.low.y > span.high.y + clearance || own.high.y < span.low.y - clearance) {
            continue;
        }
        const double first = std::ceil((span.low.x - clearance - own.high.x) / period);
        const double last = std::floor((span.high.x + clearance - own.low.x) / period);
        for (double k = first; k <= last; k += 1.0) {
            std::vector<Point2d>& moved = near.emplace_back(rim);
            for (Point2d& p : moved) {
                p.x += k * period;
            }
            for (std::size_t i = rim.size() - 1; i-- > 1;) {
                moved.push_back(moved[i]);
            }
        }
    }
    return near;
}

bool fitsRound(const Letters& letters, const Ground& ground, double period, double clearance) {
    Span all;
    for (const PlacedLetter& letter : letters) {
        for (const AreaLoops& outline : letter.outlines) {
            const Span span = spanOf(outline);
            all.add(span.low);
            all.add(span.high);
        }
    }
    if (all.high.x - all.low.x > period - clearance) {
        return false; // the end would meet the beginning
    }
    for (const PlacedLetter& letter : letters) {
        for (const AreaLoops& outline : letter.outlines) {
            if (!onFace(ground, period, outline.front().front())) {
                return false;
            }
            for (const std::vector<Point2d>& rim :
                 rimsNear(ground, period, spanOf(outline), clearance)) {
                if (areasTouch(outline, {rim}, clearance)) {
                    return false;
                }
            }
        }
    }
    return true;
}

// --- winding a piece of a letter onto cylinders
// ---------------------------------------------------

// The curve with x -> scaleX * x + moveX, y -> scaleY * y + moveY, keeping its parameters. For
// lines only with scales of 1 or -1.
occ::handle<Geom2d_Curve> moved(const occ::handle<Geom2d_Curve>& curve, double scaleX, double moveX,
                                double scaleY, double moveY) {
    const auto point = [&](const gp_Pnt2d& p) {
        return gp_Pnt2d(scaleX * p.X() + moveX, scaleY * p.Y() + moveY);
    };
    if (const auto line = occ::down_cast<Geom2d_Line>(curve); !line.IsNull()) {
        const gp_Dir2d way = line->Direction();
        return new Geom2d_Line(point(line->Location()),
                               gp_Dir2d(scaleX * way.X(), scaleY * way.Y()));
    }
    const occ::handle<Geom2d_BSplineCurve> spline =
        occ::down_cast<Geom2d_BSplineCurve>(curve->Copy());
    for (int i = 1; i <= spline->NbPoles(); ++i) {
        spline->SetPole(i, point(spline->Pole(i)));
    }
    return occ::handle<Geom2d_Curve>(spline);
}

// One stroke of an outline, from `from` to `to` in the unrolled plane.
struct Stroke {
    enum class Kind { upright, level, free };
    Kind kind = Kind::free;
    Point2d from;
    Point2d to;
    bool fromSeam = false; // it begins on the seam of the face
    double first = 0.0;    // the parameters of its curves
    double last = 0.0;
    occ::handle<Geom2d_Curve> flat;       // in the parameters of the cylinder of the piece
    occ::handle<Geom_BSplineCurve> wound; // on the face itself; only a free one
};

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

class Piece {
public:
    Piece(const TopoDS_Face& drawn, const PlacedLetter& letter, const AreaLoops& outline,
          const Around& around, const std::optional<double>& seam)
        : around_(around) {
        const Span span = spanOf(outline);
        middle_ = 0.5 * (span.low.x + span.high.x);
        if (seam) { // in the parameters of the piece: from 0 to one turn
            const double turns = (*seam - middle_) / around.period() + 0.5;
            seam_ = (turns - std::floor(turns)) * 2.0 * kPi;
        }
        const gp_Vec z = around.zero().Crossed(around.u());
        lift_ = z.Dot(around.v()) > 0.0 ? 1.0 : -1.0;
        // The seam of the cylinder lies opposite the letter.
        system_ = gp_Ax3(around.axisPoint(), gp_Dir(z), gp_Dir(-around.radial(middle_)));
        const TopoDS_Wire outer = BRepTools::OuterWire(drawn);
        loops_.push_back(strokesOf(outer, drawn, letter, true));
        for (TopExp_Explorer it(drawn, TopAbs_WIRE); it.More(); it.Next()) {
            if (!it.Current().IsSame(outer)) {
                loops_.push_back(strokesOf(TopoDS::Wire(it.Current()), drawn, letter, false));
            }
        }
    }

    // Whether a corner lies on the seam or a curve touches it without crossing: too near to tell
    // the sides apart.
    bool grazesSeam() const { return grazes_; }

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
    // The place of a point in the parameters of the cylinder of this piece.
    gp_Pnt2d flatAt(Point2d p) const {
        return {(p.x - middle_) / around_.radius() + kPi, lift_ * p.y};
    }
    occ::handle<Geom_Surface> cylinder(double height) const {
        return new Geom_CylindricalSurface(system_, around_.radiusAt(height));
    }

    std::vector<Stroke> strokesOf(const TopoDS_Wire& wire, const TopoDS_Face& drawn,
                                  const PlacedLetter& letter, bool outer) {
        struct Drawn {
            occ::handle<Geom2d_BSplineCurve> curve;
            bool straight = false;
        };
        const auto onFace = [&](const gp_Pnt2d& p) {
            const Point2d q = turned({p.X(), p.Y()}, letter.degrees);
            return Point2d{q.x + letter.at.x, q.y + letter.at.y};
        };
        std::vector<Drawn> curves;
        for (BRepTools_WireExplorer it(wire, drawn); it.More(); it.Next()) {
            double first = 0.0;
            double last = 0.0;
            const occ::handle<Geom_Curve> curve = BRep_Tool::Curve(it.Current(), first, last);
            if (curve.IsNull()) {
                throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a broken letter");
            }
            Drawn& stroke = curves.emplace_back();
            stroke.straight = BRepAdaptor_Curve(it.Current()).GetType() == GeomAbs_Line;
            const occ::handle<Geom2d_Curve> flat =
                GeomAPI::To2d(new Geom_TrimmedCurve(curve, first, last),
                              gp_Pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)));
            stroke.curve = Geom2dConvert::CurveToBSplineCurve(flat);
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

        std::vector<Stroke> strokes;
        for (const Drawn& stroke : curves) {
            Stroke& made = strokes.emplace_back();
            made.from = onFace(stroke.curve->StartPoint());
            made.to = onFace(stroke.curve->EndPoint());
            const double dx = made.to.x - made.from.x;
            const double dy = made.to.y - made.from.y;
            const gp_Pnt2d start = flatAt(made.from);
            if (stroke.straight && std::abs(dx) < kSameLine) {
                made.kind = Stroke::Kind::upright;
                made.flat = new Geom2d_Line(start, gp_Dir2d(0.0, dy > 0.0 ? lift_ : -lift_));
                made.last = std::abs(dy);
            } else if (stroke.straight && std::abs(dy) < kSameLine) {
                made.kind = Stroke::Kind::level;
                made.flat = new Geom2d_Line(start, gp_Dir2d(dx > 0.0 ? 1.0 : -1.0, 0.0));
                made.last = std::abs(dx) / around_.radius();
            } else {
                for (int i = 1; i <= stroke.curve->NbPoles(); ++i) {
                    stroke.curve->SetPole(i, flatAt(onFace(stroke.curve->Pole(i))));
                }
                made.flat = stroke.curve;
                made.first = stroke.curve->FirstParameter();
                made.last = stroke.curve->LastParameter();
            }
        }
        if (seam_) {
            strokes = cutAtSeam(std::move(strokes));
        }
        for (Stroke& stroke : strokes) {
            if (stroke.kind == Stroke::Kind::free) {
                stroke.wound = windOnto(stroke);
            }
        }
        return strokes;
    }

    // The strokes, with a corner wherever one crosses the seam, so that each lies on one side.
    std::vector<Stroke> cutAtSeam(std::vector<Stroke> whole) {
        constexpr double kNear = 4e-3; // mm; shorter pieces are not worth a wall
        std::vector<Stroke> strokes;
        for (Stroke& stroke : whole) {
            const auto apart = [&](double t) { return stroke.flat->Value(t).X() - *seam_; };
            const double near = kNear / around_.radius();
            grazes_ = grazes_ || std::abs(apart(stroke.first)) < near ||
                      std::abs(apart(stroke.last)) < near;
            std::vector<double> cuts;
            if (stroke.kind != Stroke::Kind::upright) {
                constexpr int kParts = 400;
                const double step = (stroke.last - stroke.first) / kParts;
                for (int i = 0; i < kParts; ++i) {
                    double a = stroke.first + i * step;
                    double b = i + 1 == kParts ? stroke.last : a + step;
                    if ((apart(a) < 0.0) == (apart(b) < 0.0)) {
                        // It comes near and turns back without crossing.
                        const double before = i > 0 ? apart(a - step) : apart(a);
                        grazes_ = grazes_ || (i > 0 && std::abs(apart(a)) < near &&
                                              std::abs(before) >= std::abs(apart(a)) &&
                                              std::abs(apart(b)) >= std::abs(apart(a)) &&
                                              (before < 0.0) == (apart(a) < 0.0));
                        continue;
                    }
                    const bool below = apart(a) < 0.0;
                    for (int k = 0; k < 60; ++k) {
                        const double middle = 0.5 * (a + b);
                        ((apart(middle) < 0.0) == below ? a : b) = middle;
                    }
                    cuts.push_back(0.5 * (a + b));
                    if (cuts.size() > 1) { // through and at once back
                        const gp_Pnt2d p = stroke.flat->Value(cuts[cuts.size() - 2]);
                        const gp_Pnt2d q = stroke.flat->Value(cuts.back());
                        grazes_ = grazes_ || std::abs(p.Y() - q.Y()) < kNear;
                    }
                }
            }
            if (grazes_) {
                return {}; // tried again a little aside
            }
            cuts.push_back(stroke.last);
            const Point2d end = stroke.to;
            double from = stroke.first;
            for (const double to : cuts) {
                Stroke& part = strokes.emplace_back(stroke);
                part.first = from;
                part.last = to;
                if (from > stroke.first) {
                    part.from = strokes[strokes.size() - 2].to;
                    part.fromSeam = true;
                }
                const gp_Pnt2d uv = stroke.flat->Value(to);
                part.to = to < stroke.last
                              ? Point2d{(uv.X() - kPi) * around_.radius() + middle_, lift_ * uv.Y()}
                              : end;
                from = to;
                if (stroke.kind == Stroke::Kind::free && cuts.size() > 1) {
                    // A curve of its own whose parameter runs like a length: the kernel does not
                    // wind a tiny stretch of a long one.
                    const occ::handle<Geom2d_BSplineCurve> own = Geom2dConvert::CurveToBSplineCurve(
                        new Geom2d_TrimmedCurve(stroke.flat, part.first, part.last));
                    NCollection_Array1<double> knots = own->Knots();
                    const double length = std::max(
                        std::hypot(part.to.x - part.from.x, part.to.y - part.from.y), kNear);
                    BSplCLib::Reparametrize(0.0, length, knots);
                    own->SetKnots(knots);
                    part.flat = own;
                    part.first = 0.0;
                    part.last = length;
                }
            }
        }
        return strokes;
    }

    // The curve in space, on the round face.
    occ::handle<Geom_BSplineCurve> windOnto(const Stroke& stroke) const {
        const TopoDS_Edge edge =
            BRepBuilderAPI_MakeEdge(stroke.flat, cylinder(0.0), stroke.first, stroke.last).Edge();
        double first = 0.0;
        double last = 0.0;
        if (!BRepLib::BuildCurve3d(edge, kCurve, GeomAbs_C1, 14, 200)) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a curve did not wind");
        }
        const occ::handle<Geom_Curve> curve = BRep_Tool::Curve(edge, first, last);
        if (curve.IsNull()) {
            throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a curve did not wind");
        }
        const occ::handle<Geom_BSplineCurve> spline =
            GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(curve, first, last));
        // Checked, not trusted: every point where the letter has it.
        constexpr int kParts = 32;
        const occ::handle<Geom_Surface> round = cylinder(0.0);
        for (int i = 0; i <= kParts; ++i) {
            const double t = stroke.first + (stroke.last - stroke.first) * i / kParts;
            const gp_Pnt2d uv = stroke.flat->Value(t);
            if (spline->Value(t).Distance(round->Value(uv.X(), uv.Y())) > kEdgeTolerance) {
                throw GeometryError(GeometryErrorCode::kernelFailure,
                                    "emboss: a curve left the cylinder");
            }
        }
        return spline;
    }

    // The same curve nearer to the axis or farther from it.
    gp_Pnt scaled(const gp_Pnt& p, double height) const {
        const gp_Vec from(around_.axisPoint(), p);
        const gp_Vec along = around_.v() * from.Dot(around_.v());
        return around_.axisPoint().Translated(
            along + (from - along) * (around_.radiusAt(height) / around_.radius()));
    }

    static void close(TopoDS_Edge& edge, const TopoDS_Vertex& a, const TopoDS_Vertex& b,
                      double first, double last) {
        BRep_Builder builder;
        builder.Add(edge, a.Oriented(TopAbs_FORWARD));
        builder.Add(edge, b.Oriented(TopAbs_REVERSED));
        builder.Range(edge, first, last);
    }

    TopoDS_Edge edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
                       const TopoDS_Vertex& b, const occ::handle<Geom_Surface>& round) const {
        BRep_Builder builder;
        TopoDS_Edge edge;
        const gp_Vec z = around_.zero().Crossed(around_.u());
        switch (stroke.kind) {
        case Stroke::Kind::upright: {
            const gp_Vec way = stroke.to.y > stroke.from.y ? around_.v() : -around_.v();
            builder.MakeEdge(edge, new Geom_Line(around_.at(stroke.from, height), gp_Dir(way)),
                             Precision::Confusion());
            break;
        }
        case Stroke::Kind::level: {
            const gp_Pnt middle = around_.axisPoint().Translated(around_.v() * stroke.from.y);
            const gp_Vec turn = stroke.to.x > stroke.from.x ? z : -z;
            // Parameter `first` is where the stroke begins: after a cut it is not 0.
            const double start = stroke.from.x - (stroke.to.x > stroke.from.x ? 1.0 : -1.0) *
                                                     stroke.first * around_.radius();
            const gp_Ax2 system(middle, gp_Dir(turn), gp_Dir(around_.radial(start)));
            builder.MakeEdge(edge, new Geom_Circle(system, around_.radiusAt(height)),
                             Precision::Confusion());
            break;
        }
        case Stroke::Kind::free: {
            const auto curve = occ::down_cast<Geom_BSplineCurve>(stroke.wound->Copy());
            for (int i = 1; i <= curve->NbPoles(); ++i) {
                curve->SetPole(i, scaled(curve->Pole(i), height));
            }
            builder.MakeEdge(edge, curve, kEdgeTolerance);
            break;
        }
        }
        builder.UpdateEdge(edge, stroke.flat, round, TopLoc_Location(), kEdgeTolerance);
        close(edge, a, b, stroke.first, stroke.last);
        return edge;
    }

    // The curve of an edge in the parameters of the face it is cut into.
    void layOn(const TopoDS_Edge& edge, const Stroke& stroke, const Ground& ground) const {
        // U = angle about the axis - middle + pi, V = lift * y
        double from = ground.turn * (middle_ / around_.radius() - kPi) + ground.from;
        const double at =
            ground.turn * stroke.flat->Value(0.5 * (stroke.first + stroke.last)).X() + from;
        const double centre = 0.5 * (ground.first + ground.last);
        from += 2.0 * kPi * std::round((centre - at) / (2.0 * kPi)); // into the range of the face
        const occ::handle<Geom2d_Curve> curve =
            moved(stroke.flat, ground.turn, from, ground.lift * lift_, ground.base);
        BRep_Builder().UpdateEdge(edge, curve, ground.surface, ground.place, kEdgeTolerance);
        BRep_Builder().Range(edge, stroke.first, stroke.last);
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
            const occ::handle<Geom_BSplineCurve>& curve = stroke.wound;
            const int count = curve->NbPoles();
            NCollection_Array2<gp_Pnt> poles(1, count, 1, 2);
            NCollection_Array2<double> weights(1, count, 1, 2);
            for (int i = 1; i <= count; ++i) {
                poles(i, 1) = scaled(curve->Pole(i), near);
                poles(i, 2) = scaled(curve->Pole(i), far);
                weights(i, 1) = weights(i, 2) = curve->Weight(i);
            }
            NCollection_Array1<double> knots(1, curve->NbKnots());
            NCollection_Array1<int> times(1, curve->NbKnots());
            for (int i = 1; i <= curve->NbKnots(); ++i) {
                knots(i) = curve->Knot(i);
                times(i) = curve->Multiplicity(i);
            }
            NCollection_Array1<double> heights(1, 2);
            heights(1) = 0.0;
            heights(2) = height;
            NCollection_Array1<int> twice(1, 2);
            twice(1) = twice(2) = 2;
            const occ::handle<Geom_Surface> surface = new Geom_BSplineSurface(
                poles, weights, knots, heights, times, twice, curve->Degree(), 1);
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

    const Around& around_;
    double middle_ = 0.0;
    double lift_ = 1.0;
    std::optional<double> seam_;
    bool grazes_ = false;
    gp_Ax3 system_;
    std::vector<std::vector<Stroke>> loops_;
};

// --- what else is there
// ---------------------------------------------------------------------------

// The least way from the face under the letters, straight to or from the axis, to where the
// material ends; through a full pin at most to its axis.
double wallBehind(const TopoDS_Shape& shape, const Letters& letters, const Around& around,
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

// Whether a piece between two heights touches any face but the one it stands on.
bool touchesOthers(const TopoDS_Shape& shape, const Ground& ground, const Around& around,
                   const Piece& piece, const Span& span, double low, double high) {
    const TopoDS_Solid body = piece.body(low, high);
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

// --- putting the letters on
// -----------------------------------------------------------------------

struct Placed {
    std::string name;
    Piece piece;
    AreaLoops outline;
    bool touches = false; // something else than the face
};

// The seam of the face without the parts of it that lie under letters.
void addSeam(const Ground& ground, const Around& around, const std::vector<Placed>& pieces,
             const std::vector<TopoDS_Vertex>& corners, NCollection_List<TopoDS_Shape>& edges) {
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
        for (const TopoDS_Vertex& corner : corners) {
            const double at = ElCLib::Parameter(curve.Line(), BRep_Tool::Pnt(corner));
            if (at > curve.FirstParameter() && at < curve.LastParameter()) {
                stops.emplace_back(at, corner);
            }
        }
        std::ranges::sort(stops, {}, [](const auto& stop) { return stop.first; });
        for (std::size_t k = 0; k + 1 < stops.size(); ++k) {
            const gp_Pnt middle = curve.Value(0.5 * (stops[k].first + stops[k + 1].first));
            const double y = gp_Vec(around.axisPoint(), middle).Dot(around.v());
            const bool covered = std::ranges::any_of(pieces, [&](const Placed& placed) {
                const Span span = spanOf(placed.outline);
                const double turns = std::ceil((span.low.x - *ground.seam) / around.period());
                return !placed.touches &&
                       insideArea(placed.outline, {*ground.seam + turns * around.period(), y});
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

// The skin with the pieces that touch nothing else.
std::optional<NamedSolid> onSkin(const NamedSolid& solid, const Ground& ground,
                                 const Around& around, const std::vector<Placed>& pieces,
                                 double height, const std::function<bool()>& stop) {
    // All edges of the new round face, as the face itself has them when it looks forward. The
    // kernel sorts them into faces: the face with its openings, and what is left inside an O.
    const bool forward = ground.face.Orientation() != TopAbs_REVERSED;
    NCollection_List<TopoDS_Shape> edges;
    for (TopExp_Explorer it(ground.face.Oriented(TopAbs_FORWARD), TopAbs_EDGE); it.More();
         it.Next()) {
        if (!BRep_Tool::IsClosed(TopoDS::Edge(it.Current()), ground.face)) {
            edges.Append(it.Current());
        }
    }
    SkinEdit edit;
    std::vector<TopoDS_Vertex> corners;
    for (const Placed& placed : pieces) {
        if (placed.touches) {
            continue;
        }
        stopIfAsked(stop);
        const Walls walls = placed.piece.walls(0.0, height, &ground);
        corners.insert(corners.end(), walls.onSeam.begin(), walls.onSeam.end());
        for (const std::vector<TopoDS_Edge>& loop : walls.near) {
            for (const TopoDS_Edge& edge :
                 loop) { // the letter is on its left, the face on its right
                edges.Append(edge.Oriented(forward ? TopAbs_REVERSED : TopAbs_FORWARD));
            }
        }
        edit.added.emplace_back(placed.name + (height > 0.0 ? "Top" : "Floor"),
                                placed.piece.cap(walls.far, walls.farRound, true));
        int count = 0;
        for (const TopoDS_Face& side : walls.sides) {
            edit.added.emplace_back(placed.name + "Side" + std::to_string(++count), side);
        }
    }
    if (edit.added.empty()) {
        return std::nullopt;
    }
    if (ground.seam) {
        addSeam(ground, around, pieces, corners, edges);
    }
    BOPAlgo_BuilderFace sorter;
    sorter.SetFace(TopoDS::Face(ground.face.Oriented(TopAbs_FORWARD)));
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
                           TopoDS::Face(part.Oriented(ground.face.Orientation())));
    }
    std::ranges::stable_sort(parts, {}, [](const auto& part) { return part.first; });
    if (parts.size() == 1) {
        edit.replaced[ground.number] = parts.front().second;
    } else {
        for (const auto& [size, part] : parts) { // the face itself, then what lies in letters
            edit.divided[ground.number].push_back(part);
        }
    }
    return withSkinEdit(solid, edit, "emboss");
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
    Ground ground = groundOf(shapeOf(solid), faceId, around);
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
    const TopoDS_Shape& shape = shapeOf(solid.solid);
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
        wall = wallBehind(shape, letters, around, std::max(spec.lettering.size / 10.0, 0.2),
                          spec.stop);
        if (-spec.height > wall - 1e-3) {
            refuseDepth(wall);
        }
    } else if (!around.outside() && spec.height > kFullest * around.radius()) {
        GeometryError error(GeometryErrorCode::invalidInput, "emboss: higher than the hole is wide",
                            "height");
        error.withNumber("maxValue", kFullest * around.radius());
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
        placed.touches =
            touchesOthers(shape, ground, around, placed.piece, spanOf(placed.outline), low, high);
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
    if (auto made = onSkin(solid, ground, around, pieces, spec.height, spec.stop)) {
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
