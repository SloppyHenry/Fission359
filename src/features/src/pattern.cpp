// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Pattern step for bodies (AP-2.8b): linear and circular patterns.

#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "fission/features/builtin.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

// `prefix` + "X"/"Y"/"Z" (dirX ...) or, for the axis direction, "axisDx" ... (`suffixLower`).
std::optional<geo::Point3d> directionOf(const ResolvedParams& params, const char* prefix,
                                        bool suffixLower = false) {
    const double x = valueOf(params, (std::string(prefix) + (suffixLower ? "x" : "X")).c_str());
    const double y = valueOf(params, (std::string(prefix) + (suffixLower ? "y" : "Y")).c_str());
    const double z = valueOf(params, (std::string(prefix) + (suffixLower ? "z" : "Z")).c_str());
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        return std::nullopt;
    }
    return geo::Point3d{x, y, z};
}

std::optional<geo::Point3d> pointOf(const ResolvedParams& params, const char* prefix) {
    const double x = valueOf(params, (std::string(prefix) + "X").c_str());
    const double y = valueOf(params, (std::string(prefix) + "Y").c_str());
    const double z = valueOf(params, (std::string(prefix) + "Z").c_str());
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        return std::nullopt;
    }
    return geo::Point3d{x, y, z};
}

// Parse a comma-separated list of non-negative integers ("3, 7,12"; blanks around the numbers
// are fine, an empty text is an empty list). Anything else is an error that names `skip`.
std::vector<int> parseSkipIndices(const std::string& text) {
    std::vector<int> indices;
    const auto bad = [] {
        return geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                  "pattern: skip is not a list of whole numbers", "skip");
    };
    const auto isBlank = [](char c) { return c == ' ' || c == '\t'; };
    if (std::all_of(text.begin(), text.end(), isBlank)) {
        return indices;
    }
    std::istringstream stream(text);
    std::string token;
    while (std::getline(stream, token, ',')) {
        while (!token.empty() && isBlank(token.front())) {
            token.erase(token.begin());
        }
        while (!token.empty() && isBlank(token.back())) {
            token.pop_back();
        }
        if (token.empty() || token.size() > 9 ||
            !std::all_of(token.begin(), token.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            throw bad();
        }
        indices.push_back(std::stoi(token));
    }
    return indices;
}

