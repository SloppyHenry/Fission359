// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "helperPlane" (AP-2.12b): a plane without a body, offset from a base plane or from a
// flat face, passed on like the plane of an empty sketch.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;

namespace {

core::FeatureId addPlane(RefWorld& world, const char* distance,
                         std::vector<core::PersistentRef> face = {},
                         std::vector<core::BodyId> inputs = {}) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("helperPlane"));
    draft.params.at("distance").expression = distance;
    if (!face.empty()) {
        draft.refs["plane"] = std::move(face);
    }
    draft.inputs = std::move(inputs);
    return *world.document.addFeature(std::move(draft));
}

} // namespace

TEST_CASE("helper plane: offset from the ground plane, no body", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId up = addPlane(world, "10");
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(up) != nullptr);
    CHECK(result.state(up)->status == core::FeatureStatus::ok);
    CHECK(result.bodies.empty());
    const auto plane = result.sketches.at(up).plane;
    REQUIRE(plane.has_value());
    CHECK(plane->origin().z == Approx(10.0));
    CHECK(plane->normal().z == Approx(1.0));

    REQUIRE(world.document.setFeatureValue(up, "distance", "-5"));
    const core::RecomputeResult down = world.run();
    CHECK(down.sketches.at(up).plane->origin().z == Approx(-5.0));
}

TEST_CASE("helper plane: from the top of a body, it moves with the body",
          "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    std::string top;
    for (const core::NamedLook& face : world.looksOf(first, box).faces) {
        if (face.name.ends_with("/box/top")) {
            top = face.name;
        }
    }
    REQUIRE_FALSE(top.empty());
    const core::FeatureId plane = addPlane(
        world, "10", {world.pick(first, box, core::ElementKind::face, top)}, {world.bodyOf(box)});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(plane) != nullptr);
    CHECK(result.state(plane)->status == core::FeatureStatus::ok);
    CHECK(result.sketches.at(plane).plane->origin().z == Approx(20.0));

    REQUIRE(world.document.setFeatureValue(box, "height", "20"));
    const core::RecomputeResult taller = world.run();
    CHECK(taller.sketches.at(plane).plane->origin().z == Approx(30.0));
}

TEST_CASE("helper plane: an unknown mode is a problem that helps", "[helperplane][feature]") {
    RefWorld world;
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("helperPlane"));
    draft.texts["mode"] = "wobble";
    const core::FeatureId id = *world.document.addFeature(std::move(draft));
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(id) != nullptr);
    CHECK(result.state(id)->status == core::FeatureStatus::error);
}

namespace {

core::FeatureId addModePlane(RefWorld& world, const char* mode,
                             std::map<std::string, std::string> values,
                             std::map<std::string, std::vector<core::PersistentRef>> refs = {},
                             std::vector<core::BodyId> inputs = {}) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("helperPlane"));
    draft.texts["mode"] = mode;
    for (const auto& [name, text] : values) {
        draft.params.at(name).expression = text;
    }
    draft.refs = std::move(refs);
    draft.inputs = std::move(inputs);
    return *world.document.addFeature(std::move(draft));
}

std::string faceEnding(RefWorld& world, const core::RecomputeResult& result,
                       const core::FeatureId& box, const char* suffix) {
    for (const core::NamedLook& face : world.looksOf(result, box).faces) {
        if (face.name.ends_with(suffix)) {
            return face.name;
        }
    }
    FAIL("no face ending in " << suffix);
    return {};
}

} // namespace

