// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The gear generator (AP-4.8c): a spur gear with involute teeth, pressure angle 20 degrees, no
// profile shift, as a rack with the basic profile of ISO 53 would cut it (addendum 1 m, dedendum
// 1.25 m). Formulas: G. Niemann, H. Winter, Maschinenelemente II; the involute function is
// inv(a) = tan(a) - a. Below the involute the foot of the tooth is the path of the rack's corner
// (a trochoid): with fewer than about 21 teeth it cuts into the flank, as on a real gear, and so
// any two gears of one module turn in each other.
//
// Two gears of module m run at the axle distance m (z1 + z2) / 2. `clearance` is the play between
// a pair of teeth: each gear gives half of it. Tips narrower than a nozzle are cut lower, never
// printed too thin.

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/generator.h"
#include "fission/features/builtin.h"
#include "fission/geo/primitives.h"

#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
constexpr double kPressure = 20.0 * kPi / 180.0;
constexpr double kDedendum = 1.25;      // times the module
constexpr double kThinnestTip = 0.45;   // mm: one line of a 0.4 mm nozzle
constexpr double kLargestWheel = 250.0; // mm across: it has to fit on the bed
// Foot and flank are three arcs each: within 0.002 mm of the involute and 0.005 mm of the foot for
// every gear inside the limits. Arcs make true cylinder faces, which are quick to mesh and to cut.
constexpr int kArcs = 3;
constexpr int kCurvePoints = 2 * kArcs + 1;

double involute(double angle) {
    return std::tan(angle) - angle;
}

double footRadius(double module, double teeth) {
    return module * (teeth - 2.0 * kDedendum) / 2.0;
}

struct Polar {
    double radius = 0.0;
    double angle = 0.0; ///< from the middle of the tooth
};

// Half a tooth: the foot from the bottom of the gap to the flank, and the flank up to the tip.
struct HalfTooth {
    std::vector<Polar> foot;
    std::vector<Polar> flank; ///< starts where the foot ends
};

class ToothMaker {
public:
    ToothMaker(double module, int teeth, double clearance)
        : pitch_(module * teeth / 2.0), base_(pitch_ * std::cos(kPressure)),
          depth_(kDedendum * module), half_((kPi * module / 2.0 - clearance / 2.0) / 2.0),
          corner_(half_ + depth_ * std::tan(kPressure)), highest_(pitch_ + module) {}

    HalfTooth make() const {
        HalfTooth tooth;
        const double start = corner_ / pitch_;
        const double end = footEnd(start);
        for (int i = 0; i < kCurvePoints; ++i) {
            tooth.foot.push_back(footAt(start + (end - start) * i / (kCurvePoints - 1)));
        }
        const double low = tooth.foot.back().radius;
        const double high = tipRadius(low);
        // Even steps of the roll angle: close together where the involute bends most.
        const auto roll = [this](double radius) {
            return std::sqrt(std::max(0.0, radius * radius / (base_ * base_) - 1.0));
        };
        for (int i = 0; i < kCurvePoints; ++i) {
            const double t = roll(low) + (roll(high) - roll(low)) * i / (kCurvePoints - 1);
            const double radius = base_ * std::sqrt(1.0 + t * t);
            tooth.flank.push_back({radius, flankAngle(radius)});
        }
        tooth.flank.front() = tooth.foot.back();
        return tooth;
    }

private:
    // Half the angle the tooth takes up at `radius` (on the involute).
    double flankAngle(double radius) const {
        return half_ / pitch_ + involute(kPressure) -
               involute(std::acos(std::clamp(base_ / radius, 0.0, 1.0)));
    }

    // Where the corner of the rack is in the gear once the gear has turned by `turn`.
    Polar footAt(double turn) const {
        const double along = corner_ - pitch_ * turn;
        const double up = pitch_ - depth_;
        return {std::hypot(along, up), std::atan2(along, up) + turn};
    }

    // The turn at which the foot meets the flank.
    double footEnd(double start) const {
        const double contact = (corner_ + depth_ / std::tan(kPressure)) / pitch_;
        if (depth_ <= pitch_ * std::sin(kPressure) * std::sin(kPressure)) {
            return contact; // smoothly, no undercut
        }
        // Undercut: the corner leaves the tooth where its path crosses the involute.
        const auto outside = [this](double turn) {
            const Polar at = footAt(turn);
            return at.radius > base_ && at.angle >= flankAngle(at.radius);
        };
        constexpr int kSteps = 400;
        double inside = start;
        for (int i = 1; i <= kSteps; ++i) {
            const double turn = start + (contact - start) * i / kSteps;
            if (footAt(turn).radius > base_ && outside(turn)) {
                double out = turn;
                for (int k = 0; k < 60; ++k) {
                    const double middle = (inside + out) / 2.0;
                    (outside(middle) ? out : inside) = middle;
                }
                return out;
            }
            inside = turn;
        }
        return contact;
    }

