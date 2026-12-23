// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The snowflake generator (AP-4.8h): six equal arms, each with pairs of branches, and twigs on
// those, all at 60 degrees like in a crystal. A seed decides where they are and how long. Every bar
// is as wide as asked and ends in a point of 120 degrees.
//
// The outline is written down directly, without merging bars. That works because no two bars
// touch, except at their roots:
//   - branches of one side are parallel, at least a bar and a gap apart;
//   - a branch ends half a gap before the line halfway to the next arm (30 degrees);
//   - a twig stays on its side of the middle between two branches, and of that same line.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/generator.h"
#include "fission/features/builtin.h"
#include "fission/geo/primitives.h"

#include "generator_limits.h"
#include "primitives.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
const double kSin60 = std::sqrt(3.0) / 2.0;
constexpr int kMostBranches = 6;

/// What follows from the sizes alone, before any number is drawn. Lengths in mm, along the arm
/// from the middle of the flake.
struct Room {
    double radius = 0.0;
    double bar = 0.0;
    double gap = 0.0;      ///< air between two bars
    double coreLow = 0.0;  ///< the plate in the middle: from its centre to its sides, smallest
    double coreHigh = 0.0; ///< and largest
    double first = 0.0;    ///< the lowest place for a branch
    double last = 0.0;     ///< the highest
    double apart = 0.0;    ///< the least distance of two branches

    int branches() const {
        return std::clamp(1 + static_cast<int>(std::floor((last - first) / apart + 1e-9)), 1,
                          kMostBranches);
    }
    /// Where the edge of the arm leaves the plate in the middle.
    double armStart(double core) const { return (core - bar / 4.0) / kSin60; }
};

Room roomOf(const ResolvedParams& p) {
    Room room;
    room.radius = valueOf(p, "diameter") / 2.0;
    room.bar = valueOf(p, "web");
    room.gap = std::max(0.8, 0.5 * room.bar);
    room.coreLow = std::max(room.bar + 0.5, valueOf(p, "bore") / 2.0 + 1.2);
    room.coreHigh = std::max(room.coreLow, 0.22 * room.radius);
    room.first =
        std::max(room.armStart(room.coreHigh) + 0.29 * room.bar + 0.5, 3.0 * room.bar + room.gap);
    room.last = 0.85 * room.radius - 0.87 * room.bar;
    room.apart = (room.bar + room.gap) / kSin60;
    return room;
}

/// Half an arm, the arm pointing up: the right side from the plate in the middle to the tip, each
/// piece with a name (the piece starts at its point).
struct Corner {
    std::string name;
    geo::Point2d at;
};

class ArmMaker {
public:
    ArmMaker(const Room& room, int branches, std::uint64_t seed)
        : room_(room), bar_(room.bar), engine_(seed) {
        core_ = room.coreLow + draw() * (room.coreHigh - room.coreLow);
        // Evenly spread, and moved about as far as the least distance allows.
        const double span = std::max(0.0, room.last - room.first);
        const double step = branches > 1 ? span / (branches - 1) : 0.0;
        const double play = branches > 1 ? std::max(0.0, step - room.apart) / 2.0 : 0.0;
        for (int i = 0; i < branches; ++i) {
            const double chance = draw();
            const double even =
                branches > 1 ? room.first + step * i : room.first + (0.4 + 0.6 * chance) * span;
            places_.push_back(std::clamp(even + (branches > 1 ? (2.0 * chance - 1.0) * play : 0.0),
                                         room.first, std::max(room.first, room.last)));
        }
    }

    double core() const { return core_; }

    std::vector<Corner> make() {
        out_.clear();
        put("Root", {bar_ / 2.0, room_.armStart(core_)});
        for (std::size_t i = 0; i < places_.size(); ++i) {
            branch(i);
        }
        put("Tip", {bar_ / 2.0, room_.radius - kShoulder * bar_});
        return std::move(out_);
    }

private:
    // A point of 120 degrees starts this far (times the bar) before its end.
    static constexpr double kShoulder = 0.28867513459481287; // tan(30) / 2
    // How far a bar that leaves at 60 degrees reaches along the edge it leaves: from -kShoulder to
    // +kFoot (times the bar).
    static constexpr double kFoot = 0.86602540378443865;

    double draw() { return static_cast<double>(engine_() >> 11U) * 0x1.0p-53; }

