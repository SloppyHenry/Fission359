// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "kaleidoscope" (AP-4.9d): bodies repeated about an axis, mirrored or not, each joined
// with its own copies.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fission/core/serialize.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;
namespace geo = fission::geo;

namespace {

core::FeatureId addCube(RefWorld& world, const char* x, const char* y) {
    return world.add("box", {{"width", "4"}, {"depth", "4"}, {"height", "4"}, {"x", x}, {"y", y}});
}

core::FeatureId addKaleidoscope(RefWorld& world, const std::vector<core::FeatureId>& bodies,
                                const char* mirrored,
                                const std::map<std::string, std::string>& values = {}) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("kaleidoscope"));
    for (const core::FeatureId& body : bodies) {
        draft.inputs.push_back(world.bodyOf(body));
    }
    draft.newBodies = static_cast<int>(bodies.size());
    draft.texts["mirrored"] = mirrored;
    for (const auto& [name, expression] : values) {
        draft.params.at(name).expression = expression;
    }
    return *world.document.addFeature(std::move(draft));
}

geo::SolidReport reportOf(RefWorld& world, const core::RecomputeResult& result,
                          const core::FeatureId& step, std::size_t output = 0) {
    const core::BodyId body = world.document.findFeature(step)->outputs.at(output);
    return world.kernel->measure(result.bodies.at(body).solid);
}

std::set<std::string> namesOf(RefWorld& world, const core::RecomputeResult& result,
                              const core::FeatureId& step) {
    std::set<std::string> names;
    for (const core::BodyFace& face : result.bodies.at(world.bodyOf(step)).faces) {
        names.insert(face.name);
    }
    return names;
}

} // namespace

TEST_CASE("kaleidoscope step: six turned copies, twelve with the mirror",
          "[kaleidoscope][feature]") {
    RefWorld plain;
    const core::FeatureId turned = addKaleidoscope(plain, {addCube(plain, "30", "6")}, "no");
    const core::RecomputeResult six = plain.run();
    REQUIRE(six.state(turned)->status == core::FeatureStatus::ok);
    const geo::SolidReport a = reportOf(plain, six, turned);
    CHECK(a.valid);
    CHECK(a.solids == 6);
    CHECK(a.faces == 36);
    CHECK(a.volume == Approx(6 * 64.0).epsilon(1e-6));
    CHECK(a.area == Approx(6 * 96.0).epsilon(1e-6));

    RefWorld both;
    const core::FeatureId mirrored = addKaleidoscope(both, {addCube(both, "30", "6")}, "yes");
    const core::RecomputeResult twelve = both.run();
    REQUIRE(twelve.state(mirrored)->status == core::FeatureStatus::ok);
    const geo::SolidReport b = reportOf(both, twelve, mirrored);
    CHECK(b.valid);
    CHECK(b.solids == 12);
    CHECK(b.volume == Approx(12 * 64.0).epsilon(1e-6));
    // Every face has a name of its own, and those of the turned copies are the same as before.
    const std::set<std::string> names = namesOf(both, twelve, mirrored);
    CHECK(names.size() == 72);
    CHECK(std::ranges::includes(names, namesOf(plain, six, turned)));
}

TEST_CASE("kaleidoscope step: copies that touch, overlap or coincide become one valid body",
          "[kaleidoscope][feature]") {
    RefWorld world;
    // On the mirror plane: the mirror image lies on the body itself.
    const core::FeatureId same = addKaleidoscope(world, {addCube(world, "30", "0")}, "yes");
    // On the axis: every quarter turn lies on the body.
    const core::FeatureId middle =
        addKaleidoscope(world, {addCube(world, "0", "0")}, "yes", {{"count", "4"}});
    // A bar from the axis outwards: six arms joined in the middle.
    const core::FeatureId bar = world.add(
        "box", {{"width", "20"}, {"depth", "2"}, {"height", "4"}, {"x", "10"}, {"y", "0"}});
    const core::FeatureId star = addKaleidoscope(world, {bar}, "no");
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(same)->status == core::FeatureStatus::ok);
    CHECK(reportOf(world, result, same).valid);
    CHECK(reportOf(world, result, same).volume == Approx(6 * 64.0).epsilon(1e-6));
    REQUIRE(result.state(middle)->status == core::FeatureStatus::ok);
    CHECK(reportOf(world, result, middle).valid);
    CHECK(reportOf(world, result, middle).volume == Approx(64.0).epsilon(1e-6));
    REQUIRE(result.state(star)->status == core::FeatureStatus::ok);
    const geo::SolidReport arms = reportOf(world, result, star);
    CHECK(arms.valid);
    CHECK(arms.solids == 1);
    CHECK(arms.volume < 6 * 160.0);
    CHECK(arms.volume > 5 * 160.0);
}

