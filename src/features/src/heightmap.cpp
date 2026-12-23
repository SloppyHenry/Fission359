// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <memory>
#include <numbers>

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

double numberOf(const ResolvedParams& params, const char* name, double fallback) {
    const auto found = params.find(name);
    return found != params.end() ? found->second.value : fallback;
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
class HeightmapType final : public FeatureType {
public:
    std::string_view id() const override { return "heightmap"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"width", QuantityKind::length, "100"},
                          {"radius", QuantityKind::length, "40"},
                          {"minThickness", QuantityKind::length, "0"},
                          {"maxThickness", QuantityKind::length, "2"},
                          {"frameWidth", QuantityKind::length, "0"},
                          {"contrast", QuantityKind::plain, "1"},
                          {"gamma", QuantityKind::plain, "1"},
                          {"pointSpacing", QuantityKind::length, "0.2", true}});
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"asset", ""}, {"shape", "flat"}, {"invert", "false"}, {"use", "relief"}};
    }

    bool draftable() const override { return true; }

    void addDerived(const Feature& feature, const AssetMap& assets,
                    ResolvedParams& params) const override {
        const auto put = [&params](const char* name, double value) {
            params[name] = Quantity{value, dimensionOf(QuantityKind::plain)};
        };
        if (const auto shape = parseReliefShape(textOf(feature, "shape", "flat"))) {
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
