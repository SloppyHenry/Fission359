// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/features/picture_relief.h"
#include "fission/geo/error.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr const char* kShape = "derived.shape";
constexpr const char* kRatio = "derived.ratio";
constexpr const char* kContent = "derived.content";
// Only there when the relief lies on a face of a body: 0 = raised, 1 = engraved.
constexpr const char* kEngraved = "derived.engraved";

double numberOf(const ResolvedParams& params, const char* name, double fallback) {
    const auto found = params.find(name);
    return found != params.end() ? found->second.value : fallback;
}

bool liesOnFace(const ResolvedParams& params) {
    return params.contains(kEngraved);
}

// The spec as far as the values say; the word `invert` is added by `execute`.
ReliefSpec specOf(const ResolvedParams& params) {
    ReliefSpec spec;
    spec.shape = static_cast<ReliefShape>(static_cast<int>(numberOf(params, kShape, 0.0)));
    spec.width = valueOf(params, "width");
    spec.minThickness = valueOf(params, "minThickness");
    spec.maxThickness = valueOf(params, "maxThickness");
    spec.frameWidth = valueOf(params, "frameWidth");
    spec.contrast = valueOf(params, "contrast");
    spec.gamma = valueOf(params, "gamma");
    spec.radius = valueOf(params, "radius");
    spec.spacing = valueOf(params, "pointSpacing");
    if (numberOf(params, kEngraved, 0.0) > 0.5) { // only its depth counts
        spec.minThickness = 0.0;
        spec.frameWidth = 0.0;
    }
    return spec;
}

double ratioOf(const ResolvedParams& params) {
    return numberOf(params, kRatio, 1.0);
}

FeatureIssue outOfRange(const char* name) {
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = name;
    return issue;
}

