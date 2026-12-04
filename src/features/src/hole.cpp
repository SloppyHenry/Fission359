// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Drilling a hole (AP-2.7b): one flat face of the one input body, the place of the hole on it
// (u, v in the face's own sketch plane) and the sizes. The kernel builds the cutting tool and
// subtracts it; the result keeps the names of the body.

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

// A body and its single "face" reference.
const FeatureOutput& bodyOf(const ExecuteInput& input, const char* type) {
    if (input.inputs.size() != 1) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 std::string(type) + ": needs exactly one body");
    }
    return input.inputs.front();
}

std::vector<std::uint32_t> facesOf(const ExecuteInput& input, const char* slot, const char* type,
                                   std::size_t most) {
    const auto picked = input.refs.find(slot);
    if (picked == input.refs.end() || picked->second.empty() || picked->second.size() > most) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 std::string(type) + ": needs the reference '" + slot + "'");
    }
    std::vector<std::uint32_t> ids;
    for (const ResolvedRef& ref : picked->second) {
        ids.push_back(ref.id);
    }
    return ids;
}

FeatureResult resultOf(const ExecuteInput& input, geo::NamedSolid made) {
    FeatureResult result;
    result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                              std::move(made.faces), std::move(made.history)});
    return result;
}

std::optional<FeatureIssue> outOfRange(const char* name) {
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = name;
    return issue;
}

std::optional<geo::HoleKind> kindOf(const std::string& word) {
    if (word == "plain") {
        return geo::HoleKind::plain;
    }
    if (word == "counterbore") {
        return geo::HoleKind::counterbore;
    }
    if (word == "countersink") {
        return geo::HoleKind::countersink;
    }
    if (word == "nutTrap") {
        return geo::HoleKind::nutTrap;
    }
    return std::nullopt;
}

class HoleType final : public FeatureType {
public:
    std::string_view id() const override { return "hole"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        // `u` and `v` place the hole on the face, in the plane of its sketch (the face's centre
        // is (0, 0)); the sizes are the hole's and its head's.
        return {{"u", QuantityKind::length, "0"},
                {"v", QuantityKind::length, "0"},
                {"diameter", QuantityKind::length, "3.4"},
                {"depth", QuantityKind::length, "10"},
                {"headDiameter", QuantityKind::length, "0"},
                {"headDepth", QuantityKind::length, "0"},
                {"nutWidth", QuantityKind::length, "0"},
                {"nutDepth", QuantityKind::length, "0"},
                // What the printer takes away from a hole (AP-2.7f): added to the diameter, the
                // head diameter and the nut width. 0 = the table sizes as they are.
                {"correction", QuantityKind::length, "0"},
                // Where the grips stand (AP-2.7g): the middle of the face (u = v = 0), the way
                // out of the body and the two ways along the face. Set when the step is made, not
                // shown (all 0 = no grips).
                {"anchorX", QuantityKind::length, "0"},
                {"anchorY", QuantityKind::length, "0"},
                {"anchorZ", QuantityKind::length, "0"},
                {"anchorDx", QuantityKind::plain, "0"},
                {"anchorDy", QuantityKind::plain, "0"},
                {"anchorDz", QuantityKind::plain, "0"},
                {"anchorUx", QuantityKind::plain, "0"},
                {"anchorUy", QuantityKind::plain, "0"},
                {"anchorUz", QuantityKind::plain, "0"},
                {"anchorVx", QuantityKind::plain, "0"},
                {"anchorVy", QuantityKind::plain, "0"},
                {"anchorVz", QuantityKind::plain, "0"}};
    }

