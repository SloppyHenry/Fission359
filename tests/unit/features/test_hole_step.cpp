// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "hole" (AP-2.7b2): a hole drilled into a flat face as a step of the recipe.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kPlate = 40.0 * 40.0 * 10.0;

struct Drilled {
    RefWorld world;
    core::FeatureId box;
    core::FeatureId step;
    core::RecomputeResult result;
};

std::string topOf(RefWorld& world, const core::RecomputeResult& result,
                  const core::FeatureId& box) {
    const std::string suffix = "/box/top";
    for (const core::NamedLook& face : world.looksOf(result, box).faces) {
        if (face.name.size() > suffix.size() &&
            face.name.compare(face.name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return face.name;
        }
    }
    FAIL("no top face");
    return {};
}

// A 40 x 40 x 10 plate with a hole put into its top face.
void drill(Drilled& d, std::map<std::string, std::string> values) {
    d.box = d.world.add(
        "box", {{"width", "40"}, {"depth", "40"}, {"height", "10"}, {"x", "0"}, {"y", "0"}});
    const core::RecomputeResult first = d.world.run();
    core::FeatureDraft draft = core::defaultDraft(*d.world.registry.find("hole"));
    draft.inputs = {d.world.bodyOf(d.box)};
    draft.refs["face"] = {
        d.world.pick(first, d.box, core::ElementKind::face, topOf(d.world, first, d.box))};
    for (const auto& [name, expression] : values) {
        if (name == "kind") { // a word, not a number
            draft.texts[name] = expression;
        } else {
            draft.params.at(name).expression = expression;
        }
    }
    d.step = *d.world.document.addFeature(std::move(draft));
    d.result = d.world.run();
}

double volumeOf(Drilled& d) {
    const fission::geo::SolidReport report =
        d.world.kernel->measure(d.result.bodies.at(d.world.bodyOf(d.step)).solid);
    CHECK(report.valid);
    return report.volume;
}

} // namespace

TEST_CASE("hole: an M3 hole straight through the top", "[holes]") {
    Drilled d;
    drill(d, {{"diameter", "3.4"}, {"depth", "12"}});
    REQUIRE(d.result.state(d.step) != nullptr);
    CHECK(d.result.state(d.step)->status == core::FeatureStatus::ok);
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.7 * 1.7 * 10.0).epsilon(1e-6));
}

TEST_CASE("hole: a blind hole is as deep as asked", "[holes]") {
    Drilled d;
    drill(d, {{"diameter", "3.4"}, {"depth", "4"}});
    REQUIRE(d.result.state(d.step) != nullptr);
    CHECK(d.result.state(d.step)->status == core::FeatureStatus::ok);
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.7 * 1.7 * 4.0).epsilon(1e-6));
}

TEST_CASE("hole: u moves the hole along the face", "[holes]") {
    Drilled d;
    drill(d, {{"diameter", "3.4"}, {"depth", "12"}, {"u", "5"}});
    REQUIRE(d.result.state(d.step) != nullptr);
    CHECK(d.result.state(d.step)->status == core::FeatureStatus::ok);
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.7 * 1.7 * 10.0).epsilon(1e-6));
    // Moved the other way, the hole is still inside the plate and cuts the same.
    REQUIRE(d.world.document.setFeatureValue(d.step, "u", "-5"));
    d.result = d.world.run();
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.7 * 1.7 * 10.0).epsilon(1e-6));
    // Beyond the edge (the plate is 20 mm to each side of the middle) only part of it cuts.
    REQUIRE(d.world.document.setFeatureValue(d.step, "u", "20"));
    d.result = d.world.run();
    CHECK(volumeOf(d) == Approx(kPlate - 0.5 * kPi * 1.7 * 1.7 * 10.0).epsilon(1e-6));
}

TEST_CASE("hole: a diameter of 0 is a problem that helps", "[holes]") {
    Drilled d;
    drill(d, {{"diameter", "0"}});
    REQUIRE(d.result.state(d.step) != nullptr);
    CHECK(d.result.state(d.step)->status == core::FeatureStatus::error);
    REQUIRE(d.result.state(d.step)->issue.has_value());
    CHECK(d.result.state(d.step)->issue->subject == "diameter");
}

TEST_CASE("hole: the correction widens the hole by the amount the printer takes away",
          "[holes][correction]") {
    Drilled d;
    // M3 "medium" 3.4 mm, +0.2 mm for the printer: 3.6 mm in the part.
    drill(d, {{"diameter", "3.4"}, {"depth", "12"}, {"correction", "0.2"}});
    REQUIRE(d.result.state(d.step) != nullptr);
    CHECK(d.result.state(d.step)->status == core::FeatureStatus::ok);
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.8 * 1.8 * 10.0).epsilon(1e-6));
    // Back to 0: the table size as it is.
    REQUIRE(d.world.document.setFeatureValue(d.step, "correction", "0"));
    d.result = d.world.run();
    CHECK(volumeOf(d) == Approx(kPlate - kPi * 1.7 * 1.7 * 10.0).epsilon(1e-6));
}

TEST_CASE("hole: the correction widens the head of a countersink too, not an absent head",
          "[holes][correction]") {
    Drilled d;
    // The countersink head of 90 degrees: the cone is cut from the face down, the correction
    // makes it wider at the face, so the volume taken out grows (more than the shaft alone).
    drill(
        d,
        {{"kind", "countersink"}, {"diameter", "4.5"}, {"headDiameter", "8.96"}, {"depth", "12"}});
    const double plain = volumeOf(d);
    REQUIRE(d.world.document.setFeatureValue(d.step, "correction", "0.2"));
    d.result = d.world.run();
    const double corrected = volumeOf(d);
    CHECK(corrected < plain);
    // A plain hole has no head: headDiameter 0 stays 0 (the correction adds only to a head that
    // is there), so the same step with the head taken away cuts exactly the shaft.
    Drilled plainHole;
    drill(plainHole, {{"diameter", "4.5"}, {"depth", "12"}, {"correction", "0.2"}});
    CHECK(volumeOf(plainHole) == Approx(kPlate - kPi * 2.35 * 2.35 * 10.0).epsilon(1e-6));
}

TEST_CASE("hole: a correction that is negative or far too big is a problem that helps",
          "[holes][correction]") {
    for (const char* bad : {"-0.1", "3"}) {
        Drilled d;
        drill(d, {{"diameter", "3.4"}, {"correction", bad}});
        REQUIRE(d.result.state(d.step) != nullptr);
        CHECK(d.result.state(d.step)->status == core::FeatureStatus::error);
        REQUIRE(d.result.state(d.step)->issue.has_value());
        CHECK(d.result.state(d.step)->issue->subject == "correction");
    }
}
