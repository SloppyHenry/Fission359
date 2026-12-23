// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The bauble for the tree (AP-4.8g): a hollow ball in two halves that lie side by side on the bed,
// both with the open side down, so that nothing needs a support outside. The upper half has a knob
// with a hole for the thread. The lower half has a rim, half as thick as the wall, that goes into
// the upper half; between them is the play of the fit assistant ("snap", AP-3.3).

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/generator.h"
#include "fission/features/builtin.h"
#include "fission/features/fit_tables.h"
#include "fission/geo/primitives.h"

#include "generator_limits.h"
#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
constexpr double kApart = 8.0;      // mm between the halves on the bed
constexpr double kRimHeight = 2.0;  // of the rim that goes into the other half
constexpr double kRound = 1.8;      // material round the hole of the knob
constexpr double kUnderHole = 1.0;  // between the ball and the hole
constexpr double kRingsUpTo = 70.0; // degrees above the seam: the knob stays free

class Maker {
public:
    Maker(const ResolvedParams& p, const geo::GeometryKernel& kernel)
        : kernel_(kernel), outer_(valueOf(p, "diameter") / 2.0),
          inner_(outer_ - valueOf(p, "wall")), hole_(valueOf(p, "holeDiameter") / 2.0),
          rings_(static_cast<int>(std::lround(valueOf(p, "rings")))) {
        const FitKind* kind = findFitKind("snap");
        play_ = (kind != nullptr ? kind->factor : 1.0) * valueOf(p, "clearance");
        // The wall at the end of the rim, without the play, is shared evenly.
        const double wide = std::sqrt(outer_ * outer_ - kRimHeight * kRimHeight);
        rim_ = inner_ + (wide - inner_ - play_) / 2.0;
    }

    double knobRadius() const { return hole_ + kRound; }
    double knobTop() const { return outer_ + kUnderHole + 2.0 * hole_ + kRound; }

    geo::NamedSolid upper(const geo::Point3d& at) const {
        const double knob = knobRadius();
        const double top = knobTop();
        const double groove = rim_ + play_;
        const double deep = kRimHeight + play_;
        geo::TurnedSpec spec;
        line(spec, "seam", {groove, 0.0}, {outer_, 0.0});
        const double end = std::acos(knob / outer_);
        const geo::Point2d foot = outside(spec, 0.0, end);
        line(spec, "knob", foot, {knob, top});
        line(spec, "knobTop", {knob, top}, {0.0, top});
        line(spec, "axis", {0.0, top}, {0.0, inner_});
        // The step for the rim ends in a slope of 45 degrees, not in a flat ceiling.
        const double a = groove - deep;
        const double b = groove * groove + deep * deep - inner_ * inner_;
        const double s = (a - std::sqrt(std::max(0.0, a * a - 2.0 * b))) / 2.0;
        const geo::Point2d meet{groove - s, deep + s};
        arc(spec, "inside", 0.0, inner_, kPi / 2.0, std::atan2(meet.y, meet.x), {0.0, inner_},
            meet);
        line(spec, "slope", meet, {groove, deep});
        line(spec, "groove", {groove, deep}, {groove, 0.0});
        const geo::NamedSolid whole = kernel_.makePrimitive(spec, at);
        const geo::Point3d middle{at.x, at.y, at.z + outer_ + kUnderHole + hole_};
        const double reach = knob + 1.0;
        geo::NamedSolid thread = kernel_.rotate(
            kernel_.makeCylinder(hole_, 2.0 * reach, {middle.x, middle.y, middle.z - reach}),
            middle, {0.0, 90.0, 0.0});
        for (geo::NamedFace& face : thread.faces) {
            face.role = face.role == "side" ? "hole" : "hole" + face.role;
        }
        return kernel_.boolean(geo::BooleanOp::subtract, whole, {thread});
    }

    // The rim stands on the bed; the ball begins above it.
    geo::NamedSolid lower(const geo::Point3d& at) const {
        geo::TurnedSpec spec;
        line(spec, "rimEnd", {inner_, 0.0}, {rim_, 0.0});
        line(spec, "rim", {rim_, 0.0}, {rim_, kRimHeight});
        line(spec, "seam", {rim_, kRimHeight}, {outer_, kRimHeight});
        outside(spec, kRimHeight, kPi / 2.0);
        line(spec, "axis", {0.0, kRimHeight + outer_}, {0.0, kRimHeight + inner_});
        arc(spec, "inside", kRimHeight, inner_, kPi / 2.0, 0.0, {0.0, kRimHeight + inner_},
            {inner_, kRimHeight});
        line(spec, "rimInside", {inner_, kRimHeight}, {inner_, 0.0});
        return kernel_.makePrimitive(spec, at);
    }

private:
    static void line(geo::TurnedSpec& spec, const char* name, geo::Point2d from, geo::Point2d to) {
        spec.outline.push_back({name, geo::ProfileEdge::Kind::line, {from, to}});
    }

    static void arc(geo::TurnedSpec& spec, const std::string& name, double middle, double radius,
                    double from, double to, geo::Point2d first, geo::Point2d last) {
        const double half = (from + to) / 2.0;
        spec.outline.push_back(
            {name,
             geo::ProfileEdge::Kind::arc,
             {first, {radius * std::cos(half), middle + radius * std::sin(half)}, last}});
    }