    double tipRadius(double low) const {
        const auto wide = [this](double radius) {
            return 2.0 * radius * flankAngle(radius) >= kThinnestTip;
        };
        if (wide(highest_)) {
            return highest_;
        }
        double good = std::max(low, base_);
        double thin = highest_;
        for (int k = 0; k < 60; ++k) {
            const double middle = (good + thin) / 2.0;
            (wide(middle) ? good : thin) = middle;
        }
        return good;
    }

    double pitch_;   ///< radius
    double base_;    ///< radius of the circle the involute unrolls from
    double depth_;   ///< from the pitch circle to the bottom of the gaps
    double half_;    ///< half the thickness of a tooth on the pitch circle
    double corner_;  ///< of the rack, from the middle of the tooth
    double highest_; ///< radius of the tips
};

geo::ProfileSpec gearProfile(double module, int teeth, double clearance) {
    const HalfTooth half = ToothMaker(module, teeth, clearance).make();
    geo::ProfileSpec spec;
    // The first tooth points to the back (+Y); counter-clockwise from there. `side` -1 is the
    // right flank seen from the middle. Angles are reckoned per tooth, so equal points come out
    // as equal numbers.
    const auto place = [teeth](const Polar& at, int tooth, double side) {
        const double angle = kPi / 2.0 + 2.0 * kPi * (tooth % teeth) / teeth + side * at.angle;
        return geo::Point2d{at.radius * std::cos(angle), at.radius * std::sin(angle)};
    };
    using Kind = geo::ProfileEdge::Kind;
    const Polar tip{half.flank.back().radius, 0.0};
    const double gap = half.foot.front().radius;
    for (int t = 0; t < teeth; ++t) {
        const std::string name = "tooth" + std::to_string(t + 1);
        // The arcs of one curve, numbered from the bottom of the gap to the tip: up on the right
        // of the tooth, down on its left.
        const auto arcs = [&](const std::vector<Polar>& points, const std::string& what,
                              double side) {
            for (int i = 0; i < kArcs; ++i) {
                const bool up = side < 0.0;
                const int arc = up ? i : kArcs - 1 - i;
                const auto low = static_cast<std::size_t>(2 * arc);
                spec.outline.push_back(
                    {name + what + std::to_string(arc + 1),
                     Kind::arc,
                     {place(points[up ? low : low + 2], t, side), place(points[low + 1], t, side),
                      place(points[up ? low + 2 : low], t, side)}});
            }
        };
        arcs(half.foot, "RightFoot", -1.0);
        arcs(half.flank, "Right", -1.0);
        spec.outline.push_back({name + "Tip",
                                Kind::arc,
                                {place(half.flank.back(), t, -1.0), place(tip, t, 1.0),
                                 place(half.flank.back(), t, 1.0)}});
        arcs(half.flank, "Left", 1.0);
        arcs(half.foot, "LeftFoot", 1.0);
        spec.outline.push_back(
            {"gap" + std::to_string(t + 1),
             Kind::arc,
             {place(half.foot.front(), t, 1.0), place({gap, kPi / teeth}, t, 1.0),
              place(half.foot.front(), t + 1, -1.0)}});
    }
    return spec;
}

