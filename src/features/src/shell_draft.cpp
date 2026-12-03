// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Hollowing and draft (AP-2.6). Both take one body and faces as persistent references (ADR-0003)
// and give back one body that carries the names of its input.

#include <algorithm>
#include <cmath>
#include <memory>

#include "fission/core/datum_ref.h"
#include "fission/features/builtin.h"
#include "fission/features/draft_neutral.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

std::vector<std::uint32_t> idsOf(const ExecuteInput& input, const char* slot) {
    std::vector<std::uint32_t> ids;
    const auto picked = input.refs.find(slot);
    if (picked != input.refs.end()) {
        for (const ResolvedRef& ref : picked->second) {
            ids.push_back(ref.id);
        }
    }
    return ids;
}

std::size_t countOf(const Feature& feature, const char* slot) {
    const auto found = feature.refs.find(slot);
    return found == feature.refs.end() ? 0 : found->second.size();
}

// --- hollowing ----------------------------------------------------------------------------

// A hollow body whose faces have different walls (AP-2.6c): the cavity is the body with every face
// moved inwards by its own wall (open faces moved outwards, past the end of the body), cut out of
// the body. Only believed when the result is one valid body whose wall volume fits the areas and
// walls (a quarter either way), else "unsure": nothing is returned.
geo::NamedSolid hollowWithWalls(const geo::GeometryKernel& kernel, const geo::NamedSolid& whole,
                                const std::vector<std::uint32_t>& open,
                                const std::vector<std::uint32_t>& thick, double wall,
                                double otherWall, const std::string& prefix) {
    const auto unsure = [](const char* detail) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 std::string("hollow: ") + detail, "unsure");
    };
    const auto wallOf = [&](std::uint32_t id) {
        return std::find(thick.begin(), thick.end(), id) != thick.end() ? otherWall : wall;
    };
    const geo::SolidReport before = kernel.measure(whole.solid);
    const geo::BodySignatures looks = kernel.signatures(whole.solid);
    const double thinnest =
        std::min({before.boxMax.x - before.boxMin.x, before.boxMax.y - before.boxMin.y,
                  before.boxMax.z - before.boxMin.z});
    const double biggest = std::max(wall, otherWall);
    if (!(biggest <= 0.25 * thinnest)) {
        geo::GeometryError error(geo::GeometryErrorCode::invalidInput,
                                 "hollow: the wall is too thick", "thickness");
        error.withNumber("given", biggest).withNumber("thinnest", thinnest);
        throw error;
    }
    double wallVolume = 0.0;
    for (const geo::ElementSignature& face : looks.faces) {
        if (std::find(open.begin(), open.end(), face.id) == open.end()) {
            wallVolume += face.size * wallOf(face.id);
        }
    }
    geo::NamedSolid inner = whole;
    for (const geo::NamedFace& face : whole.faces) {
        const bool isOpen = std::find(open.begin(), open.end(), face.faceId) != open.end();
        const auto now = std::find_if(inner.faces.begin(), inner.faces.end(),
                                      [&](const geo::NamedFace& f) { return f.role == face.role; });
        if (now == inner.faces.end()) {
            unsure("a face went missing");
        }
        inner =
            kernel.offsetFace(inner, now->faceId, isOpen ? biggest + 2.0 : -wallOf(face.faceId));
    }
    for (geo::NamedFace& face : inner.faces) {
        face.role = prefix + "[" + face.role + "]";
    }
    geo::NamedSolid made = kernel.boolean(geo::BooleanOp::subtract, whole, {inner});
    const geo::SolidReport after = kernel.measure(made.solid);
    // What is left is the wall: about the area of each wall face times its thickness.
    if (!after.valid || !(after.volume > 0.0) || after.volume >= before.volume ||
        after.volume < 0.75 * wallVolume || after.volume > 1.25 * wallVolume) {
        unsure("the walls do not add up");
    }
    return made;
}

