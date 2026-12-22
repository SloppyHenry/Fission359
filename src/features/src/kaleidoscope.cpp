// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The kaleidoscope for bodies (AP-4.9d): every chosen body is repeated `count` times about an
// axis, with the word `mirrored` = "yes" also mirrored at the plane through the axis, and joined
// with its copies. One output for each input, in the same order. The step works on the bodies
// chosen when it was made, never on ones built later.

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/pattern.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kGripWay = 4.0; // mm the grip moves along the axis for one segment more

std::optional<FeatureIssue> outOfRange(const char* subject) {
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = subject;
    return issue;
}

geo::Point3d axisPointOf(const ResolvedParams& params) {
    return {valueOf(params, "axisX"), valueOf(params, "axisY"), valueOf(params, "axisZ")};
}

geo::Point3d axisWayOf(const ResolvedParams& params) {
    return {valueOf(params, "axisDx"), valueOf(params, "axisDy"), valueOf(params, "axisDz")};
}

class KaleidoscopeType final : public FeatureType {
public:
    std::string_view id() const override { return "kaleidoscope"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return {{"count", QuantityKind::plain, "6"},
                {"axisX", QuantityKind::length, "0"},
                {"axisY", QuantityKind::length, "0"},
                {"axisZ", QuantityKind::length, "0"},
                {"axisDx", QuantityKind::plain, "0"},
                {"axisDy", QuantityKind::plain, "0"},
                {"axisDz", QuantityKind::plain, "1"},
                // Where the grip starts: this far along the axis from its point (set by the
                // program, just above the bodies).
                {"anchor", QuantityKind::length, "0"}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"mirrored", "no"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const double count = valueOf(params, "count");
        if (!std::isfinite(count) || count < kaleidoscopeMinN || count > kaleidoscopeMaxN ||
            std::floor(count) != count) {
            return outOfRange("count");
        }
        const geo::Point3d way = axisWayOf(params);
        if (!(std::hypot(way.x, way.y, way.z) > 1e-9)) {
            return outOfRange("axisDz"); // the axis has no direction
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.empty() || input.feature.outputs.size() != input.inputs.size()) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "kaleidoscope: needs a body, and a result for each");
        }
        const std::string word = textOf(input.feature, "mirrored", "no");
        if (word != "yes" && word != "no") {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "kaleidoscope: unknown word '" + word + "'", "mirrored");
        }
        const int count = static_cast<int>(std::round(valueOf(input.params, "count")));
        const geo::Point3d point = axisPointOf(input.params);
        const geo::Point3d way = axisWayOf(input.params);
        const std::vector<geo::Transform3> turns = geo::circularPattern(point, way, count, 360.0);
        // The mirror plane holds the axis and the x direction (y when the axis runs along x).
        const double length = std::hypot(way.x, way.y, way.z);
        const geo::Point3d normal = std::abs(way.x) > 0.9 * length
                                        ? geo::Point3d{-way.z, 0.0, way.x}  // way × y
                                        : geo::Point3d{0.0, way.z, -way.y}; // way × x

        FeatureResult result;
        for (std::size_t i = 0; i < input.inputs.size(); ++i) {
            const geo::NamedSolid original{input.inputs[i].solid, input.inputs[i].faces};
            std::vector<geo::NamedSolid> copies;
            const auto add = [&](geo::NamedSolid copy, const std::string& tag) {
                for (geo::NamedFace& face : copy.faces) {
                    face.role += "[" + tag + "]";
                }
                copies.push_back(std::move(copy));
            };
            // Named by the turn, a mirrored one with "m", as in a sketch: switching the mirror
            // image on or off leaves the names of the others alone.
            for (std::size_t k = 1; k < turns.size(); ++k) {
                add(context.kernel.transformed(original, turns[k]), std::to_string(k));
            }
            if (word == "yes") {
                const geo::NamedSolid image =
                    context.kernel.transformed(original, geo::mirrorPlane(point, normal));
                add(image, "0m");
                for (std::size_t k = 1; k < turns.size(); ++k) {
                    add(context.kernel.transformed(image, turns[k]), std::to_string(k) + "m");
                }
            }
            geo::NamedSolid joined =
                context.kernel.boolean(geo::BooleanOp::merge, original, copies, 0.0);
            result.outputs.push_back({input.feature.outputs[i], std::move(joined.solid),
                                      std::move(joined.faces), std::move(joined.history)});
        }
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"kaleidoscope", {params.at("count")}};
    }

    bool passesOnNames() const override { return true; }

    // The grip stands on the axis above the bodies; along the axis it changes the number.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const geo::Point3d way = axisWayOf(params);
        const double length = std::hypot(way.x, way.y, way.z);
        if (!(length > 1e-9)) {
            return {};
        }
        const geo::Point3d unit{way.x / length, way.y / length, way.z / length};
        const geo::Point3d point = axisPointOf(params);
        const double up =
            valueOf(params, "anchor") + kGripWay * (valueOf(params, "count") - kaleidoscopeMinN);
        HandleSpec grip = makeHandle(
            "count", HandleKind::distance,
            {point.x + unit.x * up, point.y + unit.y * up, point.z + unit.z * up}, unit, 0.0);
        grip.travel = kGripWay;
        return {grip};
    }

    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeKaleidoscopeType() {
    return std::make_unique<KaleidoscopeType>();
}
} // namespace detail

} // namespace fission::features
