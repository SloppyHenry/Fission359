// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Hollowing an extrusion (AP-2.6b, docs/arbeitspakete/anleitungen/AP-2.6.md, way 1). A straight
// prism is the product of its outline and its height, so the inner body is the product of the
// outline moved inwards by the wall and the height shortened by the wall at every closed end. A
// rounded outer corner of radius r becomes one of radius r - wall (a sharp one once the wall is
// as thick as r); where the outline turns inwards, the cavity gets a round corner of radius wall,
// so the wall is equally thick everywhere. Nothing is believed unchecked: the body must equal the
// prism of its end face, every point of the moved outline must lie exactly the wall away from the
// outline, and the volume must follow from the two areas.

#include "shell_prism.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

#include "fission/geo/error.h"
#include "fission/geo/occt/solids.h"
#include "fission/geo/plausibility.h"

#include "occt_build.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

namespace fission::geo::occt {

namespace {

constexpr double kOnOutline = 1e-4; // how exactly the moved outline keeps its distance (mm)
constexpr int kMaxTries = 20;       // halvings when looking for the thickest wall
constexpr double kStep = 0.1;       // the thickest wall is rounded down to this (mm)

double areaOf(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::SurfaceProperties(shape, properties);
    return properties.Mass();
}

double volumeOfShape(const TopoDS_Shape& shape) {
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape, properties);
    return std::abs(properties.Mass());
}

double distanceBetween(const gp_Pnt& point, const TopoDS_Shape& shape) {
    const BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(point).Vertex(), shape);
    return distance.IsDone() ? distance.Value() : -1.0;
}

gp_Pnt pointOn(const TopoDS_Edge& edge, double fraction) {
    const BRepAdaptor_Curve curve(edge);
    return curve.Value(curve.FirstParameter() +
                       fraction * (curve.LastParameter() - curve.FirstParameter()));
}

// The prism: its two end faces and the way from the first to the second.
struct Ends {
    std::uint32_t first = 0;
    std::uint32_t second = 0;
    TopoDS_Face face; ///< The first end.
    gp_Dir inward;    ///< From the first end into the body.
    double height = 0.0;
};

// True if the body is nothing but its end face drawn along `way`.
bool isPrism(const TopoDS_Shape& body, const TopoDS_Face& end, const gp_Vec& way, double volume) {
    BRepPrimAPI_MakePrism drawn(end, way);
    if (!drawn.IsDone()) {
        return false;
    }
    const double slack = 1e-6 * std::max(1.0, volume);
    if (std::abs(volumeOfShape(drawn.Shape()) - volume) > slack) {
        return false;
    }
    BRepAlgoAPI_Cut over(body, drawn.Shape());
    BRepAlgoAPI_Cut under(drawn.Shape(), body);
    return over.IsDone() && under.IsDone() && volumeOfShape(over.Shape()) <= slack &&
           volumeOfShape(under.Shape()) <= slack;
}

std::optional<Ends> findEnds(const TopoDS_Shape& shape, const ShapeMap& faces,
                             const BodySignatures& looks, const std::set<std::uint32_t>& open,
                             double volume) {
    for (const ElementSignature& a : looks.faces) {
        if (a.shape != SignatureShape::plane) {
            continue;
        }
        for (const ElementSignature& b : looks.faces) {
            if (b.id <= a.id || b.shape != SignatureShape::plane) {
                continue;
            }
            const double facing = a.direction.x * b.direction.x + a.direction.y * b.direction.y +
                                  a.direction.z * b.direction.z;
            if (facing > -1.0 + 1e-9 || std::abs(a.size - b.size) > 1e-6 * std::max(1.0, a.size)) {
                continue;
            }
            if (!std::ranges::all_of(open,
                                     [&](std::uint32_t id) { return id == a.id || id == b.id; })) {
                continue;
            }
            Ends ends;
            ends.first = a.id;
            ends.second = b.id;
            ends.face = TopoDS::Face(faces(static_cast<int>(a.id)));
            ends.inward = gp_Dir(-a.direction.x, -a.direction.y, -a.direction.z);
            ends.height = gp_Vec(gp_Pnt(a.centroid.x, a.centroid.y, a.centroid.z),
                                 gp_Pnt(b.centroid.x, b.centroid.y, b.centroid.z))
                              .Dot(gp_Vec(ends.inward));
            if (ends.height > 0.0 &&
                isPrism(shape, ends.face, gp_Vec(ends.inward) * ends.height, volume)) {
                return ends;
            }
        }
    }
    return std::nullopt;
}

