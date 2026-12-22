// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Combining bodies (AP-1.7, ADR-0011): merge, subtract (also what a hole does) and intersect.
// `inputs[0]` is the target, `inputs[1..]` are the tools; the one output is the result.
//
// As soon as one of them is a free-form body (a mesh), all of them are combined as meshes and the
// result is free-form too (ADR-0015). Exact bodies among themselves stay exact.

#include <algorithm>
#include <memory>

#include "fission/features/builtin.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

std::optional<geo::BooleanOp> modeOf(const std::string& word) {
    if (word == "merge") {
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

geo::Bounds boundsOf(const FeatureOutput& body, const ExecuteContext& context) {
    return body.isFree() ? context.meshKernel->bounds(body.mesh)
                         : context.kernel.bounds(body.solid);
}

class CombineType final : public FeatureType {
public:
    std::string_view id() const override { return "combine"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override { return {}; }

    std::vector<TextFieldSpec> texts() const override {
        // `auto`: "yes" for a step the program keeps up to date for a hole (ADR-0011).
        // `keepTools`: "yes" keeps the tools of a subtract as bodies of their own.
        return {{"mode", "merge"}, {"auto", "no"}, {"keepTools", "no"}, {"fuzzy", "no"}};
    }

    std::optional<FeatureIssue> validate(const ResolvedParams&) const override {
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::optional<geo::BooleanOp> mode = modeOf(textOf(input.feature, "mode", "merge"));
        if (!mode || input.inputs.size() < 2) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "combine: needs a known mode, a target and a tool");
        }
        const bool free = std::any_of(input.inputs.begin(), input.inputs.end(),
                                      [](const FeatureOutput& body) { return body.isFree(); });
        if (free && context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "combine: there is no mesh kernel");
        }
        const auto named = [](const FeatureOutput& body) {
            return geo::NamedSolid{body.solid, body.faces};
        };
        // A cutter chosen by hand that is nowhere near the body is a mistake worth telling: the
        // result would be the body unchanged. (A hole put down by the program may miss: then it
        // simply has no cut.)
        if (*mode == geo::BooleanOp::subtract && textOf(input.feature, "auto", "no") != "yes") {
            const geo::Bounds target = boundsOf(input.inputs.front(), context);
            for (std::size_t i = 1; i < input.inputs.size(); ++i) {
                const geo::Bounds tool = boundsOf(input.inputs[i], context);
                const bool apart = tool.min.x > target.max.x || tool.max.x < target.min.x ||
                                   tool.min.y > target.max.y || tool.max.y < target.min.y ||
                                   tool.min.z > target.max.z || tool.max.z < target.min.z;
                if (apart) {
                    throw geo::GeometryError(geo::GeometryErrorCode::noOverlap,
                                             "combine: a cutter does not touch the body");
                }
            }
        }
        // Mixed bodies: `left` collects what the tools leave of the target, as a mesh.
        geo::MeshBody left;
        const auto meshOf = [&](const geo::Solid& solid) {
            return geo::meshOfSolid(context.kernel, *context.meshKernel, solid);
        };
        if (free) {
            const FeatureOutput& target = input.inputs.front();
            left = target.isFree() ? target.mesh : meshOf(target.solid);
        }
        std::vector<geo::NamedSolid> tools;
        const bool forHoles = textOf(input.feature, "auto", "no") == "yes";
        const double targetSize = boundsOf(input.inputs.front(), context).diagonal();
        for (std::size_t i = 1; i < input.inputs.size(); ++i) {
            if (context.cancel.stop_requested()) {
                throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                         "combine: cancelled");
            }
            // A hole goes all the way through (rule 13): its step makes the shape again, longer.
            if (forHoles && *mode == geo::BooleanOp::subtract) {
                const double reach = targetSize + boundsOf(input.inputs[i], context).diagonal();
                if (i < input.producers.size()) {
                    if (auto longer = throughTool(input.producers[i], reach, context)) {
                        if (free) {
                            left = context.meshKernel->boolean(*mode, left, meshOf(longer->solid));
                        } else {
                            tools.push_back(std::move(*longer));
                        }
                        continue;
                    }
                }
            }
            if (free) {
                const FeatureOutput& tool = input.inputs[i];
                left = context.meshKernel->boolean(*mode, left,
                                                   tool.isFree() ? tool.mesh : meshOf(tool.solid));
            } else {
                tools.push_back(named(input.inputs[i]));
            }
        }
        if (free) {
            FeatureResult result;
            FeatureOutput output;
            output.body = input.feature.outputs.at(0);
            output.mesh = std::move(left);
            result.outputs.push_back(std::move(output));
            return result;
        }
        // `fuzzy` = yes: faces closer than 0.001 mm count as one (the person asked for it).
        const double fuzzy = textOf(input.feature, "fuzzy", "no") == "yes" ? 0.001 : 0.0;
        geo::NamedSolid made =
            context.kernel.boolean(*mode, named(input.inputs.front()), tools, fuzzy);
        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        return result;
    }

    Description describe(const ResolvedParams&) const override { return {"combine.merge", {}}; }

    Description describeStep(const Feature& feature, const ResolvedParams&) const override {
        const std::string mode = textOf(feature, "mode", "merge");
        const double tools = feature.inputs.empty() ? 0.0 : double(feature.inputs.size() - 1);
        return {"combine." + mode, {Quantity{tools, {}}}};
    }

    bool passesOnNames() const override { return true; }

    bool acceptsFreeBodies() const override { return true; }

    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeCombineType() {
    return std::make_unique<CombineType>();
}
} // namespace detail

} // namespace fission::features
