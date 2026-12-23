// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A cookie cutter round an area of a sketch (AP-4.5d, "Ausstechform"). The drawing is the size of
// the cookie: the wall stands outside of it. It names the sketch step and the region like the step
// "extrude" does, so it follows the sketch; a region that is not there any more is a problem of the
// step, never another area.

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fission/features/builtin.h"
#include "fission/features/sketch_regions.h"
#include "fission/geo/cutter.h"
#include "fission/geo/error.h"

#include "cutter_outline.h"
#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kTipHeight = 2.0;  // mm: the sharpened part of the wall
constexpr double kBarWidth = 3.0;   // mm: the bars that hold inner walls
constexpr double kThinnest = 1.2;   // printed lines: a thinner piece of wall is left out
constexpr double kMostGrowth = 4.0; // a drawing that would have to grow more stays as it is

double areaOf(const std::vector<geo::Point2d>& polygon) {
    double twice = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const geo::Point2d& a = polygon[i];
        const geo::Point2d& b = polygon[(i + 1) % polygon.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return 0.5 * twice;
}

class CookieCutterType final : public FeatureType {
public:
    std::string_view id() const override { return "cookieCutter"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return {{"height", QuantityKind::length, "12"},
                {"blade", QuantityKind::length, "1"},
                {"rim", QuantityKind::length, "6"},
                {"rimHeight", QuantityKind::length, "2"},
                {"holes", QuantityKind::plain, "0"},
                {"sharpen", QuantityKind::plain, "0"},
                // The width of the printed line when the step was made: a sharpened wall ends in
                // one line. Not shown.
                {"nozzle", QuantityKind::length, "0.4"}};
    }

    std::vector<TextFieldSpec> texts() const override {
        return {{"sketch", ""}, {"region", ""}}; // as for the step "extrude"
    }

    std::optional<FeatureId> readsSketch(const Feature& feature) const override {
        const std::string text = textOf(feature, "sketch", "");
        return text.empty() ? std::nullopt : std::optional<FeatureId>(FeatureId{text});
    }

    std::optional<FeatureIssue> validate(const ResolvedParams& params) const override {
        if (auto issue =
                requirePositive(params, {"height", "blade", "rim", "rimHeight", "nozzle"})) {
            return issue;
        }
        const auto refuse = [](const char* name, const char* limit, double value) {
            FeatureIssue issue;
            issue.code = FeatureIssueCode::parameterOutOfRange;
            issue.subject = name;
            issue.numbers[limit] = value;
            return issue;
        };
        if (!(valueOf(params, "rim") > valueOf(params, "blade"))) {
            return refuse("rim", "minValue", valueOf(params, "blade") + 1.0);
        }
        if (!(valueOf(params, "height") > valueOf(params, "rimHeight"))) {
            return refuse("height", "minValue", valueOf(params, "rimHeight") + 5.0);
        }
        return std::nullopt;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const auto invalid = [](const std::string& why, const char* subject) {
            return geo::GeometryError(geo::GeometryErrorCode::invalidInput, "cookieCutter: " + why,
                                      subject);
        };
        if (!input.inputs.empty()) {
            throw invalid("takes no body", "");
        }
        if (context.meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "cookieCutter: needs the mesh kernel");
        }
        const SketchResult* sketch = nullptr;
        if (input.sketches != nullptr) {
            const auto found = input.sketches->find(FeatureId{textOf(input.feature, "sketch", "")});
            sketch = found != input.sketches->end() ? &found->second : nullptr;
        }
        if (sketch == nullptr || !sketch->plane) {
            throw invalid("the sketch is not there", "sketch");
        }
        const SketchCurves built = sketchCurvesOf(sketch->data);
        const SketchRegionSet regions = computeSketchRegions(context.kernel, sketch->data);
        const auto region = std::ranges::find(regions.regions, textOf(input.feature, "region", ""),
                                              &SketchRegionInfo::id);
        if (region == regions.regions.end()) {
            throw invalid("the region is not there any more", "region");
        }

        const bool holes = valueOf(input.params, "holes") >= 0.5;
        const double blade = valueOf(input.params, "blade");
        const double nozzle = valueOf(input.params, "nozzle");
        const std::vector<Chain> drawn = chainsOf(region->shape, built.curves, built.ids, holes);
        // In the tip of a pointed cut the wall gets thinner than one printed line.
        const std::vector<Chain> chains =
            withoutSlivers(drawn, kThinnest * nozzle, *context.meshKernel);

        geo::CutterSpec spec;
        spec.cookie = loopsOf(chains);
        spec.height = valueOf(input.params, "height");
        spec.rimHeight = valueOf(input.params, "rimHeight");
        spec.tipHeight = std::min(kTipHeight, 0.5 * (spec.height - spec.rimHeight));
        const double rim = valueOf(input.params, "rim");
        if (chains.size() > 1) {
            spec.bars = barsFor(chains, kBarWidth, 0.5 * (blade + std::min(rim, 2.0 * blade)));
        }
        const SketchPlane& plane = *sketch->plane;
        const geo::SketchFrame frame{plane.origin(), plane.uAxis(), plane.vAxis()};

        // First as exact lines and arcs. Should the kernel not take them, with outlines that are
        // polygons within 0.01 mm. A wall that cannot be sharpened stays as it is, and says so.
        const bool sharpen = valueOf(input.params, "sharpen") >= 0.5 && blade > nozzle + 1e-6;
        bool blunt = false;
        std::optional<geo::NamedSolid> made;
        for (const bool exact : {true, false}) {
            const MovedOutline wall = movedOutwards(chains, blade, *context.meshKernel, exact);
            spec.blade = wall.loops;
            spec.rim = movedOutwards(chains, rim, *context.meshKernel, exact).loops;
            stopIfAsked(context);
            for (const bool sharp : {true, false}) {
                if (sharp && !sharpen) {
                    continue;
                }
                try {
                    spec.tips.clear();
                    if (sharp) {
                        spec.tips = tipsFor(
                            wall, movedOutwards(chains, nozzle, *context.meshKernel, exact));
                        if (spec.tips.empty()) {
                            continue;
                        }
                    }
                    limitVolume(spec, chains);
                    made = context.kernel.cutter(spec, frame);
                    blunt = sharpen && !sharp;
                    break;
                } catch (const geo::GeometryError& error) {
                    if (error.code() == geo::GeometryErrorCode::invalidInput ||
                        (!exact && !sharp)) {
                        throw;
                    }
                    made.reset();
                }
                stopIfAsked(context);
            }
            if (made) {
                break;
            }
        }

        FeatureResult result;
        result.handles = handlesAt(chains.front(), plane, input.params);
        result.hint = narrowHint(drawn, plane, blade, nozzle, spec.height);
        if (!result.hint && blunt) {
            result.hint.emplace();
            result.hint->code = FeatureIssueCode::cutterBlunt;
            result.hint->subject = "sharpen";
        }
        result.outputs.push_back({input.feature.outputs.at(0), std::move(made->solid),
                                  std::move(made->faces), std::move(made->history)});
        return result;
    }

    Description describe(const ResolvedParams& params) const override {
        return {"cookieCutter", {params.at("height"), params.at("blade"), params.at("rim")}};
    }

    // Where they are depends on the outline: see `execute`.
    std::vector<HandleSpec> handles(const ResolvedParams&) const override { return {}; }

    std::vector<std::string> sizeParameters() const override {
        return {"height", "rim", "rimHeight"};
    }

private:
    static void stopIfAsked(const ExecuteContext& context) {
        if (context.cancel.stop_requested()) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure,
                                     "cookieCutter: stopped");
        }
    }

    // The outlines say how much material there is. A body with less or more is a fragment, even
    // when it closes.
    static void limitVolume(geo::CutterSpec& spec, const std::vector<Chain>& chains) {
        double cookie = 0.0;
        double outline = 0.0;
        for (const Chain& chain : chains) {
            cookie += areaOf(polygonOf(chain, 1e-3));
            for (const ChainElement& e : chain) {
                outline += std::hypot(e.to.x - e.from.x, e.to.y - e.from.y);
            }
        }
        const auto rough = [](const std::vector<geo::FlatLoop>& loops) {
            double area = 0.0;
            for (const geo::FlatLoop& loop : loops) {
                std::vector<geo::Point2d> points;
                for (const geo::ProfileEdge& edge : loop) {
                    points.push_back(edge.through.front());
                    if (edge.kind != geo::ProfileEdge::Kind::arc) {
                        continue;
                    }
                    // The segment of the circle past the chord, by its bow.
                    const geo::Point2d& a = edge.through[0];
                    const geo::Point2d& m = edge.through[1];
                    const geo::Point2d& b = edge.through[2];
                    const double chord = std::hypot(b.x - a.x, b.y - a.y);
                    const double bow = std::hypot(m.x - 0.5 * (a.x + b.x), m.y - 0.5 * (a.y + b.y));
                    if (!(bow > 0.0)) {
                        continue;
                    }
                    const double radius = (0.25 * chord * chord + bow * bow) / (2.0 * bow);
                    const double sweep = 4.0 * std::atan2(2.0 * bow, chord);
                    const double segment = 0.5 * radius * radius * (sweep - std::sin(sweep));
                    const double side = (b.x - a.x) * (m.y - a.y) - (b.y - a.y) * (m.x - a.x);
                    area += side < 0.0 ? segment : -segment;
                }
                area += areaOf(points);
            }
            return area;
        };
        const double wall = rough(spec.blade) - cookie;
        const double foot = rough(spec.rim) - cookie;
        double least = foot * spec.rimHeight + wall * (spec.height - spec.rimHeight);
        double most = least;
        if (!spec.tips.empty()) {
            least -= wall * spec.tipHeight;
        }
        for (const geo::CutterSpec::Bar& bar : spec.bars) {
            most += std::hypot(bar.to.x - bar.from.x, bar.to.y - bar.from.y) * bar.width *
                    spec.rimHeight;
        }
        const double slack = 1e-3 * most + 0.01 * outline;
        spec.leastVolume = least - slack;
        spec.mostVolume = most + slack;
    }

    // At the four outermost points of the outline: there the wall and the rim always run past.
    static std::vector<HandleSpec> handlesAt(const Chain& outline, const SketchPlane& plane,
                                             const ResolvedParams& params) {
        const std::vector<geo::Point2d> polygon = polygonOf(outline, 0.01);
        const double blade = valueOf(params, "blade");
        const double rim = valueOf(params, "rim");
        const double height = valueOf(params, "height");
        const geo::Point3d up = plane.normal();
        const auto lifted = [&](const SketchPoint& p, double z) {
            const geo::Point3d q = plane.toWorld(p);
            return geo::Point3d{q.x + z * up.x, q.y + z * up.y, q.z + z * up.z};
        };
        std::vector<HandleSpec> tall;
        std::vector<HandleSpec> wide;
        for (const SketchPoint& way :
             {SketchPoint{1, 0}, SketchPoint{0, -1}, SketchPoint{-1, 0}, SketchPoint{0, 1}}) {
            const geo::Point2d& far = *std::ranges::max_element(
                polygon, {}, [&](const geo::Point2d& p) { return p.x * way.u + p.y * way.v; });
            tall.push_back(makeHandle(
                "height", HandleKind::distance,
                lifted({far.x + 0.5 * blade * way.u, far.y + 0.5 * blade * way.v}, height), up,
                height));
            wide.push_back(makeHandle(
                "rim", HandleKind::distance,
                lifted({far.x + rim * way.u, far.y + rim * way.v}, valueOf(params, "rimHeight")),
                plane.directionToWorld(way), rim));
        }
        tall.insert(tall.end(), wide.begin(), wide.end());
        return tall;
    }

    static std::optional<FeatureIssue> narrowHint(const std::vector<Chain>& chains,
                                                  const SketchPlane& plane, double blade,
                                                  double nozzle, double height) {
        const std::optional<NarrowPlace> narrow = narrowestCut(chains, 2.0 * blade);
        if (!narrow) {
            return std::nullopt;
        }
        FeatureIssue hint;
        hint.code = FeatureIssueCode::cutterNarrow;
        hint.subject = "blade";
        const double thin = std::floor(narrow->gap / 2.0 * 0.98 * 100.0) / 100.0;
        const double factor = std::ceil(2.0 * blade / narrow->gap * 1.02 * 20.0) / 20.0;
        hint.numbers["gap"] = narrow->gap;
        hint.numbers["blade"] = thin >= nozzle ? thin : 0.0;
        hint.numbers["factor"] = factor <= kMostGrowth ? factor : 0.0;
        const geo::Point3d foot = plane.toWorld({narrow->at.x, narrow->at.y});
        const geo::Point3d up = plane.normal();
        hint.where =
            geo::Point3d{foot.x + height * up.x, foot.y + height * up.y, foot.z + height * up.z};
        return hint;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeCookieCutterType() {
    return std::make_unique<CookieCutterType>();
}
} // namespace detail

} // namespace fission::features