class ShellType final : public FeatureType {
public:
    std::string_view id() const override { return "shell"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        // Where the grip stands: a point on the first open face and the way into the body (all 0 =
        // no grip). Set when the step is made; the person does not edit them (they are not shown).
        // `wallThickness`: the wall of the faces in `wallFaces` (0: the same as `thickness`).
        std::vector<ParamSpec> own{{"thickness", QuantityKind::length, "2"},
                                   {"wallThickness", QuantityKind::length, "0"}};
        for (const char* name : {"anchorX", "anchorY", "anchorZ"}) {
            own.push_back({name, QuantityKind::length, "0"});
        }
        for (const char* name : {"anchorDx", "anchorDy", "anchorDz"}) {
            own.push_back({name, QuantityKind::plain, "0"});
        }
        return own;
    }

    // "side": "inside" makes the wall inside the body, "outside" around it.
    std::vector<TextFieldSpec> texts() const override { return {{"side", "inside"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (const auto issue = requirePositive(params, {"thickness"})) {
            return issue;
        }
        const double other = valueOf(params, "wallThickness");
        if (!std::isfinite(other) || other < 0.0) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "wallThickness";
            return issue;
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.inputs.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "shell: needs exactly one body");
        }
        const double otherWall = valueOf(input.params, "wallThickness");
        const std::vector<std::uint32_t> thick = idsOf(input, "wallFaces");
        if (!thick.empty() && otherWall > 0.0) {
            if (textOf(input.feature, "side", "inside") == "outside") {
                throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                         "shell: walls per face are made inside only", "side");
            }
            const FeatureOutput& body = input.inputs.front();
            geo::NamedSolid made = hollowWithWalls(
                context.kernel, {body.solid, body.faces}, idsOf(input, "openFaces"), thick,
                valueOf(input.params, "thickness"), otherWall, elementName(input.feature, "inner"));
            FeatureResult result;
            result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                      std::move(made.faces), std::move(made.history)});
            return result;
        }
        const FeatureOutput& body = input.inputs.front();
        const geo::NamedSolid whole{body.solid, body.faces};
        const bool outside = textOf(input.feature, "side", "inside") == "outside";
        geo::NamedSolid made = context.kernel.hollow(whole, idsOf(input, "openFaces"),
                                                     valueOf(input.params, "thickness"), outside,
                                                     elementName(input.feature, "inner"));
        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"shell", {Quantity{0.0, {}}, params.at("thickness")}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        return {"shell",
                {Quantity{double(countOf(feature, "openFaces")), {}}, params.at("thickness")}};
    }

    bool passesOnNames() const override { return true; }

    // The grip sits as deep inside as the wall is thick; dragging it makes the wall thicker.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const geo::Point3d way{valueOf(params, "anchorDx"), valueOf(params, "anchorDy"),
                               valueOf(params, "anchorDz")};
        const double length = std::hypot(way.x, way.y, way.z);
        if (!(length > 0.5)) {
            return {};
        }
        const double thickness = valueOf(params, "thickness");
        const geo::Point3d unit{way.x / length, way.y / length, way.z / length};
        const geo::Point3d spot{valueOf(params, "anchorX"), valueOf(params, "anchorY"),
                                valueOf(params, "anchorZ")};
        return {makeHandle(
            "thickness", HandleKind::distance,
            {spot.x + unit.x * thickness, spot.y + unit.y * thickness, spot.z + unit.z * thickness},
            unit, thickness)};
    }

    std::vector<std::string> sizeParameters() const override { return {"thickness"}; }
};

// --- draft --------------------------------------------------------------------------------

