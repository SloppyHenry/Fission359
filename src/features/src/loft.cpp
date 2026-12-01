// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Blending between the regions of several sketches into a body (AP-2.3, "Übergang"). The step
// names its profiles in the word "sections" (see `core::decodeLoftSections`), in the order of the
// blend; "ruled" ("true" / "false") joins them by straight faces instead of smoothly. The
// recompute passes all the sketches and puts them into the cache key.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/loft_sections.h"
#include "fission/features/builtin.h"
#include "fission/features/sketch_regions.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

[[noreturn]] void refuse(const std::string& what, const char* subject) {
    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "loft: " + what, subject);
}

// The point inside the region: where the step was made, or the middle of the outer boundary when
// that still lies inside; never a guess.
SketchPoint pointInside(const geo::SketchRegion& shape, const SketchPoint& wanted) {
    if (regionContains(shape, wanted)) {
        return wanted;
    }
    const std::vector<geo::Point2d>& polygon = shape.outer.polygon;
    SketchPoint middle{};
    for (const geo::Point2d& point : polygon) {
        middle.u += point.x / static_cast<double>(polygon.size());
        middle.v += point.y / static_cast<double>(polygon.size());
    }
    if (!regionContains(shape, middle)) {
        refuse("no point inside the region", "region");
    }
    return middle;
}

class LoftType final : public FeatureType {
public:
    std::string_view id() const override { return "loft"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override { return {}; }

    std::vector<TextFieldSpec> texts() const override {
        return {{"sections", ""}, {"ruled", "false"}, {"mode", "new"}};
    }

    std::optional<FeatureId> readsSketch(const Feature& feature) const override {
        const std::vector<FeatureId> all = readsSketches(feature);
        if (all.empty()) {
            return std::nullopt;
        }
        return all.front();
    }

    std::vector<FeatureId> readsSketches(const Feature& feature) const override {
        std::vector<FeatureId> all;
        if (const auto sections = decodeLoftSections(textOf(feature, "sections", ""))) {
            for (const LoftSection& section : *sections) {
                all.push_back(section.sketch);
            }
        }
        return all;
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        (void)params;
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::string mode = textOf(input.feature, "mode", "new");
        if (mode == "new" ? !input.inputs.empty()
                          : (mode != "merge" && mode != "subtract") || input.inputs.size() != 1) {
            refuse(mode == "new" || mode == "merge" || mode == "subtract"
                       ? "needs one body to join or cut, or none"
                       : "unknown mode '" + mode + "'",
                   "mode");
        }
        const std::string ruled = textOf(input.feature, "ruled", "false");
        if (ruled != "true" && ruled != "false") {
            refuse("unknown value '" + ruled + "' for ruled", "ruled");
        }
        const auto sections = decodeLoftSections(textOf(input.feature, "sections", ""));
        if (!sections) {
            refuse("the profiles cannot be read", "sections");
        }
        std::vector<geo::LoftProfile> profiles;
        std::vector<std::string> firstIds; // element id of curve i of the first profile
        for (const LoftSection& section : *sections) {
            const SketchResult* sketch = nullptr;
            if (input.sketches != nullptr) {
                const auto found = input.sketches->find(section.sketch);
                sketch = found == input.sketches->end() ? nullptr : &found->second;
            }
            if (sketch == nullptr || !sketch->plane) {
                refuse("a sketch is not there", "sketch");
            }
            SketchCurves built = sketchCurvesOf(sketch->data.elements);
            const SketchRegionSet regions =
                computeSketchRegions(context.kernel, sketch->data.elements);
            const SketchRegionInfo* region = nullptr;
            for (const SketchRegionInfo& info : regions.regions) {
                if (info.id == section.region) {
                    region = &info;
                    break;
                }
            }
            if (region == nullptr) {
                refuse("a region is not there any more", "region");
            }
            const SketchPoint inside = pointInside(region->shape, section.inside);
            const SketchPlane& plane = *sketch->plane;
            if (profiles.empty()) {
                firstIds = built.ids;
            }
            profiles.push_back({std::move(built.curves),
                                {inside.u, inside.v},
                                {plane.origin(), plane.uAxis(), plane.vAxis()}});
        }

        geo::NamedSolid made = context.kernel.loftRegions(profiles, ruled == "true");

        // The kernel names the sides after the curve index of the first profile ("side[c3]",
        // "side[c3:2]"); the element ids are the stable names ("side[L3]", "side[L3:2]").
        for (geo::NamedFace& face : made.faces) {
            const std::string& role = face.role;
            if (role.starts_with("side[c")) {
                std::size_t end = 6;
                while (end < role.size() && role[end] >= '0' && role[end] <= '9') {
                    ++end;
                }
                if (end > 6) {
                    const std::size_t index = std::stoul(role.substr(6, end - 6));
                    if (index < firstIds.size()) {
                        face.role = "side[" + firstIds[index] + role.substr(end);
                    }
                }
            }
            face.role = elementName(input.feature, face.role);
        }

        FeatureResult result;
        if (mode == "new") {
            result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                      std::move(made.faces), std::move(made.history)});
            return result;
        }
        const FeatureOutput& target = input.inputs.front();
        const geo::BooleanOp op =
            mode == "merge" ? geo::BooleanOp::merge : geo::BooleanOp::subtract;
        if (op == geo::BooleanOp::subtract) {
            const geo::Bounds body = context.kernel.bounds(target.solid);
            const geo::Bounds cut = context.kernel.bounds(made.solid);
            const bool apart = cut.min.x > body.max.x || cut.max.x < body.min.x ||
                               cut.min.y > body.max.y || cut.max.y < body.min.y ||
                               cut.min.z > body.max.z || cut.max.z < body.min.z;
            if (apart) {
                throw geo::GeometryError(geo::GeometryErrorCode::noOverlap,
                                         "loft: the cut does not touch the body");
            }
        }
        geo::NamedSolid joined = context.kernel.boolean(
            op, geo::NamedSolid{target.solid, target.faces}, {std::move(made)}, 0.0);
        result.outputs.push_back({input.feature.outputs.at(0), std::move(joined.solid),
                                  std::move(joined.faces), std::move(joined.history)});
        return result;
    }

    bool passesOnNames() const override { return true; }

    Description describe(const ResolvedParams& params) const override {
        (void)params;
        return {"loft", {}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        (void)params;
        const std::string mode = textOf(feature, "mode", "new");
        return {mode == "new" ? std::string("loft") : "loft." + mode, {}};
    }

    // No grip: the loft has no number to drag.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        (void)params;
        return {};
    }

    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeLoftType() {
    return std::make_unique<LoftType>();
}
} // namespace detail

} // namespace fission::features