TEST_CASE("helper plane: turned about the ground plane's axis", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId tilted = addModePlane(world, "angle", {{"angle", "90"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(tilted)->status == core::FeatureStatus::ok);
    const auto plane = result.sketches.at(tilted).plane;
    REQUIRE(plane.has_value());
    CHECK(plane->origin().z == Approx(0.0).margin(1e-9));
    CHECK(std::abs(plane->normal().z) == Approx(0.0).margin(1e-9));
    CHECK(std::abs(plane->normal().y) == Approx(1.0));
    // 0 degrees is the base plane itself.
    REQUIRE(world.document.setFeatureValue(tilted, "angle", "0"));
    CHECK(world.run().sketches.at(tilted).plane->normal().z == Approx(1.0));
}

TEST_CASE("helper plane: through three points", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId three =
        addModePlane(world, "threePoints", {{"p1z", "5"}, {"p2z", "5"}, {"p3z", "5"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(three)->status == core::FeatureStatus::ok);
    const auto plane = result.sketches.at(three).plane;
    CHECK(plane->origin().z == Approx(5.0));
    CHECK(plane->normal().z == Approx(1.0));

    // Three points on one line have no plane: an error that names the point numbers.
    REQUIRE(world.document.setFeatureValue(three, "p3x", "40"));
    REQUIRE(world.document.setFeatureValue(three, "p3y", "0"));
    REQUIRE(world.document.setFeatureValue(three, "p3z", "5"));
    CHECK(world.run().state(three)->status == core::FeatureStatus::error);
}

TEST_CASE("helper plane: half way between two faces moves with the body",
          "[helperplane][feature][naming]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const auto top =
        world.pick(first, box, core::ElementKind::face, faceEnding(world, first, box, "/box/top"));
    const auto bottom = world.pick(first, box, core::ElementKind::face,
                                   faceEnding(world, first, box, "/box/bottom"));
    const core::FeatureId middle = addModePlane(
        world, "midPlane", {}, {{"plane", {top}}, {"plane2", {bottom}}}, {world.bodyOf(box)});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(middle)->status == core::FeatureStatus::ok);
    CHECK(result.sketches.at(middle).plane->origin().z == Approx(5.0));

    REQUIRE(world.document.setFeatureValue(box, "height", "20"));
    CHECK(world.run().sketches.at(middle).plane->origin().z == Approx(10.0));
}

TEST_CASE("helper plane: faces that are not parallel have no middle", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const auto top =
        world.pick(first, box, core::ElementKind::face, faceEnding(world, first, box, "/box/top"));
    const auto left =
        world.pick(first, box, core::ElementKind::face, faceEnding(world, first, box, "/box/left"));
    const core::FeatureId middle = addModePlane(
        world, "midPlane", {}, {{"plane", {top}}, {"plane2", {left}}}, {world.bodyOf(box)});
    const core::RecomputeResult result = world.run();
    CHECK(result.state(middle)->status == core::FeatureStatus::error);
}

TEST_CASE("helper plane: an unknown mode is refused", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId odd = addModePlane(world, "bend", {});
    CHECK(world.run().state(odd)->status == core::FeatureStatus::error);
}

namespace {

// The name of the first face of `step` that is round.
std::string roundFaceOf(RefWorld& world, const core::RecomputeResult& result,
                        const core::FeatureId& step) {
    for (const core::NamedLook& face : world.looksOf(result, step).faces) {
        if (face.look.shape == core::ElementShape::cylinder) {
            return face.name;
        }
    }
    FAIL("no round face");
    return {};
}

core::FeatureId addDatum(RefWorld& world, const char* type, const char* mode,
                         std::map<std::string, std::string> values,
                         std::vector<core::PersistentRef> face = {},
                         std::vector<core::BodyId> inputs = {}) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find(type));
    draft.texts["mode"] = mode;
    for (const auto& [name, text] : values) {
        draft.params.at(name).expression = text;
    }
    if (!face.empty()) {
        draft.refs[std::string(type) == "helperPlane" ? "plane" : "face"] = std::move(face);
    }
    draft.inputs = std::move(inputs);
    return *world.document.addFeature(std::move(draft));
}

} // namespace

TEST_CASE("helper plane: tangent to a cylinder at an angle round it", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId cylinder = world.add("cylinder", {{"radius", "10"}, {"height", "20"}});
    const core::RecomputeResult first = world.run();
    const auto wall =
        world.pick(first, cylinder, core::ElementKind::face, roundFaceOf(world, first, cylinder));
    const core::FeatureId tangent = addDatum(world, "helperPlane", "tangent", {{"angle", "0"}},
                                             {wall}, {world.bodyOf(cylinder)});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(tangent)->status == core::FeatureStatus::ok);
    // The axis is z; angle 0 looks along +x: the plane stands at x = radius, looking along x.
    const auto plane = result.sketches.at(tangent).plane;
    CHECK(plane->normal().x == Approx(1.0));
    CHECK(plane->origin().x == Approx(10.0));

    REQUIRE(world.document.setFeatureValue(tangent, "angle", "90"));
    const auto turned = world.run().sketches.at(tangent).plane;
    CHECK(turned->normal().y == Approx(1.0));
    CHECK(turned->origin().y == Approx(10.0));

    // It follows the radius of the cylinder.
    REQUIRE(world.document.setFeatureValue(cylinder, "radius", "15"));
    CHECK(world.run().sketches.at(tangent).plane->origin().y == Approx(15.0));
}

