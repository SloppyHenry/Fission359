// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "texture" (AP-4.7d): presses wood, leather, hammered dents or waves into one face of a
// body. The result is always a new free-form body (ADR-0015); the body it is made from stays exact
// and can be changed in its own steps. The structure only goes inwards, so nothing gets thicker
// than its measures say, and it is worked out from the numbers of the step alone.

#include "fission/features/texture.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/error.h"
#include "fission/geo/mesh_repair.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kMostSeed = 999999.0;
constexpr double kPointsPerScale = 4.0; // fewer points between two lines would lose them

struct StyleWord {
    const char* word;
    geo::TextureStyle style;
};
constexpr StyleWord kStyles[] = {{"wood", geo::TextureStyle::wood},
                                 {"leather", geo::TextureStyle::leather},
                                 {"hammered", geo::TextureStyle::hammered},
                                 {"waves", geo::TextureStyle::waves}};

FeatureIssue outOfRange(const char* name) {
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = name;
    return issue;
}

geo::GeometryError rejected(const char* what, const char* subject) {
    return {geo::GeometryErrorCode::invalidInput, std::string("texture: ") + what, subject};
}

geo::Point3d anchorOf(const ResolvedParams& params, const std::string& name, bool upper) {
    const char* const axes = upper ? "XYZ" : "xyz";
    return {valueOf(params, (name + axes[0]).c_str()), valueOf(params, (name + axes[1]).c_str()),
            valueOf(params, (name + axes[2]).c_str())};
}

geo::Point3d along(const geo::Point3d& from, const geo::Point3d& way, double distance) {
    return {from.x + distance * way.x, from.y + distance * way.y, from.z + distance * way.z};
}

class TextureType final : public FeatureType {
public:
    std::string_view id() const override { return "texture"; }
    int version() const override { return 1; }
    bool draftable() const override { return true; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> params{{"depth", QuantityKind::length, "0.6"},
                                      {"structureSize", QuantityKind::length, "4"},
                                      {"direction", QuantityKind::angle, "0"},
                                      {"seed", QuantityKind::plain, "1"},
                                      {"pointSpacing", QuantityKind::length, "0.2", true}};
        // Where the grips stand: set when the step is made, not shown (all 0 = no grips).
        for (const char* name : {"anchorX", "anchorY", "anchorZ"}) {
            params.push_back({name, QuantityKind::length, "0"});
        }
        for (const char* name :
             {"anchorDx", "anchorDy", "anchorDz", "anchorUx", "anchorUy", "anchorUz"}) {
            params.push_back({name, QuantityKind::plain, "0"});
        }
        return params;
    }

