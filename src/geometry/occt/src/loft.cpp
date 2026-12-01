// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Blending between the regions of several sketches into one body (AP-2.3, "Übergang"). The region
// of every profile is placed on its plane and `BRepOffsetAPI_ThruSections` joins the outer wires in
// the order given (the kernel makes the wires compatible, so they may have different numbers of
// edges). Two neighbouring profiles in one plane are refused; so is a body that is not valid or
// cuts itself.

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
#include "sketch_region_face.h"
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

namespace fission::geo::occt {

namespace {

[[noreturn]] void refuse(const char* what, const char* subject) {
    throw GeometryError(GeometryErrorCode::invalidInput, std::string("loft: ") + what, subject);
}

// How near two planes have to be to count as the same one (mm, and the sine of the angle).
constexpr double kPlaneTolerance = 1e-6;
constexpr double kParallelLimit = 1e-9;

Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double lengthOf(const Point3d& v) {
    return std::hypot(v.x, v.y, v.z);
}

void checkFrame(const SketchFrame& frame) {
    if (std::abs(lengthOf(frame.u) - 1.0) > 1e-9 || std::abs(lengthOf(frame.v) - 1.0) > 1e-9 ||
        std::abs(dot(frame.u, frame.v)) > 1e-9) {
        refuse("the frame is not two perpendicular unit vectors", "region");
    }
}

bool samePlane(const SketchFrame& a, const SketchFrame& b) {
    const Point3d n = cross(a.u, a.v);
    const Point3d between{b.origin.x - a.origin.x, b.origin.y - a.origin.y,
                          b.origin.z - a.origin.z};
    return lengthOf(cross(n, cross(b.u, b.v))) < kParallelLimit &&
           std::abs(dot(between, n)) < kPlaneTolerance;
}

// The move that puts the XY plane on `frame` (see extrude.cpp for the direction of the call).
gp_Trsf placement(const SketchFrame& frame) {
    const Point3d n = cross(frame.u, frame.v);
    const gp_Ax3 target(gp_Pnt(frame.origin.x, frame.origin.y, frame.origin.z),
                        gp_Dir(n.x, n.y, n.z), gp_Dir(frame.u.x, frame.u.y, frame.u.z));
    gp_Trsf place;
    place.SetTransformation(target, gp_Ax3());
    return place;
}

} // namespace

NamedSolid loftRegions(const std::vector<LoftProfile>& profiles, bool ruled) {
    if (profiles.size() < 2) {
        refuse("needs at least two profiles", "loftTooFew");
    }
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        checkFrame(profiles[i].frame);
        if (i > 0 && samePlane(profiles[i - 1].frame, profiles[i].frame)) {
            refuse("two profiles lie in the same plane", "loftSamePlane");
        }
    }
    try {
        BRepOffsetAPI_ThruSections loft(/*isSolid=*/true, ruled);
        loft.SetMutableInput(false);
        // The edges of the first profile on its plane, with the curve each one lies on: the sides
        // are named after them.
        std::vector<std::pair<TopoDS_Shape, std::size_t>> firstEdges;
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            const std::optional<RegionFace> region =
                regionFaceAt(profiles[i].curves, profiles[i].inside);
            if (!region) {
                refuse("no region at that point", "region");
            }
            BRepBuilderAPI_Transform moved(region->face, placement(profiles[i].frame),
                                           /*Copy=*/true);
            const TopoDS_Face face = TopoDS::Face(moved.Shape());
            std::size_t wires = 0;
            for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
                ++wires;
            }
            if (wires != 1) {
                refuse("an area with a hole cannot be blended yet", "regionHole");
            }
            if (i == 0) {
                for (const auto& [edge, indices] : region->edgeCurves) {
                    firstEdges.push_back(
                        {moved.ModifiedShape(edge), *std::ranges::min_element(indices)});
                }
            }
            loft.AddWire(BRepTools::OuterWire(face));
        }
        loft.CheckCompatibility(true);
        loft.Build();
        if (!loft.IsDone()) {
            refuse("the kernel could not join the profiles", "loftFailed");
        }
        TopoDS_Shape result = loft.Shape();
        {
            GProp_GProps props;
            BRepGProp::VolumeProperties(result, props);
            if (props.Mass() < 0.0) {
                result.Reverse();
            }
        }
        if (!BRepCheck_Analyzer(result).IsValid()) {
            refuse("the result is not valid", "loftFailed");
        }
        BOPAlgo_ArgumentAnalyzer analyzer;
        analyzer.SetShape1(result);
        analyzer.SelfInterMode() = true;
        analyzer.Perform();
        if (analyzer.HasFaulty()) {
            refuse("the body would cut itself", "loftFailed");
        }

        std::vector<std::pair<TopoDS_Shape, std::size_t>> generated;
        for (const auto& [edge, curve] : firstEdges) {
            for (const TopoDS_Shape& side : loft.Generated(edge)) {
                generated.push_back({side, curve});
            }
        }
        const TopoDS_Shape start = loft.FirstShape();
        const TopoDS_Shape end = loft.LastShape();
        std::map<std::size_t, int> seen;
        return nameFaces(result, "loft", [&](const TopoDS_Face& face) -> std::string {
            if (!start.IsNull() && face.IsSame(start)) {
                return "capStart";
            }
            if (!end.IsNull() && face.IsSame(end)) {
                return "capEnd";
            }
            for (const auto& [shape, curve] : generated) {
                for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) {
                    if (e.Current().IsSame(face)) {
                        const int k = ++seen[curve];
                        return "side[c" + std::to_string(curve) +
                               (k > 1 ? ":" + std::to_string(k) : "") + "]";
                    }
                }
            }
            return {};
        });
    } catch (const Standard_Failure&) {
        refuse("the kernel could not join the profiles", "loftFailed");
    }
}

} // namespace fission::geo::occt
