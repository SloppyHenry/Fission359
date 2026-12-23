// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The star generator (AP-4.8b): tips with a true rounding, flat on top or with ridges that run up
// to one point in the middle. The plain star of the basic shapes stays as it is (shapes.cpp).

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>

#include "fission/core/generator.h"
#include "fission/features/builtin.h"
#include "fission/geo/primitives.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
constexpr double kTallest = 100.0;

double sine(double points) {
    return std::sin(kPi / std::clamp(points, 3.0, 24.0));
}

// Half a tip, the tip along +x: the straight edge from the notch to where the rounding begins.
struct TipEdge {
    geo::Point2d notch;
    geo::Point2d touch;  ///< where the edge runs into the rounding
    geo::Point2d normal; ///< of the edge, away from the middle
    double distance = 0; ///< of the edge's line from the middle
};

TipEdge tipEdge(double points, double outer, double inner, double rounding) {
    const double angle = kPi / points;
    TipEdge edge;
    edge.notch = {inner * std::cos(angle), inner * std::sin(angle)};
    const double centre = outer - rounding; // of the rounding, on the x axis
    // The tangent from the notch to the circle, on the outer side.
    const double dx = centre - edge.notch.x;
    const double dy = -edge.notch.y;
    const double far = std::hypot(dx, dy);
    const double turn = std::acos(std::clamp(rounding / far, 0.0, 1.0));
    const double way = std::atan2(-dy, -dx) - turn; // seen from the centre
    edge.normal = {std::cos(way), std::sin(way)};
    edge.touch = {centre + rounding * edge.normal.x, rounding * edge.normal.y};
    edge.distance = edge.normal.x * edge.touch.x + edge.normal.y * edge.touch.y;
    return edge;
}

double rimOf(double height) {
    return std::clamp(height / 4.0, 0.8, 3.0);
}

