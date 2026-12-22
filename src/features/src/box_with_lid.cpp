// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The box with a lid (AP-4.8d): two bodies that lie side by side on the bed, ready to print. The
// lid is put on (a plate with a rim that goes into the box; it lies on its back) or slides in from
// the front, under a lip on three sides. The air between the parts is the play of the fit
// assistant (AP-3.3): "snap" for the lid that is put on, "loose" for the one that slides.

#include <algorithm>
#include <cmath>
#include <memory>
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

constexpr double kApart = 8.0;     // mm between the box and the lid on the bed
constexpr double kRimWall = 1.6;   // of the rim under a lid that is put on
constexpr double kRimHeight = 4.0; // how deep it goes into the box
constexpr double kLip = 1.6;       // above a lid that slides
constexpr double kOutside = 1.0;   // what the groove leaves of the wall
constexpr double kHold = 0.4;      // how far a sliding lid reaches under the lip, at least
constexpr double kOver = 1.0;      // how far cutting bodies stick out

double playOf(const ResolvedParams& p, bool sliding) {
    const FitKind* kind = findFitKind(sliding ? "loose" : "snap");
    return (kind != nullptr ? kind->factor : 1.0) * valueOf(p, "clearance");
}

bool slides(const ResolvedParams& p) {
    return valueOf(p, "sliding") >= 0.5;
}

/// A rectangle seen from above, square in front (the lid comes in there), the corners at the back
/// rounded with `radius`.
struct Plan {
    double halfWidth = 0.0;
    double front = 0.0;
    double back = 0.0;
    double radius = 0.0;
};

geo::ProfileSpec pulledUp(const Plan& plan, double height, const std::string& name) {
    using Kind = geo::ProfileEdge::Kind;
    const double r = plan.radius < 0.05 ? 0.0 : plan.radius;
    const double x = plan.halfWidth;
    geo::ProfileSpec spec;
    spec.height = height;
    const auto line = [&](const char* side, geo::Point2d from, geo::Point2d to) {
        spec.outline.push_back({name + side, Kind::line, {from, to}});
    };
    line("Front", {-x, plan.front}, {x, plan.front});
    line("Right", {x, plan.front}, {x, plan.back - r});
    const double lean = r * (1.0 - std::sqrt(0.5));
    if (r > 0.0) {
        spec.outline.push_back(
            {name + "CornerRight",
             Kind::arc,
             {{x, plan.back - r}, {x - lean, plan.back - lean}, {x - r, plan.back}}});
    }
    line("Back", {x - r, plan.back}, {r - x, plan.back});
    if (r > 0.0) {
        spec.outline.push_back(
            {name + "CornerLeft",
             Kind::arc,
             {{r - x, plan.back}, {lean - x, plan.back - lean}, {-x, plan.back - r}}});
    }
    line("Left", {-x, plan.back - r}, {-x, plan.front});
    return spec;
}

// Every face of `made` called after the part it belongs to ("rimTop"): merged and cut bodies then
// never have one name twice.
geo::NamedSolid called(geo::NamedSolid made, const std::string& part) {
    for (geo::NamedFace& face : made.faces) {
        if (!face.role.starts_with(part)) {
            face.role.front() = static_cast<char>(face.role.front() - 'a' + 'A');
            face.role = part + face.role;
        }
    }
    return made;
}

class BoxWithLidType final : public GeneratorType {
public:
    std::string_view id() const override { return "boxWithLid"; }
    int version() const override { return 1; }
    int newBodies() const override { return 2; }

    std::vector<ParamSpec> parameters() const override {
        return withPlace({{"width", QuantityKind::length, "80"},
                          {"depth", QuantityKind::length, "50"},
                          {"height", QuantityKind::length, "35"},
                          {"wall", QuantityKind::length, "2"},
                          {"cornerRadius", QuantityKind::length, "5"},
                          {"sliding", QuantityKind::plain, "0"},
                          {"clearance", QuantityKind::length, "0.2"}});
    }