// The outline of `end` moved inwards by `wall`, as a face; empty if that does not work out.
std::optional<TopoDS_Face> insetFace(const TopoDS_Face& end, double wall) {
    try {
        BRepOffsetAPI_MakeOffset offset(end, GeomAbs_Arc);
        offset.Perform(-wall);
        if (!offset.IsDone() || offset.Shape().IsNull()) {
            return std::nullopt;
        }
        std::vector<std::pair<double, TopoDS_Wire>> wires; // by the area they enclose
        const gp_Pln plane = BRepAdaptor_Surface(end).Plane();
        for (TopExp_Explorer w(offset.Shape(), TopAbs_WIRE); w.More(); w.Next()) {
            const TopoDS_Wire wire = TopoDS::Wire(w.Current());
            BRepBuilderAPI_MakeFace alone(plane, wire);
            if (!wire.Closed() && !BRep_Tool::IsClosed(wire)) {
                return std::nullopt;
            }
            if (!alone.IsDone()) {
                return std::nullopt;
            }
            wires.emplace_back(std::abs(areaOf(alone.Face())), wire);
        }
        std::size_t outlines = 0;
        for (TopExp_Explorer w(end, TopAbs_WIRE); w.More(); w.Next()) {
            ++outlines;
        }
        // An outline that fell apart, or ran into a hole, is not the same prism any more.
        if (wires.size() != outlines) {
            return std::nullopt;
        }
        std::ranges::sort(wires, [](const auto& x, const auto& y) { return x.first > y.first; });
        BRepBuilderAPI_MakeFace maker(plane, wires.front().second);
        for (std::size_t i = 1; i < wires.size(); ++i) {
            maker.Add(wires[i].second);
        }
        if (!maker.IsDone()) {
            return std::nullopt;
        }
        ShapeFix_Face fix(maker.Face());
        fix.FixOrientation();
        const TopoDS_Face face = fix.Face();
        const double area = areaOf(face);
        if (!BRepCheck_Analyzer(face).IsValid() || !(area > 1e-9) || !(area < areaOf(end))) {
            return std::nullopt;
        }
        // Every point of the moved outline lies the wall away from the old one, and inside it.
        TopoDS_Compound old;
        BRep_Builder builder;
        builder.MakeCompound(old);
        for (TopExp_Explorer e(end, TopAbs_EDGE); e.More(); e.Next()) {
            builder.Add(old, e.Current());
        }
        for (TopExp_Explorer e(face, TopAbs_EDGE); e.More(); e.Next()) {
            for (const double at : {0.0, 0.25, 0.5, 0.75}) {
                const gp_Pnt point = pointOn(TopoDS::Edge(e.Current()), at);
                if (std::abs(distanceBetween(point, old) - wall) > kOnOutline ||
                    distanceBetween(point, end) > kOnOutline) {
                    return std::nullopt;
                }
            }
        }
        return face;
    } catch (const Standard_Failure&) {
        return std::nullopt;
    }
}

// The cavity, its faces named after the faces of the body they run along.
NamedSolid cavity(const TopoDS_Shape& shape, const ShapeMap& faces,
                  const std::vector<std::string>& roles, const Ends& ends, const TopoDS_Face& inset,
                  double wall, double start, double length, const std::string& prefix) {
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(ends.inward) * start);
    BRepBuilderAPI_Transform moved(inset, shift, /*Copy=*/true);
    const TopoDS_Face base = TopoDS::Face(moved.Shape());
    BRepPrimAPI_MakePrism drawn(base, gp_Vec(ends.inward) * length);
    if (!drawn.IsDone()) {
        throw GeometryError(GeometryErrorCode::invalidInput, "hollow: no cavity", "unsure");
    }
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>,
                               TopTools_ShapeMapHasher>
        beside;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, beside);
    const auto roleOf = [&](std::uint32_t id) { return roles[id - 1]; };

    ShapeMap made;
    TopExp::MapShapes(drawn.Shape(), TopAbs_FACE, made);
    std::vector<std::string> names(static_cast<std::size_t>(made.Extent()));
    const auto claim = [&](const TopoDS_Shape& face, const std::string& name) {
        const int index = made.FindIndex(face);
        if (index > 0) {
            names[static_cast<std::size_t>(index - 1)] = name;
        }
    };
    claim(drawn.FirstShape(), prefix + "[" + roleOf(ends.first) + "]");
    claim(drawn.LastShape(), prefix + "[" + roleOf(ends.second) + "]");
    for (TopExp_Explorer e(base, TopAbs_EDGE); e.More(); e.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(e.Current());
        // The faces beside the old outline edges that are exactly the wall away from the middle
        // of this edge: one for a side that follows a face, two for the round corner where the
        // outline turns inwards.
        gp_Trsf back = shift.Inverted();
        const gp_Pnt middle = pointOn(edge, 0.5).Transformed(back);
        std::set<std::string> along;
        for (TopExp_Explorer o(ends.face, TopAbs_EDGE); o.More(); o.Next()) {
            if (std::abs(distanceBetween(middle, o.Current()) - wall) > kOnOutline) {
                continue;
            }
            for (const TopoDS_Shape& face : beside.FindFromKey(o.Current())) {
                const int index = faces.FindIndex(face);
                if (index > 0 && static_cast<std::uint32_t>(index) != ends.first) {
                    along.insert(roleOf(static_cast<std::uint32_t>(index)));
                }
            }
        }
        std::string label;
        for (const std::string& role : along) {
            label += (label.empty() ? "" : "+") + role;
        }
        for (const TopoDS_Shape& face : drawn.Generated(edge)) {
            claim(face, prefix + "[" + (label.empty() ? std::string("side") : label) + "]");
        }
    }
    std::set<std::string> taken;
    for (std::string& name : names) {
        if (name.empty()) {
            name = prefix + "[side]";
        }
        std::string candidate = name;
        for (int n = 2; taken.contains(candidate); ++n) {
            candidate = name + "#" + std::to_string(n);
        }
        taken.insert(candidate);
        name = candidate;
    }
    NamedSolid result;
    result.solid = validated(drawn.Shape(), "hollow");
    for (std::size_t i = 0; i < names.size(); ++i) {
        result.faces.push_back(
            {faceNumber(drawn.Shape(), made(static_cast<int>(i) + 1)), names[i]});
    }
    return result;
}

} // namespace

