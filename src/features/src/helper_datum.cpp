// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cmath>
#include <memory>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

// Helper axes and helper points (AP-2.12d): steps without a body whose result is a frame without
// elements, passed on like the plane of a helper plane (`FeatureResult::sketch` with a set
// `plane`). A point is the origin of that frame; an axis is the line through the origin along its
// first axis (u).

geo::FlatFace flatFaceOfRef(const ExecuteInput& input, const ExecuteContext& context) {
    const auto found = input.refs.find("face");
    if (input.inputs.empty() || found == input.refs.end() || found->second.empty() ||
        found->second.front().kind != ElementKind::face) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "the face to build on is not there", "face");
    }
    return context.kernel.flatFace(input.inputs.front().solid, found->second.front().id);
}

geo::Point3d cross(const geo::Point3d& a, const geo::Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

geo::Point3d unit(const geo::Point3d& a, const char* subject) {
    const double size = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    if (!(size > 1e-9)) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "the two points of the axis are the same", subject);
    }
    return {a.x / size, a.y / size, a.z / size};
}

std::optional<FeatureIssue> finiteIssue(const ResolvedParams& params) {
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

class HelperPointType final : public FeatureType {
public:
    std::string_view id() const override { return "helperPoint"; }
    int version() const override { return 1; }
    int newBodies() const override { return 0; }
    bool carriesSketch() const override { return false; }

    std::vector<ParamSpec> parameters() const override {
        return {{"x", QuantityKind::length, "0"},
                {"y", QuantityKind::length, "0"},
                {"z", QuantityKind::length, "10"}};
    }
    std::vector<TextFieldSpec> texts() const override {
        // `mode`: coordinates | faceCentre. `shown`: "no" hides the cross the view draws.
        return {{"mode", "coordinates"}, {"shown", "yes"}};
    }
    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        return finiteIssue(params);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::string mode = textOf(input.feature, "mode", "coordinates");
        geo::Point3d at;
        if (mode == "coordinates") {
            at = {valueOf(input.params, "x"), valueOf(input.params, "y"),
                  valueOf(input.params, "z")};
        } else if (mode == "faceCentre") {
            at = flatFaceOfRef(input, context).centre;
        } else {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "helperPoint: unknown mode '" + mode + "'", "mode");
        }
        FeatureResult made;
        made.sketch = SketchResult{};
        made.sketch->plane = SketchPlane(at, {1, 0, 0}, {0, 1, 0});
        return made;
    }

    Description describe(const ResolvedParams&) const override { return {"helperPoint", {}}; }
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
    std::vector<std::string> sizeParameters() const override { return {}; }
    bool passesOnNames() const override { return false; }
};

class HelperAxisType final : public FeatureType {
public:
    std::string_view id() const override { return "helperAxis"; }
    int version() const override { return 1; }
    int newBodies() const override { return 0; }
    bool carriesSketch() const override { return false; }

    std::vector<ParamSpec> parameters() const override {
        return {{"ax", QuantityKind::length, "0"}, {"ay", QuantityKind::length, "0"},
                {"az", QuantityKind::length, "0"}, {"bx", QuantityKind::length, "0"},
                {"by", QuantityKind::length, "0"}, {"bz", QuantityKind::length, "20"}};
    }
    std::vector<TextFieldSpec> texts() const override {
        // `mode`: twoPoints | round (the axis of a round face) | faceNormal (through the middle of
        // a flat face, across it). `shown`: "no" hides the line the view draws.
        return {{"mode", "twoPoints"}, {"shown", "yes"}};
    }
    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        return finiteIssue(params);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::string mode = textOf(input.feature, "mode", "twoPoints");
        geo::Point3d from;
        geo::Point3d way;
        if (mode == "twoPoints") {
            from = {valueOf(input.params, "ax"), valueOf(input.params, "ay"),
                    valueOf(input.params, "az")};
            way = unit({valueOf(input.params, "bx") - from.x, valueOf(input.params, "by") - from.y,
                        valueOf(input.params, "bz") - from.z},
                       "bx");
        } else if (mode == "faceNormal") {
            const geo::FlatFace face = flatFaceOfRef(input, context);
            from = face.centre;
            way = face.normal;
        } else if (mode == "round") {
            const auto found = input.refs.find("face");
            if (input.inputs.empty() || found == input.refs.end() || found->second.empty() ||
                found->second.front().kind != ElementKind::face) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "the round face is not there", "face");
            }
            const geo::RoundFace round =
                context.kernel.roundFace(input.inputs.front().solid, found->second.front().id);
            from = round.base;
            way = round.axis;
        } else {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "helperAxis: unknown mode '" + mode + "'", "mode");
        }
        // Any direction across the axis completes the frame.
        const geo::Point3d helper =
            std::abs(way.z) < 0.9 ? geo::Point3d{0, 0, 1} : geo::Point3d{1, 0, 0};
        const geo::Point3d normal = unit(cross(way, helper), "face");
        const geo::Point3d v = cross(normal, way);
        FeatureResult made;
        made.sketch = SketchResult{};
        made.sketch->plane = SketchPlane(from, way, v);
        return made;
    }

    Description describe(const ResolvedParams&) const override { return {"helperAxis", {}}; }
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
    std::vector<std::string> sizeParameters() const override { return {}; }
    bool passesOnNames() const override { return false; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeHelperPointType() {
    return std::make_unique<HelperPointType>();
}
std::unique_ptr<const core::FeatureType> makeHelperAxisType() {
    return std::make_unique<HelperAxisType>();
}
} // namespace detail

} // namespace fission::features
