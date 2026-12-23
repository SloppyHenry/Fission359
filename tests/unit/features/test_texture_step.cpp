// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "texture" (AP-4.7d): closed bodies, the neighbours and the edge stay exactly where they
// were, nothing gets thicker, and values that cannot work are named with one that does.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <string>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/geo/deform.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;
constexpr const char* kStyles[] = {"wood", "leather", "hammered", "waves"};

struct World {
    FeatureRegistry registry;
    std::shared_ptr<const geo::GeometryKernel> kernel = geo::occt::makeKernel();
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

    FeatureId texture(const BodyId& body, const std::string& face, const std::string& style,
                      const Values& values = {}) {
        const RecomputeResult before = run();
        const BodyResult& made = before.bodies.at(body);
        const BodyLooks looks = describeBody(made.faces, kernel->signatures(made.solid));
        const auto found = std::ranges::find_if(
            looks.faces, [&](const NamedLook& look) { return look.name.ends_with(face); });
        REQUIRE(found != looks.faces.end());
        FeatureDraft draft = defaultDraft(*registry.find("texture"));
        draft.inputs = {body};
        draft.refs["face"] = {
            *makeRef(looks, ElementKind::face, found->id,
                     placementOf(document, registry, before.features, found->name))};
        draft.texts["textureStyle"] = style;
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

    geo::MeshBody mesh(const RecomputeResult& result, const FeatureId& step) {
        const FeatureState* state = result.state(step);
        INFO((state->issue ? state->issue->subject + " " + state->issue->detail : std::string()));
        REQUIRE(state->status == FeatureStatus::ok);
        const BodyResult& body = result.bodies.at(document.findFeature(step)->outputs.front());
        REQUIRE(body.isFree());
        return body.mesh;
    }

    FeatureIssue issue(const FeatureId& step) {
        const RecomputeResult result = run();
        REQUIRE(result.state(step)->issue.has_value());
        return *result.state(step)->issue;
    }
};

} // namespace

TEST_CASE("texture step: a flat face, everything else stays", "[features][texture]") {
    for (const char* style : kStyles) {
        CAPTURE(style);
        World world;
        const BodyId box = world.add("box", {{"width", "30"}, {"depth", "20"}, {"height", "10"}});
        const FeatureId step = world.texture(box, "/box/top", style);
        const geo::MeshBody made = world.mesh(world.run(), step);
        const geo::MeshReport report = world.meshes->report(made);
        CHECK(report.manifold);
        // Inwards only: some of the 0.6 mm is gone, never more, and nothing is added.
        CHECK(report.volume < 30.0 * 20.0 * 10.0 - 20.0);
        CHECK(report.volume > 30.0 * 20.0 * 9.4);
        CHECK(report.boxMin.z == Approx(0.0).margin(1e-9));
        CHECK(report.boxMax.z == Approx(10.0).margin(1e-9));
        CHECK(report.boxMax.x - report.boxMin.x == Approx(30.0).margin(1e-9));

        const geo::TriangleSoup soup = world.meshes->triangles(made);
        CHECK_FALSE(geo::cutsItself(soup));
        double below = 0.0;
        double offSide = 0.0; // how far a point of a side is from its lower and upper edge
        for (const geo::Point3d& p : soup.positions) {
            const double aside = std::min({p.x - report.boxMin.x, report.boxMax.x - p.x,
                                           p.y - report.boxMin.y, report.boxMax.y - p.y});
            if (aside < 1e-9) {
                offSide = std::max(offSide, std::min(std::abs(p.z), std::abs(p.z - 10.0)));
            } else if (p.z > 1e-9) {
                below = std::max(below, 10.0 - p.z);
            }
        }
        CHECK(offSide < 1e-9);
        CHECK(below <= 0.6 + 1e-9);
        CHECK(below > 0.4);
    }
}