// A picture as a relief or a lithophane (AP-4.6): the brightness becomes thickness. The picture is
// a file in the project, named in the word `asset`; `shape` says how the relief is bent,
// `invert` ("true": dark is thick, as a lithophane needs it) and `use` ("relief" or
// "lithophane") what it is for. The proportions are always those of the picture (rule 11). The
// result is a free-form body (ADR-0015).
//
// With one input body and the reference "face" the relief lies on that flat face (AP-4.6d): `side`
// says whether it is "raised" or "engraved", `u`, `v` (the middle of the picture, in the plane of
// a sketch on the face, as for a hole) and `turn` where. It is always flat then, is cut off at the
// rim of the face, and x, y, z and the turns of a free-standing relief are not used.
class HeightmapType final : public FeatureType {
public:
    std::string_view id() const override { return "heightmap"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> all =
            withPlace({{"width", QuantityKind::length, "100"},
                       {"radius", QuantityKind::length, "40"},
                       {"minThickness", QuantityKind::length, "0"},
                       {"maxThickness", QuantityKind::length, "2"},
                       {"frameWidth", QuantityKind::length, "0"},
                       {"contrast", QuantityKind::plain, "1"},
                       {"gamma", QuantityKind::plain, "1"},
                       {"pointSpacing", QuantityKind::length, "0.2", true}});
        all.push_back({"u", QuantityKind::length, "0"});
        all.push_back({"v", QuantityKind::length, "0"});
        all.push_back({"turn", QuantityKind::angle, "0"});
        return all;
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"asset", ""},
                {"shape", "flat"},
                {"invert", "false"},
                {"use", "relief"},
                {"side", "raised"}};
    }

    bool draftable() const override { return true; }

    void addDerived(const Feature& feature, const AssetMap& assets,
                    ResolvedParams& params) const override {
        const auto put = [&params](const char* name, double value) {
            params[name] = Quantity{value, dimensionOf(QuantityKind::plain)};
        };
        if (!feature.inputs.empty()) {
            put(kShape, static_cast<double>(ReliefShape::flat));
            put(kEngraved, textOf(feature, "side", "raised") == "engraved" ? 1.0 : 0.0);
        } else if (const auto shape = parseReliefShape(textOf(feature, "shape", "flat"))) {
            put(kShape, static_cast<double>(*shape));
        }
        const auto file = assets.find(textOf(feature, "asset", ""));
        if (file == assets.end()) {
            return;
        }
        if (const auto size = pictureSize(*file->second)) {
            put(kRatio, static_cast<double>(size->height) / size->width);
        }
        // A file of the same name can hold another picture later (import, undo, import again).
        std::uint64_t hash = 14695981039346656037U; // FNV-1a
        for (const std::uint8_t byte : *file->second) {
            hash = (hash ^ byte) * 1099511628211U;
        }
        put(kContent, static_cast<double>(hash >> 11U)); // 53 bits: exact as a double
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue = requirePositive(
                params, {"width", "radius", "maxThickness", "contrast", "gamma", "pointSpacing"})) {
            return issue;
        }
        for (const char* name : {"minThickness", "frameWidth"}) {
            const double value = valueOf(params, name);
            if (!std::isfinite(value) || value < 0.0) {
                return outOfRange(name);
            }
        }
        const ReliefSpec spec = specOf(params);
        if (spec.maxThickness < spec.minThickness) {
            return outOfRange("maxThickness");
        }
        if (spec.shape != ReliefShape::cylinder && spec.width - 2.0 * spec.frameWidth < 1.0) {
            return outOfRange(spec.width < 1.0 ? "width" : "frameWidth");
        }
        const ReliefSize size = reliefSize(spec, ratioOf(params));
        // Bent, the two ends must not meet; the dome is at most half a sphere.
        double smallest = 0.0;
        if (spec.shape == ReliefShape::curved) {
            smallest = size.width / (2.0 * std::numbers::pi * 0.95);
        } else if (spec.shape == ReliefShape::sphere) {
            smallest = std::hypot(size.width, size.height) / std::numbers::pi;
        }
        if (spec.radius < smallest) {
            FeatureIssue issue = outOfRange("radius");
            issue.numbers["minRadius"] = smallest;
            return issue;
        }
        return std::nullopt;
    }

    std::optional<FeatureIssue> hint(const ResolvedParams& params) const override {
        const ReliefPlan plan = planRelief(specOf(params), ratioOf(params));
        if (!plan.coarser) {
            return std::nullopt;
        }
        FeatureIssue issue;
        issue.code = FeatureIssueCode::detailReduced;
        issue.numbers["spacing"] = plan.spacing;
        return issue;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "heightmap: there is no mesh kernel");
        }
        if (!input.params.contains(kShape)) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "heightmap: unknown shape", "shape");
        }
        const std::string name = textOf(input.feature, "asset", "");
        const auto file =
            context.assets != nullptr ? context.assets->find(name) : AssetMap::const_iterator();
        if (context.assets == nullptr || file == context.assets->end()) {
            throw geo::GeometryError(geo::GeometryErrorCode::importUnreadable,
                                     "heightmap: the embedded file " + name + " is missing");
        }
        const std::optional<BrightPicture> picture = readPicture(*file->second);
        if (!picture) {
            throw geo::GeometryError(geo::GeometryErrorCode::importUnreadable,
                                     "heightmap: " + name + " is not a usable picture");
        }
        ReliefSpec spec = specOf(input.params);
        spec.darkIsThick = textOf(input.feature, "invert", "false") == "true";
        const double ratio = static_cast<double>(picture->height) / picture->width;
        // While something is dragged a coarse grid keeps up with the hand.
        const bool draft = input.params.contains(std::string(core::kDraftParameter));
        const ReliefPlan plan =
            planRelief(spec, ratio, draft ? kMaxDraftTriangles : kMaxReliefTriangles);
        const ReliefGrid grid = reliefGrid(*picture, spec, plan, context.cancel);
        if (liesOnFace(input.params)) {
            return onFace(input, context, grid, spec, ratio);
        }
        geo::TriangleSoup soup = reliefTriangles(grid, spec, ratio, context.cancel);
        if (soup.indices.empty()) { // also when asked to stop: the recompute then drops the error
            throw geo::GeometryError(geo::GeometryErrorCode::emptyResult,
                                     "heightmap: no thickness anywhere", "picture");
        }
        const geo::Point3d move{valueOf(input.params, "x"), valueOf(input.params, "y"),
                                valueOf(input.params, "z")};
        const geo::Angles turn = turnOf(input.params);
        const geo::Point3d centre = bodyCentre(input.params);
        for (geo::Point3d& p : soup.positions) {
            p = {p.x + move.x, p.y + move.y, p.z + move.z};
            if (!turn.isZero()) {
                p = geo::rotatedAbout(p, centre, turn);
            }
        }
        FeatureResult result;
        FeatureOutput output;
        output.body = input.feature.outputs.at(0);
        output.mesh = context.meshKernel->fromTriangles(soup);
        result.outputs.push_back(std::move(output));
        return result;
    }

    // The relief on (or in) the face the step names, worked out from the face as it is now.
    static FeatureResult onFace(const ExecuteInput& input, const ExecuteContext& context,
                                const ReliefGrid& grid, const ReliefSpec& spec, double ratio) {
        const auto picked = input.refs.find("face");
        if (input.inputs.size() != 1 || picked == input.refs.end() || picked->second.size() != 1) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "heightmap: needs one body and one face of it");
        }
        const geo::Solid& solid = input.inputs.front().solid;
        const std::uint32_t faceId = picked->second.front().id;
        const geo::FlatFace face = context.kernel.flatFace(solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        const double turn = valueOf(input.params, "turn") * std::numbers::pi / 180.0;
        const geo::Point3d u = plane.uAxis();
        const geo::Point3d v = plane.vAxis();
        const auto along = [&](double a, double b) {
            return geo::Point3d{a * u.x + b * v.x, a * u.y + b * v.y, a * u.z + b * v.z};
        };
        const FacePlace place{
            plane.toWorld({valueOf(input.params, "u"), valueOf(input.params, "v")}),
            along(std::cos(turn), std::sin(turn)), along(-std::sin(turn), std::cos(turn)),
            face.normal};
        const bool engraved = numberOf(input.params, kEngraved, 0.0) > 0.5;
        const geo::TriangleSoup relief =
            reliefOnFace(grid, spec, ratio, engraved, place, context.cancel);
        if (relief.indices.empty()) {
            throw geo::GeometryError(geo::GeometryErrorCode::emptyResult,
                                     "heightmap: no thickness anywhere", "picture");
        }
        const geo::MeshKernel& meshes = *context.meshKernel;
        const double reach = spec.maxThickness + 1.0;
        const double hair = 2.0 * kFaceOverlap;
        const geo::MeshBody column = meshes.fromTriangles(
            columnOverFace(trianglesOfFace(context.kernel, solid, faceId), face.normal,
                           engraved ? reach : hair, engraved ? hair : reach));
        geo::MeshBody part;
        try {
            part = meshes.boolean(geo::BooleanOp::intersect, meshes.fromTriangles(relief), column);
        } catch (const geo::GeometryError& error) {
            if (error.code() != geo::GeometryErrorCode::emptyResult) {
                throw;
            }
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "heightmap: the picture lies beside the face",
                                     "reliefOffFace");
        }
        FeatureResult result;
        FeatureOutput output;
        output.body = input.feature.outputs.at(0);
        output.mesh = meshes.boolean(engraved ? geo::BooleanOp::subtract : geo::BooleanOp::merge,
                                     geo::meshOfSolid(context.kernel, meshes, solid), part);
        result.outputs.push_back(std::move(output));
        return result;
    }

    // As fine as `meshOfSolid`, so that the rim is that of the body's own mesh.
    static geo::TriangleSoup trianglesOfFace(const geo::GeometryKernel& kernel,
                                             const geo::Solid& solid, std::uint32_t faceId) {
        const geo::TessellationParams fine;
        const std::vector<std::uint32_t> faceIds = kernel.tessellate(solid, fine).faceIds;
        const geo::TriangleSoup all = kernel.triangles(solid, fine);
        if (all.indices.size() != 3 * faceIds.size()) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "heightmap: the triangles of the face are not known");
        }
        geo::TriangleSoup face;
        std::map<std::uint32_t, std::uint32_t> known;
        for (std::size_t i = 0; i < all.indices.size(); ++i) {
            if (faceIds[i / 3] != faceId) {
                continue;
            }
            const auto next = static_cast<std::uint32_t>(face.positions.size());
            const auto [at, fresh] = known.emplace(all.indices[i], next);
            if (fresh) {
                face.positions.push_back(all.positions[all.indices[i]]);
            }
            face.indices.push_back(at->second);
        }
        return face;
    }

    Description describe(const ResolvedParams& params) const override {
        const ReliefSpec spec = specOf(params);
        const bool round = spec.shape == ReliefShape::cylinder;
        return {"heightmap", {params.at(round ? "radius" : "width")}};
    }

    geo::Point3d bodyCentre(const ResolvedParams& params) const override {
        return {valueOf(params, "x"), valueOf(params, "y"),
                valueOf(params, "z") + reliefBox(specOf(params), ratioOf(params)).sizeZ / 2.0};
    }

    // The width at both ends (along the bend, so the dot follows the edge), for a cylinder the
    // radius all around. The proportions stay: the height follows (rule 11).
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        if (liesOnFace(params)) {
            return {}; // they stand on the face, which only the document knows
        }
        const ReliefSpec spec = specOf(params);
        const ReliefBox box = reliefBox(spec, ratioOf(params));
        const double x = valueOf(params, "x");
        const double y = valueOf(params, "y");
        const double z = valueOf(params, "z");
        std::vector<HandleSpec> out;
        const double outer = spec.radius + spec.maxThickness;
        const double angle = spec.width / (2.0 * spec.radius);
        switch (spec.shape) {
        case ReliefShape::flat:
            addBothEnds(out, "width", {x, y, z + box.sizeZ}, {1, 0, 0}, spec.width / 2.0,
                        spec.width, 0.5);
            break;
        case ReliefShape::curved:
        case ReliefShape::sphere:
            for (const double side : {1.0, -1.0}) {
                const double out1 = side * outer * std::sin(angle);
                const double along = outer * std::cos(angle);
                const double across = side * std::cos(angle);
                if (spec.shape == ReliefShape::curved) {
                    out.push_back(
                        makeHandle("width", HandleKind::distance,
                                   {x + out1, y - along + box.shift.y, z + box.sizeZ / 2.0},
                                   {across, std::sin(angle), 0.0}, 0.0, 0.5 * outer / spec.radius));
                } else {
                    out.push_back(makeHandle(
                        "width", HandleKind::distance, {x + out1, y, z + along + box.shift.z},
                        {across, 0.0, -std::sin(angle)}, 0.0, 0.5 * outer / spec.radius));
                }
            }
            break;
        case ReliefShape::cylinder:
            // On the smooth inner side plus the thickness: the radius is that of the inside.
            addRing(out, "radius", HandleKind::radius, x, y, z + box.sizeZ / 2.0, outer,
                    spec.radius);
            break;
        }
        return out;
    }

    std::vector<std::string> sizeParameters() const override {
        return {"width", "radius", "minThickness", "maxThickness", "frameWidth"};
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeHeightmapType() {
    return std::make_unique<HeightmapType>();
}
} // namespace detail

} // namespace fission::features