class PatternType final : public FeatureType {
public:
    std::string_view id() const override { return "pattern"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return {{"count", QuantityKind::plain, "3"},
                {"spacing", QuantityKind::length, "20"},
                {"dirX", QuantityKind::plain, "1"},
                {"dirY", QuantityKind::plain, "0"},
                {"dirZ", QuantityKind::plain, "0"},
                {"total", QuantityKind::angle, "360"},
                {"axisX", QuantityKind::length, "0"},
                {"axisY", QuantityKind::length, "0"},
                {"axisZ", QuantityKind::length, "0"},
                {"axisDx", QuantityKind::plain, "0"},
                {"axisDy", QuantityKind::plain, "0"},
                {"axisDz", QuantityKind::plain, "1"},
                // The second way of a grid (AP-2.8c): count and distance; the way (dirB) stays
                // 0, 0, 0 = chosen by the step: across the first way, in the ground plane when
                // it can be, else up.
                {"countB", QuantityKind::plain, "2"},
                {"spacingB", QuantityKind::length, "20"},
                {"dirBX", QuantityKind::plain, "0"},
                {"dirBY", QuantityKind::plain, "0"},
                {"dirBZ", QuantityKind::plain, "0"},
                // Where the row's arrow starts: the middle of the body (set by the program).
                {"anchorX", QuantityKind::length, "0"},
                {"anchorY", QuantityKind::length, "0"},
                {"anchorZ", QuantityKind::length, "0"}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"mode", "linear"}, {"skip", ""}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const auto countIt = params.find("count");
        if (countIt == params.end()) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "count";
            return issue;
        }
        const double countValue = countIt->second.value;
        // Check that count is an integer-like finite value in [1, 10000]
        if (!std::isfinite(countValue) ||
            !(countValue >= 1.0 && countValue <= 10000.0 && std::floor(countValue) == countValue)) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "count";
            return issue;
        }
        if (const auto countB = params.find("countB"); countB != params.end()) {
            const double value = countB->second.value;
            if (!std::isfinite(value) ||
                !(value >= 1.0 && value <= 10000.0 && std::floor(value) == value)) {
                FeatureIssue issue;
                issue.code = FeatureIssueCode::parameterOutOfRange;
                issue.subject = "countB";
                return issue;
            }
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "pattern: needs exactly one body");
        }

        const std::string mode = textOf(input.feature, "mode", "linear");
        if (mode != "linear" && mode != "circular" && mode != "grid") {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "pattern: unknown mode",
                                     "mode");
        }

        const std::string skipText = textOf(input.feature, "skip", "");
        const std::vector<int> skipIndices = parseSkipIndices(skipText);

        const int count = static_cast<int>(std::round(valueOf(input.params, "count")));
        const geo::NamedSolid original{input.inputs.front().solid, input.inputs.front().faces};

        std::vector<geo::Transform3> transforms;
        if (mode == "linear" || mode == "grid") {
            const std::optional<geo::Point3d> dirOpt = directionOf(input.params, "dir");
            if (!dirOpt) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "pattern: direction not finite", "dir");
            }
            const double spacing = valueOf(input.params, "spacing");
            if (!std::isfinite(spacing)) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "pattern: spacing not finite", "spacing");
            }
            if (mode == "grid") {
                const int countB = static_cast<int>(std::round(valueOf(input.params, "countB")));
                const double spacingB = valueOf(input.params, "spacingB");
                if (!std::isfinite(spacingB)) {
                    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                             "pattern: spacing not finite", "spacingB");
                }
                geo::Point3d second =
                    directionOf(input.params, "dirB").value_or(geo::Point3d{0.0, 0.0, 0.0});
                if (std::hypot(second.x, second.y, second.z) < 1e-12) {
                    // Across the first way: Y, or Z when the first way runs along Y.
                    second = std::abs(dirOpt->y) > 0.7 * std::hypot(dirOpt->x, dirOpt->y, dirOpt->z)
                                 ? geo::Point3d{0.0, 0.0, 1.0}
                                 : geo::Point3d{0.0, 1.0, 0.0};
                }
                transforms = geo::gridPattern(*dirOpt, spacing, count, second, spacingB, countB);
            } else {
                transforms = geo::linearPattern(*dirOpt, spacing, count);
            }
        } else { // circular
            const std::optional<geo::Point3d> axisPointOpt = pointOf(input.params, "axis");
            const std::optional<geo::Point3d> axisDirOpt = directionOf(input.params, "axisD", true);
            if (!axisPointOpt || !axisDirOpt) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "pattern: axis not finite", "axis");
            }
            const double total = valueOf(input.params, "total");
            if (!std::isfinite(total)) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "pattern: total not finite", "total");
            }
            transforms = geo::circularPattern(*axisPointOpt, *axisDirOpt, count, total);
        }

        // Copies are numbered by their index in the full pattern (0 is the original, which always
        // stays); a left-out index leaves a gap, so names stay the same when others are left out.
        std::vector<geo::NamedSolid> copies;
        for (std::size_t i = 1; i < transforms.size(); ++i) {
            if (std::find(skipIndices.begin(), skipIndices.end(), static_cast<int>(i)) !=
                skipIndices.end()) {
                continue;
            }
            geo::NamedSolid copy = context.kernel.transformed(original, transforms[i]);
            for (geo::NamedFace& face : copy.faces) {
                face.role += "[" + std::to_string(i) + "]";
            }
            copies.push_back(std::move(copy));
        }
        if (copies.empty()) {
            FeatureResult result;
            result.outputs.push_back(
                {input.feature.outputs.at(0), original.solid, original.faces, {}});
            return result;
        }

        // Merge all copies with the original using boolean merge
        geo::NamedSolid result =
            context.kernel.boolean(geo::BooleanOp::merge, original, copies, 0.0);

        FeatureResult featureResult;
        featureResult.outputs.push_back({input.feature.outputs.at(0), std::move(result.solid),
                                         std::move(result.faces), std::move(result.history)});
        return featureResult;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"pattern", {params.at("count")}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        const std::string mode = textOf(feature, "mode", "linear");
        if (mode == "circular") {
            return {"pattern.circular", {params.at("count"), params.at("total")}};
        }
        if (mode == "grid") {
            return {"pattern.grid",
                    {params.at("count"), params.at("spacing"), params.at("countB"),
                     params.at("spacingB")}};
        }
        return {"pattern.linear", {params.at("count"), params.at("spacing")}};
    }

    bool passesOnNames() const override { return true; }

    // The arrow of a row stands at the second copy and points the way the row runs; dragging it
    // changes the distance (rule 1). A circle has none (the interface leaves it out).
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const std::optional<geo::Point3d> way = directionOf(params, "dir");
        if (!way) {
            return {};
        }
        const double length = std::hypot(way->x, way->y, way->z);
        const double spacing = valueOf(params, "spacing");
        if (!(length > 1e-9) || !std::isfinite(spacing)) {
            return {};
        }
        const geo::Point3d unit{way->x / length, way->y / length, way->z / length};
        const geo::Point3d spot{valueOf(params, "anchorX"), valueOf(params, "anchorY"),
                                valueOf(params, "anchorZ")};
        return {makeHandle(
            "spacing", HandleKind::distance,
            {spot.x + unit.x * spacing, spot.y + unit.y * spacing, spot.z + unit.z * spacing}, unit,
            spacing)};
    }

    std::vector<std::string> sizeParameters() const override { return {"count", "spacing"}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makePatternType() {
    return std::make_unique<PatternType>();
}
} // namespace detail

} // namespace fission::features
