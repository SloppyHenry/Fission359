// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "deform" (AP-4.3): every kind makes a closed free-form body from an exact or a free one;
// golden volumes, the axis from a sketch line, and values that cannot work are named.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    Document document{11};

    World() { fission::features::registerBuiltinFeatures(registry); }

    BodyId add(const char* type, const Values& values = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        return document.findFeature(*document.addFeature(std::move(draft)))->outputs.front();
    }

    BodyId prism() { return add("prism", {{"sides", "6"}, {"radius", "20"}, {"height", "60"}}); }

    FeatureId deform(const BodyId& body, const Values& words, const Values& values = {}) {
        FeatureDraft draft = defaultDraft(*registry.find("deform"));
        draft.inputs = {body};
        for (const auto& [name, text] : words) {
            draft.texts.at(name) = text;
        }
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        return *document.addFeature(std::move(draft));
    }

    RecomputeResult run(bool draft = false) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get(),
                                nullptr, draft);
        REQUIRE(result.has_value());
        return std::move(*result);
    }

    geo::MeshReport report(const RecomputeResult& result, const FeatureId& step) {
        const FeatureState* state = result.state(step);
        INFO((state->issue ? state->issue->subject + " " + state->issue->detail : std::string()));
        REQUIRE(state->status == FeatureStatus::ok);
        const BodyResult& body = result.bodies.at(document.findFeature(step)->outputs.front());
        REQUIRE(body.isFree());
        return meshes->report(body.mesh);
    }
};

double hexagon(double radius, double height) {
    return 1.5 * std::sqrt(3.0) * radius * radius * height;
}

} // namespace

TEST_CASE("deform: a twisted prism keeps its volume", "[features][deform]") {
    World world;
    const FeatureId step = world.deform(world.prism(), {{"kind", "twist"}});
    const RecomputeResult result = world.run();
    const geo::MeshReport vase = world.report(result, step);
    CHECK(vase.manifold);
    CHECK(vase.volume == Approx(hexagon(20, 60)).epsilon(0.005));
    CHECK(result.state(step)->description->key == "deform");
    CHECK_FALSE(result.state(step)->hint.has_value());

    // 1.5 degrees for each of 60 mm are the same 90 degrees.
    World other;
    const FeatureId rate =
        other.deform(other.prism(), {{"kind", "twist"}, {"twistBy", "perLength"}});
    const geo::MeshReport same = other.report(other.run(), rate);
    CHECK(same.volume == Approx(vase.volume));
    CHECK(same.triangles == vase.triangles);
}

TEST_CASE("deform: tapering follows the formula of a frustum", "[features][deform]") {
    World world;
    const FeatureId step = world.deform(world.prism(), {{"kind", "taper"}}, {{"taper", "50"}});
    CHECK(world.report(world.run(), step).volume ==
          Approx(hexagon(20, 60) * 1.75 / 3.0).epsilon(0.002));
}

TEST_CASE("deform: every kind makes a closed body, also from a free one", "[features][deform]") {
    for (const char* kind :
         {"twist", "bend", "taper", "waves", "bumps", "sphere", "lowPoly", "distort"}) {
        CAPTURE(kind);
        World world;
        const FeatureId first = world.deform(world.prism(), {{"kind", kind}},
                                             {{"pointSpacing", "1"}, {"stretchX", "120"}});
        const FeatureId second =
            world.deform(world.document.findFeature(first)->outputs.front(),
                         {{"kind", "taper"}, {"axis", "x"}}, {{"pointSpacing", "1"}});
        const RecomputeResult result = world.run();
        const geo::MeshReport made = world.report(result, first);
        CHECK(made.manifold);
        CHECK(made.volume > 0.2 * hexagon(20, 60));
        CHECK(world.report(result, second).volume < made.volume);
    }
}

TEST_CASE("deform: low poly keeps to its number of facets", "[features][deform]") {
    World world;
    const BodyId ball = world.add("sphere", {{"radius", "20"}});
    const FeatureId step = world.deform(ball, {{"kind", "lowPoly"}}, {{"facets", "30"}});
    const geo::MeshReport made = world.report(world.run(), step);
    CHECK(made.triangles <= 60);
    CHECK(made.volume > 0.7 * 4.0 / 3.0 * std::numbers::pi * 8000.0);
}