std::optional<NamedSolid> hollowStraightPrism(const NamedSolid& solid, const BodySignatures& looks,
                                              const std::vector<std::uint32_t>& openFaces,
                                              double wall, const std::string& rolePrefix,
                                              const SolidReport& before) {
    const auto* data = dynamic_cast<const OcctSolidData*>(solid.solid.data());
    if (data == nullptr || before.solids != 1 || before.shells != 1) {
        return std::nullopt;
    }
    const TopoDS_Shape& shape = data->shape();
    ShapeMap faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    std::vector<std::string> roles(static_cast<std::size_t>(faces.Extent()));
    for (const NamedFace& face : solid.faces) {
        roles.at(face.faceId - 1) = face.role;
    }
    const std::set<std::uint32_t> open(openFaces.begin(), openFaces.end());
    try {
        const std::optional<Ends> ends = findEnds(shape, faces, looks, open, before.volume);
        if (!ends) {
            return std::nullopt;
        }
        const bool openFirst = open.contains(ends->first);
        const bool openSecond = open.contains(ends->second);
        const int closed = (openFirst ? 0 : 1) + (openSecond ? 0 : 1);
        const double tallest = closed > 0 ? ends->height / closed : 1e300;

        std::optional<TopoDS_Face> inset;
        if (wall < tallest - 1e-9) {
            inset = insetFace(ends->face, wall);
        }
        if (!inset) {
            // Too thick, unless no wall at all works for this outline.
            double low = 0.0;
            double high = std::min(wall, tallest);
            for (int attempt = 0; attempt < kMaxTries; ++attempt) {
                const double middle = 0.5 * (low + high);
                (insetFace(ends->face, middle) ? low : high) = middle;
            }
            const double fits = std::floor(low / kStep) * kStep;
            if (!(fits >= kStep) || !(fits < tallest - 1e-9) || !insetFace(ends->face, fits)) {
                return std::nullopt;
            }
            GeometryError error(GeometryErrorCode::invalidInput, "hollow: the wall is too thick",
                                "thickness");
            error.withNumber("given", wall).withNumber("maxValue", fits);
            throw error;
        }

        const double reach = wall + 1.0; // how far the cutter reaches beyond an open end
        const double start = openFirst ? -reach : wall;
        const double stop = openSecond ? ends->height + reach : ends->height - wall;
        const NamedSolid inner =
            cavity(shape, faces, roles, *ends, *inset, wall, start, stop - start, rolePrefix);
        NamedSolid result = booleanNamed(BooleanOp::subtract, solid, {inner});

        const double expected = before.volume - areaOf(*inset) * (ends->height - closed * wall);
        Expectation expectation;
        expectation.volumeMin = expected * (1.0 - 1e-6);
        expectation.volumeMax = expected * (1.0 + 1e-6);
        expectation.solids = 1;
        expectation.shells = open.empty() ? 2 : 1;
        const PlausibilityReport judged =
            checkPlausibility(before, measure(result.solid), expectation, false);
        if (!judged.plausible) {
            throw GeometryError(GeometryErrorCode::invalidInput, "hollow: " + judged.reason,
                                "unsure");
        }
        return result;
    } catch (const Standard_Failure&) {
        return std::nullopt;
    }
}

} // namespace fission::geo::occt