    std::vector<ValueLimits> limits(const ResolvedParams& p) const override {
        const double width = valueOf(p, "width");
        const double depth = valueOf(p, "depth");
        const double wall = valueOf(p, "wall");
        const bool sliding = slides(p);
        LimitList all;
        all.add("width", 20, 250, 1, 40, 120);
        all.add("depth", 20, 250, 1, 30, 90);
        all.add("wall", 2, 5, 0.2, 2, 3);
        all.addSwitch("sliding");
        // The rim or the lip, and at least 10 mm of room inside.
        all.add("height", wall + 10.0 + (sliding ? wall + 1.0 + kLip : kRimHeight), 250, 1, 20, 60);
        all.add("cornerRadius", 0, std::min(width, depth) / 2.0 - 1.0, 0.5, 2, 12);
        // A sliding lid needs something to hold on to under the lip.
        all.add("clearance", 0, sliding ? std::min(0.5, (wall - kOutside - kHold) / 2.0) : 0.5,
                0.05)
            .rolls = false;
        return all.take();
    }

    std::vector<GeneratorValues> galleryVariants() const override {
        const auto variant = [](double width, double depth, double height, double wall,
                                double radius, double sliding) {
            return GeneratorValues{{"width", width},         {"depth", depth},
                                   {"height", height},       {"wall", wall},
                                   {"cornerRadius", radius}, {"sliding", sliding}};
        };
        return {variant(80, 50, 35, 2, 5, 0),  variant(90, 60, 30, 2.4, 4, 1),
                variant(60, 60, 45, 2, 24, 0), variant(120, 40, 25, 2, 0, 1),
                variant(50, 50, 60, 2, 8, 0),  variant(140, 90, 40, 3, 12, 0)};
    }

    Description describe(const ResolvedParams& p) const override {
        return {"boxWithLid", {p.at("width"), p.at("depth"), p.at("height"), p.at("sliding")}};
    }

    /// Wall and play stay as they are when the box is made larger.
    std::vector<std::string> sizeParameters() const override {
        return {"width", "depth", "height", "cornerRadius"};
    }

    geo::Point3d bodyCentre(const ResolvedParams& p) const override {
        return {valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z") + valueOf(p, "height") / 2.0};
    }

    std::vector<HandleSpec> handles(const ResolvedParams& p) const override {
        const double width = valueOf(p, "width");
        const double depth = valueOf(p, "depth");
        const double height = valueOf(p, "height");
        const geo::Point3d middle = bodyCentre(p);
        std::vector<HandleSpec> out;
        addBothEnds(out, "width", middle, {1, 0, 0}, width / 2.0, width, 0.5);
        addBothEnds(out, "depth", middle, {0, 1, 0}, depth / 2.0, depth, 0.5);
        // On the edge of the box: its middle is open.
        out.push_back(makeHandle(
            "height", HandleKind::distance,
            {middle.x, middle.y + (depth - valueOf(p, "wall")) / 2.0, valueOf(p, "z") + height},
            {0, 0, 1}, height));
        return out;
    }

    FeatureResult execute(const ExecuteInput& input, const ExecuteContext& context) const override {
        if (input.feature.outputs.size() != 2) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                     "box with lid: makes two bodies");
        }
        const Maker maker(input.params, context.kernel);
        const bool sliding = slides(input.params);
        FeatureResult result;
        std::size_t next = 0;
        std::vector<geo::NamedSolid> parts;
        parts.push_back(sliding ? maker.boxWithGroove() : maker.box());
        parts.push_back(sliding ? maker.slidingLid() : maker.lid());
        for (geo::NamedSolid& part : parts) {
            geo::NamedSolid made =
                turnedBody(input, context, std::move(part), bodyCentre(input.params));
            result.outputs.push_back(
                {input.feature.outputs.at(next++), std::move(made.solid), std::move(made.faces)});
        }
        return result;
    }