TEST_CASE("deform: the draft of a drag is coarser than the result", "[features][deform]") {
    World world;
    const FeatureId step = world.deform(world.prism(), {{"kind", "twist"}});
    const geo::MeshReport rough = world.report(world.run(true), step);
    const geo::MeshReport fine = world.report(world.run(), step);
    CHECK(rough.triangles < fine.triangles / 2);
    CHECK(rough.volume == Approx(fine.volume).epsilon(0.02));
}

TEST_CASE("deform: the axis can be a line of a sketch", "[features][deform]") {
    World world;
    FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
    draft.sketch = SketchData{};
    draft.sketch->elements.emplace_back("L1", SketchElementKind::line,
                                        std::vector<SketchPoint>{{-50, 0}, {50, 0}});
    draft.sketch->lastNumber[static_cast<std::size_t>(SketchElementKind::line)] = 1;
    const auto added = world.document.addFeature(std::move(draft));
    REQUIRE(added.has_value());
    const FeatureId sketch = *added;
    // Along x through the origin: the prism stands on that line.
    const FeatureId step = world.deform(
        world.prism(), {{"kind", "taper"}, {"axis", "line:L1"}, {"sketch", sketch.value}},
        {{"taper", "200"}});
    const geo::MeshReport made = world.report(world.run(), step);
    CHECK(made.boxMin.z == Approx(0.0).margin(1e-6)); // what lies on the axis stays
    CHECK(made.boxMax.z > 80.0);

    // A line that is gone is said, never guessed (rule 6).
    const FeatureId lost = world.deform(
        world.prism(), {{"kind", "taper"}, {"axis", "line:L9"}, {"sketch", sketch.value}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(lost)->issue.has_value());
    CHECK(result.state(lost)->issue->subject == "axisMissing");
}

TEST_CASE("deform: what cannot work is named", "[features][deform]") {
    const auto problem = [](const Values& words, const Values& values) {
        World world;
        const FeatureId step = world.deform(world.prism(), words, values);
        const RecomputeResult result = world.run();
        REQUIRE(result.state(step)->issue.has_value());
        return *result.state(step)->issue;
    };
    // Bent until the inner side folds: 60 mm long, 20 mm to the side.
    const FeatureIssue bend = problem({{"kind", "bend"}}, {{"bend", "200"}});
    CHECK(bend.subject == "bendTooFar");
    CHECK(bend.numbers.at("largestAngle") == Approx(171.0));
    CHECK(problem({{"kind", "waves"}}, {{"waveHeight", "25"}}).subject == "wavesTooHigh");
    // Bumps far higher than they are wide run into each other.
    CHECK(problem({{"kind", "bumps"}},
                  {{"bumpHeight", "30"}, {"bumpSize", "4"}, {"pointSpacing", "1"}})
              .subject == "selfCut");
    CHECK(problem({{"kind", "twist"}, {"twistBy", "perLength"}}, {{"twistRate", "100"}}).subject ==
          "twistTooFar");
    for (const auto& [kind, name, value] :
         {std::tuple{"twist", "twist", "4000"}, std::tuple{"taper", "taper", "0"},
          std::tuple{"lowPoly", "facets", "3"}, std::tuple{"lowPoly", "facets", "20.5"},
          std::tuple{"distort", "stretchY", "0"}, std::tuple{"sphere", "roundness", "101"},
          std::tuple{"bend", "bendTo", "0"}}) {
        CAPTURE(kind, name, value);
        const FeatureIssue issue = problem({{"kind", kind}}, {{name, value}});
        CHECK(issue.code == FeatureIssueCode::parameterOutOfRange);
        CHECK(issue.subject == name);
    }
}

TEST_CASE("deform: distorting makes round things oval, on purpose", "[features][deform]") {
    World world;
    const BodyId pin = world.add("cylinder", {{"radius", "10"}, {"height", "20"}});
    const FeatureId step = world.deform(pin, {{"kind", "distort"}}, {{"stretchX", "200"}});
    const geo::MeshReport oval = world.report(world.run(), step);
    CHECK(oval.boxMax.x - oval.boxMin.x == Approx(40.0).margin(0.05));
    CHECK(oval.boxMax.y - oval.boxMin.y == Approx(20.0).margin(0.05));
    CHECK(oval.volume == Approx(2.0 * std::numbers::pi * 100.0 * 20.0).epsilon(0.003));
}