class DraftType final : public FeatureType {
public:
    std::string_view id() const override { return "draft"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        // The neutral plane: a point on it and the way the mould is pulled (set when the step is
        // made). A face or a helper plane named by the step takes their place (draft_neutral.h).
        std::vector<ParamSpec> own{{"angle", QuantityKind::angle, "3"}};
        for (const char* name : {"neutralX", "neutralY", "neutralZ"}) {
            own.push_back({name, QuantityKind::length, "0"});
        }
        own.push_back({"pullX", QuantityKind::plain, "0"});
        own.push_back({"pullY", QuantityKind::plain, "0"});
        own.push_back({"pullZ", QuantityKind::plain, "1"});
        return own;
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        const double angle = valueOf(params, "angle");
        if (!std::isfinite(angle) || angle == 0.0) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = "angle";
            return issue;
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const std::vector<std::uint32_t> faces = idsOf(input, "faces");
        if (input.inputs.size() != 1 || faces.empty()) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "draft: needs one body and the reference 'faces'");
        }
        const FeatureOutput& body = input.inputs.front();
        const geo::NamedSolid whole{body.solid, body.faces};
        if (datumRefOf(input.feature) != nullptr && input.datum == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "draft: the helper plane is not there",
                                     std::string(kDatumSlot));
        }
        const std::vector<std::uint32_t> flat = idsOf(input, kNeutralSlot.data());
        const DraftNeutral neutral =
            draftNeutral(context.kernel, body.solid, input.params, input.datum,
                         flat.empty() ? std::nullopt : std::optional<std::uint32_t>(flat.front()));
        geo::NamedSolid made = context.kernel.draftFaces(whole, faces, neutral.point, neutral.pull,
                                                         valueOf(input.params, "angle"));
        FeatureResult result;
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                                  std::move(made.faces), std::move(made.history)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"draft", {Quantity{0.0, {}}, params.at("angle")}};
    }

    Description describeStep(const Feature& feature, const ResolvedParams& params) const override {
        return {"draft", {Quantity{double(countOf(feature, "faces")), {}}, params.at("angle")}};
    }

    bool passesOnNames() const override { return true; }
    // The arc grip for the angle stands on a face of the body, which the values do not know: the
    // interface places it from the geometry.
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeShellType() {
    return std::make_unique<ShellType>();
}
std::unique_ptr<const core::FeatureType> makeDraftType() {
    return std::make_unique<DraftType>();
}
} // namespace detail

DraftNeutral draftNeutral(const geo::GeometryKernel& kernel, const geo::Solid& body,
                          const core::ResolvedParams& params, const core::SketchPlane* datum,
                          std::optional<std::uint32_t> face) {
    const auto at = [&](const char* x, const char* y, const char* z) {
        return geo::Point3d{valueOf(params, x), valueOf(params, y), valueOf(params, z)};
    };
    if (datum != nullptr) {
        const geo::Point3d point = datum->origin();
        geo::Point3d pull = datum->normal();
        const geo::Bounds box = kernel.bounds(body);
        const double towards = (0.5 * (box.min.x + box.max.x) - point.x) * pull.x +
                               (0.5 * (box.min.y + box.max.y) - point.y) * pull.y +
                               (0.5 * (box.min.z + box.max.z) - point.z) * pull.z;
        if (towards < -1e-9) {
            pull = {-pull.x, -pull.y, -pull.z};
        }
        return {point, pull};
    }
    if (face) {
        const geo::BodySignatures looks = kernel.signatures(body);
        if (*face < 1 || *face > looks.faces.size() ||
            looks.faces[*face - 1].shape != geo::SignatureShape::plane) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "draft: the neutral face is not flat",
                                     std::string(kNeutralSlot));
        }
        const geo::FaceAnchor anchor = kernel.faceAnchor(body, *face);
        return {anchor.point, {-anchor.way.x, -anchor.way.y, -anchor.way.z}};
    }
    geo::Point3d pull = at("pullX", "pullY", "pullZ");
    const double length = std::hypot(pull.x, pull.y, pull.z);
    if (length > 1e-9) {
        pull = {pull.x / length, pull.y / length, pull.z / length};
    }
    return {at("neutralX", "neutralY", "neutralZ"), pull};
}

} // namespace fission::features
