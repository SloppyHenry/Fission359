// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The vase generator (AP-4.8e): a smooth profile through four widths (foot, belly, neck, rim), a
// round or an angular outline, twisted on its way up. The limits keep it fit for printing in one
// go: from one height to the next the outline only grows as fast as a 0.4 mm line can follow, so
// there are no flat roofs and no islands, and a whole vase works with the vase mode of a slicer
// (one wall in a single line).
// AP-5.11: belly and neck stand at any height, the top can have an outline of its own, the floor
// has its own thickness, and the rim can end in waves or in a lip.

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/generator.h"
#include "fission/features/builtin.h"
#include "fission/geo/primitives.h"

#include "generator_limits.h"
#include "primitives.h"
#include "vessel_outline.h"

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
constexpr std::array<const char*, 4> kWidths = {"footDiameter", "bellyDiameter", "neckDiameter",
                                                "rimDiameter"};
constexpr std::array<const char*, 3> kPlaceNames = {"", "bellyHeight", "neckHeight"};
/// mm to the side per mm up, from one width to the next. Between them the smooth profile is at most
/// one and a half times as steep, wherever the widths stand: 34 degrees.
constexpr double kSteepest = 0.45;
constexpr int kLevels = 32; ///< steps of the smooth sides
/// The same for a corner that moves in or out because the outline is another one at the top.
constexpr double kSteepestChange = 0.35;
constexpr double kLipReach = 3.0;      ///< a lip bends out over this many times its width,
constexpr double kLeastLipReach = 3.0; ///< and over this many mm at least
/// All that leans at the edge of a lip together: a little less than 45 degrees.
constexpr double kSteepestEdge = 0.9;
constexpr double kLeastRoom = 0.15;  ///< what is left of that for the lip in any case
constexpr double kWaveStart = 0.7;   ///< the waves of the rim begin here (part of the height)
constexpr double kSmallest = 25.0;   ///< the least width
constexpr double kLeastInside = 3.0; ///< mm from the middle to the inside

/// Where the four widths are, as a part of the height.
std::array<double, 4> placesOf(const ResolvedParams& p) {
    return {0.0, valueOf(p, "bellyHeight") / 100.0, valueOf(p, "neckHeight") / 100.0, 1.0};
}

std::vector<double> allCorners() {
    return {0, 4, 5, 6, 8, 10, 12, 16, 20};
}

double leanAtRim(const ResolvedParams& p, double slope);

/// The profile: a cubic from width to width that never swings beyond them (Fritsch and Butland,
/// "A method for constructing local monotone piecewise cubic interpolants", 1984).
class Profile {
public:
    explicit Profile(const ResolvedParams& p)
        : height_(valueOf(p, "height")), lip_(valueOf(p, "lip")) {
        const std::array<double, 4> places = placesOf(p);
        for (std::size_t i = 0; i < 4; ++i) {
            radius_[i] = valueOf(p, kWidths[i]) / 2.0;
            z_[i] = places[i] * height_;
        }
        radius_[3] -= lip_; // the rim is as wide as its lip
        std::array<double, 3> chord{};
        for (std::size_t i = 0; i < 3; ++i) {
            chord[i] = (radius_[i + 1] - radius_[i]) / (z_[i + 1] - z_[i]);
        }
        slope_ = {chord[0], between(chord[0], chord[1]), between(chord[1], chord[2]), chord[2]};
        // Where the side runs outwards already the lip bends over a longer way: 2 lip / reach is
        // how steep it is at its edge, on top of the side.
        const double room =
            lip_ > 0.0 ? std::max(kSteepestEdge - leanAtRim(p, slope_[3]), kLeastRoom) : 1.0;
        reach_ = std::max({kLipReach * lip_, kLeastLipReach, 2.0 * lip_ / room});
    }

    double radius(double z) const {
        const double out = alongLip(z);
        return at(z).first + lip_ * out * out;
    }
    double slope(double z) const { return at(z).second + 2.0 * alongLip(z) * lip_ / reach_; }

