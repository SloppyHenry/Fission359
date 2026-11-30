// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "thread" (AP-2.7e): a real metric thread cut into a round face as a step of the
// recipe, and the sizes that fit a face.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "fission/features/hole_tables.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;
namespace features = fission::features;

namespace {

constexpr double kPi = std::numbers::pi;

std::string faceEnding(RefWorld& world, const core::RecomputeResult& result,
                       const core::FeatureId& step, const std::string& suffix) {
    std::string names;
    for (const core::NamedLook& face : world.looksOf(result, step).faces) {
        names += face.name + " ";
        if (face.name.size() >= suffix.size() &&
            face.name.compare(face.name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return face.name;
        }
    }
    FAIL("no face ending in " << suffix << " among " << names);
    return {};
}

struct Threaded {
    RefWorld world;
    core::FeatureId base;
    core::FeatureId step;
    core::RecomputeResult result;
};

void cut(Threaded& t, const core::FeatureId& on, const std::string& suffix,
         const std::string& size) {
    const core::RecomputeResult first = t.world.run();
    core::FeatureDraft draft = core::defaultDraft(*t.world.registry.find("thread"));
    draft.inputs = {t.world.bodyOf(on)};
    draft.refs["face"] = {
        t.world.pick(first, on, core::ElementKind::face, faceEnding(t.world, first, on, suffix))};
    draft.texts["threadSize"] = size;
    t.step = *t.world.document.addFeature(std::move(draft));
    t.result = t.world.run();
}

// A pin of 8 mm, 20 mm long.
void bolt(Threaded& t, const std::string& size) {
    t.base = t.world.add("cylinder", {{"radius", "4"}, {"height", "20"}});
    cut(t, t.base, "/cylinder/side", size);
}

double volumeOf(Threaded& t) {
    const fission::geo::SolidReport report =
        t.world.kernel->measure(t.result.bodies.at(t.world.bodyOf(t.step)).solid);
    CHECK(report.valid);
    return report.volume;
}

} // namespace

TEST_CASE("thread: an M8 bolt on an 8 mm pin", "[thread]") {
    Threaded t;
    bolt(t, "M8");
    REQUIRE(t.result.state(t.step) != nullptr);
    CHECK(t.result.state(t.step)->status == core::FeatureStatus::ok);
    const double volume = volumeOf(t);
    const double root = 3.8 - 5.0 / 8.0 * std::sqrt(3.0) / 2.0 * 1.25;
    CHECK(volume < kPi * 3.8 * 3.8 * 20.0);
    CHECK(volume > kPi * root * root * 20.0);
}

TEST_CASE("thread: a size that does not fit the pin suggests the one that does", "[thread]") {
    Threaded t;
    bolt(t, "M5");
    REQUIRE(t.result.state(t.step) != nullptr);
    CHECK(t.result.state(t.step)->status == core::FeatureStatus::error);
    REQUIRE(t.result.state(t.step)->issue.has_value());
    const core::FeatureIssue& issue = *t.result.state(t.step)->issue;
    CHECK(issue.code == core::FeatureIssueCode::kernelRejected);
    CHECK(issue.subject == "threadSize");
    CHECK(issue.numbers.at("suggestedNominal") == Approx(8.0));
    CHECK(issue.numbers.at("fits") == Approx(1.0));
    CHECK(issue.numbers.at("nut") == Approx(0.0));

    // Choosing the suggested size makes it work.
    REQUIRE(t.world.document.setFeatureText(t.step, "threadSize", "M8"));
    t.result = t.world.run();
    CHECK(t.result.state(t.step)->status == core::FeatureStatus::ok);
}

TEST_CASE("thread: an M8 nut in a drilled core hole", "[thread]") {
    Threaded t;
    const core::FeatureId box = t.world.add(
        "box", {{"width", "20"}, {"depth", "20"}, {"height", "10"}, {"x", "0"}, {"y", "0"}});
    const core::RecomputeResult first = t.world.run();
    core::FeatureDraft drill = core::defaultDraft(*t.world.registry.find("hole"));
    drill.inputs = {t.world.bodyOf(box)};
    drill.refs["face"] = {t.world.pick(first, box, core::ElementKind::face,
                                       faceEnding(t.world, first, box, "/box/top"))};
    drill.params.at("diameter").expression = "6.8";
    drill.params.at("depth").expression = "12";
    const core::FeatureId hole = *t.world.document.addFeature(std::move(drill));
    cut(t, hole, "wall", "M8");
    REQUIRE(t.result.state(t.step) != nullptr);
    CHECK(t.result.state(t.step)->status == core::FeatureStatus::ok);
    const double volume = volumeOf(t);
    CHECK(volume < 4000.0 - kPi * 3.4 * 3.4 * 10.0);
    CHECK(volume > 4000.0 - kPi * 4.2 * 4.2 * 10.0);
}

TEST_CASE("thread: a flat face is refused", "[thread]") {
    Threaded t;
    t.base = t.world.add("cylinder", {{"radius", "4"}, {"height", "20"}});
    cut(t, t.base, "/cylinder/top", "M8");
    REQUIRE(t.result.state(t.step) != nullptr);
    CHECK(t.result.state(t.step)->status == core::FeatureStatus::error);
    REQUIRE(t.result.state(t.step)->issue.has_value());
    CHECK(t.result.state(t.step)->issue->subject == "round");
}

TEST_CASE("thread sizes: which face fits which size", "[thread]") {
    const features::MetricScrew* m8 = features::findMetricScrew("M8");
    REQUIRE(m8 != nullptr);
    CHECK(features::threadMinorDiameter(*m8) == Approx(8.0 - 1.0825317547 * 1.25).epsilon(1e-9));
    CHECK(features::threadFits(*m8, 8.0, features::ThreadSide::bolt));
    CHECK(features::threadFits(*m8, 7.7, features::ThreadSide::bolt));
    CHECK_FALSE(features::threadFits(*m8, 8.5, features::ThreadSide::bolt));
    CHECK(features::threadFits(*m8, 6.8, features::ThreadSide::nut));
    CHECK_FALSE(features::threadFits(*m8, 8.0, features::ThreadSide::nut));
    CHECK(features::nearestThread(5.9, features::ThreadSide::bolt).size == "M6");
    CHECK(features::nearestThread(3.3, features::ThreadSide::nut).size == "M4");
    CHECK(features::nearestThread(100.0, features::ThreadSide::bolt).size == "M12");
    // Every tabulated size fits its own face, as a bolt and as a nut.
    for (const features::MetricScrew& screw : features::metricScrews()) {
        CHECK(features::threadFits(screw, screw.nominal, features::ThreadSide::bolt));
        CHECK(features::threadFits(screw, screw.tapDrill, features::ThreadSide::nut));
        CHECK(&features::nearestThread(screw.nominal, features::ThreadSide::bolt) == &screw);
    }
}