TEST_CASE("helper plane: a face that is not round has no tangent plane", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const auto top =
        world.pick(first, box, core::ElementKind::face, faceEnding(world, first, box, "/box/top"));
    const core::FeatureId tangent =
        addDatum(world, "helperPlane", "tangent", {}, {top}, {world.bodyOf(box)});
    CHECK(world.run().state(tangent)->status == core::FeatureStatus::error);
}

TEST_CASE("helper point: by coordinates and at the middle of a face", "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId point =
        addDatum(world, "helperPoint", "coordinates", {{"x", "1"}, {"y", "2"}, {"z", "3"}});
    core::RecomputeResult result = world.run();
    REQUIRE(result.state(point)->status == core::FeatureStatus::ok);
    CHECK(result.bodies.empty());
    const auto at = result.sketches.at(point).plane->origin();
    CHECK(at.x == Approx(1.0));
    CHECK(at.y == Approx(2.0));
    CHECK(at.z == Approx(3.0));

    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult withBox = world.run();
    const auto top = world.pick(withBox, box, core::ElementKind::face,
                                faceEnding(world, withBox, box, "/box/top"));
    const core::FeatureId centre =
        addDatum(world, "helperPoint", "faceCentre", {}, {top}, {world.bodyOf(box)});
    CHECK(world.run().sketches.at(centre).plane->origin().z == Approx(10.0));
    REQUIRE(world.document.setFeatureValue(box, "height", "25"));
    CHECK(world.run().sketches.at(centre).plane->origin().z == Approx(25.0));
}

TEST_CASE("helper axis: through two points, along a face's normal, the axis of a cylinder",
          "[helperplane][feature]") {
    RefWorld world;
    const core::FeatureId two =
        addDatum(world, "helperAxis", "twoPoints",
                 {{"ax", "1"}, {"ay", "1"}, {"az", "0"}, {"bx", "1"}, {"by", "1"}, {"bz", "50"}});
    core::RecomputeResult result = world.run();
    REQUIRE(result.state(two)->status == core::FeatureStatus::ok);
    auto frame = *result.sketches.at(two).plane;
    CHECK(frame.origin().x == Approx(1.0));
    CHECK(frame.uAxis().z == Approx(1.0)); // the axis runs along z

    // Two equal points are no axis.
    REQUIRE(world.document.setFeatureValue(two, "bz", "0"));
    CHECK(world.run().state(two)->status == core::FeatureStatus::error);

    const core::FeatureId cylinder =
        world.add("cylinder", {{"radius", "10"}, {"height", "20"}, {"x", "5"}});
    const core::RecomputeResult first = world.run();
    const auto wall =
        world.pick(first, cylinder, core::ElementKind::face, roundFaceOf(world, first, cylinder));
    const core::FeatureId round =
        addDatum(world, "helperAxis", "round", {}, {wall}, {world.bodyOf(cylinder)});
    const core::RecomputeResult withRound = world.run();
    REQUIRE(withRound.state(round)->status == core::FeatureStatus::ok);
    frame = *withRound.sketches.at(round).plane;
    CHECK(std::abs(frame.uAxis().z) == Approx(1.0));
    CHECK(frame.origin().x == Approx(5.0));

    const core::FeatureId box = world.plate("40", "40", "10");
    const core::RecomputeResult withBox = world.run();
    const auto top = world.pick(withBox, box, core::ElementKind::face,
                                faceEnding(world, withBox, box, "/box/top"));
    const core::FeatureId normal =
        addDatum(world, "helperAxis", "faceNormal", {}, {top}, {world.bodyOf(box)});
    const core::RecomputeResult last = world.run();
    REQUIRE(last.state(normal)->status == core::FeatureStatus::ok);
    CHECK(last.sketches.at(normal).plane->uAxis().z == Approx(1.0));
    CHECK(last.sketches.at(normal).plane->origin().z == Approx(10.0));
}