    /// `kLevels` steps from `from` to the top, with some more where a lip bends out.
    std::vector<double> levels(double from) const {
        std::vector<double> all;
        const double bend = height_ - reach_;
        for (int i = 0; i <= kLevels; ++i) {
            const double z = i == kLevels ? height_ : from + (height_ - from) * i / kLevels;
            if (lip_ <= 0.0 || z < bend - 0.5) {
                all.push_back(z);
            }
        }
        for (int i = 0; lip_ > 0.0 && i <= kLipLevels; ++i) {
            all.push_back(i == kLipLevels ? height_ : bend + (height_ - bend) * i / kLipLevels);
        }
        return all;
    }

private:
    static constexpr int kLipLevels = 6;

    /// 0 below the lip, 1 at its edge.
    double alongLip(double z) const {
        return lip_ > 0.0 ? std::max(0.0, 1.0 - (height_ - z) / reach_) : 0.0;
    }

    static double between(double a, double b) { return a * b > 0.0 ? 2.0 * a * b / (a + b) : 0.0; }

    std::pair<double, double> at(double z) const {
        std::size_t i = 0;
        while (i < 2 && z > z_[i + 1]) {
            ++i;
        }
        const double h = z_[i + 1] - z_[i];
        const double t = std::clamp((z - z_[i]) / h, 0.0, 1.0);
        const double a = radius_[i];
        const double b = radius_[i + 1];
        const double da = h * slope_[i];
        const double db = h * slope_[i + 1];
        const double value =
            a + t * (da + t * (3 * (b - a) - 2 * da - db + t * (2 * (a - b) + da + db)));
        const double rise =
            da + t * (2 * (3 * (b - a) - 2 * da - db) + 3 * t * (2 * (a - b) + da + db));
        return {value, rise / h};
    }

    double height_;
    double lip_;
    double reach_ = kLeastLipReach; ///< the height over which the lip bends
    std::array<double, 4> radius_{};
    std::array<double, 4> z_{};
    std::array<double, 4> slope_{};
};

/// The outline at radius 1.
struct Shape {
    std::vector<geo::Point2d> corners; ///< none: round
    double middle = 1.0;               ///< from the middle to every side
};

Shape shapeOf(const ResolvedParams& p) {
    Shape shape;
    const int corners = static_cast<int>(std::lround(valueOf(p, "corners")));
    if (corners < 3) {
        return shape;
    }
    const double half = kPi / corners;
    // How far the middle of a side may move in: no corner gets sharper than a right angle.
    const double deepest =
        std::max(0.0, 1.0 - 1.0 / (std::cos(half) * (std::cos(half) + std::sin(half))));
    const double depth = std::clamp(valueOf(p, "fluting") / 100.0, 0.0, 1.0) * deepest;
    const bool fluted = depth > 1e-4;
    const double notch = std::cos(half) * (1.0 - depth);
    for (int i = 0; i < corners; ++i) {
        const double angle = 2.0 * half * i - kPi / 2.0 - half; // a side in front
        shape.corners.push_back({std::cos(angle), std::sin(angle)});
        if (fluted) {
            shape.corners.push_back(
                {notch * std::cos(angle + half), notch * std::sin(angle + half)});
        }
    }
    const double x = notch * std::cos(half);
    const double y = notch * std::sin(half);
    shape.middle = fluted ? y / std::hypot(1.0 - x, y) : std::cos(half);
    return shape;
}

int cornersOf(const ResolvedParams& p, const char* name) {
    return static_cast<int>(std::lround(valueOf(p, name)));
}

RayShape footShape(const ResolvedParams& p) {
    return {cornersOf(p, "corners"), valueOf(p, "fluting") / 100.0};
}

bool changes(const ResolvedParams& p) {
    return valueOf(p, "topOwn") >= 0.5;
}

RayShape topShape(const ResolvedParams& p) {
    return changes(p) ? RayShape(cornersOf(p, "topCorners"), valueOf(p, "topFluting") / 100.0)
                      : footShape(p);
}

bool angular(const ResolvedParams& p) {
    return !footShape(p).round() || !topShape(p).round();
}

