// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Puts a part on a face, a straight edge or a tip of another body (ADR-0017): the part is moved and
// turned so that its docking point meets the place, its Z axis away from the body. The other body
// is only looked at. The place is worked out from the body every time, so the part follows it.

#include <cmath>
#include <memory>
#include <string>

#include "fission/core/docking.h"
#include "fission/features/builtin.h"
#include "fission/geo/pattern.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

class DockType final : public FeatureType {
public:
    std::string_view id() const override { return kDockType; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return {{"away", QuantityKind::length, "0"},
                {"along", QuantityKind::length, "0"},
                {"across", QuantityKind::length, "0"},
                {"turn", QuantityKind::angle, "0"},
                // The docking point in the part's own coordinates.
                {"fromX", QuantityKind::length, "0", true},
                {"fromY", QuantityKind::length, "0", true},
                {"fromZ", QuantityKind::length, "0", true}};
    }

    // `middle` or `start`: the middle of an edge or tip, or its lower end.
    std::vector<TextFieldSpec> texts() const override { return {{"anchor", "middle"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        for (const auto& [name, quantity] : params) {
            if (!std::isfinite(quantity.value)) {
                FeatureIssue issue;
                issue.code = FeatureIssueCode::parameterOutOfRange;
                issue.subject = name;
                return issue;
            }
        }
        return std::nullopt;
    }

    std::optional<std::size_t> refInput(const Feature&, const std::string&,
                                        std::size_t) const override {
        return std::size_t{1};
    }

    bool acceptsFreeBodies() const override { return true; }
    // The body docked to needs faces and edges that can be found again.
    bool acceptsFreeInput(std::size_t input) const override { return input == 0; }

    bool passesOnNames() const override { return true; }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto target = input.refs.find(std::string(kDockSlot));
        if (input.inputs.size() != 2 || target == input.refs.end() || target->second.empty()) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "dock: needs a part and a place", std::string(kDockSlot));
        }
        const FeatureOutput& part = input.inputs[0];
        const FeatureOutput& body = input.inputs[1];
        const DockFrame frame =
            dockFrame(context.kernel, body.solid, body.faces, target->second.front());
        const geo::Transform3 way = transformOf(frame, input);

        FeatureResult result;
        FeatureOutput output;
        output.body = input.feature.outputs.at(0);
        if (part.isFree()) {
            if (context.meshKernel == nullptr) {
                throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                         "dock: there is no mesh kernel");
            }
            output.mesh = context.meshKernel->transformed(part.mesh, way);
        } else {
            geo::NamedSolid moved = context.kernel.transformed({part.solid, part.faces}, way);
            output.solid = std::move(moved.solid);
            output.faces = std::move(moved.faces);
        }
        result.outputs.push_back(std::move(output));
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"dock", {params.at("away"), params.at("turn")}};
    }

    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }

private:
    static geo::Transform3 transformOf(const DockFrame& frame, const ExecuteInput& input) {
        const double turn = valueOf(input.params, "turn") / geo::kDegrees;
        const double c = std::cos(turn);
        const double s = std::sin(turn);
        double along = valueOf(input.params, "along");
        if (textOf(input.feature, "anchor", "middle") == "start") {
            along -= frame.length / 2.0;
        }
        const double across = valueOf(input.params, "across");
        const double away = valueOf(input.params, "away");
        const auto column = [&](double onSide, double onAcross) {
            return geo::Point3d{onSide * frame.side.x + onAcross * frame.across.x,
                                onSide * frame.side.y + onAcross * frame.across.y,
                                onSide * frame.side.z + onAcross * frame.across.z};
        };
        const geo::Point3d columns[3] = {column(c, s), column(-s, c), frame.out};
        geo::Transform3 way;
        for (int i = 0; i < 3; ++i) {
            way.r[0][i] = columns[i].x;
            way.r[1][i] = columns[i].y;
            way.r[2][i] = columns[i].z;
        }
        const geo::Point3d from =
            geo::apply(way, {valueOf(input.params, "fromX"), valueOf(input.params, "fromY"),
                             valueOf(input.params, "fromZ")});
        const geo::Point3d shift = column(along, across);
        way.t = {frame.at.x + shift.x + away * frame.out.x - from.x,
                 frame.at.y + shift.y + away * frame.out.y - from.y,
                 frame.at.z + shift.z + away * frame.out.z - from.z};
        return way;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeDockType() {
    return std::make_unique<DockType>();
}
} // namespace detail

} // namespace fission::features