class StarGeneratorType final : public GeneratorType {
public:
    std::string_view id() const override { return "starGenerator"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"points", QuantityKind::plain, "8"},
                          {"outerDiameter", QuantityKind::length, "70"},
                          {"innerDiameter", QuantityKind::length, "35"},
                          {"height", QuantityKind::length, "6"},
                          {"tapered", QuantityKind::plain, "1"},
                          {"tipRadius", QuantityKind::length, "0.5"}},
                         /*prismatic=*/true);
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double points = valueOf(p, "points");
        const double outer = valueOf(p, "outerDiameter");
        const double inner = valueOf(p, "innerDiameter");
        const double rounding = valueOf(p, "tipRadius");
        const bool tapered = valueOf(p, "tapered") >= 0.5;
        const double part = sine(points);

        std::vector<ValueLimits> all;
        const auto add = [&all](const char* name, double min, double max, double step,
                                double niceMin, double niceMax) -> ValueLimits& {
            ValueLimits limit;
            limit.name = name;
            limit.min = min;
            limit.max = std::max(min, max);
            limit.step = step;
            limit.niceMin = niceMin;
            limit.niceMax = niceMax;
            all.push_back(limit);
            return all.back();
        };
        add("points", 3, 24, 1, 5, 12).whole = true;
        // Many points need room: no tip is thinner than 2.4 mm at its foot.
        add("outerDiameter", std::max(10.0, 3.2 / part), 250, 1, 40, 100);
        add("innerDiameter", std::max(0.2 * outer, 2.4 / part), std::min(0.85 * outer, outer - 2.4),
            0.5, 0.35 * outer, 0.65 * outer);
        // Rounder than the nozzle is wide, so that the tips can be printed.
        add("tipRadius", 0.4, std::min({0.45 * inner * part, (outer - inner) / 6.0, 10.0}), 0.1,
            0.5, 2.0);
        add("tapered", 0, 1, 1, 0, 0).toggle = true;
        double tallest = kTallest;
        if (tapered) {
            // No ridge sharper than a right angle and no needle in the middle.
            double rise = inner;
            if (points >= 3.0 && points <= 24.0 && outer > inner && inner > 0.0) {
                const TipEdge edge = tipEdge(points, outer / 2.0, inner / 2.0, rounding);
                const double steep = 2.0 * edge.normal.y * edge.normal.y - 1.0;
                if (steep > 0.0) {
                    rise = std::min(rise, edge.distance / std::sqrt(steep));
                }
            }
            tallest = std::min(kTallest, rise + std::clamp(rise / 3.0, 0.8, 3.0));
        }
        add("height", tapered ? 2.0 : 1.0, tallest, 0.5, 4, 12);
        return all;
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        return {{{"points", 8},
                 {"outerDiameter", 70},
                 {"innerDiameter", 35},
                 {"height", 6},
                 {"tapered", 1},
                 {"tipRadius", 0.5}},
                {{"points", 5},
                 {"outerDiameter", 60},
                 {"innerDiameter", 24},
                 {"height", 8},
                 {"tapered", 1},
                 {"tipRadius", 0.5}},
                {{"points", 5},
                 {"outerDiameter", 60},
                 {"innerDiameter", 32},
                 {"height", 5},
                 {"tapered", 0},
                 {"tipRadius", 3}},
                {{"points", 12},
                 {"outerDiameter", 80},
                 {"innerDiameter", 48},
                 {"height", 8},
                 {"tapered", 1},
                 {"tipRadius", 0.5}},
                {{"points", 6},
                 {"outerDiameter", 70},
                 {"innerDiameter", 25},
                 {"height", 4},
                 {"tapered", 0},
                 {"tipRadius", 1}},
                {{"points", 16},
                 {"outerDiameter", 70},
                 {"innerDiameter", 56},
                 {"height", 5},
                 {"tapered", 0},
                 {"tipRadius", 1}}};
    }

    std::vector<TipSpec> tips(const ResolvedParams& p) const override {
        std::vector<TipSpec> all;
        const int points = static_cast<int>(std::lround(valueOf(p, "points")));
        for (int tip = 1; tip <= points; ++tip) {
            const std::string name = "tip" + std::to_string(tip);
            all.push_back({name + "Left", name + "Right", name + "Round"});
        }
        return all;
    }

    Description describe(const ResolvedParams& p) const override {
        return {"starGenerator", {p.at("points"), p.at("outerDiameter"), p.at("height")}};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double x = valueOf(p, "x");
        const double y = valueOf(p, "y");
        const double z = valueOf(p, "z");
        const double h = valueOf(p, "height");
        const double outer = valueOf(p, "outerDiameter");
        const double inner = valueOf(p, "innerDiameter");
        const int points = static_cast<int>(std::lround(valueOf(p, "points")));
        const double level = z + (valueOf(p, "tapered") >= 0.5 ? rimOf(h) : h) / 2.0;
        std::vector<HandleSpec> out;
        addRing(out, "outerDiameter", HandleKind::distance, x, y, level, outer / 2.0, outer, false,
                points, kPi / 2.0);
        const std::size_t notches = out.size();
        addRing(out, "innerDiameter", HandleKind::distance, x, y, level, inner / 2.0, inner, false,
                points, kPi / 2.0 + kPi / points);
        for (HandleSpec& handle : out) {
            handle.travel = 0.5; // both sides move
        }
        markRole(out, notches, HandleRole::detail);
        out.push_back(makeHandle("height", HandleKind::distance, {x, y, z + h}, {0, 0, 1}, h));
        return out;
    }

    std::optional<ResolvedParams> throughParams(const ResolvedParams& params,
                                                double reach) const override {
        return valueOf(params, "tapered") >= 0.5 ? std::nullopt : prismaticThrough(params, reach);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const ResolvedParams& p = input.params;
        const geo::Point3d base{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")};
        geo::NamedSolid made = turnedBody(
            input, context, context.kernel.makePrimitive(profile(p), base), bodyCentre(p));
        FeatureResult result;
        result.outputs.push_back(
            {input.feature.outputs.at(0), std::move(made.solid), std::move(made.faces)});
        return result;
    }

private:
    static geo::ProfileSpec profile(const ResolvedParams& p) {
        const int points = static_cast<int>(std::lround(valueOf(p, "points")));
        const double outer = valueOf(p, "outerDiameter") / 2.0;
        const TipEdge edge =
            tipEdge(points, outer, valueOf(p, "innerDiameter") / 2.0, valueOf(p, "tipRadius"));
        geo::ProfileSpec spec;
        spec.height = valueOf(p, "height");
        spec.rim = valueOf(p, "tapered") >= 0.5 ? rimOf(spec.height) : 0.0;
        // The first tip points to the back (+Y); counter-clockwise from there.
        const auto turned = [points](const geo::Point2d& at, int tip) {
            const double angle = kPi / 2.0 + 2.0 * kPi * (tip % points) / points;
            return geo::Point2d{at.x * std::cos(angle) - at.y * std::sin(angle),
                                at.x * std::sin(angle) + at.y * std::cos(angle)};
        };
        const auto mirrored = [](const geo::Point2d& at) { return geo::Point2d{at.x, -at.y}; };
        using Kind = geo::ProfileEdge::Kind;
        for (int tip = 0; tip < points; ++tip) {
            const std::string name = "tip" + std::to_string(tip + 1);
            const geo::Point2d right = turned(mirrored(edge.touch), tip);
            const geo::Point2d left = turned(edge.touch, tip);
            const geo::Point2d notch = turned(edge.notch, tip);
            // The next tip begins at this very point (the same numbers, not nearly the same).
            const geo::Point2d next = turned(mirrored(edge.touch), tip + 1);
            spec.outline.push_back(
                {name + "Round", Kind::arc, {right, turned({outer, 0.0}, tip), left}});
            spec.outline.push_back({name + "Left", Kind::line, {left, notch}});
            spec.outline.push_back({"tip" + std::to_string((tip + 1) % points + 1) + "Right",
                                    Kind::line,
                                    {notch, next}});
        }
        return spec;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeStarGeneratorType() {
    return std::make_unique<StarGeneratorType>();
}
} // namespace detail

} // namespace fission::features
