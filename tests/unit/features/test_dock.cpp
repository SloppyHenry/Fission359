// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "dock" (AP-5.3, ADR-0017): a part on a face, an edge and a tip, and how it follows.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/docking.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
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
    Document document{7};

    World() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId step(const char* type, const std::vector<BodyId>& inputs, const Values& values,
                   const Values& words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        draft.inputs = inputs;
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts.at(name) = text;
        }
        return *document.addFeature(std::move(draft));
    }
    BodyId made(const FeatureId& id) const { return document.findFeature(id)->outputs.front(); }

    RecomputeResult run() {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get());
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    BodyLooks looks(const RecomputeResult& result, const BodyId& body) const {
        const BodyResult& found = result.bodies.at(body);
        return describeBody(found.faces, kernel->signatures(found.solid));
    }
    // A small block of 2 × 4 × 6 mm that stands on its docking point.
    BodyId block() {
        return made(step("box", {}, {{"width", "2"}, {"depth", "4"}, {"height", "6"}}));
    }
    FeatureId dock(const BodyId& part, const BodyId& target, const PersistentRef& ref,
                   const Values& values = {}, const char* anchor = "middle") {
        const FeatureId id = step("dock", {part, target}, values, {{"anchor", anchor}});
        REQUIRE(document.setFeatureRefs(id, kDockSlot, {ref}));
        return id;
    }
    PersistentRef tip(const BodyId& body, int number) {
        const RecomputeResult result = run();
        for (FoundTip& found : tipsOf(document, registry, result, looks(result, body))) {
            if (found.number == number) {
                return found.ref;
            }
        }
        FAIL("no such tip");
        return {};
    }
    geo::Point3d middle(const RecomputeResult& result, const FeatureId& id) const {
        const geo::Bounds box = kernel->exactBounds(result.bodies.at(made(id)).solid);
        return {(box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2,
                (box.min.z + box.max.z) / 2};
    }
};

void checkPoint(const geo::Point3d& is, const geo::Point3d& wanted) {
    CHECK(is.x == Approx(wanted.x).margin(1e-6));
    CHECK(is.y == Approx(wanted.y).margin(1e-6));
    CHECK(is.z == Approx(wanted.z).margin(1e-6));
}

// The middle of the block when it stands on tip `k` (from 1) of a star.
geo::Point3d onTip(int k, int points, double radius, double level) {
    const double angle = std::numbers::pi / 2 + 2 * std::numbers::pi * (k - 1) / points;
    return {(radius + 3) * std::cos(angle), (radius + 3) * std::sin(angle), level};
}

const Values kStar{{"points", "8"}, {"radius", "30"}, {"innerRadius", "15"}, {"height", "5"}};

} // namespace

TEST_CASE("tip names", "[dock]") {
    Feature star;
    star.number = 12;
    star.type = "star";
    CHECK(tipName(star, 3) == "F12/star/tip[3]");
    CHECK(tipNumber("F12/star/tip[3]") == 3);
    for (const char* other :
         {"F12/star/tip[0]", "F12/star/tip[]", "F12/star/tip[3", "F12/star/side3", "tip[3]", "",
          "F1/starGenerator/tip3Round", "edge[F1/star/side1|F1/star/side2]"}) {
        CAPTURE(other);
        CHECK_FALSE(tipNumber(other).has_value());
    }
}

TEST_CASE("a part stands on the tips of a star and follows them", "[dock][naming]") {
    World world;
    const FeatureId star = world.step("star", {}, kStar);
    const BodyId target = world.made(star);
    const RecomputeResult first = world.run();
    REQUIRE(tipsOf(world.document, world.registry, first, world.looks(first, target)).size() == 8);

    const FeatureId dock = world.dock(world.block(), target, world.tip(target, 3));
    RecomputeResult result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::ok);
    checkPoint(world.middle(result, dock), onTip(3, 8, 30, 2.5));
    // The star is only looked at.
    CHECK_FALSE(world.document.consumerOf(target).has_value());

    // Another size, another number of tips: still the third one.
    world.document.setFeatureValue(star, "radius", "42");
    result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::ok);
    checkPoint(world.middle(result, dock), onTip(3, 8, 42, 2.5));
    world.document.setFeatureValue(star, "points", "6");
    result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::ok);
    checkPoint(world.middle(result, dock), onTip(3, 6, 42, 2.5));
    applyHealedRefs(world.document, result);
    CHECK(world.document.findFeature(dock)->refs.at("target").front().name == "F1/star/tip[3]");
    CHECK(world.run().healed.empty());

    // Turned and moved, with the star.
    world.document.setFeatureValue(star, "x", "100");
    world.document.setFeatureValue(star, "rotZ", "90");
    result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::ok);
    const geo::Point3d flat = onTip(3, 6, 42, 2.5);
    checkPoint(world.middle(result, dock), {100 - flat.y, flat.x, 2.5});
}

