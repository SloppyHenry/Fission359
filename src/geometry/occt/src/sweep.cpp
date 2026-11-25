// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Sweeping the region of a sketch along a path of a second sketch (AP-2.3, "Entlang Pfad"). The
// profile face is placed on its plane, the curves of the path are chained into one wire on the
// plane of the path sketch, and `BRepOffsetAPI_MakePipeShell` sweeps the outer wire of the profile
// along it (corners mitred). Nothing is moved: a path that does not start in the plane of the
// profile, or runs along that plane there, is refused. A body that would cut itself is refused.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/sketch_regions.h"

#include "occt_build.h"
#include "sketch_curve_edge.h"
#include "sketch_region_face.h"
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepBuilderAPI_TransitionMode.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <NCollection_HSequence.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

[[noreturn]] void refuse(const char* what, const char* subject) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("sweep: ") + what, subject);
}

[[noreturn]] void failed(const char* what) {
    throw GeometryError(GeometryErrorCode::kernelFailure, std::string("sweep: ") + what);
}

// How near the path has to come to the plane of the profile (mm), and how far from running along
// it the direction has to be (the sine of the angle).
constexpr double kPlaneTolerance = 1e-6;
constexpr double kParallelLimit = 1e-3;

void checkFrame(const SketchFrame& frame) {
    const auto length = [](const Point3d& v) { return std::hypot(v.x, v.y, v.z); };
    const double dot = frame.u.x * frame.v.x + frame.u.y * frame.v.y + frame.u.z * frame.v.z;
    if (std::abs(length(frame.u) - 1.0) > 1e-9 || std::abs(length(frame.v) - 1.0) > 1e-9 ||
        std::abs(dot) > 1e-9) {
        refuse("the frame is not two perpendicular unit vectors", "region");
    }
}

// The move that puts the XY plane on `frame` (see revolve.cpp for the direction of the call).
gp_Trsf placement(const SketchFrame& frame) {
    const Point3d n{frame.u.y * frame.v.z - frame.u.z * frame.v.y,
                    frame.u.z * frame.v.x - frame.u.x * frame.v.z,
                    frame.u.x * frame.v.y - frame.u.y * frame.v.x};
    const gp_Ax3 target(gp_Pnt(frame.origin.x, frame.origin.y, frame.origin.z),
                        gp_Dir(n.x, n.y, n.z), gp_Dir(frame.u.x, frame.u.y, frame.u.z));
    gp_Trsf place;
    place.SetTransformation(target, gp_Ax3());
    return place;
}

std::string sideRole(std::size_t curve, std::map<std::size_t, int>& seen) {
    const int k = ++seen[curve];
    return "side[c" + std::to_string(curve) + (k > 1 ? ":" + std::to_string(k) : "") + "]";
}

} // namespace