    std::vector<TextFieldSpec> texts() const override { return {{"textureStyle", "wood"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue = requirePositive(params, {"depth", "structureSize", "pointSpacing"})) {
            return issue;
        }
        const double least = kPointsPerScale * valueOf(params, "pointSpacing");
        if (valueOf(params, "structureSize") < least - 1e-9) {
            FeatureIssue issue = outOfRange("structureSize");
            issue.numbers["minValue"] = least;
            return issue;
        }
        if (!(std::abs(valueOf(params, "direction")) <= 360.0)) {
            return outOfRange("direction");
        }
        const double seed = valueOf(params, "seed");
        if (!(seed >= 0.0 && seed <= kMostSeed) || std::floor(seed) != seed) {
            return outOfRange("seed");
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto picked = input.refs.find("face");
        if (input.inputs.size() != 1 || input.feature.outputs.size() != 1 ||
            picked == input.refs.end() || picked->second.size() != 1) {
            throw rejected("needs one body and one face", "face");
        }
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "texture: there is no mesh kernel");
        }
        const auto style = parseTextureStyle(textOf(input.feature, "textureStyle", "wood"));
        if (!style) {
            throw rejected("unknown structure", "textureStyle");
        }
        const FeatureOutput& body = input.inputs.front();
        const std::uint32_t face = picked->second.front().id;
        const auto ground = textureGroundOf(context.kernel, body.solid, face);
        if (!ground) {
            throw rejected("the face is neither flat nor round", "surface");
        }

        geo::TextureInput job;
        std::vector<std::uint32_t> faces;
        const geo::TriangleSoup loose =
            context.kernel.faceTriangles(body.solid, geo::TessellationParams{}, faces);
        std::vector<std::uint32_t> kept;
        job.soup = geo::weldedMesh(loose, &kept);
        if (geo::openSides(job.soup) != 0) { // the same corner, but for the last digits
            geo::TriangleSoup rounded = loose;
            for (geo::Point3d& p : rounded.positions) {
                p = {std::round(p.x * 1e7) / 1e7, std::round(p.y * 1e7) / 1e7,
                     std::round(p.z * 1e7) / 1e7};
            }
            job.soup = geo::weldedMesh(rounded, &kept);
        }
        job.onFace.reserve(kept.size());
        for (const std::uint32_t triangle : kept) {
            job.onFace.push_back(faces.at(triangle) == face ? 1 : 0);
        }
        job.ground = *ground;
        const ResolvedParams& params = input.params;
        job.look.style = *style;
        job.look.scale = valueOf(params, "structureSize");
        job.look.degrees = valueOf(params, "direction");
        job.look.seed = static_cast<std::uint32_t>(std::lround(valueOf(params, "seed")));
        job.look.around = 2.0 * std::numbers::pi * ground->radius;
        job.depth = valueOf(params, "depth");
        job.fade = geo::textureFade(job.look.scale);
        job.spacing = valueOf(params, "pointSpacing");
        const bool draft = params.contains(std::string(kDraftParameter));
        const geo::StopAsked stop = [cancel = context.cancel] { return cancel.stop_requested(); };
        geo::TextureResult made;
        if (draft) { // keeps up with the hand: as fine as a small number of triangles allows
            job.maxTriangles = std::max<std::size_t>(60'000, 2 * job.onFace.size());
            job.spacing = std::max(job.spacing, job.look.scale / 8.0);
            made = geo::texturedMesh(job, stop);
            for (int i = 0; i < 6 && made.smallestSpacing; ++i) {
                job.spacing = 1.2 * *made.smallestSpacing;
                made = geo::texturedMesh(job, stop);
            }
        } else {
            made = geo::texturedMesh(std::move(job), stop);
        }
        if (made.largestDepth) {
            geo::GeometryError error = rejected("deeper than half the wall", "depth");
            if (*made.largestDepth >= 0.01) {
                error.withNumber("maxValue", *made.largestDepth);
                error.withNumber("given", valueOf(params, "depth"));
            }
            throw error;
        }
        if (made.smallestSpacing) {
            geo::GeometryError error = rejected("too many triangles", "pointSpacing");
            error.withNumber("minValue", *made.smallestSpacing);
            throw error;
        }
        if (made.soup.indices.empty()) { // asked to stop: the recompute drops the error
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure, "texture: stopped");
        }
        FeatureResult result;
        FeatureOutput output;
        output.body = input.feature.outputs.front();
        output.mesh = context.meshKernel->fromTriangles(made.soup);
        result.outputs.push_back(std::move(output));
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"texture", {params.at("depth"), params.at("structureSize")}};
    }

    // From the middle of the face: how far apart the lines are, along the face, and how deep.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const geo::Point3d out = anchorOf(params, "anchorD", false);
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const geo::Point3d from = anchorOf(params, "anchor", true);
        const geo::Point3d way = anchorOf(params, "anchorU", false);
        const double scale = valueOf(params, "structureSize");
        const double depth = valueOf(params, "depth");
        return {
            makeHandle("structureSize", HandleKind::distance, along(from, way, scale), way, scale),
            makeHandle("depth", HandleKind::distance, along(from, out, -depth),
                       {-out.x, -out.y, -out.z}, depth)};
    }
    std::vector<std::string> sizeParameters() const override { return {"depth", "structureSize"}; }
};

} // namespace

std::optional<geo::TextureStyle> parseTextureStyle(const std::string& word) {
    for (const StyleWord& known : kStyles) {
        if (word == known.word) {
            return known.style;
        }
    }
    return std::nullopt;
}

std::optional<geo::TextureGround> textureGroundOf(const geo::GeometryKernel& kernel,
                                                  const geo::Solid& solid, std::uint32_t faceId) {
    geo::TextureGround ground;
    try {
        const geo::FlatFace face = kernel.flatFace(solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        ground.origin = plane.origin();
        ground.x = plane.uAxis();
        ground.out = face.normal;
        return ground;
    } catch (const geo::GeometryError& error) {
        if (error.code() != geo::GeometryErrorCode::invalidInput) {
            throw;
        }
    }
    try {
        const geo::RoundFace face = kernel.roundFace(solid, faceId);
        ground.origin = face.base;
        ground.x = face.axis;
        ground.radius = face.radius;
        ground.outside = face.outside;
        // Any way square to the axis will do, always the same one.
        const geo::Point3d& a = face.axis;
        const geo::Point3d rough =
            std::abs(a.y) > 0.9 ? geo::Point3d{1.0, 0.0, 0.0} : geo::Point3d{0.0, -1.0, 0.0};
        const double lean = rough.x * a.x + rough.y * a.y + rough.z * a.z;
        const geo::Point3d out{rough.x - lean * a.x, rough.y - lean * a.y, rough.z - lean * a.z};
        const double length = std::hypot(out.x, out.y, out.z);
        ground.out = {out.x / length, out.y / length, out.z / length};
        return ground;
    } catch (const geo::GeometryError& error) {
        if (error.code() != geo::GeometryErrorCode::invalidInput) {
            throw;
        }
    }
    return std::nullopt;
}

namespace detail {
std::unique_ptr<const core::FeatureType> makeTextureType() {
    return std::make_unique<TextureType>();
}
} // namespace detail

} // namespace fission::features
