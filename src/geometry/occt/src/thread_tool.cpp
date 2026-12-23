// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Real metric threads (AP-2.7e): the facts of a round face and the cutting tool of a thread.
//
// The tool is the groove of an ISO 68-1 basic profile (60 degrees) swept along a helix, plus the
// part that takes the printing clearance: for a bolt a tube that turns the crests down to
// d/2 - clearance, for a nut a core that opens the hole to D1/2 + clearance. The groove is shifted
// by the clearance as well, so the flanks keep their 60 degrees and move apart. The tool is cut off
// flat at both ends of the threaded length, so it never reaches into the rest of the body.

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <string>

#include "fission/geo/error.h"
#include "fission/geo/occt/solids.h"

#include "occt_build.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Line.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Dir2d.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kPi = std::numbers::pi;
const double kTan30 = std::tan(kPi / 6.0);

const TopoDS_Shape& shapeOf(const Solid& solid) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.data());
    if (data == nullptr) {
        throw GeometryError(GeometryErrorCode::invalidInput,
                            "thread: a body is empty or was not created by this kernel");
    }
    return data->shape();
}

[[noreturn]] void refuse(const char* why) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("thread: ") + why);
}

// The helix of radius `radius` around +Z from z = `from`, `turns` turns of `pitch`.
TopoDS_Wire helix(double radius, double pitch, double from, double turns) {
    const occ::handle<Geom_CylindricalSurface> surface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), radius);
    const occ::handle<Geom2d_Line> line =
        new Geom2d_Line(gp_Pnt2d(0.0, from), gp_Dir2d(2.0 * kPi, pitch));
    const double length = turns * std::hypot(2.0 * kPi, pitch);
    TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(line, surface, 0.0, length);
    BRepLib::BuildCurves3d(edge);
    return BRepBuilderAPI_MakeWire(edge);
}

// A groove profile in the half plane y = 0, x > 0, centred on z = `at`: `wideRadius` is the
// radius where it is `wideWidth` wide, `narrowRadius` where it is `narrowWidth` wide.
TopoDS_Wire groove(double at, double narrowRadius, double narrowWidth, double wideRadius,
                   double wideWidth) {
    BRepBuilderAPI_MakePolygon polygon;
    polygon.Add(gp_Pnt(narrowRadius, 0, at - 0.5 * narrowWidth));
    polygon.Add(gp_Pnt(wideRadius, 0, at - 0.5 * wideWidth));
    polygon.Add(gp_Pnt(wideRadius, 0, at + 0.5 * wideWidth));
    polygon.Add(gp_Pnt(narrowRadius, 0, at + 0.5 * narrowWidth));
    polygon.Close();
    return polygon.Wire();
}

TopoDS_Shape sweep(const TopoDS_Wire& spine, const TopoDS_Wire& profile) {
    BRepOffsetAPI_MakePipeShell pipe(spine);
    pipe.SetMode(gp_Dir(0.0, 0.0, 1.0)); // fixed binormal: the profile keeps its attitude
    pipe.Add(profile);
    pipe.Build();
    if (!pipe.IsDone() || !pipe.MakeSolid()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "thread: the helix sweep failed");
    }
    return pipe.Shape();
}

TopoDS_Shape cylinder(double radius, double from, double height) {
    return BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, from), gp_Dir(0, 0, 1)), radius, height)
        .Shape();
}

TopoDS_Shape checked(BRepAlgoAPI_BooleanOperation& operation) {
    operation.Build();
    if (!operation.IsDone() || operation.Shape().IsNull()) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "thread: a boolean failed");
    }
    return operation.Shape();
}

double volumeOf(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape, properties);
    return properties.Mass();
}

