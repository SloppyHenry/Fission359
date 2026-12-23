// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: a round face unrolled into a plane, and outlines of that plane
// wound onto cylinders (AP-4.4c). What letters (emboss_round.cpp) and motifs (relief.cpp) share.

#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "emboss_letters.h"
#include "occt_build.h"
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_Surface.hxx>
#include <NCollection_List.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

/// Of the radius: how far ink may stand into a hole.
inline constexpr double kFullestInside = 0.8;

inline constexpr double kPi = std::numbers::pi;
inline constexpr double kSameLine = 1e-7; // mm: a stroke this upright (or level) is upright (level)
inline constexpr double kCurve = 1e-6;    // mm: how near a wound curve stays to the cylinder
inline constexpr double kEdgeTolerance = 5e-6; // mm, for the edges on wound curves

const TopoDS_Shape& shapeOfBody(const Solid& solid);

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

Ground groundOf(const TopoDS_Shape& shape, std::uint32_t faceId, const Around& around);

struct Span {
    Point2d low{std::numeric_limits<double>::max(), std::numeric_limits<double>::max()};
    Point2d high{std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
    void add(Point2d p) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
};

Span spanOf(const AreaLoops& loops);

bool fitsRound(const Letters& letters, const Ground& ground, double period, double clearance);

/// The least way from the face under the letters, straight to or from the axis, to where the
/// material ends; through a full pin at most to its axis.
double wallBehindRound(const TopoDS_Shape& shape, const Letters& letters, const Around& around,
                       double step, const std::function<bool()>& stop);

/// Whether `body`, which lies above `span` between two heights, touches any face but the one it
/// stands on.
bool touchesOthers(const TopoDS_Shape& shape, const Ground& ground, const Around& around,
                   const TopoDS_Shape& body, const Span& span, double low, double high);

/// What is put on a face or cut into it, without what lies beneath.
struct SkinPatch {
    std::vector<TopoDS_Edge> rim; ///< On the face, the ink on their left.
    std::vector<std::pair<std::string, TopoDS_Face>> faces;
    std::vector<AreaLoops> outlines;     ///< What the rim encloses, unrolled.
    std::vector<TopoDS_Vertex> onSeam{}; ///< Corners of the rim on the seam of the face.
};
std::optional<NamedSolid> patchRound(const NamedSolid& solid, const Ground& ground,
                                     const Around& around, const SkinPatch& patch);
/// The same on any face. `seam`: more edges the face gets.
std::optional<NamedSolid> patchFace(const NamedSolid& solid, int number, const TopoDS_Face& face,
                                    const SkinPatch& patch,
                                    const NCollection_List<TopoDS_Shape>& seam);

// --- winding outlines onto cylinders
// --------------------------------------------------------------

/// One curve of an outline in the plane, forward.
struct Drawn {
    occ::handle<Geom2d_BSplineCurve> curve;
    bool straight = false;
};
Drawn drawnOf(const TopoDS_Edge& edge);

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
    occ::handle<Geom_Curve> plane;        // in the plane itself; only on a flat face
};

/// Winds strokes of one drawing round the axis. Keeps the `Around` it was made with, by reference.
class Winding {
public:
    /// The seam of the cylinders lies opposite of x = `middle`. `seam`: x of the seam of the face,
    /// where the strokes get a corner.
    Winding(const Around& around, double middle, const std::optional<double>& seam);

    /// Whether a corner lies on the seam or a curve touches it without crossing: too near to tell
    /// the sides apart.
    bool grazesSeam() const { return grazes_; }

    std::vector<Stroke> strokes(const std::vector<Drawn>& curves);
    occ::handle<Geom_Surface> cylinder(double height) const;
    TopoDS_Edge edgeAt(const Stroke& stroke, double height, const TopoDS_Vertex& a,
                       const TopoDS_Vertex& b, const occ::handle<Geom_Surface>& round) const;
    /// The curve of an edge in the parameters of the face it is cut into.
    void layOn(const TopoDS_Edge& edge, const Stroke& stroke, const Ground& ground) const;
    /// The wall of a free stroke between two heights: U as the stroke, V from 0 at `near`.
    occ::handle<Geom_Surface> ruled(const Stroke& stroke, double near, double far) const;
    static void close(TopoDS_Edge& edge, const TopoDS_Vertex& a, const TopoDS_Vertex& b,
                      double first, double last);

protected:
    const Around& around_;

private:
    gp_Pnt2d flatAt(Point2d p) const;
    std::vector<Stroke> cutAtSeam(std::vector<Stroke> whole);
    occ::handle<Geom_BSplineCurve> windOnto(const Stroke& stroke) const;
    gp_Pnt scaled(const gp_Pnt& p, double height) const;

    double middle_ = 0.0;
    double lift_ = 1.0;
    std::optional<double> seam_;
    bool grazes_ = false;
    gp_Ax3 system_;
};

} // namespace fission::geo::occt
