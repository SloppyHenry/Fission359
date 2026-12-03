// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The fit assistant (AP-3.3): the faces of the receiving part (a hole, a groove, the inside of a
// lid) get air, so that the other part fits in. "Play" is air per side. The faces move away from
// the material by play x factor of the kind (loose, snap, press, turn); a negative factor (press
// fit) makes the opening smaller. The plug stays exactly as designed. The work is the face offset
// of the kernel (AP-2.4e); the result keeps the names of the body.

#include <cmath>
#include <memory>
#include <string>

#include "fission/features/builtin.h"
#include "fission/features/fit_tables.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

class FitType final : public FeatureType {
public:
    std::string_view id() const override { return "fit"; }
    int version() const override { return 1; }

    // The play s per side; the kind says how much of it the part gets.
    std::vector<ParamSpec> parameters() const override {
        return {{"clearance", QuantityKind::length, "0.2"}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"fitKind", "snap"}}; }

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
                                     "fit: needs exactly one body");
        }
        const auto picked = input.refs.find("faces");
        if (picked == input.refs.end() || picked->second.empty()) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "fit: needs the reference 'faces'");
        }
        const FitKind* kind = findFitKind(textOf(input.feature, "fitKind", "snap"));
        if (kind == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "fit: unknown kind",
                                     "fitKind");
        }
        const FeatureOutput& body = input.inputs.front();
        const geo::NamedSolid whole{body.solid, body.faces};
        // Air means the material moves away: the face goes against the way it looks out.
        const double distance = -kind->factor * valueOf(input.params, "clearance");
        geo::NamedSolid made = whole;
        if (std::abs(distance) > 1e-9) {
            std::vector<std::uint32_t> ids;
            for (const ResolvedRef& ref : picked->second) {
                ids.push_back(ref.id);
            }
            made = context.kernel.offsetFaces(whole, ids, distance);
        }
        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"fit", {params.at("clearance")}};
    }

    bool passesOnNames() const override { return true; }
    // The play is typed or taken from the profile; there is no place for a grip.
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
    // The play is a fit, not a size of the body.
    std::vector<std::string> sizeParameters() const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeFitType() {
    return std::make_unique<FitType>();
}
} // namespace detail

} // namespace fission::features