    std::vector<TextFieldSpec> texts() const override { return {{"kind", "plain"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue = requirePositive(params, {"diameter", "depth"})) {
            return issue;
        }
        if (const double correction = valueOf(params, "correction");
            !(correction >= 0.0 && correction <= 2.0)) {
            return outOfRange("correction");
        }
        // The head and nut measures count only when they are set (the word `kind` says which);
        // the kernel refuses the combinations that do not fit (requireFitting).
        const double diameter = valueOf(params, "diameter");
        if (const double headDiameter = valueOf(params, "headDiameter");
            headDiameter > 0.0 && !(headDiameter > diameter)) {
            return outOfRange("headDiameter");
        }
        if (const double nutWidth = valueOf(params, "nutWidth");
            nutWidth > 0.0 && !(valueOf(params, "nutDepth") > 0.0)) {
            return outOfRange("nutDepth");
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const FeatureOutput& body = bodyOf(input, "hole");
        const std::uint32_t faceId = facesOf(input, "face", "hole", 1).front();
        const std::string kindWord = textOf(input.feature, "kind", "plain");
        const std::optional<geo::HoleKind> kind = kindOf(kindWord);
        if (!kind) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "hole: unknown kind '" + kindWord + "'");
        }
        // The plane of the face, worked out from the face itself, so the hole follows the body.
        const geo::FlatFace face = context.kernel.flatFace(body.solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        geo::HoleToolSpec spec;
        spec.kind = *kind;
        const double correction = valueOf(input.params, "correction");
        spec.diameter = valueOf(input.params, "diameter") + correction;
        spec.depth = valueOf(input.params, "depth");
        // The head and the nut pocket grow with the hole, when they are there at all.
        const auto corrected = [&](const char* name) {
            const double size = valueOf(input.params, name);
            return size > 0.0 ? size + correction : size;
        };
        spec.headDiameter = corrected("headDiameter");
        spec.headDepth = valueOf(input.params, "headDepth");
        spec.nutWidth = corrected("nutWidth");
        spec.nutDepth = valueOf(input.params, "nutDepth");
        spec.at = plane.toWorld({valueOf(input.params, "u"), valueOf(input.params, "v")});
        spec.up = face.normal;
        const geo::NamedSolid tool = context.kernel.makeHoleTool(spec);
        const geo::NamedSolid whole{body.solid, body.faces};
        return resultOf(input,
                        context.kernel.boolean(geo::BooleanOp::subtract, whole, {tool}, 0.0));
    }

    Description describe(const ResolvedParams& params) const override {
        return {"hole", {params.at("diameter"), params.at("depth")}};
    }

    bool passesOnNames() const override { return true; }
    // A ring of grips for the diameter around the hole and an arrow for the depth at its bottom
    // (UX 2.2). They stand where the hole was put; without that place there are none.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const auto vector = [&](const char* x, const char* y, const char* z) {
            return geo::Point3d{valueOf(params, x), valueOf(params, y), valueOf(params, z)};
        };
        const geo::Point3d out = vector("anchorDx", "anchorDy", "anchorDz");
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const geo::Point3d from = vector("anchorX", "anchorY", "anchorZ");
        const geo::Point3d along = vector("anchorUx", "anchorUy", "anchorUz");
        const geo::Point3d across = vector("anchorVx", "anchorVy", "anchorVz");
        const double u = valueOf(params, "u");
        const double v = valueOf(params, "v");
        const geo::Point3d centre{from.x + u * along.x + v * across.x,
                                  from.y + u * along.y + v * across.y,
                                  from.z + u * along.z + v * across.z};
        const double depth = valueOf(params, "depth");
        const double radius = 0.5 * (valueOf(params, "diameter") + valueOf(params, "correction"));
        std::vector<HandleSpec> grips;
        // The hole goes into the body: the arrow points that way and stands on the bottom.
        grips.push_back(makeHandle(
            "depth", HandleKind::distance,
            {centre.x - depth * out.x, centre.y - depth * out.y, centre.z - depth * out.z},
            {-out.x, -out.y, -out.z}, depth));
        for (const geo::Point3d& way : {along, across}) {
            for (const double side : {1.0, -1.0}) {
                // The edge of the hole moves half as far as the diameter grows.
                grips.push_back(
                    makeHandle("diameter", HandleKind::distance,
                               {centre.x + side * radius * way.x, centre.y + side * radius * way.y,
                                centre.z + side * radius * way.z},
                               {side * way.x, side * way.y, side * way.z}, radius, 0.5));
            }
        }
        return grips;
    }
    // `u` and `v` place the hole, they are no sizes of it.
    std::vector<std::string> sizeParameters() const override {
        return {"diameter", "depth", "headDiameter", "headDepth", "nutWidth", "nutDepth"};
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeHoleType() {
    return std::make_unique<HoleType>();
}
} // namespace detail

} // namespace fission::features
