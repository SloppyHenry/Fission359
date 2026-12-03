// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "fit" (AP-3.3): the faces of the receiving part get air by the kind of fit. A pin of
// 10 mm goes into a hole of the plate; the play is air per side.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

#include "fission/features/fit_tables.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;
namespace features = fission::features;

namespace {

constexpr double kPi = std::numbers::pi;

// A 40 x 40 x 10 plate with a hole of 5 mm radius (a pin of 10 mm goes in).
core::FeatureId plateWithHole(RefWorld& world) {
    const core::FeatureId box = world.add(
        "box", {{"width", "40"}, {"depth", "40"}, {"height", "10"}, {"x", "0"}, {"y", "0"}});
    const core::FeatureId pin = world.add(
        "cylinder", {{"radius", "5"}, {"height", "30"}, {"x", "0"}, {"y", "0"}, {"z", "-10"}});
    return world.add("combine", {}, {world.bodyOf(box), world.bodyOf(pin)}, {{"mode", "subtract"}});
}

struct Fitted {
    core::FeatureId step;
    core::RecomputeResult result;
    double volume = 0.0;
    bool valid = false;
};

Fitted fitHole(RefWorld& world, const core::FeatureId& plate, const std::string& kind,
               const std::string& clearance) {
    const core::RecomputeResult first = world.run();
    std::string wall;
    for (const core::NamedLook& face : world.looksOf(first, plate).faces) {
        if (face.name.find("/cylinder/side") != std::string::npos) {
            wall = face.name;
        }
    }
    REQUIRE_FALSE(wall.empty());
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("fit"));
    draft.inputs = {world.bodyOf(plate)};
    draft.refs["faces"] = {world.pick(first, plate, core::ElementKind::face, wall)};
    draft.params.at("clearance").expression = clearance;
    draft.texts["fitKind"] = kind;
    Fitted made;
    made.step = *world.document.addFeature(std::move(draft));
    made.result = world.run();
    if (made.result.state(made.step) != nullptr &&
        made.result.state(made.step)->status == core::FeatureStatus::ok) {
        const fission::geo::SolidReport report =
            world.kernel->measure(made.result.bodies.at(world.bodyOf(made.step)).solid);
        made.valid = report.valid;
        made.volume = report.volume;
    }
    return made;
}

double plateVolume(double holeRadius) {
    return 40.0 * 40.0 * 10.0 - kPi * holeRadius * holeRadius * 10.0;
}

} // namespace

TEST_CASE("fit: the kinds and their factors", "[fit]") {
    REQUIRE(features::findFitKind("loose") != nullptr);
    CHECK(features::findFitKind("loose")->factor == Approx(2.0));
    CHECK(features::findFitKind("snap")->factor == Approx(1.0));
    CHECK(features::findFitKind("press")->factor == Approx(-0.25));
    CHECK(features::findFitKind("turn")->factor == Approx(1.5));
    CHECK(features::findFitKind("tight") == nullptr);
}

TEST_CASE("fit: snap fit widens the hole by the play per side", "[fit]") {
    RefWorld world;
    const core::FeatureId plate = plateWithHole(world);
    const Fitted made = fitHole(world, plate, "snap", "0.2");
    REQUIRE(made.result.state(made.step) != nullptr);
    CHECK(made.result.state(made.step)->status == core::FeatureStatus::ok);
    CHECK(made.valid);
    CHECK(made.volume == Approx(plateVolume(5.2)).epsilon(1e-6)); // hole 10.4 mm
}

TEST_CASE("fit: loose, turn and press fit", "[fit]") {
    struct Row {
        const char* kind;
        double radius;
    };
    for (const Row& row : {Row{"loose", 5.4}, Row{"turn", 5.3}, Row{"press", 4.95}}) {
        INFO(row.kind);
        RefWorld world;
        const core::FeatureId plate = plateWithHole(world);
        const Fitted made = fitHole(world, plate, row.kind, "0.2");
        REQUIRE(made.result.state(made.step) != nullptr);
        CHECK(made.result.state(made.step)->status == core::FeatureStatus::ok);
        CHECK(made.valid);
        CHECK(made.volume == Approx(plateVolume(row.radius)).epsilon(1e-6));
    }
}

TEST_CASE("fit: the play is a number that can be changed", "[fit]") {
    RefWorld world;
    const core::FeatureId plate = plateWithHole(world);
    const Fitted made = fitHole(world, plate, "snap", "0.1");
    CHECK(made.valid);
    CHECK(made.volume == Approx(plateVolume(5.1)).epsilon(1e-6));
    const Fitted none = fitHole(world, plate, "snap", "0");
    CHECK(none.valid);
    CHECK(none.volume == Approx(plateVolume(5.0)).epsilon(1e-6)); // no play: the body as it was
}

TEST_CASE("fit: an unknown kind and a play out of range are refused", "[fit]") {
    RefWorld world;
    const core::FeatureId plate = plateWithHole(world);
    const Fitted unknown = fitHole(world, plate, "tight", "0.2");
    REQUIRE(unknown.result.state(unknown.step) != nullptr);
    CHECK(unknown.result.state(unknown.step)->status != core::FeatureStatus::ok);
    const Fitted wide = fitHole(world, plate, "snap", "2");
    REQUIRE(wide.result.state(wide.step) != nullptr);
    REQUIRE(wide.result.state(wide.step)->issue.has_value());
    CHECK(wide.result.state(wide.step)->issue->code == core::FeatureIssueCode::parameterOutOfRange);
}
