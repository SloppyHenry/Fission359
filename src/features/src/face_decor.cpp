// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Decoration cut exactly into one face of a body (AP-4.7b, c).
//
// "perforate": a pattern of openings in a flat face: Voronoi cells, honeycombs, circles or
// diamonds, through the wall behind the face or to a depth. The seed of the Voronoi cells is a
// value of the step, so the pattern is the same every time and on every computer.
//
// "knurl": grooves round the outside of a cylinder for a better grip, along the axis or crossed.

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/error.h"
#include "fission/geo/pattern2d.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr std::size_t kMostOpenings = 1000; // more take too long and make a body hard to handle
constexpr double kMostSeed = 999999.0;
constexpr double kOutlineDeflection = 0.005; // mm, for the edge the openings keep away from

struct PatternWord {
    const char* word;
    geo::OpeningPattern pattern;
};
constexpr PatternWord kPatterns[] = {{"voronoi", geo::OpeningPattern::voronoi},
                                     {"honeycomb", geo::OpeningPattern::honeycomb},
                                     {"circles", geo::OpeningPattern::circles},
                                     {"diamonds", geo::OpeningPattern::diamonds}};

FeatureIssue outOfRange(const char* name) {
    FeatureIssue issue;
    issue.code = FeatureIssueCode::parameterOutOfRange;
    issue.subject = name;
    return issue;
}

// With the smallest value that works: the interface offers it with one click.
FeatureIssue tooSmall(const char* name, double least) {
    FeatureIssue issue = outOfRange(name);
    issue.numbers["minValue"] = least;
    return issue;
}

bool wholeBetween(double value, double least, double most) {
    return std::isfinite(value) && value >= least && value <= most &&
           std::abs(value - std::round(value)) < 1e-9;
}

const FeatureOutput& bodyOf(const ExecuteInput& input) {
    if (input.inputs.size() != 1) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "needs exactly one body");
    }
    return input.inputs.front();
}

std::uint32_t faceOf(const ExecuteInput& input) {
    const auto picked = input.refs.find("face");
    if (picked == input.refs.end() || picked->second.size() != 1) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "needs the reference 'face'");
    }
    return picked->second.front().id;
}

FeatureResult resultOf(const ExecuteInput& input, geo::NamedSolid made) {
    FeatureResult result;
    result.outputs.push_back({input.feature.outputs.at(0), std::move(made.solid),
                              std::move(made.faces), std::move(made.history)});
    return result;
}

[[noreturn]] void refuse(const char* subject, const char* why, double least = 0.0) {
    geo::GeometryError error(geo::GeometryErrorCode::invalidInput, why, subject);
    if (least > 0.0) {
        error.withNumber("minValue", least);
    }
    throw error;
}

geo::Point3d vectorOf(const ResolvedParams& params, const std::string& prefix, bool upper) {
    const char* const names = upper ? "XYZ" : "xyz";
    return {valueOf(params, (prefix + names[0]).c_str()),
            valueOf(params, (prefix + names[1]).c_str()),
            valueOf(params, (prefix + names[2]).c_str())};
}

geo::Point3d along(const geo::Point3d& from, const geo::Point3d& way, double distance) {
    return {from.x + distance * way.x, from.y + distance * way.y, from.z + distance * way.z};
}

// Where the grips stand: set when the step is made, not shown (all 0 = no grips).
void addAnchor(std::vector<ParamSpec>& params, std::initializer_list<const char*> ways) {
    for (const char* name : {"anchorX", "anchorY", "anchorZ"}) {
        params.push_back({name, QuantityKind::length, "0"});
    }
    for (const char* way : ways) {
        for (const char* axis : {"x", "y", "z"}) {
            params.push_back({std::string("anchor") + way + axis, QuantityKind::plain, "0"});
        }
    }
}

class PerforateType final : public FeatureType {
public:
    std::string_view id() const override { return "perforate"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> params{{"cellSize", QuantityKind::length, "8"},
                                      {"web", QuantityKind::length, "1.6"},
                                      {"margin", QuantityKind::length, "3"},
                                      {"depth", QuantityKind::length, "1"},
                                      {"seed", QuantityKind::plain, "1"},
                                      // The thinnest wall of the printer when the step was made.
                                      {"minWeb", QuantityKind::length, "0.8", true}};
        addAnchor(params, {"D", "U"});
        return params;
    }

