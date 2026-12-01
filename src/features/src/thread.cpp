// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A real metric thread (AP-2.7e): one round face of the one input body, the size from the screw
// table (M2 ... M12) and the radial clearance for printing. The outside of a pin becomes a bolt,
// the wall of a hole a nut. The kernel builds the cutting tool along the face and subtracts it;
// the result keeps the names of the body.
//
// A face whose diameter does not fit the size is refused with the size that would fit (never a
// thread cut into air or half the pin away, rule 6).

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/features/builtin.h"
#include "fission/features/hole_tables.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

class ThreadType final : public FeatureType {
public:
    std::string_view id() const override { return "thread"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return {{"clearance", QuantityKind::length, "0.2"}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"threadSize", "M8"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const double clearance = valueOf(params, "clearance");
        if (!std::isfinite(clearance) || clearance < 0.0 || clearance > 0.5) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "clearance";
            return issue;
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "thread: needs exactly one body");
        }
        const FeatureOutput& body = input.inputs.front();
        const auto picked = input.refs.find("face");
        if (picked == input.refs.end() || picked->second.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "thread: needs the reference 'face'");
        }
        const geo::RoundFace face = context.kernel.roundFace(body.solid, picked->second.front().id);
        const ThreadSide side = face.outside ? ThreadSide::bolt : ThreadSide::nut;
        const double diameter = 2.0 * face.radius;
        const std::string size = textOf(input.feature, "threadSize", "M8");
        const MetricScrew* screw = findMetricScrew(size);
        if (screw == nullptr || !threadFits(*screw, diameter, side)) {
            const MetricScrew& better = nearestThread(diameter, side);
            geo::GeometryError error(geo::GeometryErrorCode::invalidInput,
                                     "thread: the face does not fit " + size, "threadSize");
            error.withNumber("diameter", diameter);
            error.withNumber("suggestedNominal", better.nominal);
            error.withNumber("fits", threadFits(better, diameter, side) ? 1.0 : 0.0);
            error.withNumber("nut", side == ThreadSide::nut ? 1.0 : 0.0);
            throw error;
        }
        geo::ThreadToolSpec spec;
        spec.base = face.base;
        spec.axis = face.axis;
        spec.radius = face.radius;
        spec.length = face.length;
        spec.nominal = screw->nominal;
        spec.pitch = screw->pitch;
        spec.clearance = valueOf(input.params, "clearance");
        spec.outside = face.outside;
        const geo::NamedSolid tool = context.kernel.makeThreadTool(spec);
        const geo::NamedSolid whole{body.solid, body.faces};
        geo::NamedSolid made = context.kernel.boolean(geo::BooleanOp::subtract, whole, {tool}, 0.0);
        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"thread", {params.at("clearance")}};
    }

    bool passesOnNames() const override { return true; }
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
    // The clearance is a fit, not a size of the body.
    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeThreadType() {
    return std::make_unique<ThreadType>();
}
} // namespace detail

} // namespace fission::features
