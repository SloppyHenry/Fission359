// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The vase generator (AP-4.8e): a smooth profile through four widths (foot, belly, neck, rim), a
// round or an angular outline, twisted on its way up. The limits keep it fit for printing in one
// go: from one height to the next the outline only grows as fast as a 0.4 mm line can follow, so
// there are no flat roofs and no islands, and a whole vase works with the vase mode of a slicer
// (one wall in a single line).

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

namespace fission::features {

namespace {

using namespace fission::core;

constexpr double kPi = std::numbers::pi;
/// Where the four widths are, as a part of the height.
constexpr std::array<double, 4> kPlaces = {0.0, 0.4, 0.78, 1.0};
constexpr std::array<const char*, 4> kWidths = {"footDiameter", "bellyDiameter", "neckDiameter",
                                                "rimDiameter"};
constexpr double kSteepest = 0.45; ///< mm to the side per mm up, from one width to the next
constexpr int kLevels = 32;        ///< steps of the smooth sides

/// The profile: a cubic from width to width that never swings beyond them (Fritsch and Butland,
/// "A method for constructing local monotone piecewise cubic interpolants", 1984).
class Profile {
public:
    explicit Profile(const ResolvedParams& p) : height_(valueOf(p, "height")) {
        for (std::size_t i = 0; i < 4; ++i) {
            radius_[i] = valueOf(p, kWidths[i]) / 2.0;
            z_[i] = kPlaces[i] * height_;
        }
        std::array<double, 3> chord{};
        for (std::size_t i = 0; i < 3; ++i) {
            chord[i] = (radius_[i + 1] - radius_[i]) / (z_[i + 1] - z_[i]);
        }
        slope_ = {chord[0], between(chord[0], chord[1]), between(chord[1], chord[2]), chord[2]};
    }

    double radius(double z) const { return at(z).first; }
    double slope(double z) const { return at(z).second; }

private:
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
                          {"wall", QuantityKind::length, "1.6"}});
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double height = std::max(valueOf(p, "height"), 1.0);
        const bool angular = valueOf(p, "corners") >= 3.0;
        LimitList all;
        all.add("height", 40, 250, 1, 80, 180);
        all.add(kWidths[0], 25, 150, 1, 35, 70);
        double widest = valueOf(p, kWidths[0]);
        double narrowest = widest;
        for (std::size_t i = 1; i < 4; ++i) {
            const double before = valueOf(p, kWidths[i - 1]);
            const double step = 2.0 * kSteepest * (kPlaces[i] - kPlaces[i - 1]) * height;
            all.add(kWidths[i], std::max(25.0, before - step), std::min(200.0, before + step), 1);
            widest = std::max(widest, valueOf(p, kWidths[i]));
            narrowest = std::min(narrowest, valueOf(p, kWidths[i]));
        }
        all.add("corners", 0, 20, 1).choices = {0, 4, 5, 6, 8, 10, 12, 16, 20};
        all.add("fluting", 0, 100, 5).active = angular;
        // The edges lean no more than 45 degrees.
        const double turn =
            std::min(360.0, std::floor(180.0 / kPi * height / std::max(widest / 2.0, 1.0)));
        ValueLimits& twist = all.add("twist", -turn, turn, 5, -90, 90);
        twist.active = angular;
        all.addSwitch("hollow");
        const double room = shapeOf(p).middle * narrowest / 2.0 - 3.0;
        all.add("wall", 1.2, std::min(4.0, room / 1.8), 0.1, 1.2, 2.4).active =
            valueOf(p, "hollow") >= 0.5;
        return all.take();
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        const auto variant = [](std::array<double, 5> sizes, double corners, double fluting,
                                double twist, double hollow) {
            return GeneratorValues{{"height", sizes[0]},        {"footDiameter", sizes[1]},
                                   {"bellyDiameter", sizes[2]}, {"neckDiameter", sizes[3]},
                                   {"rimDiameter", sizes[4]},   {"corners", corners},
                                   {"fluting", fluting},        {"twist", twist},
                                   {"hollow", hollow},          {"wall", 1.6}};
        };
        return {variant({120, 50, 80, 45, 60}, 0, 0, 0, 1),
                variant({140, 60, 80, 50, 65}, 6, 0, 60, 1),
                variant({130, 50, 85, 55, 70}, 12, 100, 45, 1),
                variant({100, 45, 65, 70, 80}, 8, 60, 0, 1),
                variant({160, 70, 60, 50, 60}, 5, 0, 90, 1),
                variant({120, 60, 75, 60, 70}, 20, 100, -60, 0)};
    }

    Description describe(const ResolvedParams& p) const override {
        return {"vase", {p.at("height"), p.at("bellyDiameter"), p.at("corners"), p.at("hollow")}};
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
        for (std::size_t i = 0; i < 4; ++i) {
            const double wide = valueOf(p, kWidths[i]);
            addRing(out, kWidths[i], HandleKind::distance, x, y, z + kPlaces[i] * height,
                    wide / 2.0, wide);
        }
        for (HandleSpec& handle : out) {
            handle.travel = 0.5; // both sides move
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
    static geo::VesselSpec vessel(const ResolvedParams& p) {
        const Profile profile(p);
        const Shape shape = shapeOf(p);
        const double height = valueOf(p, "height");
        const double wall = valueOf(p, "wall");
        const double turning =
            shape.corners.empty() ? 0.0 : valueOf(p, "twist") * kPi / 180.0 / height;
        geo::VesselSpec spec;
        spec.corners = shape.corners;
        for (int i = 0; i <= kLevels; ++i) {
            const double z = i == kLevels ? height : height * i / kLevels;
            spec.outside.push_back({z, profile.radius(z), turning * z});
        }
        if (valueOf(p, "hollow") >= 0.5) {
            for (int i = 0; i <= kLevels; ++i) {
                const double z = i == kLevels ? height : wall + (height - wall) * i / kLevels;
                const double radius = profile.radius(z);
                // A side that leans is thinner than it is wide on a level: it gets more there.
                const double lean =
                    std::hypot(1.0, shape.middle * profile.slope(z), radius * turning);
                spec.inside.push_back({z, radius - wall * lean / shape.middle, turning * z});
            }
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