/// Whether the outline is not the same at every height.
bool shifting(const ResolvedParams& p) {
    return (changes(p) && angular(p)) || valueOf(p, "waves") >= 1.0;
}

VesselOutline outlineOf(const ResolvedParams& p) {
    const int waves = std::max(0, cornersOf(p, "waves"));
    // As deep as looks good, but no steeper than a line can follow: neither round the rim nor up.
    const double rim = std::max(valueOf(p, "rimDiameter") / 2.0, 1.0);
    const double upwards = (1.0 - kWaveStart) * valueOf(p, "height");
    const double depth =
        waves > 0 ? std::min({0.07, 0.35 * kPi / (2.0 * waves), 0.125 * upwards / rim}) : 0.0;
    return {footShape(p), topShape(p), waves, depth, kWaveStart};
}

double turningOf(const ResolvedParams& p) {
    return angular(p) ? valueOf(p, "twist") * kPi / 180.0 / valueOf(p, "height") : 0.0;
}

/// How far the rim leans outwards without its lip, looked at all round: because the side runs
/// outwards with `slope`, because corners turn and because the outline changes.
double leanAtRim(const ResolvedParams& p, double slope) {
    constexpr double kStep = 1e-3;
    const VesselOutline outline = outlineOf(p);
    const auto here = outline.samples(1.0);
    const auto below = outline.samples(1.0 - kStep);
    const double radius = valueOf(p, "rimDiameter") / 2.0;
    const double turning = turningOf(p);
    double most = std::max(slope, 0.0);
    for (std::size_t i = 0; i < here.size(); ++i) {
        const geo::Point2d& at = here[i].at;
        const geo::Point2d& out = here[i].out;
        const double change = ((at.x - below[i].at.x) * out.x + (at.y - below[i].at.y) * out.y) /
                              (kStep * valueOf(p, "height"));
        const double round = turning * (at.x * out.y - at.y * out.x);
        most = std::max(most, slope * (at.x * out.x + at.y * out.y) + radius * (change + round));
    }
    return most;
}

/// By how much of its size the inside has to be smaller at `z` for a wall of 1 mm, looked at all
/// round. A side that leans is thinner than it is wide on a level: it gets more there.
double insetAt(const VesselOutline& outline, const Profile& profile, double turning, double height,
               double z) {
    const double step = 1e-3 * height;
    const double low = std::max(0.0, z - step);
    const double high = std::min(height, z + step);
    const auto here = outline.samples(z / height);
    const auto below = outline.samples(low / height);
    const auto above = outline.samples(high / height);
    const double radius = profile.radius(z);
    double most = 0.0;
    for (std::size_t i = 0; i < here.size(); ++i) {
        const geo::Point2d& at = here[i].at;
        const geo::Point2d& out = here[i].out;
        const double reach = at.x * out.x + at.y * out.y;
        const double change =
            ((above[i].at.x - below[i].at.x) * out.x + (above[i].at.y - below[i].at.y) * out.y) /
            (high - low);
        const double round = turning * (at.x * out.y - at.y * out.x);
        const double lean = profile.slope(z) * reach + radius * (change + round);
        most = std::max(most, std::hypot(1.0, lean) / (radius * reach));
    }
    return most;
}

/// The corners the top can have without a side that leans too much, and for `corners` how far it
/// can be fluted (percent).
struct TopChoices {
    std::vector<double> corners;
    double leastFluting = 0.0;
    double mostFluting = 100.0;
};