TEST_CASE("a tip that is gone needs help and is never replaced", "[dock][naming]") {
    World world;
    const FeatureId star = world.step("star", {}, kStar);
    const BodyId target = world.made(star);
    const FeatureId dock = world.dock(world.block(), target, world.tip(target, 8));
    RecomputeResult result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::ok);
    const geo::Point3d before = world.middle(result, dock);

    world.document.setFeatureValue(star, "points", "6");
    result = world.run();
    REQUIRE(result.state(dock)->status == FeatureStatus::warning);
    CHECK(result.state(dock)->issue->code == FeatureIssueCode::referenceNeedsHelp);
    CHECK(result.state(dock)->issue->subject == "target");
    CHECK(result.state(dock)->stale);
    checkPoint(world.middle(result, dock), before); // where it was, and marked as out of date

    // Back again, it is found again.
    world.document.setFeatureValue(star, "points", "8");
    CHECK(world.run().state(dock)->status == FeatureStatus::ok);
}

TEST_CASE("a tip that was cut off needs help", "[dock][naming]") {
    World world;
    const BodyId star = world.made(world.step("star", {}, kStar));
    const BodyId knife = world.made(
        world.step("box", {}, {{"width", "20"}, {"depth", "10"}, {"height", "20"}, {"y", "30"}}));
    const BodyId cut = world.made(world.step("combine", {star, knife}, {}, {{"mode", "subtract"}}));
    const RecomputeResult result = world.run();
    const auto left = tipsOf(world.document, world.registry, result, world.looks(result, cut));
    CHECK(left.size() == 7);
    CHECK(left.front().number == 2);

    PersistentRef gone = left.front().ref;
    gone.name = "F1/star/tip[1]";
    const FeatureId dock = world.dock(world.block(), cut, gone);
    CHECK(world.run().state(dock)->issue->code == FeatureIssueCode::referenceNeedsHelp);
    // The second one is the same tip as on the whole star.
    const FeatureId other = world.dock(world.block(), cut, left.front().ref);
    const RecomputeResult both = world.run();
    REQUIRE(both.state(other)->status == FeatureStatus::ok);
    checkPoint(world.middle(both, other), onTip(2, 8, 30, 2.5));
}

TEST_CASE("the rounded tips of the star generator", "[dock][naming]") {
    for (const char* tapered : {"0", "1"}) {
        CAPTURE(tapered);
        World world;
        const FeatureId star = world.step(
            "starGenerator", {}, {{"points", "5"}, {"tapered", tapered}, {"tipRadius", "1.5"}});
        const BodyId target = world.made(star);
        const FeatureId dock = world.dock(world.block(), target, world.tip(target, 4));
        // The middle of the rounding: on the tapered star its rim (1.5 mm) runs up a little into
        // the slopes beside the tip.
        const auto checkTip = [&](const geo::Point3d& is, double radius) {
            const bool slopes = std::string(tapered) == "1";
            checkPoint({is.x, is.y, 0}, onTip(4, 5, radius, 0));
            CHECK(is.z > (slopes ? 0.75 : 3 - 1e-6));
            CHECK(is.z < (slopes ? 1.0 : 3 + 1e-6));
        };
        RecomputeResult result = world.run();
        REQUIRE(result.state(dock)->status == FeatureStatus::ok);
        checkTip(world.middle(result, dock), 35);
        world.document.setFeatureValue(star, "outerDiameter", "90");
        result = world.run();
        REQUIRE(result.state(dock)->status == FeatureStatus::ok);
        checkTip(world.middle(result, dock), 45);
    }
}