    // The outside of a half from the seam up to the angle `end`, with its rings. Gives where it
    // ends.
    geo::Point2d outside(geo::TurnedSpec& spec, double middle, double end) const {
        const auto on = [&](double angle, double radius) {
            const double x = radius * std::cos(angle);
            return geo::Point2d{x < 1e-9 ? 0.0 : x, middle + radius * std::sin(angle)};
        };
        const double wide = std::clamp(0.045 * outer_, 1.0, 2.5);
        double at = 0.0;
        geo::Point2d from{outer_, middle};
        for (int i = 1; i <= rings_; ++i) {
            const double angle = kRingsUpTo * kPi / 180.0 * i / (rings_ + 1);
            const double half = wide / outer_;
            const geo::Point2d low = on(angle - half, outer_);
            const geo::Point2d high = on(angle + half, outer_);
            arc(spec, "outside" + std::to_string(i), middle, outer_, at, angle - half, from, low);
            spec.outline.push_back({"ring" + std::to_string(i),
                                    geo::ProfileEdge::Kind::arc,
                                    {low, on(angle, outer_ + 0.6 * wide), high}});
            at = angle + half;
            from = high;
        }
        const geo::Point2d last = on(end, outer_);
        arc(spec, "outside" + std::to_string(rings_ + 1), middle, outer_, at, end, from, last);
        return last;
    }

    const geo::GeometryKernel& kernel_;
    double outer_;
    double inner_;
    double hole_;
    int rings_;
    double play_ = 0.0;
    double rim_ = 0.0; ///< outer radius of the rim
};

class BaubleType final : public GeneratorType {
public:
    std::string_view id() const override { return "bauble"; }
    int version() const override { return 1; }
    int newBodies() const override { return 2; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"diameter", QuantityKind::length, "60"},
                          {"wall", QuantityKind::length, "2.4"},
                          {"rings", QuantityKind::plain, "1"},
                          {"holeDiameter", QuantityKind::length, "3"},
                          {"clearance", QuantityKind::length, "0.2"}});
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        LimitList all;
        all.add("diameter", 30, 150, 1, 40, 90);
        // Each half of the wall is wider than two lines, also at the seam.
        all.add("wall", 2.4, std::clamp(0.1 * valueOf(p, "diameter"), 2.4, 5.0), 0.2, 2.4, 3.2);
        all.add("rings", 0, 3, 1).whole = true;
        all.add("holeDiameter", 2, 6, 0.5, 2, 4);
        all.add("clearance", 0, 0.5, 0.05).rolls = false;
        return all.take();
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        const auto variant = [](double diameter, double wall, double rings, double hole) {
            return GeneratorValues{
                {"diameter", diameter}, {"wall", wall}, {"rings", rings}, {"holeDiameter", hole}};
        };
        return {variant(60, 2.4, 1, 3), variant(60, 2.4, 0, 3), variant(70, 2.4, 3, 3),
                variant(40, 2.4, 2, 2), variant(90, 3, 2, 4),   variant(120, 3, 3, 5)};
    }

    Description describe(const ResolvedParams& p) const override {
        return {"bauble", {p.at("diameter"), p.at("wall")}};
    }

    /// The wall and the hole for the thread stay as they are when the ball is made larger.
    std::vector<std::string> sizeParameters() const override { return {"diameter"}; }

    geo::Point3d bodyCentre(const ResolvedParams& p) const override {
        return {valueOf(p, "x"), valueOf(p, "y"),
                valueOf(p, "z") + (valueOf(p, "diameter") / 2.0 + kUnderHole +
                                   valueOf(p, "holeDiameter") + kRound) /
                                      2.0};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double wide = valueOf(p, "diameter");
        std::vector<HandleSpec> out;
        addRing(out, "diameter", HandleKind::distance, valueOf(p, "x"), valueOf(p, "y"),
                valueOf(p, "z"), wide / 2.0, wide);
        for (HandleSpec& handle : out) {
            handle.travel = 0.5; // both sides move
        }
        return out;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.feature.outputs.size() != 2) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "bauble: makes two bodies");
        }
        const ResolvedParams& p = input.params;
        const Maker maker(p, context.kernel);
        const geo::Point3d base{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")};
        // Rings stand out a little: they count for the distance.
        const double apart = 1.06 * valueOf(p, "diameter") + kApart;
        std::vector<geo::NamedSolid> halves;
        halves.push_back(maker.upper(base));
        halves.push_back(maker.lower({base.x + apart, base.y, base.z}));
        FeatureResult result;
        std::size_t next = 0;
        for (geo::NamedSolid& half : halves) {
            geo::NamedSolid made = turnedBody(input, context, std::move(half), bodyCentre(p));
            result.outputs.push_back(
                {input.feature.outputs.at(next++), std::move(made.solid), std::move(made.faces)});
        }
        return result;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeBaubleType() {
    return std::make_unique<BaubleType>();
}
} // namespace detail

} // namespace fission::features