private:
    class Maker {
    public:
        Maker(const ResolvedParams& p, const geo::GeometryKernel& kernel)
            : kernel_(kernel), width_(valueOf(p, "width")), depth_(valueOf(p, "depth")),
              height_(valueOf(p, "height")), wall_(valueOf(p, "wall")),
              radius_(valueOf(p, "cornerRadius")), play_(playOf(p, slides(p))),
              base_{valueOf(p, "x"), valueOf(p, "y"), valueOf(p, "z")},
              lidAt_{base_.x + width_ + kApart, base_.y, base_.z} {}

        geo::NamedSolid box() const {
            return kernel_.boolean(
                geo::BooleanOp::subtract, block(base_, 0.0, 0.0, height_),
                {called(block(base_, wall_, wall_, height_ - wall_ + kOver), "inside")});
        }

        // Upside down: the plate on the bed, the rim up.
        geo::NamedSolid lid() const {
            const double inset = wall_ + play_;
            const geo::NamedSolid rim = kernel_.boolean(
                geo::BooleanOp::subtract,
                called(block(lidAt_, inset, wall_ / 2.0, wall_ / 2.0 + kRimHeight), "rim"),
                {called(block(lidAt_, inset + kRimWall, 0.0, wall_ + kRimHeight + kOver),
                        "rimInside")});
            return kernel_.boolean(geo::BooleanOp::merge,
                                   called(block(lidAt_, 0.0, 0.0, wall_), "lid"), {rim});
        }

        geo::NamedSolid boxWithGroove() const {
            const double groove = wall_ + play_; // as high as the lid, and air
            const double level = height_ - kLip - groove;
            const geo::NamedSolid outside = pulled(plan(0.0), height_, base_, /*lift=*/0.0, "side");
            const geo::NamedSolid inside =
                pulled(plan(wall_), height_ - wall_ + kOver, base_, wall_, "inside");
            Plan slot = plan(kOutside);
            slot.front = -depth_ / 2.0 - kOver;
            Plan mouth = plan(wall_); // the front wall ends where the lid lies on it
            mouth.front = slot.front;
            mouth.back = 0.0;
            mouth.radius = 0.0;
            return kernel_.boolean(geo::BooleanOp::subtract, outside,
                                   {inside, pulled(slot, groove, base_, level, "groove"),
                                    pulled(mouth, height_ - level - groove / 2.0 + kOver, base_,
                                           level + groove / 2.0, "mouth")});
        }

        // As it slides in: flush with the front of the box, with a dent for the finger.
        geo::NamedSolid slidingLid() const {
            Plan plate = plan(kOutside + play_);
            plate.front = -depth_ / 2.0;
            Plan dent;
            dent.halfWidth = std::min(10.0, width_ / 5.0);
            dent.front = -depth_ / 2.0 + 3.0;
            dent.back = dent.front + 4.0;
            return kernel_.boolean(geo::BooleanOp::subtract,
                                   pulled(plate, wall_, lidAt_, 0.0, "lid"),
                                   {pulled(dent, wall_, lidAt_, wall_ / 2.0, "dent")});
        }

    private:
        // The outline of the box moved in by `inset`, with corners that stay parallel.
        Plan plan(double inset) const {
            return {width_ / 2.0 - inset, inset - depth_ / 2.0, depth_ / 2.0 - inset,
                    std::max(0.0, radius_ - inset)};
        }

        geo::NamedSolid block(const geo::Point3d& at, double inset, double lift,
                              double height) const {
            const double radius = radius_ - inset;
            return kernel_.makeBox(
                width_ - 2.0 * inset, depth_ - 2.0 * inset, height,
                {at.x - width_ / 2.0 + inset, at.y - depth_ / 2.0 + inset, at.z + lift},
                radius < 0.05 ? 0.0 : radius);
        }

        geo::NamedSolid pulled(const Plan& plan, double height, const geo::Point3d& at, double lift,
                               const std::string& name) const {
            return called(
                kernel_.makePrimitive(pulledUp(plan, height, name), {at.x, at.y, at.z + lift}),
                name);
        }

        const geo::GeometryKernel& kernel_;
        double width_;
        double depth_;
        double height_;
        double wall_;
        double radius_;
        double play_;
        geo::Point3d base_;
        geo::Point3d lidAt_;
    };
};

} // namespace

namespace detail {
std::unique_ptr<const core::FeatureType> makeBoxWithLidType() {
    return std::make_unique<BoxWithLidType>();
}
} // namespace detail

} // namespace fission::features