// The groove between z = 0 and z = length, swept from below 0 to above `length` and cut off
// flat. OCCT now and then drops the swept body in this boolean when a seam of the trimming
// cylinder or the start of the helix lines up badly, and answers with less than the groove
// (seen for some lengths). So the result is checked against Pappus (area times the path of its
// centroid, `expected`) and the sweep is tried again turned by another angle; if no try fits,
// the thread is refused (never a thread with the groove missing, rule 6).
TopoDS_Shape grooveTool(const TopoDS_Wire& profile, double mid, double pitch, double length,
                        double reach, double expected, const TopoDS_Shape& crest) {
    const double crestVolume = volumeOf(crest);
    const double turns = std::ceil(length / pitch) + 2.0;
    const double start = -pitch;
    for (const double turn : {0.37, 1.91, 3.03, 4.6, 5.55}) {
        gp_Trsf twist;
        twist.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), turn);
        // Turning the swept body about the axis by `turn` also shifts it along the axis by
        // turn / 2 pi pitches; that is harmless, the trim takes the threaded length out anyway.
        const TopoDS_Shape swept =
            BRepBuilderAPI_Transform(sweep(helix(mid, pitch, start, turns), profile), twist, true)
                .Shape();
        TopoDS_Shape trim = cylinder(reach, 0.0, length);
        trim = BRepBuilderAPI_Transform(trim, twist.Inverted(), true).Shape(); // seam elsewhere
        BRepAlgoAPI_Common common(swept, trim);
        common.Build();
        if (!common.IsDone() || common.Shape().IsNull()) {
            continue;
        }
        const TopoDS_Shape inside = common.Shape();
        if (std::abs(volumeOf(inside) - expected) > 0.02 * expected + 1e-9 ||
            !BRepCheck_Analyzer(inside).IsValid()) {
            continue;
        }
        // The tool must hold both parts; a boolean that dropped one would cut too little.
        BRepAlgoAPI_Fuse joined(inside, crest);
        joined.Build();
        if (!joined.IsDone() || joined.Shape().IsNull()) {
            continue;
        }
        const double whole = volumeOf(joined.Shape());
        if (whole > crestVolume + 0.5 * expected && whole <= (crestVolume + expected) * 1.03 &&
            BRepCheck_Analyzer(joined.Shape()).IsValid()) {
            return joined.Shape();
        }
    }
    throw GeometryError(GeometryErrorCode::kernelFailure,
                        "thread: the groove could not be cut cleanly");
}

// The tool in its own system: axis +Z, threaded length from z = 0 to z = length.
TopoDS_Shape localTool(const ThreadToolSpec& spec) {
    const double p = spec.pitch;
    const double h = std::sqrt(3.0) / 2.0 * p; // height of the fundamental triangle
    const double depth = 5.0 / 8.0 * h;        // from the major to the minor diameter
    const double c = spec.clearance;
    const double major = spec.nominal / 2.0;
    const double overshoot = 0.05 * p; // the groove reaches a little past the crest cylinder
    const double reach = std::max(spec.radius, major + c) + 2.0 * p;

    // A trapezoid between radii a < b with widths wa, wb: area and centroid radius.
    const auto pappus = [&](double a, double wa, double b, double wb) {
        const double area = 0.5 * (wa + wb) * (b - a);
        const double centroid = a + (b - a) * (wa + 2.0 * wb) / (3.0 * (wa + wb));
        return area * 2.0 * kPi * centroid * spec.length / p;
    };

    TopoDS_Shape tool;
    TopoDS_Shape crest;
    if (spec.outside) {
        // Bolt: the groove is P/4 wide at the root, 7/8 P at the major diameter.
        const double crestRadius = major - c;
        const double rootRadius = crestRadius - depth;
        const double outer = crestRadius + overshoot;
        const double rootWidth = p / 4.0;
        const double outerWidth = rootWidth + 2.0 * (outer - rootRadius) * kTan30;
        crest = cylinder(std::max(spec.radius, crestRadius) + p, 0.0, spec.length);
        BRepAlgoAPI_Cut tube(crest, cylinder(crestRadius, -p, spec.length + 2.0 * p));
        crest = checked(tube);
        tool = grooveTool(groove(-p, rootRadius, rootWidth, outer, outerWidth),
                          0.5 * (rootRadius + outer), p, spec.length, reach,
                          pappus(rootRadius, rootWidth, outer, outerWidth), crest);
    } else {
        // Nut: the groove is P/8 wide at the root (the major diameter), 3/4 P at the minor one.
        const double rootRadius = major + c;
        const double crestRadius = major - depth + c;
        const double inner = crestRadius - overshoot;
        const double rootWidth = p / 8.0;
        const double innerWidth = rootWidth + 2.0 * (rootRadius - inner) * kTan30;
        crest = cylinder(crestRadius, 0.0, spec.length);
        tool = grooveTool(groove(-p, rootRadius, rootWidth, inner, innerWidth),
                          0.5 * (inner + rootRadius), p, spec.length, reach,
                          pappus(inner, innerWidth, rootRadius, rootWidth), crest);
    }
    ShapeUpgrade_UnifySameDomain unify(tool, true, true, false);
    unify.Build();
    return unify.Shape();
}

