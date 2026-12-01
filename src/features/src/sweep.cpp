// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Sweeping one region of a sketch along a path of a second sketch into a body (AP-2.3, "Entlang
// Pfad"). The step names the profile sketch (word "sketch") and its region (word "region", as
// `SketchRegionInfo::id`; the point inside it is "insideU" / "insideV"), the sketch of the path
// (word "path", an id as text) and the elements of the path in it (word "pathElements", the ids
// joined by ","). The recompute passes both sketches and puts both into the cache key. Nothing is
// moved: a path that does not start in the plane of the profile is refused by the kernel.

#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "fission/features/builtin.h"
#include "fission/features/sketch_regions.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

const SketchResult* findSketch(const ExecuteInput& input, const std::string& id) {
    if (input.sketches == nullptr) {
        return nullptr;
    }
    const auto found = input.sketches->find(FeatureId{id});
    return found == input.sketches->end() ? nullptr : &found->second;
}

geo::SketchFrame frameOf(const SketchResult& sketch) {
    const SketchPlane& plane = *sketch.plane;
    return {plane.origin(), plane.uAxis(), plane.vAxis()};
}

class SweepType final : public FeatureType {
public:
    std::string_view id() const override { return "sweep"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        // Where the person pointed inside the region, in sketch coordinates (u, v); not shown.
        return {{"insideU", QuantityKind::length, "0"}, {"insideV", QuantityKind::length, "0"}};
    }

    std::vector<TextFieldSpec> texts() const override {
        return {
            {"sketch", ""}, {"region", ""}, {"path", ""}, {"pathElements", ""}, {"mode", "new"}};
    }

    std::optional<FeatureId> readsSketch(const Feature& feature) const override {
        const std::string text = textOf(feature, "sketch", "");
        if (text.empty()) {
            return std::nullopt;
        }
        return FeatureId{text};
    }

    std::vector<FeatureId> readsSketches(const Feature& feature) const override {
        std::vector<FeatureId> all;
        for (const char* word : {"sketch", "path"}) {
            const std::string text = textOf(feature, word, "");
            if (!text.empty()) {
                all.push_back(FeatureId{text});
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
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     mode == "new" || mode == "merge" || mode == "subtract"
                                         ? "sweep: needs one body to join or cut, or none"
                                         : "sweep: unknown mode '" + mode + "'",
                                     "mode");
        }
        const SketchResult* profile = findSketch(input, textOf(input.feature, "sketch", ""));
        if (profile == nullptr || !profile->plane) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "sweep: the sketch is not there", "sketch");
        }
        const SketchResult* pathSketch = findSketch(input, textOf(input.feature, "path", ""));
        if (pathSketch == nullptr || !pathSketch->plane) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "sweep: the sketch of the path is not there", "pathMissing");
        }
        // The curves of the path, from the elements the step names.
        std::vector<geo::SketchCurve> pathCurves;
        std::stringstream names(textOf(input.feature, "pathElements", ""));
        std::string name;
        while (std::getline(names, name, ',')) {
            const SketchElement* element = nullptr;
            for (const SketchElement& candidate : pathSketch->data.elements) {
                if (candidate.id == name && candidate.kind != SketchElementKind::point) {
                    element = &candidate;
                }
            }
            if (element == nullptr) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "sweep: an element of the path is not there any more",
                                         "pathMissing");
            }
            pathCurves.push_back(sketchCurveOfElement(*element));
        }
        if (pathCurves.empty()) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "sweep: the path has no element", "pathMissing");
        }

        const SketchCurves built = sketchCurvesOf(profile->data.elements);
        const SketchRegionSet regions =
            computeSketchRegions(context.kernel, profile->data.elements);
        const std::string regionId = textOf(input.feature, "region", "");
        const SketchRegionInfo* region = nullptr;
        for (const SketchRegionInfo& info : regions.regions) {
            if (info.id == regionId) {
                region = &info;
                break;
            }
        }
        if (region == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "sweep: the region is not there any more", "region");
        }
        // A point inside the region: where the step was made, or the middle of the outer
        // boundary when that still lies inside; never a guess.
        SketchPoint inside{valueOf(input.params, "insideU"), valueOf(input.params, "insideV")};
        if (!regionContains(region->shape, inside)) {
            const std::vector<geo::Point2d>& polygon = region->shape.outer.polygon;
            geo::Point2d middle{};
            for (const geo::Point2d& point : polygon) {
                middle.x += point.x;
                middle.y += point.y;
            }
            if (!polygon.empty()) {
                middle.x /= static_cast<double>(polygon.size());
                middle.y /= static_cast<double>(polygon.size());
            }
            const SketchPoint fallback{middle.x, middle.y};
            if (!regionContains(region->shape, fallback)) {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "sweep: no point inside the region", "region");
            }
            inside = fallback;
        }

        geo::NamedSolid made =
            context.kernel.sweepRegion(built.curves, {inside.u, inside.v}, frameOf(*profile),
                                       pathCurves, frameOf(*pathSketch));

        // The kernel names the sides after the curve index ("side[c3]", "side[c3:2]"); the
        // element ids are the stable names ("side[L3]", "side[L3:2]").
        for (geo::NamedFace& face : made.faces) {
            const std::string& role = face.role;
            if (role.starts_with("side[c")) {
                std::size_t end = 6;
                while (end < role.size() && role[end] >= '0' && role[end] <= '9') {
                    ++end;
                }
                if (end > 6) {
                    const std::size_t index = std::stoul(role.substr(6, end - 6));
                    if (index < built.ids.size()) {
                        face.role = "side[" + built.ids[index] + role.substr(end);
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
                                         "sweep: the cut does not touch the body");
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
        return {"sweep", {}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        (void)params;
        const std::string mode = textOf(feature, "mode", "new");
        return {mode == "new" ? std::string("sweep") : "sweep." + mode, {}};
    }

    // No grip: the sweep has no number to drag.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        (void)params;
        return {};
    }

    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeSweepType() {
    return std::make_unique<SweepType>();
}
} // namespace detail

} // namespace fission::features
