// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The loft step (AP-2.3, "Übergang"): blends one region of each of several sketches into a body.
// The first profile here is a 10 mm square on the ground, the second the same square 30 mm above.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/loft_sections.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;

namespace {

constexpr const char* kSquare = "L1+L2+L3+L4";

struct LoftWorld {
    FeatureRegistry registry;
    std::unique_ptr<fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    RecomputeCache cache;
    History history{Document(33)};
    FeatureId lower;
    FeatureId upper;
    FeatureId loft;

    LoftWorld() {
        fission::features::registerBuiltinFeatures(registry);
        lower = addSquare("0 mm");
        upper = addSquare("30 mm");
        FeatureDraft draft = defaultDraft(*registry.find("loft"));
        draft.texts["sections"] =
            encodeLoftSections({{lower, kSquare, {0, 0}}, {upper, kSquare, {0, 0}}});
        loft = *history.addFeature(std::move(draft));
    }

    FeatureId addSquare(const char* height) {
        FeatureDraft draft = defaultDraft(*registry.find("sketch"));
        draft.texts["basePlane"] = "xy";
        draft.params.at("z").expression = height;
        const FeatureId sketch = *history.addFeature(std::move(draft));
        for (const auto& side : std::vector<std::vector<SketchPoint>>{
                 {{-5, -5}, {5, -5}}, {{5, -5}, {5, 5}}, {{5, 5}, {-5, 5}}, {{-5, 5}, {-5, -5}}}) {
            history.execute(
                std::make_unique<AddSketchElementCommand>(sketch, SketchElementKind::line, side));
        }
        return sketch;
    }

    RecomputeResult calculate() {
        const auto result = recompute(history.document(), registry, *kernel, cache);
        REQUIRE(result.has_value());
        return *result;
    }

    double volume() {
        const RecomputeResult result = calculate();
        REQUIRE(history.document().bodies().size() == 1);
        const BodyId body = history.document().bodies().front().id;
        REQUIRE(result.bodies.contains(body));
        return kernel->measure(result.bodies.at(body).solid).volume;
    }

    std::string issue() {
        const RecomputeResult result = calculate();
        const FeatureState* state = result.state(loft);
        REQUIRE(state != nullptr);
        CHECK(state->status != FeatureStatus::ok);
        REQUIRE(state->issue.has_value());
        return state->issue->subject;
    }
};

} // namespace

TEST_CASE("loft sections: the text and the list say the same", "[loft][feature]") {
    const std::vector<LoftSection> sections{{FeatureId{"a"}, "L1+L2/lr#2", {1.5, -0.1}},
                                            {FeatureId{"b"}, "C1", {1.0 / 3.0, 0}}};
    CHECK(decodeLoftSections(encodeLoftSections(sections)) == sections);
    CHECK(decodeLoftSections("")->empty());
    for (const char* broken : {"a", "a:C1:0", "a:C1:0:x", "a:C1:0:1,5", ":C1:0:0", "a::0:0",
                               "a:C1:0:0;", "a:C1:0:nan"}) {
        INFO(broken);
        CHECK_FALSE(decodeLoftSections(broken).has_value());
    }
}

TEST_CASE("loft: two squares make a prism with named faces", "[loft][feature]") {
    LoftWorld world;
    const RecomputeResult result = world.calculate();
    const FeatureState* state = result.state(world.loft);
    REQUIRE(state != nullptr);
    CHECK(state->status == FeatureStatus::ok);
    CHECK(state->description->key == "loft");
    CHECK(world.volume() == Approx(3000.0).epsilon(1e-6));
    std::set<std::string> names;
    std::size_t count = 0;
    for (const auto& [id, body] : result.bodies) {
        for (const BodyFace& face : body.faces) {
            names.insert(face.name);
            ++count;
        }
    }
    CHECK(names.size() == count);
    for (const char* ending :
         {"side[L1]", "side[L2]", "side[L3]", "side[L4]", "capStart", "capEnd"}) {
        INFO(ending);
        CHECK(
            std::ranges::any_of(names, [&](const std::string& n) { return n.ends_with(ending); }));
    }
}

TEST_CASE("loft: straight edges can be chosen and undone", "[loft][feature]") {
    LoftWorld world;
    REQUIRE(world.history.execute(makeSetFeatureText(world.loft, "ruled", "true")));
    CHECK(world.volume() == Approx(3000.0).epsilon(1e-6));
    REQUIRE(world.history.undo());
    CHECK(world.history.document().findFeature(world.loft)->texts.at("ruled") == "false");
}

TEST_CASE("loft: when one of the sketches changes, the body is calculated again",
          "[loft][feature]") {
    LoftWorld world;
    CHECK(world.volume() == Approx(3000.0).epsilon(1e-6));
    REQUIRE(world.history.execute(makeSetFeatureValue(world.upper, "z", "50 mm")));
    CHECK(world.volume() == Approx(5000.0).epsilon(1e-6));
}

TEST_CASE("loft: profiles in the same plane are an error on the step", "[loft][feature]") {
    LoftWorld world;
    REQUIRE(world.history.execute(makeSetFeatureValue(world.upper, "z", "0 mm")));
    CHECK(world.issue() == "loftSamePlane");
}

TEST_CASE("loft: a region that is gone is a message, not a guess", "[loft][feature]") {
    LoftWorld world;
    REQUIRE(world.history.execute(makeRemoveSketchElement(world.upper, "L2")));
    CHECK(world.issue() == "region");
}

TEST_CASE("loft: one profile is not enough", "[loft][feature]") {
    LoftWorld world;
    REQUIRE(world.history.execute(makeSetFeatureText(
        world.loft, "sections", encodeLoftSections({{world.lower, kSquare, {0, 0}}}))));
    CHECK(world.issue() == "loftTooFew");
}

TEST_CASE("loft: deleting any of the sketches warns about the loft that reads it",
          "[loft][feature]") {
    LoftWorld world;
    for (const FeatureId& sketch : {world.lower, world.upper}) {
        const std::vector<FeatureId> dependents = world.history.document().dependentsOf(sketch);
        CHECK(std::ranges::find(dependents, world.loft) != dependents.end());
    }
}
