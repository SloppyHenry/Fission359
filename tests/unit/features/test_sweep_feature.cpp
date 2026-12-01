// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The sweep step (AP-2.3, "Entlang Pfad"): sweeps one region of a profile sketch along the elements
// of a path in a second sketch. The profile here is a rectangle x -5..5, y -2..2 on the XY plane;
// the path is drawn on the XZ plane (u = x, v = z): L1 up 30 mm, L2 across 20 mm.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;

namespace {

struct SweepWorld {
    FeatureRegistry registry;
    std::unique_ptr<fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    RecomputeCache cache;
    History history{Document(31)};
    FeatureId profile;
    FeatureId path;
    FeatureId sweep;

    SweepWorld() {
        fission::features::registerBuiltinFeatures(registry);
        profile = addSketch("xy");
        for (const auto& side : std::vector<std::vector<SketchPoint>>{
                 {{-5, -2}, {5, -2}}, {{5, -2}, {5, 2}}, {{5, 2}, {-5, 2}}, {{-5, 2}, {-5, -2}}}) {
            history.execute(
                std::make_unique<AddSketchElementCommand>(profile, SketchElementKind::line, side));
        }
        path = addSketch("xz");
        for (const auto& leg :
             std::vector<std::vector<SketchPoint>>{{{0, 0}, {0, 30}}, {{0, 30}, {20, 30}}}) {
            history.execute(
                std::make_unique<AddSketchElementCommand>(path, SketchElementKind::line, leg));
        }
        sweep = addSweep("L1,L2");
    }

    FeatureId addSketch(const char* plane) {
        FeatureDraft draft = defaultDraft(*registry.find("sketch"));
        draft.texts["basePlane"] = plane;
        return *history.addFeature(std::move(draft));
    }

    FeatureId addSweep(const std::string& elements) {
        FeatureDraft draft = defaultDraft(*registry.find("sweep"));
        draft.texts["sketch"] = profile.value;
        draft.texts["region"] = "L1+L2+L3+L4";
        draft.texts["path"] = path.value;
        draft.texts["pathElements"] = elements;
        draft.params.at("insideU").expression = "0";
        draft.params.at("insideV").expression = "0";
        return *history.addFeature(std::move(draft));
    }

    RecomputeResult calculate() {
        const auto result = recompute(history.document(), registry, *kernel, cache);
        REQUIRE(result.has_value());
        return *result;
    }

    BodyId onlyBody() const {
        REQUIRE(history.document().bodies().size() == 1);
        return history.document().bodies().front().id;
    }

    double volume() {
        const RecomputeResult result = calculate();
        const BodyId body = onlyBody();
        REQUIRE(result.bodies.contains(body));
        return kernel->measure(result.bodies.at(body).solid).volume;
    }
};

} // namespace

TEST_CASE("sweep: a rectangle along a path of two lines is a bent bar with named faces",
          "[sweep][feature]") {
    SweepWorld world;
    const RecomputeResult result = world.calculate();
    const FeatureState* state = result.state(world.sweep);
    REQUIRE(state != nullptr);
    CHECK(state->status == FeatureStatus::ok);
    CHECK(state->description->key == "sweep");
    const BodyId body = world.onlyBody();
    REQUIRE(result.bodies.contains(body));
    CHECK(world.kernel->measure(result.bodies.at(body).solid).volume ==
          Approx(10.0 * 4.0 * 50.0).epsilon(1e-6));
    // Naming: every face has a name, none twice; the sides are named after the profile lines.
    std::set<std::string> names;
    std::size_t count = 0;
    for (const BodyFace& face : result.bodies.at(body).faces) {
        names.insert(face.name);
        ++count;
    }
    CHECK(names.size() == count);
    const auto has = [&](const std::string& ending) {
        for (const std::string& name : names) {
            if (name.ends_with(ending)) {
                return true;
            }
        }
        return false;
    };
    for (const char* ending :
         {"side[L1]", "side[L2]", "side[L3]", "side[L4]", "capStart", "capEnd"}) {
        INFO(ending);
        CHECK(has(ending));
    }
}

TEST_CASE("sweep: choosing fewer path elements can be undone", "[sweep][feature]") {
    SweepWorld world;
    const double full = world.volume();
    REQUIRE(world.history.execute(makeSetFeatureText(world.sweep, "pathElements", "L1")));
    CHECK(world.volume() == Approx(10.0 * 4.0 * 30.0).epsilon(1e-6));
    REQUIRE(world.history.undo());
    CHECK(world.volume() == Approx(full).epsilon(1e-9));
    REQUIRE(world.history.redo());
    CHECK(world.volume() == Approx(10.0 * 4.0 * 30.0).epsilon(1e-6));
}

TEST_CASE("sweep: when the path sketch changes, the body is calculated again", "[sweep][feature]") {
    SweepWorld world;
    CHECK(world.volume() == Approx(2000.0).epsilon(1e-6));
    // The second leg becomes 40 long: only the sketch of the path changed.
    REQUIRE(world.history.execute(makeMoveSketchPoints(world.path, {{"L2", {{0, 30}, {40, 30}}}})));
    const RecomputeResult again = world.calculate();
    CHECK(again.state(world.sweep)->status == FeatureStatus::ok);
    CHECK(world.volume() == Approx(10.0 * 4.0 * 70.0).epsilon(1e-6));
}

TEST_CASE("sweep: a path line that is gone is a message, not a guess", "[sweep][feature]") {
    SweepWorld world;
    REQUIRE(world.history.execute(makeRemoveSketchElement(world.path, "L2")));
    const RecomputeResult result = world.calculate();
    const FeatureState* state = result.state(world.sweep);
    REQUIRE(state != nullptr);
    CHECK(state->status != FeatureStatus::ok);
    REQUIRE(state->issue.has_value());
    CHECK(state->issue->subject == "pathMissing");
}

TEST_CASE("sweep: a path that does not start in the plane of the profile is a message",
          "[sweep][feature]") {
    SweepWorld world;
    REQUIRE(world.history.execute(makeMoveSketchPoints(world.path, {{"L1", {{0, 5}, {0, 30}}}})));
    const RecomputeResult result = world.calculate();
    const FeatureState* state = result.state(world.sweep);
    REQUIRE(state != nullptr);
    CHECK(state->status != FeatureStatus::ok);
    REQUIRE(state->issue.has_value());
    CHECK(state->issue->subject == "pathStart");
}

TEST_CASE("sweep: a body that cuts itself is an error on the step", "[sweep][feature]") {
    SweepWorld world;
    // A U turn: the third leg runs back close to the first (the bar is 10 wide).
    REQUIRE(world.history.execute(makeMoveSketchPoints(world.path, {{"L2", {{0, 30}, {4, 30}}}})));
    world.history.execute(std::make_unique<AddSketchElementCommand>(
        world.path, SketchElementKind::line, std::vector<SketchPoint>{{4, 30}, {4, 0}}));
    REQUIRE(world.history.execute(makeSetFeatureText(world.sweep, "pathElements", "L1,L2,L3")));
    const RecomputeResult result = world.calculate();
    const FeatureState* state = result.state(world.sweep);
    REQUIRE(state != nullptr);
    CHECK(state->status != FeatureStatus::ok);
    REQUIRE(state->issue.has_value());
}

TEST_CASE("sweep: deleting a sketch warns about the sweep that reads it", "[sweep][feature]") {
    SweepWorld world;
    for (const FeatureId& sketch : {world.profile, world.path}) {
        const std::vector<FeatureId> dependents = world.history.document().dependentsOf(sketch);
        CHECK(std::ranges::find(dependents, world.sweep) != dependents.end());
    }
}