TEST_CASE("a part on a face: middle, offsets, turn and the docking point", "[dock]") {
    World world;
    const BodyId box =
        world.made(world.step("box", {}, {{"width", "40"}, {"depth", "20"}, {"height", "10"}}));
    const auto faceRef = [&](const char* role) {
        const RecomputeResult result = world.run();
        const BodyLooks looks = world.looks(result, box);
        for (const NamedLook& face : looks.faces) {
            if (face.name == std::string("F1/box/") + role) {
                return PersistentRef{ElementKind::face, face.name, face.look};
            }
        }
        FAIL("no such face");
        return PersistentRef{};
    };
    const FeatureId top = world.dock(world.block(), box, faceRef("top"));
    checkPoint(world.middle(world.run(), top), {0, 0, 13});
    const FeatureId under = world.dock(world.block(), box, faceRef("bottom"), {{"away", "-1"}});
    checkPoint(world.middle(world.run(), under), {0, 0, -2});
    // `fromZ` 6: hanging from its upper end instead.
    const FeatureId sunk = world.dock(world.block(), box, faceRef("top"), {{"fromZ", "6"}});
    checkPoint(world.middle(world.run(), sunk), {0, 0, 7});

    const FeatureId turned = world.dock(world.block(), box, faceRef("top"),
                                        {{"turn", "90"}, {"along", "5"}, {"across", "3"}});
    const RecomputeResult result = world.run();
    const geo::Point3d at = world.middle(result, turned);
    CHECK(std::hypot(at.x, at.y) == Approx(std::hypot(5, 3)));
    const geo::Bounds bounds =
        world.kernel->exactBounds(result.bodies.at(world.made(turned)).solid);
    CHECK(bounds.max.x - bounds.min.x == Approx(4)); // 2 × 4 turned by 90°
    CHECK(bounds.max.y - bounds.min.y == Approx(2));
}

TEST_CASE("a part on an edge, at its middle and at its start", "[dock]") {
    World world;
    const BodyId box =
        world.made(world.step("box", {}, {{"width", "40"}, {"depth", "20"}, {"height", "10"}}));
    const RecomputeResult plain = world.run();
    for (const NamedLook& edge : world.looks(plain, box).edges) {
        if (std::abs(edge.look.direction.z) < 0.5) {
            continue; // the four upright ones
        }
        const PersistentRef ref{ElementKind::edge, edge.name, edge.look};
        const FeatureId dock = world.dock(world.block(), box, ref);
        const RecomputeResult result = world.run();
        REQUIRE(result.state(dock)->status == FeatureStatus::ok);
        const double sx = edge.look.centroid.x > 0 ? 1 : -1;
        const double sy = edge.look.centroid.y > 0 ? 1 : -1;
        const double part = 3 / std::numbers::sqrt2;
        checkPoint(world.middle(result, dock), {sx * (20 + part), sy * (10 + part), 5});
        const FeatureId low = world.dock(world.block(), box, ref, {}, "start");
        const double level = world.middle(world.run(), low).z;
        CHECK(std::abs(level - 5) == Approx(5));
    }
}

TEST_CASE("free-form bodies: as the part yes, as the place no", "[dock]") {
    World world;
    const BodyId box = world.made(world.step("box", {}, {}));
    const BodyId ball = world.made(world.step("sphere", {}, {{"radius", "4"}, {"z", "18"}}));
    const BodyId free = world.made(
        world.step("smoothCombine", {box, ball}, {{"softness", "1"}}, {{"mode", "union"}}));
    const BodyId star = world.made(world.step("star", {}, kStar));
    const PersistentRef tip = world.tip(star, 1);
    const FeatureId good = world.dock(free, star, tip);
    const FeatureId bad = world.dock(world.block(), free, tip);
    const RecomputeResult result = world.run();
    REQUIRE(result.state(good)->status == FeatureStatus::ok);
    CHECK(result.bodies.at(world.made(good)).isFree());
    REQUIRE(result.state(bad)->issue.has_value());
    CHECK(result.state(bad)->issue->code == FeatureIssueCode::inputFreeForm);
}

TEST_CASE("two equal bodies keep names of their own", "[dock][naming][recompute]") {
    World world;
    const BodyId first = world.block();
    const BodyId second = world.block();
    // Moved in the same way: equal steps on equal inputs, only the names of the faces differ.
    const BodyId movedFirst = world.made(world.step("place", {first}, {{"x", "50"}}));
    const BodyId movedSecond = world.made(world.step("place", {second}, {{"x", "50"}}));
    const RecomputeResult result = world.run();
    for (const auto& [body, prefix] :
         {std::pair{first, "F1/"}, std::pair{second, "F2/"}, std::pair{movedFirst, "F1/"},
          std::pair{movedSecond, "F2/"}}) {
        for (const BodyFace& face : result.bodies.at(body).faces) {
            CHECK(face.name.starts_with(prefix));
        }
    }
}