TEST_CASE("texture step: the outside of a pin and the wall of a hole", "[features][texture]") {
    const double pi = std::numbers::pi;
    for (const char* style : kStyles) {
        CAPTURE(style);
        World world;
        const BodyId pin = world.add("cylinder", {{"radius", "10"}, {"height", "30"}});
        const FeatureId step = world.texture(pin, "/cylinder/side", style);
        const geo::MeshBody made = world.mesh(world.run(), step);
        const geo::MeshReport report = world.meshes->report(made);
        CHECK(report.manifold);
        CHECK(report.triangles < 200'000);
        CHECK(report.volume < pi * 100.0 * 30.0 - 50.0);
        CHECK(report.volume > pi * 9.4 * 9.4 * 30.0);
        const geo::TriangleSoup soup = world.meshes->triangles(made);
        CHECK_FALSE(geo::cutsItself(soup));
        double furthest = 0.0;
        double offRim = 0.0; // how far the round edge of a cap went inwards
        for (const geo::Point3d& p : soup.positions) {
            const double r = std::hypot(p.x, p.y);
            furthest = std::max(furthest, r);
            if ((p.z < 1e-9 || p.z > 30.0 - 1e-9) && r > 1e-9) {
                offRim = std::max(offRim, 10.0 - r);
            }
        }
        CHECK(furthest <= 10.0 + 1e-9);
        CHECK(offRim < 0.011); // the fineness of the round edge itself
    }
    World world;
    const BodyId tube = world.add("tube");
    const double before = world.kernel->measure(world.run().bodies.at(tube).solid).volume;
    const FeatureId step = world.texture(tube, "/tube/inner", "hammered", {{"depth", "0.3"}});
    const geo::MeshReport report = world.meshes->report(world.mesh(world.run(), step));
    CHECK(report.manifold);
    CHECK(report.volume < before - 10.0); // deeper into the material: the hole gets wider
}

TEST_CASE("texture step: on a body with rounded edges", "[features][texture]") {
    // The rounded rim of a cylinder gets more triangles than the display has.
    for (const bool box : {true, false}) {
        CAPTURE(box);
        World world;
        const BodyId sharp =
            box ? world.add("box", {{"width", "30"}, {"depth", "30"}, {"height", "20"}})
                : world.add("cylinder", {{"radius", "30"}, {"height", "50"}});
        const RecomputeResult now = world.run();
        const BodyResult& made = now.bodies.at(sharp);
        const BodyLooks looks = describeBody(made.faces, world.kernel->signatures(made.solid));
        FeatureDraft draft = defaultDraft(*world.registry.find("fillet"));
        draft.inputs = {sharp};
        draft.params.at("radius").expression = "2";
        for (const NamedLook& edge : looks.edges) {
            draft.refs["edges"].push_back(
                *makeRef(looks, ElementKind::edge, edge.id,
                         placementOf(world.document, world.registry, now.features, edge.name)));
        }
        const FeatureId fillet = *world.document.addFeature(std::move(draft));
        const BodyId round = world.document.findFeature(fillet)->outputs.front();
        const RecomputeResult rounded = world.run();
        REQUIRE(rounded.state(fillet)->status == FeatureStatus::ok);

        const FeatureId step = world.texture(round, box ? "/box/top" : "/cylinder/top", "hammered");
        const geo::MeshBody body = world.mesh(world.run(), step);
        CHECK(world.meshes->report(body).manifold);
        CHECK_FALSE(geo::cutsItself(world.meshes->triangles(body)));
        const double before = world.meshes
                                  ->report(geo::meshOfSolid(*world.kernel, *world.meshes,
                                                            rounded.bodies.at(round).solid))
                                  .volume;
        const double top = box ? 26.0 * 26.0 : std::numbers::pi * 28.0 * 28.0;
        const double gone = before - world.meshes->report(body).volume;
        CHECK(gone > 0.0);
        CHECK(gone < 0.6 * top);
    }
}

TEST_CASE("texture step: the same numbers make the same body", "[features][texture]") {
    World world;
    const BodyId box = world.add("box");
    const FeatureId step = world.texture(box, "/box/top", "leather");
    const auto points = [&] {
        world.cache = RecomputeCache{};
        return world.meshes->triangles(world.mesh(world.run(), step)).positions;
    };
    const auto once = points();
    const auto twice = points();
    REQUIRE(once.size() == twice.size());
    CHECK(std::ranges::equal(once, twice, [](const geo::Point3d& a, const geo::Point3d& b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    }));
    REQUIRE(world.document.setFeatureValue(step, "seed", "2"));
    const auto other = points();
    CHECK_FALSE((other.size() == once.size() &&
                 std::ranges::equal(once, other, [](const geo::Point3d& a, const geo::Point3d& b) {
                     return a.z == b.z;
                 })));
}

TEST_CASE("texture step: at most half the wall, with the value that works", "[features][texture]") {
    World world;
    const BodyId lid = world.add("box", {{"width", "30"}, {"depth", "30"}, {"height", "1"}});
    const FeatureId step = world.texture(lid, "/box/top", "waves", {{"depth", "0.8"}});
    const FeatureIssue issue = world.issue(step);
    CHECK(issue.subject == "depth");
    CHECK(issue.numbers.at("maxValue") == Approx(0.5).margin(1e-6));
    CHECK(issue.numbers.at("given") == Approx(0.8));
    REQUIRE(world.document.setFeatureValue(step, "depth", "0.5"));
    CHECK(world.meshes->report(world.mesh(world.run(), step)).manifold);

    // A pin is not eaten up from all sides.
    World other;
    const BodyId pin = other.add("cylinder", {{"radius", "2"}, {"height", "20"}});
    CHECK(other.issue(other.texture(pin, "/cylinder/side", "hammered", {{"depth", "1.5"}}))
              .numbers.at("maxValue") == Approx(1.0).margin(0.02));
}

TEST_CASE("texture step: never coarser in silence", "[features][texture]") {
    World world;
    const BodyId plate = world.add("box", {{"width", "400"}, {"depth", "400"}, {"height", "10"}});
    const FeatureId step = world.texture(plate, "/box/top", "leather",
                                         {{"structureSize", "3"}, {"pointSpacing", "0.1"}});
    const FeatureIssue issue = world.issue(step);
    REQUIRE(issue.subject == "pointSpacing");
    const double least = issue.numbers.at("minValue");
    CHECK(least > 0.1);
    CHECK(least < 1.0);
    REQUIRE(world.document.setFeatureValue(step, "pointSpacing",
                                           std::to_string(std::ceil(least * 100.0) / 100.0)));
    const auto result = world.run();
    if (result.state(step)->issue) { // then the lines are too close for so few points: said too
        CHECK(result.state(step)->issue->subject == "structureSize");
    }
}

TEST_CASE("texture step: what cannot work is named", "[features][texture]") {
    World world;
    const BodyId ball = world.add("sphere");
    CHECK(world.issue(world.texture(ball, "/sphere/surface", "wood")).subject == "surface");
    for (const auto& [name, value] :
         {std::pair{"depth", "0"}, std::pair{"structureSize", "0.5"}, std::pair{"seed", "1.5"},
          std::pair{"direction", "400"}, std::pair{"pointSpacing", "-1"}}) {
        CAPTURE(name);
        World other;
        const BodyId box = other.add("box");
        const FeatureIssue issue =
            other.issue(other.texture(box, "/box/top", "wood", {{name, value}}));
        CHECK(issue.code == FeatureIssueCode::parameterOutOfRange);
        CHECK(issue.subject == name);
    }
    World unknown;
    const BodyId box = unknown.add("box");
    CHECK(unknown.issue(unknown.texture(box, "/box/top", "velvet")).subject == "textureStyle");
}

TEST_CASE("texture step: a body with holes and slanted walls", "[features][texture]") {
    // The top of a pyramid's base and a wedge end in sharp edges, where the wall gets thin.
    for (const auto& [shape, face] :
         {std::pair{"wedge", "/wedge/slope"}, std::pair{"tube", "/tube/top"},
          std::pair{"star", "/star/top"}}) {
        CAPTURE(shape);
        World world;
        const BodyId body = world.add(shape);
        const FeatureId step = world.texture(body, face, "hammered", {{"depth", "0.2"}});
        const geo::MeshBody made = world.mesh(world.run(), step);
        CHECK(world.meshes->report(made).manifold);
        CHECK_FALSE(geo::cutsItself(world.meshes->triangles(made)));
    }
}

TEST_CASE("texture step: a drag gets a quick draft, and stopping works", "[features][texture]") {
    World world;
    const BodyId box = world.add("box", {{"width", "60"}, {"depth", "60"}, {"height", "10"}});
    const FeatureId step = world.texture(box, "/box/top", "leather");
    const auto rough = world.meshes->report(world.mesh(world.run(true), step));
    const auto fine = world.meshes->report(world.mesh(world.run(), step));
    CHECK(rough.triangles <= 60'000);
    CHECK(rough.triangles < fine.triangles);
    CHECK(rough.volume == Approx(fine.volume).epsilon(0.02));

    CancelSource stop;
    stop.request_stop();
    RecomputeCache empty;
    CHECK_FALSE(recompute(world.document, world.registry, *world.kernel, empty, stop.token(),
                          nullptr, world.meshes.get())
                    .has_value());
}

TEST_CASE("texture step: how long a face of 60 x 60 mm takes", "[.time][texture]") {
    for (const char* style : kStyles) {
        World world;
        const BodyId box = world.add("box", {{"width", "60"}, {"depth", "60"}, {"height", "10"}});
        const FeatureId step = world.texture(box, "/box/top", style);
        const auto start = std::chrono::steady_clock::now();
        const auto report = world.meshes->report(world.mesh(world.run(), step));
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
        WARN(style << ": " << took.count() << " s, " << report.triangles << " triangles");
    }
}
