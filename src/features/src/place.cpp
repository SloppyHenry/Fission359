// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Puts a part where the person moved it (ADR-0010 point 3, ADR-0011): a body made by a step that
// makes several bodies (a split) cannot be moved through that step, so each part gets a step of
// its own that moves it by the values x, y and z (mm). It can also be turned by rotX, rotY and
// rotZ: about the point `anchorX`, `anchorY`, `anchorZ` of the body as it comes in (before it is
// moved), which is written when the step is first turned (the middle of its box) and no value to
// type. That is how a body whose last step has no turn of its own is laid down for printing
// (AP-3.6). A step without these values (older files) only moves.

#include <cstddef>
#include <memory>

#include "fission/features/builtin.h"
#include "fission/geo/rotation.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

class PlaceType final : public FeatureType {
public:
    std::string_view id() const override { return "place"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> own{{"x", QuantityKind::length, "0"},
                                   {"y", QuantityKind::length, "0"},
                                   {"z", QuantityKind::length, "0"}};
        for (const char* name : {"anchorX", "anchorY", "anchorZ"}) {
            own.push_back({name, QuantityKind::length, "0", true});
        }
        for (ParamSpec& turn : turnParameters()) {
            own.push_back(std::move(turn));
        }
        return own;
    }

    std::optional<FeatureIssue> validate(const ResolvedParams&) const override {
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "place: needs exactly one body");
        }
        const FeatureOutput& part = input.inputs.front();
        const geo::Point3d way{valueOf(input.params, "x"), valueOf(input.params, "y"),
                               valueOf(input.params, "z")};
        const geo::Point3d centre = bodyCentre(input.params);
        if (part.isFree()) {
            if (context.meshKernel == nullptr) {
                throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                         "place: there is no mesh kernel");
            }
            FeatureResult result;
            FeatureOutput output;
            output.body = input.feature.outputs.at(0);
            output.mesh = context.meshKernel->transformed(part.mesh, *movement(input.params));
            result.outputs.push_back(std::move(output));
            return result;
        }
        geo::NamedSolid moved = turnedBody(
            input, context, context.kernel.translate({part.solid, part.faces}, way), centre);
        FeatureResult result;
        result.outputs.push_back(
            {input.feature.outputs.at(0), std::move(moved.solid), std::move(moved.faces)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        const Description moved{"place", {params.at("x"), params.at("y"), params.at("z")}};
        if (turnOf(params).isZero()) {
            return moved;
        }
        return {"place.turned",
                {params.at("rotX"), params.at("rotY"), params.at("rotZ"), params.at("x"),
                 params.at("y"), params.at("z")}};
    }

    geo::Point3d bodyCentre(const ResolvedParams& params) const override {
        return {valueOf(params, "x") + valueOf(params, "anchorX"),
                valueOf(params, "y") + valueOf(params, "anchorY"),
                valueOf(params, "z") + valueOf(params, "anchorZ")};
    }

    // First moved, then turned about `bodyCentre`.
    std::optional<geo::Transform3> movement(const ResolvedParams& params) const override {
        const geo::Point3d way{valueOf(params, "x"), valueOf(params, "y"), valueOf(params, "z")};
        const geo::Angles angles = turnOf(params);
        geo::Transform3 move;
        move.t = way;
        if (!angles.isZero()) {
            const geo::Matrix3 turn = geo::rotationOf(angles);
            for (std::size_t row = 0; row < 3; ++row) {
                for (std::size_t column = 0; column < 3; ++column) {
                    move.r[row][column] = turn.m[row][column];
                }
            }
            const geo::Point3d centre = bodyCentre(params);
            const geo::Point3d moved =
                turn.apply({way.x - centre.x, way.y - centre.y, way.z - centre.z});
            move.t = {centre.x + moved.x, centre.y + moved.y, centre.z + moved.z};
        }
        return move;
    }

    bool passesOnNames() const override { return true; }

    std::vector<std::string> sizeParameters() const override { return {}; }

    bool acceptsFreeBodies() const override { return true; }

    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makePlaceType() {
    return std::make_unique<PlaceType>();
}
} // namespace detail

} // namespace fission::features