class GearType final : public GeneratorType {
public:
    std::string_view id() const override { return "gear"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"teeth", QuantityKind::plain, "20"},
                          {"module", QuantityKind::plain, "1"},
                          {"height", QuantityKind::length, "6"},
                          {"bore", QuantityKind::length, "5"},
                          {"hubHeight", QuantityKind::length, "0"},
                          {"hubDiameter", QuantityKind::length, "10"},
                          {"clearance", QuantityKind::length, "0.2"}},
                         /*prismatic=*/true);
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double module = std::max(valueOf(p, "module"), 0.01);
        const double foot = 2.0 * footRadius(module, valueOf(p, "teeth"));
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
        add("module", 0.5, 3, 0.25, 0, 0).choices = {0.5, 0.75, 1, 1.25, 1.5, 2, 2.5, 3};
        add("teeth", 8, std::clamp(std::floor(kLargestWheel / module - 2.0), 8.0, 100.0), 1, 12, 40)
            .whole = true;
        // More play than this and small teeth no longer reach each other.
        add("clearance", 0, std::min(0.5, 0.4 * module), 0.05, 0, 0).rolls = false;
        add("height", 2, 50, 0.5, 4, 12);
        const bool hub = valueOf(p, "hubHeight") > 0.0;
        add("hubHeight", 0, 30, 0.5, 0, 6);
        add("hubDiameter", std::min(3.0, foot - 0.4), foot - 0.4, 0.5, 0.4 * foot, 0.7 * foot)
            .active = hub;
        // Round the bore stays a wall of 1 mm below the teeth, of 0.8 mm in the hub.
        add("bore", 0, hub ? valueOf(p, "hubDiameter") - 1.6 : foot - 2.0, 0.5, 0.2 * foot,
            0.5 * foot);
        return all;
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        return {{{"module", 1}, {"teeth", 20}, {"height", 6}, {"bore", 5}, {"hubHeight", 0}},
                {{"module", 2}, {"teeth", 12}, {"height", 8}, {"bore", 5}, {"hubHeight", 0}},
                {{"module", 1.5},
                 {"teeth", 24},
                 {"height", 6},
                 {"bore", 8},
                 {"hubHeight", 6},
                 {"hubDiameter", 16}},
                {{"module", 1},
                 {"teeth", 40},
                 {"height", 5},
                 {"bore", 8},
                 {"hubHeight", 5},
                 {"hubDiameter", 16}},
                {{"module", 1}, {"teeth", 60}, {"height", 4}, {"bore", 40}, {"hubHeight", 0}},
                {{"module", 3}, {"teeth", 10}, {"height", 12}, {"bore", 8}, {"hubHeight", 0}}};
    }

    /// Teeth, module and the pitch circle: half the pitch circles of two gears together are the
    /// distance of their axles.
    Description describe(const ResolvedParams& p) const override {
        return {"gear",
                {p.at("teeth"), p.at("module"),
                 Quantity{valueOf(p, "module") * valueOf(p, "teeth"),
                          dimensionOf(QuantityKind::length)}}};
    }

    /// A gear that is only made larger no longer fits the others: its size is teeth and module.
    std::vector<std::string> sizeParameters() const override { return {}; }

    geo::Point3d bodyCentre(const ResolvedParams& p) const override {
        return {valueOf(p, "x"), valueOf(p, "y"),
                valueOf(p, "z") + (valueOf(p, "height") + valueOf(p, "hubHeight")) / 2.0};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double x = valueOf(p, "x");
        const double y = valueOf(p, "y");
        const double z = valueOf(p, "z");
        const double h = valueOf(p, "height");
        const double bore = valueOf(p, "bore");
        const double hub = valueOf(p, "hubHeight");
        const double wide = valueOf(p, "hubDiameter");
        std::vector<HandleSpec> out;
        // On the ring between the hub (or the bore) and the teeth.
        const double foot = footRadius(valueOf(p, "module"), valueOf(p, "teeth"));
        const double inner = (hub > 0.0 ? wide : bore) / 2.0;
        addRing(out, "height", HandleKind::distance, x, y, z + h, (foot + inner) / 2.0, h);
        for (HandleSpec& handle : out) {
            handle.direction = {0, 0, 1};
        }
        const std::size_t details = out.size();
        if (bore > 0.0) {
            addRing(out, "bore", HandleKind::distance, x, y, z + h + hub, bore / 2.0, bore);
        }
        if (hub > 0.0) {
            addRing(out, "hubDiameter", HandleKind::distance, x, y, z + h + hub, wide / 2.0, wide);
        }
        for (std::size_t i = details; i < out.size(); ++i) {
            out[i].travel = 0.5; // both sides move
        }
        markRole(out, details, HandleRole::detail);
        return out;
    }

    std::optional<ResolvedParams> throughParams(const ResolvedParams& params,
                                                double reach) const override {
        return valueOf(params, "hubHeight") > 0.0 ? std::nullopt : prismaticThrough(params, reach);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const ResolvedParams& p = input.params;
        const geo::Point3d base{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")};
        geo::ProfileSpec spec =
            gearProfile(valueOf(p, "module"), static_cast<int>(std::lround(valueOf(p, "teeth"))),
                        valueOf(p, "clearance"));
        spec.height = valueOf(p, "height");
        spec.bore = valueOf(p, "bore") / 2.0;
        spec.hubHeight = valueOf(p, "hubHeight");
        spec.hubRadius = valueOf(p, "hubDiameter") / 2.0;
        geo::NamedSolid made =
            turnedBody(input, context, context.kernel.makePrimitive(spec, base), bodyCentre(p));
        FeatureResult result;
        result.outputs.push_back(
            {input.feature.outputs.at(0), std::move(made.solid), std::move(made.faces)});
        return result;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeGearType() {
    return std::make_unique<GearType>();
}
} // namespace detail

} // namespace fission::features