TopChoices topChoices(const ResolvedParams& p, double height, double widest) {
    TopChoices found;
    const RayShape foot = footShape(p);
    const int below = cornersOf(p, "corners");
    const double flutes = std::clamp(valueOf(p, "fluting"), 0.0, 100.0);
    const auto fits = [&](int corners, double fluting) {
        return widest / 2.0 * farthestApart(foot, RayShape(corners, fluting / 100.0)) <=
               kSteepestChange * height;
    };
    for (const double choice : allCorners()) {
        const int corners = static_cast<int>(choice);
        // What fits is one range: with more fluting a side goes in and in.
        double least = 200.0;
        double most = -1.0;
        const auto take = [&](double fluting) {
            least = std::min(least, fluting);
            most = std::max(most, fluting);
        };
        if (corners == below) {
            take(flutes);
        }
        for (int fluting = 0; fluting <= 100; fluting += 10) {
            if (fits(corners, fluting)) {
                take(fluting);
            }
        }
        if (most < 0.0) {
            continue;
        }
        found.corners.push_back(choice);
        if (corners == cornersOf(p, "topCorners")) {
            found.leastFluting = least;
            found.mostFluting = most;
        }
    }
    if (found.corners.empty()) { // corners that do not exist: refused elsewhere
        found.corners = allCorners();
    }
    return found;
}