NamedSolid sweepRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                       const SketchFrame& frame, const std::vector<SketchCurve>& path,
                       const SketchFrame& pathFrame) {
    checkFrame(frame);
    checkFrame(pathFrame);
    if (path.empty()) {
        refuse("the path has no curve", "pathBroken");
    }
    try {
        const std::optional<RegionFace> region = regionFaceAt(curves, inside);
        if (!region) {
            refuse("no region at that point", "region");
        }
        // The profile on its plane.
        BRepBuilderAPI_Transform movedProfile(region->face, placement(frame), /*Copy=*/true);
        const TopoDS_Face profile = TopoDS::Face(movedProfile.Shape());
        std::size_t wires = 0;
        for (TopExp_Explorer w(profile, TopAbs_WIRE); w.More(); w.Next()) {
            ++wires;
        }
        if (wires != 1) {
            refuse("an area with a hole cannot be swept yet", "regionHole");
        }
        const TopoDS_Wire outer = BRepTools::OuterWire(profile);

        // The path: its curves as edges on the plane of the path sketch, chained into one wire.
        occ::handle<NCollection_HSequence<TopoDS_Shape>> pieces =
            new NCollection_HSequence<TopoDS_Shape>();
        const gp_Trsf pathPlace = placement(pathFrame);
        for (const SketchCurve& curve : path) {
            BRepBuilderAPI_Transform moved(sketchCurveEdge(curve, "sweep"), pathPlace, true);
            pieces->Append(moved.Shape());
        }
        const occ::handle<NCollection_HSequence<TopoDS_Shape>> chains =
            ShapeAnalysis_FreeBounds::ConnectEdgesToWires(pieces, 1e-5, false);
        if (chains->Length() != 1) {
            refuse("the curves of the path are not one chain", "pathBroken");
        }
        TopoDS_Wire spine = TopoDS::Wire(chains->Value(1));
        std::size_t spineEdges = 0;
        for (TopExp_Explorer e(spine, TopAbs_EDGE); e.More(); e.Next()) {
            ++spineEdges;
        }
        if (spineEdges != path.size()) {
            refuse("the curves of the path are not one chain", "pathBroken");
        }
        const bool closedPath = BRep_Tool::IsClosed(spine);

        // The plane of the profile.
        const gp_Pnt planePoint(frame.origin.x, frame.origin.y, frame.origin.z);
        const gp_Vec planeNormal(frame.u.y * frame.v.z - frame.u.z * frame.v.y,
                                 frame.u.z * frame.v.x - frame.u.x * frame.v.z,
                                 frame.u.x * frame.v.y - frame.u.y * frame.v.x);
        const auto distanceToPlane = [&](const gp_Pnt& p) {
            return gp_Vec(planePoint, p).Dot(planeNormal);
        };
        // Where the path starts: its first end when that lies in the plane of the profile, else
        // (an open path) its last end, which then turns the path around.
        TopoDS_Vertex first;
        TopoDS_Vertex last;
        TopExp::Vertices(spine, first, last);
        const gp_Pnt firstPoint = BRep_Tool::Pnt(first);
        const gp_Pnt lastPoint = BRep_Tool::Pnt(last);
        if (std::abs(distanceToPlane(firstPoint)) > kPlaneTolerance) {
            if (closedPath || std::abs(distanceToPlane(lastPoint)) > kPlaneTolerance) {
                refuse("the path does not start in the plane of the profile", "pathStart");
            }
            spine.Reverse();
            std::swap(first, last);
        }
        // The direction of the path where it starts.
        {
            TopExp::Vertices(spine, first, last);
            const gp_Pnt start = BRep_Tool::Pnt(first);
            bool found = false;
            for (TopExp_Explorer e(spine, TopAbs_EDGE); e.More(); e.Next()) {
                const TopoDS_Edge edge = TopoDS::Edge(e.Current());
                const BRepAdaptor_Curve adapt(edge);
                for (const double at : {adapt.FirstParameter(), adapt.LastParameter()}) {
                    gp_Pnt p;
                    gp_Vec tangent;
                    adapt.D1(at, p, tangent);
                    if (p.Distance(start) < kPlaneTolerance && tangent.Magnitude() > 0.0) {
                        tangent.Normalize();
                        if (std::abs(tangent.Dot(planeNormal)) < kParallelLimit) {
                            refuse("the path runs along the plane of the profile at its start",
                                   "pathParallel");
                        }
                        found = true;
                        break;
                    }
                }
            }
            if (!found) {
                // Never let the check pass without having looked at a direction.
                failed("the direction of the path at its start could not be found");
            }
        }

        BRepOffsetAPI_MakePipeShell pipe(spine);
        pipe.SetTransitionMode(BRepBuilderAPI_RightCorner);
        pipe.Add(outer);
        pipe.Build();
        if (!pipe.IsDone() || !pipe.MakeSolid()) {
            failed("the sweep did not work");
        }
        TopoDS_Shape result = pipe.Shape();
        {
            GProp_GProps props;
            BRepGProp::VolumeProperties(result, props);
            if (props.Mass() < 0.0) {
                result.Reverse();
            }
        }
        // The body must not cut itself (looked at first: a body that cuts itself is often also
        // "not valid", and the person should hear the reason, not the symptom).
        BOPAlgo_ArgumentAnalyzer analyzer;
        analyzer.SetShape1(result);
        analyzer.SelfInterMode() = true;
        analyzer.Perform();
        if (analyzer.HasFaulty()) {
            refuse("the body would cut itself", "pathSelfCross");
        }

        if (!BRepCheck_Analyzer(result).IsValid()) {
            failed("the result is not valid");
        }
        // Names: the faces a profile edge made are its sides; the flat rest are the two caps.
        std::vector<std::pair<TopoDS_Shape, std::size_t>> generated;
        for (const auto& [edge, indices] : region->edgeCurves) {
            const TopoDS_Shape placed = movedProfile.ModifiedShape(edge);
            for (const TopoDS_Shape& side : pipe.Generated(placed)) {
                generated.push_back({side, *std::ranges::min_element(indices)});
            }
        }
        const gp_Pnt profileCentre = faceCentre(profile);
        std::map<std::size_t, int> seen;
        int startCaps = 0;
        int endCaps = 0;
        NamedSolid named = nameFaces(result, "sweep", [&](const TopoDS_Face& face) -> std::string {
            for (const auto& [shape, curve] : generated) {
                for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) {
                    if (e.Current().IsSame(face)) {
                        return sideRole(curve, seen);
                    }
                }
            }
            if (!closedPath && isFlat(face)) {
                // A path that ends in the plane it starts in (a U, a half circle) has both caps in
                // that plane: the start cap is the one where the profile was put.
                if (faceCentre(face).Distance(profileCentre) < kPlaneTolerance) {
                    ++startCaps;
                    return "capStart";
                }
                ++endCaps;
                return "capEnd";
            }
            return {};
        });
        if (startCaps > 1 || endCaps > 1 || (!closedPath && (startCaps != 1 || endCaps != 1))) {
            failed("the caps could not be told apart");
        }
        return named;
    } catch (const Standard_Failure&) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "sweep: the kernel failed");
    }
}

} // namespace fission::geo::occt
