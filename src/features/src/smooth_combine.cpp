// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "smoothCombine" (AP-4.2b, ADR-0016): merges bodies, cuts the others out of the first or
// keeps what they share, and lets the edges between them flow into each other. The result is always
// a new free-form body (ADR-0015); the bodies it is made from stay as they are and can be changed
// in their own steps.

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "fission/features/builtin.h"
#include "fission/geo/error.h"
#include "fission/geo/melt.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kLargestSoftness = 1000.0; // mm

std::optional<geo::BooleanOp> modeOf(const std::string& word) {
    if (word == "union") {
        return geo::BooleanOp::merge;
    }
    if (word == "subtract") {
        return geo::BooleanOp::subtract;
    }
    if (word == "intersect") {
        return geo::BooleanOp::intersect;
    }
    return std::nullopt;
}

class SmoothCombineType final : public FeatureType {
public:
    std::string_view id() const override { return "smoothCombine"; }
    int version() const override { return 1; }
    bool acceptsFreeBodies() const override { return true; }
    bool draftable() const override { return true; }

    std::vector<ParamSpec> parameters() const override {
        // `nozzle` is the one the step was made for: the same file gives the same body everywhere.
        return {{"softness", QuantityKind::length, "3"},
                {"fineness", QuantityKind::plain, "1", true},
                {"nozzle", QuantityKind::length, "0.4", true}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"mode", "union"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const auto within = [&](const char* name, double low,
                                double high) -> std::optional<FeatureIssue> {
            const double value = valueOf(params, name);
            if (std::isfinite(value) && value >= low && value <= high) {
                return std::nullopt;
            }
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = name;
            issue.numbers["lowest"] = low;
            issue.numbers["highest"] = high;
            return issue;
        };
        if (auto issue = within("softness", 0.0, kLargestSoftness)) {
            return issue;
        }
        if (auto issue = within("fineness", 0.5, 2.0)) {
            return issue;
        }
        return within("nozzle", 0.05, 5.0);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::optional<geo::BooleanOp> mode = modeOf(textOf(input.feature, "mode", "union"));
        if (!mode || input.inputs.size() < 2 || input.feature.outputs.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "smoothCombine: needs a known mode and two bodies", "mode");
        }
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "smoothCombine: there is no mesh kernel");
        }
        geo::MeltSpec spec;
        spec.op = *mode;
        spec.detail.softness = valueOf(input.params, "softness");
        spec.detail.fineness = valueOf(input.params, "fineness");
        spec.detail.nozzle = valueOf(input.params, "nozzle");
        spec.detail.draft = input.params.contains(std::string(kDraftParameter));

        std::vector<geo::MeltPart> parts;
        for (std::size_t i = 0; i < input.inputs.size(); ++i) {
            if (context.cancel.stop_requested()) {
                throw stopped();
            }
            parts.push_back(partOf(input, i, spec.detail, context));
        }
        if (*mode == geo::BooleanOp::subtract) {
            requireNear(parts, spec.detail.softness, *context.meshKernel);
        }
        geo::MeltedBody made =
            geo::meltTogether(*context.meshKernel, parts, spec,
                              [cancel = context.cancel] { return cancel.stop_requested(); });
        if (made.body.empty()) {
            throw stopped();
        }
        FeatureResult result;
        if (made.unsure) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::transitionUnsure;
            result.hint = std::move(issue);
        } else if (made.coarser && !spec.detail.draft) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::detailReduced;
            issue.numbers["spacing"] = made.cell;
            result.hint = std::move(issue);
        }
        FeatureOutput output;
        output.body = input.feature.outputs.front();
        output.mesh = std::move(made.body);
        result.outputs.push_back(std::move(output));
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"smoothCombine", {params.at("softness")}};
    }

    // Where it stands depends on the size of the bodies: the interface places it (DocumentModel).
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }

private:
    // The recompute drops this error when it asked for the stop.
    static geo::GeometryError stopped() {
        return {geo::GeometryErrorCode::kernelFailure, "smoothCombine: stopped"};
    }

    static geo::MeltPart partOf(const ExecuteInput& input, std::size_t i,
                                const geo::FieldDetail& detail, const ExecuteContext& context) {
        const FeatureOutput& body = input.inputs[i];
        geo::MeltPart part;
        if (body.isFree()) {
            part.body = body.mesh;
        } else if (detail.draft) { // keeps up with the hand
            part.body = context.meshKernel->fromTriangles(
                context.kernel.triangles(body.solid, {0.05, 0.2}));
        } else {
            part.body = geo::meshOfSolid(context.kernel, *context.meshKernel, body.solid);
        }
        if (!(detail.softness > 0.0)) {
            return part; // nobody asks the field
        }
        // An untouched basic shape has a formula: faster, and exact.
        if (i < input.producers.size() && input.producers[i].type != nullptr) {
            part.field = input.producers[i].type->field(input.producers[i].params);
        }
        if (part.field == nullptr) {
            part.field = geo::meshField(context.meshKernel->triangles(part.body));
        }
        return part;
    }

    // A cutter nowhere near the body is a mistake worth telling (as for a sharp cut).
    static void requireNear(const std::vector<geo::MeltPart>& parts, double softness,
                            const geo::MeshKernel& meshes) {
        const geo::Bounds target = meshes.bounds(parts.front().body);
        for (std::size_t i = 1; i < parts.size(); ++i) {
            const geo::Bounds tool = meshes.bounds(parts[i].body);
            const double gap = std::max({tool.min.x - target.max.x, target.min.x - tool.max.x,
                                         tool.min.y - target.max.y, target.min.y - tool.max.y,
                                         tool.min.z - target.max.z, target.min.z - tool.max.z});
            if (gap > softness) {
                throw geo::GeometryError(geo::GeometryErrorCode::noOverlap,
                                         "smoothCombine: a cutter does not touch the body");
            }
        }
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeSmoothCombineType() {
    return std::make_unique<SmoothCombineType>();
}
} // namespace detail

} // namespace fission::features
