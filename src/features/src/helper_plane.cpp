// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <memory>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/datum.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

// The flat face named in `slot`, as a plane that looks out of the body.
geo::DatumPlane facePlane(const core::ExecuteInput& input, const core::ExecuteContext& context,
                          const char* slot) {
    const auto found = input.refs.find(slot);
    if (input.inputs.empty() || found == input.refs.end() || found->second.empty() ||
        found->second.front().kind != core::ElementKind::face) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "helperPlane: the face to build on is not there", slot);
    }
    // Throws for a face that is not flat.
    const geo::FlatFace face =
        context.kernel.flatFace(input.inputs.front().solid, found->second.front().id);
    const core::SketchPlane plane = core::planeOnFace(face.centre, face.normal, face.longestEdge);
    return {plane.origin(), plane.normal(), plane.uAxis()};
}

// The plane that touches the round face in "plane" at the place `degrees` round its axis,
// counted from a fixed direction across the axis (the x axis of the model, or y when the axis
// runs along x), right-handed about the axis direction.
geo::DatumPlane tangentOf(const core::ExecuteInput& input, const core::ExecuteContext& context,
                          double degrees) {
    const auto found = input.refs.find("plane");
    if (input.inputs.empty() || found == input.refs.end() || found->second.empty() ||
        found->second.front().kind != core::ElementKind::face) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "helperPlane: the round face is not there", "plane");
    }
    // Throws for a face that is not round.
    const geo::RoundFace round =
        context.kernel.roundFace(input.inputs.front().solid, found->second.front().id);
    const geo::Point3d& a = round.axis;
    const bool alongX = std::abs(a.x) > 0.9;
    const geo::Point3d base = alongX ? geo::Point3d{0, 1, 0} : geo::Point3d{1, 0, 0};
    const double along = base.x * a.x + base.y * a.y + base.z * a.z;
    const geo::Point3d across{base.x - along * a.x, base.y - along * a.y, base.z - along * a.z};
    const double size = std::sqrt(across.x * across.x + across.y * across.y + across.z * across.z);
    const geo::Point3d ref{across.x / size, across.y / size, across.z / size};
    const geo::Point3d side{a.y * ref.z - a.z * ref.y, a.z * ref.x - a.x * ref.z,
                            a.x * ref.y - a.y * ref.x};
    const double turn = degrees * 3.14159265358979323846 / 180.0;
    const geo::Point3d radial{ref.x * std::cos(turn) + side.x * std::sin(turn),
                              ref.y * std::cos(turn) + side.y * std::sin(turn),
                              ref.z * std::cos(turn) + side.z * std::sin(turn)};
    return geo::tangentPlane(round.base, round.axis, round.radius, radial);
}

// The plane to start from: a face of a body, or a base plane (xy, xz, yz).
geo::DatumPlane basePlaneOf(const core::ExecuteInput& input, const core::ExecuteContext& context) {
    const auto onFace = input.feature.refs.find("plane");
    if (onFace != input.feature.refs.end() && !onFace->second.empty()) {
        return facePlane(input, context, "plane");
    }
    const auto bp = core::basePlaneFromWord(textOf(input.feature, "basePlane", "xy"));
    if (!bp) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "helperPlane: unknown base plane", "basePlane");
    }
    const core::SketchPlane plane = core::placedBasePlane(*bp, {0, 0, 0}, {0, 0, 0});
    return {plane.origin(), plane.normal(), plane.uAxis()};
}

// A helper plane (AP-2.12b): a step without a body, whose result is a plane without elements.
// It is passed on like the result of an empty sketch (`FeatureResult::sketch` with a set `plane`
// and empty `data`), so that later steps (sketch on helper plane) can read it.
class HelperPlaneType final : public FeatureType {
public:
    std::string_view id() const override { return "helperPlane"; }
    int version() const override { return 1; }
    int newBodies() const override { return 0; }
    bool carriesSketch() const override { return false; }

    std::vector<ParamSpec> parameters() const override {
        // Which numbers count depends on `mode`: offset uses `distance`, angle `angle`, threePoints
        // the nine coordinates, midPlane none (two faces are referenced instead).
        return {{"distance", QuantityKind::length, "10"}, {"angle", QuantityKind::angle, "45"},
                {"p1x", QuantityKind::length, "0"},       {"p1y", QuantityKind::length, "0"},
                {"p1z", QuantityKind::length, "0"},       {"p2x", QuantityKind::length, "20"},
                {"p2y", QuantityKind::length, "0"},       {"p2z", QuantityKind::length, "0"},
                {"p3x", QuantityKind::length, "0"},       {"p3y", QuantityKind::length, "20"},
                {"p3z", QuantityKind::length, "0"}};
    }

    std::vector<TextFieldSpec> texts() const override {
        // `shown`: "no" hides the square the view draws for the plane (the plane stays there).
        return {{"mode", "offset"}, {"basePlane", "xy"}, {"shown", "yes"}};
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        for (const auto& [name, value] : params) {
            if (!std::isfinite(value.value)) {
                FeatureIssue issue;
                issue.code = FeatureIssueCode::parameterOutOfRange;
                issue.subject = name;
                return issue;
            }
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::string mode = textOf(input.feature, "mode", "offset");
        if (mode != "offset" && mode != "angle" && mode != "threePoints" && mode != "midPlane" &&
            mode != "tangent") {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "helperPlane: unknown mode '" + mode + "'", "mode");
        }
        const auto number = [&](const char* name) { return valueOf(input.params, name); };
        geo::DatumPlane result;
        if (mode == "threePoints") {
            result = geo::planeThroughPoints({number("p1x"), number("p1y"), number("p1z")},
                                             {number("p2x"), number("p2y"), number("p2z")},
                                             {number("p3x"), number("p3y"), number("p3z")});
        } else if (mode == "tangent") {
            result = tangentOf(input, context, number("angle"));
        } else if (mode == "midPlane") {
            result = geo::midPlane(facePlane(input, context, "plane"),
                                   facePlane(input, context, "plane2"));
        } else {
            const geo::DatumPlane base = basePlaneOf(input, context);
            if (mode == "offset") {
                result = geo::offsetPlane(base, number("distance"));
            } else {
                // The edge to turn about: the line along the first axis of the plane (for a face
                // the direction of its longest edge) through the middle of the plane.
                result = geo::anglePlane(base.origin, base.uAxis, base, number("angle"));
            }
        }
        const geo::Point3d& n = result.normal;
        const geo::Point3d& u = result.uAxis;
        const geo::Point3d v{n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
        FeatureResult made;
        made.sketch = SketchResult{};
        made.sketch->plane = SketchPlane(result.origin, u, v);
        return made;
    }

    Description describe(const ResolvedParams& params) const override {
        const auto distanceIt = params.find("distance");
        return {"helperPlane", distanceIt != params.end() ? std::vector{distanceIt->second}
                                                          : std::vector<Quantity>{}};
    }

    // The numbers that count in the mode: the distance, the angle or none (the words in the step
    // say which mode it is).
    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        const std::string mode = textOf(feature, "mode", "offset");
        const auto number = params.find(mode == "angle" ? "angle" : "distance");
        if ((mode == "offset" || mode == "angle") && number != params.end()) {
            return {"helperPlane", {number->second}};
        }
        return {"helperPlane", {}};
    }

    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }

    std::vector<std::string> sizeParameters() const override { return {"distance"}; }

    bool passesOnNames() const override { return false; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeHelperPlaneType() {
    return std::make_unique<HelperPlaneType>();
}
} // namespace detail

} // namespace fission::features