    void put(std::string name, geo::Point2d at) { out_.push_back({std::move(name), at}); }

    void branch(std::size_t i) {
        // Always the same count of numbers for a branch: one that is shorter does not change the
        // ones after it.
        const double size = draw();
        const double where = draw();
        const double upChance = draw();
        const double upSize = draw();
        const double downChance = draw();
        const double downSize = draw();

        const double y = places_[i];
        const double reach = 0.97 * room_.radius;
        const double inCircle =
            (std::sqrt(std::max(0.0, 4.0 * reach * reach - 3.0 * y * y)) - y) / 2.0;
        const double longest = std::min(y - bar_ - room_.gap, inCircle);
        const double length = std::max(2.0 * bar_, (0.45 + 0.55 * size) * longest);
        // `s` along the branch, `q` across it (up is positive).
        const auto at = [y](double s, double q) {
            return geo::Point2d{s * kSin60 - q / 2.0, y + s / 2.0 + q * kSin60};
        };
        const std::string name = "Branch" + std::to_string(i + 1);

        const double from = room_.apart; // a bar and a gap beside the arm
        const double to = length - (kFoot + kShoulder) * bar_ - 0.3;
        const double foot = from + (0.2 + 0.6 * where) * (to - from);
        const auto twig = [&](double side, double chance, double part, double limit) {
            const double wanted = std::min(limit, (0.6 + 0.4 * part) * 0.6 * length);
            if (to <= from || chance > 0.8 || wanted < 1.6 * bar_) {
                return std::vector<geo::Point2d>{};
            }
            const double h = bar_ / 2.0;
            const double neck = wanted - kShoulder * bar_;
            // Along the twig (1/2, sin 60), and across it back to the arm (-sin 60, 1/2).
            return std::vector<geo::Point2d>{
                at(foot - kShoulder * bar_, side * h),
                at(foot + neck / 2.0 - kSin60 * h, side * (neck * kSin60 + h / 2.0)),
                at(foot + wanted / 2.0, side * wanted * kSin60),
                at(foot + neck / 2.0 + kSin60 * h, side * (neck * kSin60 - h / 2.0)),
                at(foot + kFoot * bar_, side * h)};
        };
        // Down: the branch below, or nothing, and the line halfway to the next arm. Up: the branch
        // above, and the circle.
        double down = (y - foot) / 2.0 - room_.gap / 2.0;
        if (i > 0) {
            down = std::min(down, (y - places_[i - 1]) / 2.0 - room_.gap / (2.0 * kSin60));
        }
        double up = std::sqrt(std::max(0.0, reach * reach - foot * foot * 0.75)) - y - foot / 2.0;
        if (i + 1 < places_.size()) {
            up = std::min(up, (places_[i + 1] - y) / 2.0 - room_.gap / (2.0 * kSin60));
        }

        put(name + "Down", at(kShoulder * bar_, -bar_ / 2.0));
        const auto under = twig(-1.0, downChance, downSize, down);
        for (std::size_t k = 0; k < under.size(); ++k) {
            put(name + "TwigDown" + std::to_string(k + 1), under[k]);
        }
        put(name + "TipDown", at(length - kShoulder * bar_, -bar_ / 2.0));
        put(name + "TipUp", at(length, 0.0));
        put(name + "Up", at(length - kShoulder * bar_, bar_ / 2.0));
        const auto over = twig(1.0, upChance, upSize, up);
        for (std::size_t k = 0; k < over.size(); ++k) {
            put(name + "TwigUp" + std::to_string(k + 1), over[over.size() - 1 - k]);
        }
        put("Arm" + std::to_string(i + 1), at(kFoot * bar_, bar_ / 2.0));
    }

    Room room_;
    double bar_;
    std::mt19937_64 engine_;
    double core_ = 0.0;
    std::vector<double> places_;
    std::vector<Corner> out_;
};