TEST_CASE("kaleidoscope step: several bodies each get their own result",
          "[kaleidoscope][feature]") {
    RefWorld world;
    const core::FeatureId a = addCube(world, "30", "6");
    const core::FeatureId b = world.add(
        "box", {{"width", "2"}, {"depth", "2"}, {"height", "2"}, {"x", "15"}, {"y", "3"}});
    const core::FeatureId step = addKaleidoscope(world, {a, b}, "no", {{"count", "5"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(step)->status == core::FeatureStatus::ok);
    CHECK(reportOf(world, result, step, 0).volume == Approx(5 * 64.0).epsilon(1e-6));
    CHECK(reportOf(world, result, step, 1).volume == Approx(5 * 8.0).epsilon(1e-6));
}

TEST_CASE("kaleidoscope step: any axis, the largest number", "[kaleidoscope][feature]") {
    RefWorld world;
    // About the x axis through z = -50: the cubes stand on a wheel in the y-z plane.
    const core::FeatureId wheel =
        addKaleidoscope(world, {addCube(world, "0", "5")}, "yes",
                        {{"count", "4"}, {"axisZ", "-50"}, {"axisDx", "1"}, {"axisDz", "0"}});
    const core::FeatureId full =
        addKaleidoscope(world, {addCube(world, "200", "10")}, "yes", {{"count", "32"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(wheel)->status == core::FeatureStatus::ok);
    CHECK(reportOf(world, result, wheel).volume == Approx(8 * 64.0).epsilon(1e-6));
    const geo::Bounds box = world.kernel->exactBounds(result.bodies.at(world.bodyOf(wheel)).solid);
    CHECK(box.min.x == Approx(-2.0).margin(1e-6)); // nothing moved along the axis
    CHECK(box.max.x == Approx(2.0).margin(1e-6));
    CHECK(box.min.z == Approx(-104.0).margin(1e-6));
    REQUIRE(result.state(full)->status == core::FeatureStatus::ok);
    CHECK(reportOf(world, result, full).volume == Approx(64 * 64.0).epsilon(1e-6));
}

TEST_CASE("kaleidoscope step: numbers that cannot be are refused", "[kaleidoscope][feature]") {
    RefWorld world;
    const core::FeatureType& type = *world.registry.find("kaleidoscope");
    core::ResolvedParams params;
    for (const core::ParamSpec& spec : type.parameters()) {
        params[spec.name].value = 0.0;
    }
    params["axisDz"].value = 1.0;
    for (const double good : {2.0, 6.0, 32.0}) {
        params["count"].value = good;
        CHECK_FALSE(type.validate(params));
    }
    for (const double bad : {0.0, 1.0, 33.0, 6.5, -3.0, std::numeric_limits<double>::quiet_NaN()}) {
        params["count"].value = bad;
        REQUIRE(type.validate(params));
        CHECK(type.validate(params)->subject == "count");
    }
    params["count"].value = 6.0;
    // The grip stands on the axis and goes up with the number.
    const std::vector<core::HandleSpec> grips = type.handles(params);
    REQUIRE(grips.size() == 1);
    CHECK(grips[0].parameter == "count");
    params["count"].value = 7.0;
    CHECK(type.handles(params)[0].origin.z - grips[0].origin.z == Approx(grips[0].travel));
    params["axisDz"].value = 0.0;
    REQUIRE(type.validate(params)); // no direction
    CHECK(type.handles(params).empty());
}

TEST_CASE("kaleidoscope step: saved and read back, and known as unknown where the type is missing",
          "[kaleidoscope][feature]") {
    RefWorld world;
    const core::FeatureId step =
        addKaleidoscope(world, {addCube(world, "30", "6")}, "yes", {{"count", "8"}});
    const core::LoadResult loaded = core::fromJson(core::toJson(world.document));
    REQUIRE(loaded.document);
    CHECK(loaded.problems.empty());
    CHECK(loaded.document->sameContentAs(world.document));

    // A program without the step: the file opens, the step is reported and nothing is lost.
    const core::FeatureRegistry older;
    core::RecomputeCache cache;
    const auto result = core::recompute(*loaded.document, older, *world.kernel, cache);
    REQUIRE(result);
    REQUIRE(result->state(step)->issue);
    CHECK(result->state(step)->issue->code == core::FeatureIssueCode::unknownType);
}