    // cutThrough: "wall" (through the wall behind the face) or "depth"
    std::vector<TextFieldSpec> texts() const override {
        return {{"pattern", "voronoi"}, {"cutThrough", "wall"}};
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue = requirePositive(params, {"cellSize", "web", "depth", "minWeb"})) {
            return issue;
        }
        const double least = valueOf(params, "minWeb");
        const double web = valueOf(params, "web");
        if (web < least - 1e-9) {
            return tooSmall("web", least);
        }
        if (!(valueOf(params, "margin") >= least - 1e-9)) {
            return tooSmall("margin", least);
        }
        if (const double size = geo::smallestCellSize(web);
            valueOf(params, "cellSize") < size - 1e-9) {
            return tooSmall("cellSize", size);
        }
        if (!wholeBetween(valueOf(params, "seed"), 0.0, kMostSeed)) {
            return outOfRange("seed");
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const FeatureOutput& body = bodyOf(input);
        const std::uint32_t faceId = faceOf(input);
        const std::string word = textOf(input.feature, "pattern", "voronoi");
        const auto* const chosen =
            std::ranges::find_if(kPatterns, [&](const PatternWord& p) { return word == p.word; });
        if (chosen == std::end(kPatterns)) {
            refuse("pattern", "perforate: unknown pattern");
        }
        // The plane of the face, worked out from the face itself, so the pattern follows the body.
        const geo::FlatFace face = context.kernel.flatFace(body.solid, faceId);
        const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
        geo::PerforateSpec spec;
        spec.frame = {plane.origin(), plane.uAxis(), plane.vAxis()};
        const geo::AreaLoops area =
            context.kernel.faceLoops(body.solid, faceId, spec.frame, kOutlineDeflection);
        geo::OpeningSpec openings;
        openings.pattern = chosen->pattern;
        openings.cellSize = valueOf(input.params, "cellSize");
        openings.web = valueOf(input.params, "web");
        openings.margin = valueOf(input.params, "margin");
        openings.seed = static_cast<std::uint32_t>(std::lround(valueOf(input.params, "seed")));
        if (const std::size_t count = geo::expectedOpenings(area, openings);
            count > kMostOpenings) {
            const double grow = std::sqrt(static_cast<double>(count) / kMostOpenings);
            refuse("tooManyOpenings", "perforate: too many openings",
                   std::ceil(openings.cellSize * grow * 10.0) / 10.0);
        }
        spec.prefix = elementName(input.feature, "");
        spec.stop = [&context] { return context.cancel.stop_requested(); };
        spec.cells = geo::patternOpenings(area, openings, spec.stop);
        if (spec.cells.empty()) {
            refuse("noOpenings", "perforate: no opening fits");
        }
        if (textOf(input.feature, "cutThrough", "wall") == "depth") {
            spec.depth = valueOf(input.params, "depth");
        }
        return resultOf(input, context.kernel.perforate({body.solid, body.faces}, spec));
    }

    Description describe(const ResolvedParams& params) const override {
        return {"perforate", {params.at("cellSize"), params.at("web")}};
    }

    bool passesOnNames() const override { return true; }

    // From the middle of the face: how wide a cell is, along the face, and how deep it goes.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const geo::Point3d out = vectorOf(params, "anchorD", false);
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const geo::Point3d from = vectorOf(params, "anchor", true);
        const geo::Point3d way = vectorOf(params, "anchorU", false);
        const double size = valueOf(params, "cellSize");
        const double depth = valueOf(params, "depth");
        return {makeHandle("cellSize", HandleKind::distance, along(from, way, size), way, size),
                makeHandle("depth", HandleKind::distance, along(from, out, -depth),
                           {-out.x, -out.y, -out.z}, depth)};
    }
    std::vector<std::string> sizeParameters() const override {
        return {"cellSize", "web", "margin", "depth"};
    }
};

class KnurlType final : public FeatureType {
public:
    std::string_view id() const override { return "knurl"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        std::vector<ParamSpec> params{{"count", QuantityKind::plain, "40"},
                                      {"depth", QuantityKind::length, "0.6"}};
        addAnchor(params, {"D"});
        return params;
    }

    std::vector<TextFieldSpec> texts() const override { return {{"knurlStyle", "straight"}}; }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (!wholeBetween(valueOf(params, "count"), 3.0, 500.0)) {
            return outOfRange("count");
        }
        return requirePositive(params, {"depth"});
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const FeatureOutput& body = bodyOf(input);
        geo::KnurlSpec spec;
        spec.count = static_cast<int>(std::lround(valueOf(input.params, "count")));
        spec.depth = valueOf(input.params, "depth");
        spec.diamond = textOf(input.feature, "knurlStyle", "straight") == "diamond";
        spec.prefix = elementName(input.feature, "");
        spec.stop = [&context] { return context.cancel.stop_requested(); };
        return resultOf(input, context.kernel.knurl({body.solid, body.faces}, faceOf(input), spec));
    }

    Description describe(const ResolvedParams& params) const override {
        return {"knurl", {params.at("count"), params.at("depth")}};
    }

    bool passesOnNames() const override { return true; }

    // An arrow at the round face, half way up: pushed in, the grooves get deeper.
    std::vector<HandleSpec> handles(const ResolvedParams& params) const override {
        const geo::Point3d out = vectorOf(params, "anchorD", false);
        if (std::hypot(out.x, out.y, out.z) < 1e-9) {
            return {};
        }
        const double depth = valueOf(params, "depth");
        return {makeHandle("depth", HandleKind::distance,
                           along(vectorOf(params, "anchor", true), out, -depth),
                           {-out.x, -out.y, -out.z}, depth)};
    }
    std::vector<std::string> sizeParameters() const override { return {"depth"}; }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makePerforateType() {
    return std::make_unique<PerforateType>();
}
std::unique_ptr<const core::FeatureType> makeKnurlType() {
    return std::make_unique<KnurlType>();
}
} // namespace detail

} // namespace fission::features
