// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "round_walls.h"

#include <algorithm>
#include <utility>

#include "fission/geo/error.h"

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

namespace fission::geo::occt {

const TopoDS_Shape& shapeOfBody(const Solid& solid) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.data());
    if (data == nullptr) {
        refuseEmboss("not a body of this kernel");
    }
    return data->shape();
}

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

namespace {

// Whether the point lies on the face: a line from it along the axis leaves the face an odd number
// of times. The rims count wherever they come round again.
bool oddAbove(const Ground& ground, double period, Point2d p) {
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

// Straight above or below the seam all rims begin and end, and rounding decides whether both ends
// count or none. A hair beside it there is no doubt.
bool onFace(const Ground& ground, double period, Point2d p) {
    constexpr double kHair = 1e-6; // mm
    int votes = 0;
    for (const double aside : {-kHair, 0.0, kHair}) {
        votes += oddAbove(ground, period, {p.x + aside, p.y}) ? 1 : 0;
    }
    return votes >= 2;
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

} // namespace

Span spanOf(const AreaLoops& loops) {
    Span span;
    for (const Point2d& p : loops.front()) {
        span.add(p);
    }
    return span;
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

Drawn drawnOf(const TopoDS_Edge& edge) {
    double first = 0.0;
    double last = 0.0;
    const occ::handle<Geom_Curve> curve = BRep_Tool::Curve(edge, first, last);
    if (curve.IsNull()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "emboss: a broken letter");
    }
    const occ::handle<Geom2d_Curve> flat = GeomAPI::To2d(new Geom_TrimmedCurve(curve, first, last),
                                                         gp_Pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)));
    return {Geom2dConvert::CurveToBSplineCurve(flat),
            BRepAdaptor_Curve(edge).GetType() == GeomAbs_Line};
}

namespace {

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

} // namespace

Winding::Winding(const Around& around, double middle, const std::optional<double>& seam)
    : around_(around), middle_(middle) {
    if (seam) { // in the parameters of the cylinders: from 0 to one turn
        const double turns = (*seam - middle_) / around.period() + 0.5;
        seam_ = (turns - std::floor(turns)) * 2.0 * kPi;
    }
    const gp_Vec z = around.zero().Crossed(around.u());
    lift_ = z.Dot(around.v()) > 0.0 ? 1.0 : -1.0;
    system_ = gp_Ax3(around.axisPoint(), gp_Dir(z), gp_Dir(-around.radial(middle_)));
}

// The place of a point in the parameters of the cylinder of this piece.
gp_Pnt2d Winding::flatAt(Point2d p) const {
    return {(p.x - middle_) / around_.radius() + kPi, lift_ * p.y};
}
occ::handle<Geom_Surface> Winding::cylinder(double height) const {
    return new Geom_CylindricalSurface(system_, around_.radiusAt(height));
}

std::vector<Stroke> Winding::strokes(const std::vector<Drawn>& curves) {
    const auto inPlane = [](const gp_Pnt2d& p) { return Point2d{p.X(), p.Y()}; };
    std::vector<Stroke> strokes;
    for (const Drawn& stroke : curves) {
        Stroke& made = strokes.emplace_back();
        made.from = inPlane(stroke.curve->StartPoint());
        made.to = inPlane(stroke.curve->EndPoint());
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
                stroke.curve->SetPole(i, flatAt(inPlane(stroke.curve->Pole(i))));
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
std::vector<Stroke> Winding::cutAtSeam(std::vector<Stroke> whole) {
    constexpr double kNear = 4e-3; // mm; shorter pieces are not worth a wall
    std::vector<Stroke> strokes;
    for (Stroke& stroke : whole) {
        const auto apart = [&](double t) { return stroke.flat->Value(t).X() - *seam_; };
        const double near = kNear / around_.radius();
        grazes_ =
            grazes_ || std::abs(apart(stroke.first)) < near || std::abs(apart(stroke.last)) < near;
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
                const double length =
                    std::max(std::hypot(part.to.x - part.from.x, part.to.y - part.from.y), kNear);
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
occ::handle<Geom_BSplineCurve> Winding::windOnto(const Stroke& stroke) const {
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
gp_Pnt Winding::scaled(const gp_Pnt& p, double height) const {
    const gp_Vec from(around_.axisPoint(), p);
    const gp_Vec along = around_.v() * from.Dot(around_.v());
    return around_.axisPoint().Translated(
        along + (from - along) * (around_.radiusAt(height) / around_.radius()));
}

void Winding::close(TopoDS_Edge& edge, const TopoDS_Vertex& a, const TopoDS_Vertex& b, double first,
                    double last) {
    BRep_Builder builder;
    builder.Add(edge, a.Oriented(TopAbs_FORWARD));
    builder.Add(edge, b.Oriented(TopAbs_REVERSED));
    builder.Range(edge, first, last);
}

TopoDS_Edge Winding::edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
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
void Winding::layOn(const TopoDS_Edge& edge, const Stroke& stroke, const Ground& ground) const {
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

occ::handle<Geom_Surface> Winding::ruled(const Stroke& stroke, double near, double far) const {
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
    heights(2) = std::abs(far - near);
    NCollection_Array1<int> twice(1, 2);
    twice(1) = twice(2) = 2;
    return new Geom_BSplineSurface(poles, weights, knots, heights, times, twice, curve->Degree(),
                                   1);
}

} // namespace fission::geo::occt