void requireFitting(const ThreadToolSpec& spec) {
    const double values[] = {spec.radius, spec.length, spec.nominal, spec.pitch, spec.clearance};
    for (const double value : values) {
        if (!std::isfinite(value)) {
            refuse("sizes must be numbers");
        }
    }
    if (spec.radius <= 0.0 || spec.length <= 0.0 || spec.nominal <= 0.0 || spec.pitch <= 0.0) {
        refuse("radius, length, diameter and pitch must be positive");
    }
    if (spec.clearance < 0.0 || spec.clearance > spec.pitch / 2.0) {
        refuse("the clearance must lie between 0 and half the pitch");
    }
    const double depth = 5.0 / 8.0 * std::sqrt(3.0) / 2.0 * spec.pitch;
    const double major = spec.nominal / 2.0;
    if (spec.outside) {
        if (!(major - spec.clearance - depth > 0.0) ||
            !(spec.radius > major - spec.clearance - depth)) {
            refuse("the pin is too thin for this thread");
        }
    } else if (!(spec.radius < major + spec.clearance)) {
        refuse("the hole is too wide for this thread");
    }
    if (spec.length > 100000.0 * spec.pitch) {
        refuse("too many turns");
    }
}

gp_Trsf placing(const ThreadToolSpec& spec) {
    const double length = std::sqrt(spec.axis.x * spec.axis.x + spec.axis.y * spec.axis.y +
                                    spec.axis.z * spec.axis.z);
    if (!(length > 0.0) || !isFinite(spec.axis) || !isFinite(spec.base)) {
        refuse("the axis must be a direction");
    }
    const gp_Ax3 target(gp_Pnt(spec.base.x, spec.base.y, spec.base.z),
                        gp_Dir(spec.axis.x / length, spec.axis.y / length, spec.axis.z / length));
    gp_Trsf move;
    move.SetTransformation(target, gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)));
    return move;
}

// The kind of a face of the tool; numbered in the body's own order so that every role is unique.
std::string kindOf(const TopoDS_Face& face) {
    switch (BRepAdaptor_Surface(face).GetType()) {
    case GeomAbs_Plane:
        return "end";
    case GeomAbs_Cylinder:
        return "crest";
    default:
        return "flank";
    }
}

} // namespace

RoundFace roundFaceOf(const Solid& solid, std::uint32_t faceId) {
    ShapeMap faces;
    TopExp::MapShapes(shapeOf(solid), TopAbs_FACE, faces);
    if (faceId < 1 || static_cast<int>(faceId) > faces.Extent()) {
        throw GeometryError(GeometryErrorCode::invalidInput, "roundFace: the face is not there",
                            "round");
    }
    const TopoDS_Face face = TopoDS::Face(faces(static_cast<int>(faceId)));
    try {
        const BRepAdaptor_Surface surface(face);
        if (surface.GetType() != GeomAbs_Cylinder) {
            throw GeometryError(GeometryErrorCode::invalidInput,
                                "roundFace: the face is not a cylinder", "round");
        }
        const gp_Cylinder round = surface.Cylinder();
        double uMin = 0.0;
        double uMax = 0.0;
        double vMin = 0.0;
        double vMax = 0.0;
        BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
        const gp_Ax1 axis = round.Axis();
        const gp_Pnt from = axis.Location().Translated(gp_Vec(axis.Direction()) * vMin);

        // Which way does the face look: away from the axis (a pin) or towards it (a hole)?
        gp_Pnt point;
        gp_Vec du;
        gp_Vec dv;
        surface.D1(0.5 * (uMin + uMax), 0.5 * (vMin + vMax), point, du, dv);
        gp_Vec normal = du.Crossed(dv);
        if (face.Orientation() == TopAbs_REVERSED) {
            normal.Reverse();
        }
        const gp_Vec along(axis.Direction());
        const gp_Vec offAxis(axis.Location(), point);
        const gp_Vec radial = offAxis - along * offAxis.Dot(along);

        RoundFace made;
        made.base = {from.X(), from.Y(), from.Z()};
        made.axis = {along.X(), along.Y(), along.Z()};
        made.radius = round.Radius();
        made.length = vMax - vMin;
        made.outside = normal.Dot(radial) > 0.0;
        made.full = uMax - uMin > 2.0 * kPi - 1e-6;
        const gp_Vec reference(round.Position().XDirection());
        made.reference = {reference.X(), reference.Y(), reference.Z()};
        made.middle = std::atan2(radial.Dot(along.Crossed(reference)), radial.Dot(reference));
        return made;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "roundFace: the kernel failed");
    }
}

NamedSolid makeThreadToolNamed(const ThreadToolSpec& spec) {
    requireFitting(spec);
    const gp_Trsf move = placing(spec);
    try {
        const TopoDS_Shape local = localTool(spec);
        const TopoDS_Shape placed = BRepBuilderAPI_Transform(local, move, /*Copy=*/true).Shape();
        std::map<std::string, int> counts;
        return nameFaces(placed, "thread", [&](const TopoDS_Face& face) {
            const std::string kind = kindOf(face);
            return kind + "[" + std::to_string(++counts[kind]) + "]";
        });
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "thread: the kernel failed");
    }
}

} // namespace fission::geo::occt