class VaseType final : public GeneratorType {
public:
    std::string_view id() const override { return "vase"; }
    int version() const override { return 1; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"height", QuantityKind::length, "120"},
                          {"footDiameter", QuantityKind::length, "50"},
                          {"bellyDiameter", QuantityKind::length, "80"},
                          {"neckDiameter", QuantityKind::length, "45"},
                          {"rimDiameter", QuantityKind::length, "60"},
                          {"corners", QuantityKind::plain, "0"},
                          {"fluting", QuantityKind::plain, "0"},
                          {"twist", QuantityKind::angle, "0"},
                          {"hollow", QuantityKind::plain, "1"},
                          {"wall", QuantityKind::length, "1.6"},
                          {"bellyHeight", QuantityKind::plain, "40"}, // percent of the height
                          {"neckHeight", QuantityKind::plain, "78"},
                          {"topOwn", QuantityKind::plain, "0"}, // another outline at the top
                          {"topCorners", QuantityKind::plain, "0"},
                          {"topFluting", QuantityKind::plain, "0"},
                          {"floorOwn", QuantityKind::plain, "0"}, // not as thick as the wall
                          {"floor", QuantityKind::length, "1.6"},
                          {"waves", QuantityKind::plain, "0"},
                          {"lip", QuantityKind::length, "0"}});
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double height = std::max(valueOf(p, "height"), 1.0);
        LimitList all;
        all.add("height", 40, 250, 1, 80, 180);
        // In whole percent of the height, with some way between them.
        all.add("bellyHeight", 15, 65, 1, 30, 50).whole = true;
        all.add("neckHeight", std::clamp(std::ceil(valueOf(p, "bellyHeight")) + 15.0, 30.0, 80.0),
                90, 1, 65, 85)
            .whole = true;
        const std::array<double, 4> places = placesOf(p);
        all.add(kWidths[0], kSmallest, 150, 1, 35, 70);
        double widest = valueOf(p, kWidths[0]);
        double narrowest = widest;
        double least = kSmallest;
        for (std::size_t i = 1; i < 4; ++i) {
            const double before = valueOf(p, kWidths[i - 1]);
            const double step = 2.0 * kSteepest * std::max(places[i] - places[i - 1], 0.0) * height;
            least = std::max(kSmallest, before - step);
            all.add(kWidths[i], least, std::min(200.0, before + step), 1);
            widest = std::max(widest, valueOf(p, kWidths[i]));
            narrowest = std::min(narrowest, valueOf(p, kWidths[i]));
        }
        const double lip = std::max(valueOf(p, "lip"), 0.0);
        narrowest = std::min(narrowest, valueOf(p, kWidths[3]) - 2.0 * lip);

        ValueLimits& corners = all.add("corners", 0, 20, 1);
        corners.choices = allCorners();
        all.add("fluting", 0, 100, 5).active = !footShape(p).round();
        ValueLimits& own = all.add("topOwn", 0, 1, 1);
        own.toggle = true;
        own.rolls = false;
        TopChoices top;
        if (changes(p)) {
            top = topChoices(p, height, widest);
        } else {
            top.corners = allCorners();
        }
        ValueLimits& topCorners = all.add("topCorners", 0, 20, 1);
        topCorners.choices = top.corners;
        topCorners.active = changes(p);
        all.add("topFluting", top.leastFluting, top.mostFluting, 5).active =
            changes(p) && !topShape(p).round();
        // The edges lean no more than 45 degrees.
        const double turn =
            std::min(360.0, std::floor(180.0 / kPi * height / std::max(widest / 2.0, 1.0)));
        all.add("twist", -turn, turn, 5, -90, 90).active = angular(p);

        // The rim: a lip bends out as far as the way from the neck allows.
        ValueLimits& lips = all.add(
            "lip", 0, std::min({6.0, height / 20.0, (valueOf(p, kWidths[3]) - least) / 2.0}), 0.5);
        lips.rolls = false;
        ValueLimits& waves = all.add("waves", 0, 12, 1);
        waves.choices = {0, 4, 5, 6, 8, 10, 12};
        waves.rolls = false;

        all.addSwitch("hollow");
        const bool hollow = valueOf(p, "hollow") >= 0.5;
        all.add("wall", 1.2, std::min(4.0, thickestWall(p, height, narrowest)), 0.1, 1.2, 2.4)
            .active = hollow;
        ValueLimits& ownFloor = all.add("floorOwn", 0, 1, 1);
        ownFloor.toggle = true;
        ownFloor.rolls = false;
        ownFloor.active = hollow;
        ValueLimits& floor = all.add("floor", 0.8, std::min(20.0, height / 3.0), 0.2);
        floor.active = hollow && valueOf(p, "floorOwn") >= 0.5;
        floor.rolls = false;
        return all.take();
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        const auto variant = [](std::array<double, 5> sizes, double corners, double fluting,
                                double twist, double hollow) {
            return GeneratorValues{{"height", sizes[0]},
                                   {"footDiameter", sizes[1]},
                                   {"bellyDiameter", sizes[2]},
                                   {"neckDiameter", sizes[3]},
                                   {"rimDiameter", sizes[4]},
                                   {"corners", corners},
                                   {"fluting", fluting},
                                   {"twist", twist},
                                   {"hollow", hollow},
                                   {"wall", 1.6},
                                   {"bellyHeight", 40},
                                   {"neckHeight", 78},
                                   {"topOwn", 0},
                                   {"topCorners", 0},
                                   {"topFluting", 0},
                                   {"floorOwn", 0},
                                   {"waves", 0},
                                   {"lip", 0}};
        };
        return {variant({120, 50, 80, 45, 60}, 0, 0, 0, 1),
                variant({140, 60, 80, 50, 65}, 6, 0, 60, 1),
                variant({130, 50, 85, 55, 70}, 12, 100, 45, 1),
                variant({100, 45, 65, 70, 80}, 8, 60, 0, 1),
                variant({160, 70, 60, 50, 60}, 5, 0, 90, 1),
                variant({120, 60, 75, 60, 70}, 20, 100, -60, 0)};
    }

    Description describe(const ResolvedParams& p) const override {
        Quantity corners = p.at("corners");
        if (changes(p) && angular(p)) {
            corners.value = -1.0; // not the same at the foot and at the top
        }
        return {"vase", {p.at("height"), p.at("bellyDiameter"), corners, p.at("hollow")}};
    }

    /// The wall stays as it is when the vase is made larger.
    std::vector<std::string> sizeParameters() const override {
        return {"height", kWidths[0], kWidths[1], kWidths[2], kWidths[3]};
    }

    geo::Point3d bodyCentre(const ResolvedParams& p) const override {
        return {valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z") + valueOf(p, "height") / 2.0};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double x = valueOf(p, "x");
        const double y = valueOf(p, "y");
        const double z = valueOf(p, "z");
        const double height = valueOf(p, "height");
        std::vector<HandleSpec> out;
        const std::array<double, 4> places = placesOf(p);
        for (std::size_t i = 0; i < 4; ++i) {
            const double wide = valueOf(p, kWidths[i]);
            addRing(out, kWidths[i], HandleKind::distance, x, y, z + places[i] * height, wide / 2.0,
                    wide);
        }
        for (HandleSpec& handle : out) {
            handle.travel = 0.5; // both sides move
        }
        // Belly and neck go up and down on the side, between the dots of their widths.
        for (const std::size_t i : {std::size_t{1}, std::size_t{2}}) {
            const double up = places[i] * height;
            const double wide = valueOf(p, kWidths[i]) / 2.0;
            for (int k = 0; k < 8; ++k) {
                const double angle = kPi * (2 * k + 1) / 8.0;
                HandleSpec handle =
                    makeHandle(kPlaceNames[i], HandleKind::distance,
                               {x + wide * std::cos(angle), y + wide * std::sin(angle), z + up},
                               {0, 0, 1}, up, height / 100.0);
                handle.role = HandleRole::detail;
                out.push_back(std::move(handle));
            }
        }
        // On the rim: the middle is open.
        out.push_back(
            makeHandle("height", HandleKind::distance,
                       {x, y + (valueOf(p, kWidths[3]) - valueOf(p, "wall")) / 2.0, z + height},
                       {0, 0, 1}, height));
        return out;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        const ResolvedParams& p = input.params;
        const geo::Point3d base{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")};
        geo::NamedSolid made = turnedBody(
            input, context, context.kernel.makePrimitive(vessel(p), base), bodyCentre(p));
        FeatureResult result;
        result.outputs.push_back(
            {input.feature.outputs.at(0), std::move(made.solid), std::move(made.faces)});
        return result;
    }

private:
    static double thickestWall(const ResolvedParams& p, double height, double narrowest) {
        if (!shifting(p)) {
            return (shapeOf(p).middle * narrowest / 2.0 - kLeastInside) / 1.8;
        }
        // Looked at on a few levels, with a reserve for what lies between them.
        constexpr int kLooks = 10;
        const Profile profile(p);
        const VesselOutline outline = outlineOf(p);
        const double turning = turningOf(p);
        double most = 4.0;
        for (int i = 0; i <= kLooks; ++i) {
            const double z = height * i / kLooks;
            const double radius = std::max(profile.radius(z), 1.0);
            most = std::min(most, 0.85 * (1.0 - kLeastInside / radius) /
                                      insetAt(outline, profile, turning, height, z));
        }
        return most;
    }

    static geo::VesselSpec vessel(const ResolvedParams& p) {
        const Profile profile(p);
        const double height = valueOf(p, "height");
        const double wall = valueOf(p, "wall");
        const bool hollow = valueOf(p, "hollow") >= 0.5;
        const double bottom = valueOf(p, "floorOwn") >= 0.5 ? valueOf(p, "floor") : wall;
        const double turning = turningOf(p);
        geo::VesselSpec spec;
        if (shifting(p)) {
            const VesselOutline outline = outlineOf(p);
            const auto levelAt = [&](double z, double radius) {
                VesselOutline::Level level = outline.at(z / height);
                return geo::VesselSpec::Level{z, radius, turning * z, std::move(level.corners),
                                              std::move(level.bends)};
            };
            spec.weights = outline.weights();
            for (const double z : profile.levels(0.0)) {
                spec.outside.push_back(levelAt(z, profile.radius(z)));
            }
            spec.corners = spec.outside.front().corners;
            for (const double z : hollow ? profile.levels(bottom) : std::vector<double>{}) {
                const double inset = wall * insetAt(outline, profile, turning, height, z);
                spec.inside.push_back(levelAt(z, profile.radius(z) * (1.0 - inset)));
            }
            return spec;
        }
        const Shape shape = shapeOf(p);
        spec.corners = shape.corners;
        for (const double z : profile.levels(0.0)) {
            spec.outside.push_back({z, profile.radius(z), turning * z});
        }
        for (const double z : hollow ? profile.levels(bottom) : std::vector<double>{}) {
            const double radius = profile.radius(z);
            // A side that leans is thinner than it is wide on a level: it gets more there.
            const double lean = std::hypot(1.0, shape.middle * profile.slope(z), radius * turning);
            spec.inside.push_back({z, radius - wall * lean / shape.middle, turning * z});
        }
        return spec;
    }
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeVaseType() {
    return std::make_unique<VaseType>();
}
} // namespace detail

} // namespace fission::features