geo::ProfileSpec flake(const ResolvedParams& p) {
    const Room room = roomOf(p);
    ArmMaker maker(room, static_cast<int>(std::lround(valueOf(p, "branches"))),
                   static_cast<std::uint64_t>(std::llround(valueOf(p, "seed"))));
    const std::vector<Corner> side = maker.make();
    // Once round: up the right side of an arm, down its left side, along the plate to the next arm.
    std::vector<Corner> corners;
    for (int arm = 0; arm < 6; ++arm) {
        const double c = std::cos(arm * kPi / 3.0);
        const double s = std::sin(arm * kPi / 3.0);
        const auto turned = [c, s](const geo::Point2d& at) {
            return geo::Point2d{c * at.x - s * at.y, s * at.x + c * at.y};
        };
        const std::string name = "arm" + std::to_string(arm + 1);
        for (const Corner& corner : side) {
            corners.push_back({name + "Right" + corner.name, turned(corner.at)});
        }
        corners.push_back({name + "LeftTip", turned({0.0, room.radius})});
        // Backwards, every piece starts where it ended on the other side.
        for (std::size_t i = side.size(); i-- > 0;) {
            const geo::Point2d mirrored{-side[i].at.x, side[i].at.y};
            corners.push_back(
                {i > 0 ? name + "Left" + side[i - 1].name : "core" + std::to_string(arm + 1),
                 turned(mirrored)});
        }
    }
    geo::ProfileSpec spec;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        spec.outline.push_back({corners[i].name,
                                geo::ProfileEdge::Kind::line,
                                {corners[i].at, corners[(i + 1) % corners.size()].at}});
    }
    spec.height = valueOf(p, "height");
    spec.bore = valueOf(p, "bore") / 2.0;
    return spec;
}

class SnowflakeType final : public GeneratorType {
public:
    std::string_view id() const override { return "snowflake"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"seed", QuantityKind::plain, "1"},
                          {"diameter", QuantityKind::length, "80"},
                          {"web", QuantityKind::length, "2.4"},
                          {"branches", QuantityKind::plain, "4"},
                          {"height", QuantityKind::length, "3"},
                          {"bore", QuantityKind::length, "0"}},
                         /*prismatic=*/true);
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double wide = valueOf(p, "diameter");
        LimitList all;
        all.add("seed", 1, 9999, 1).whole = true;
        all.add("diameter", 30, 200, 1, 50, 120);
        all.add("web", 1.2, std::clamp(wide / 20.0, 1.2, 6.0), 0.1, wide / 40.0, wide / 25.0);
        all.add("bore", 0, 0.2 * wide, 0.5).rolls = false;
        all.add("branches", 1, roomOf(p).branches(), 1, 2, kMostBranches).whole = true;
        all.add("height", 1, 20, 0.5, 2, 5);
        return all.take();
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        const auto variant = [](double seed, double wide, double web, double branches) {
            return GeneratorValues{
                {"seed", seed}, {"diameter", wide}, {"web", web}, {"branches", branches}};
        };
        return {variant(1, 80, 2.4, 4), variant(7, 80, 2.4, 3), variant(12, 100, 2.4, 5),
                variant(23, 60, 2, 3),  variant(42, 120, 3, 6), variant(77, 80, 3.5, 2)};
    }

    Description describe(const ResolvedParams& p) const override {
        return {"snowflake", {p.at("diameter"), p.at("height"), p.at("seed")}};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double x = valueOf(p, "x");
        const double y = valueOf(p, "y");
        const double z = valueOf(p, "z");
        const double h = valueOf(p, "height");
        const double wide = valueOf(p, "diameter");
        std::vector<HandleSpec> out;
        addRing(out, "diameter", HandleKind::distance, x, y, z + h / 2.0, wide / 2.0, wide, false,
                6, kPi / 2.0);
        for (HandleSpec& handle : out) {
            handle.travel = 0.5; // both sides move
        }
        // On an arm: the middle may have a hole.
        out.push_back(
            makeHandle("height", HandleKind::distance, {x, y + 0.35 * wide, z + h}, {0, 0, 1}, h));
        return out;
    }

    std::optional<ResolvedParams> throughParams(const ResolvedParams& params,
                                                double reach) const override {
        return prismaticThrough(params, reach);
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const ResolvedParams& p = input.params;
        const geo::Point3d base{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")};
        geo::NamedSolid made =
            turnedBody(input, context, context.kernel.makePrimitive(flake(p), base), bodyCentre(p));
        FeatureResult result;
        result.outputs.push_back(
            {input.feature.outputs.at(0), std::move(made.solid), std::move(made.faces)});
        return result;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeSnowflakeType() {
    return std::make_unique<SnowflakeType>();
}
} // namespace detail

} // namespace fission::features
