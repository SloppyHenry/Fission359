// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Using a helper plane (AP-2.12c): a sketch, a split and a mirror lie on the plane of a
// "helperPlane" step through one reference (slot `datum`), no coordinates. Moving the helper plane
// moves them; a helper plane that is gone makes them ask for help.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "fission/core/datum_ref.h"
#include "fission/core/history.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;

namespace {

core::FeatureId addPlane(RefWorld& world, const char* distance, const char* base = "xy") {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("helperPlane"));
    draft.params.at("distance").expression = distance;
    draft.texts["basePlane"] = base;
    return *world.document.addFeature(std::move(draft));
}

// A sketch with a rectangle of width x depth on the helper plane.
core::FeatureId addSketchOn(RefWorld& world, const core::FeatureId& plane, double width = 20,
                            double depth = 10) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("sketch"));
    draft.refs[std::string(core::kDatumSlot)] = {
        core::datumRefTo(*world.document.findFeature(plane))};
    const core::FeatureId sketch = *world.document.addFeature(std::move(draft));
    const std::vector<std::vector<core::SketchPoint>> sides = {
        {{0, 0}, {width, 0}},
        {{width, 0}, {width, depth}},
        {{width, depth}, {0, depth}},
        {{0, depth}, {0, 0}},
    };
    for (const auto& side : sides) {
        REQUIRE(world.document.addSketchElement(sketch, core::SketchElementKind::line, side));
    }
    return sketch;
}

core::FeatureId addExtrude(RefWorld& world, const core::FeatureId& sketch) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("extrude"));
    draft.texts["sketch"] = sketch.value;
    draft.texts["region"] = "L1+L2+L3+L4";
    draft.params.at("distance").expression = "15";
    draft.params.at("insideU").expression = "10";
    draft.params.at("insideV").expression = "5";
    return *world.document.addFeature(std::move(draft));
}

core::FeatureId addSplitOn(RefWorld& world, const core::FeatureId& body,
                           const core::FeatureId& plane) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("split"));
    draft.inputs = {world.bodyOf(body)};
    draft.refs[std::string(core::kDatumSlot)] = {
        core::datumRefTo(*world.document.findFeature(plane))};
    return *world.document.addFeature(std::move(draft));
}

core::FeatureId addMirrorOn(RefWorld& world, const core::FeatureId& body,
                            const core::FeatureId& plane, const char* mode) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("mirror"));
    draft.inputs = {world.bodyOf(body)};
    draft.texts["mode"] = mode;
    draft.newBodies = std::string(mode) == "copy" ? 2 : 1;
    draft.refs[std::string(core::kDatumSlot)] = {
        core::datumRefTo(*world.document.findFeature(plane))};
    return *world.document.addFeature(std::move(draft));
}

} // namespace

TEST_CASE("helper plane use: a sketch lies on the plane, at the right place",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(sketch) != nullptr);
    CHECK(result.state(sketch)->status == core::FeatureStatus::ok);
    const core::SketchPlane& there = *result.sketches.at(sketch).plane;
    CHECK(there.origin().z == Approx(12.0));
    CHECK(there.normal().z == Approx(1.0));
    CHECK(there.toWorld({20, 10}).z == Approx(12.0));
}

TEST_CASE("helper plane use: moving the plane moves the sketch and the body pulled from it",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    const core::FeatureId pull = addExtrude(world, sketch);
    const core::RecomputeResult first = world.run();
    REQUIRE(first.state(pull)->status == core::FeatureStatus::ok);
    const core::BodyResult& before = first.bodies.at(world.bodyOf(pull));
    CHECK(world.kernel->bounds(before.solid).min.z == Approx(12.0));
    CHECK(world.kernel->bounds(before.solid).max.z == Approx(27.0));

    REQUIRE(world.document.setFeatureValue(plane, "distance", "30"));
    const core::RecomputeResult moved = world.run();
    CHECK(moved.state(sketch)->status == core::FeatureStatus::ok);
    CHECK(moved.sketches.at(sketch).plane->origin().z == Approx(30.0));
    const core::BodyResult& after = moved.bodies.at(world.bodyOf(pull));
    CHECK(world.kernel->bounds(after.solid).min.z == Approx(30.0));
    CHECK(world.kernel->bounds(after.solid).max.z == Approx(45.0));
}

TEST_CASE("helper plane use: a helper plane that is gone makes the sketch ask for help",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    CHECK(world.run().state(sketch)->status == core::FeatureStatus::ok);

    SECTION("removed") {
        REQUIRE(world.document.removeFeature(plane));
    }
    SECTION("switched off") {
        REQUIRE(world.document.setFeatureSuppressed(plane, true));
    }
    const core::RecomputeResult result = world.run();
    const core::FeatureState* state = result.state(sketch);
    REQUIRE(state != nullptr);
    CHECK(state->status == core::FeatureStatus::warning);
    REQUIRE(state->issue.has_value());
    CHECK(state->issue->code == core::FeatureIssueCode::referenceNeedsHelp);
    CHECK(state->issue->subject == core::kDatumSlot);
    // Never moved to some other plane: the last good result stays, marked stale.
    CHECK(state->stale);
}

TEST_CASE("helper plane use: the plane has to come before the step",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    CHECK_FALSE(world.document.moveFeature(plane, 1));  // behind the sketch that lies on it
    CHECK_FALSE(world.document.moveFeature(sketch, 0)); // before the plane it lies on
    const std::vector<core::FeatureId> users = world.document.dependentsOf(plane);
    REQUIRE(users.size() == 1);
    CHECK(users.front() == sketch);
}

TEST_CASE("helper plane use: a failed helper plane passes its problem on",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    REQUIRE(world.document.setFeatureText(plane, "mode", "wobble"));
    const core::RecomputeResult result = world.run();
    CHECK(result.state(plane)->status == core::FeatureStatus::error);
    CHECK(result.state(sketch)->status == core::FeatureStatus::error);
    CHECK(result.state(sketch)->issue->code == core::FeatureIssueCode::inputFailed);
}

TEST_CASE("helper plane use: split at a helper plane, volumes and names",
          "[helperplane][datum][split][golden]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10"); // z from 0 to 10
    const core::FeatureId plane = addPlane(world, "4");
    const core::FeatureId split = addSplitOn(world, box, plane);
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == core::FeatureStatus::ok);
    CHECK(result.state(split)->description->key == "split.datum");
    const core::BodyResult& below = result.bodies.at(world.bodyOf(split));
    const core::BodyResult& above =
        result.bodies.at(world.document.findFeature(split)->outputs.at(1));
    CHECK(world.kernel->measure(below.solid).volume == Approx(40.0 * 40.0 * 4.0).epsilon(1e-6));
    CHECK(world.kernel->measure(above.solid).volume == Approx(40.0 * 40.0 * 6.0).epsilon(1e-6));
    CHECK(world.kernel->bounds(below.solid).max.z == Approx(4.0));
    CHECK(world.kernel->bounds(above.solid).min.z == Approx(4.0));
    bool cutA = false;
    for (const core::BodyFace& face : below.faces) {
        cutA = cutA || face.name.ends_with("/split/cutA");
    }
    CHECK(cutA);

    // The plane moves, the cut follows.
    REQUIRE(world.document.setFeatureValue(plane, "distance", "7"));
    const core::RecomputeResult moved = world.run();
    CHECK(world.kernel->measure(moved.bodies.at(world.bodyOf(split)).solid).volume ==
          Approx(40.0 * 40.0 * 7.0).epsilon(1e-6));
}

TEST_CASE("helper plane use: split at a plane that misses the body is a problem that helps",
          "[helperplane][datum][split][feature]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::FeatureId plane = addPlane(world, "25");
    const core::FeatureId split = addSplitOn(world, box, plane);
    const core::RecomputeResult result = world.run();
    CHECK(result.state(split)->status == core::FeatureStatus::error);
    CHECK(result.state(split)->issue->subject == core::kDatumSlot);
}

TEST_CASE("helper plane use: mirror at a helper plane", "[helperplane][datum][mirror][golden]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10"); // z from 0 to 10
    const core::FeatureId plane = addPlane(world, "-5");
    const core::FeatureId mirror = addMirrorOn(world, box, plane, "copy");
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(mirror)->status == core::FeatureStatus::ok);
    CHECK(result.state(mirror)->description->key == "mirror.datum");
    const core::BodyResult& image =
        result.bodies.at(world.document.findFeature(mirror)->outputs.at(1));
    const fission::geo::Bounds bounds = world.kernel->bounds(image.solid);
    CHECK(bounds.min.z == Approx(-20.0)); // 0..10 mirrored at z = -5
    CHECK(bounds.max.z == Approx(-10.0));
    CHECK(world.kernel->measure(image.solid).volume == Approx(40.0 * 40.0 * 10.0).epsilon(1e-6));

    REQUIRE(world.document.setFeatureValue(plane, "distance", "-10"));
    const core::RecomputeResult moved = world.run();
    const fission::geo::Bounds next = world.kernel->bounds(
        moved.bodies.at(world.document.findFeature(mirror)->outputs.at(1)).solid);
    CHECK(next.max.z == Approx(-20.0));
}

TEST_CASE("helper plane use: a mirror whose helper plane is gone asks for help",
          "[helperplane][datum][mirror][feature]") {
    RefWorld world;
    const core::FeatureId box = world.plate("40", "40", "10");
    const core::FeatureId plane = addPlane(world, "-5");
    const core::FeatureId mirror = addMirrorOn(world, box, plane, "merge");
    CHECK(world.run().state(mirror)->status == core::FeatureStatus::ok);
    REQUIRE(world.document.removeFeature(plane));
    const core::RecomputeResult result = world.run();
    CHECK(result.state(mirror)->status == core::FeatureStatus::warning);
    CHECK(result.state(mirror)->issue->code == core::FeatureIssueCode::referenceNeedsHelp);
}

TEST_CASE("helper plane use: history undoes a change of the helper plane",
          "[helperplane][datum][feature]") {
    RefWorld world;
    const core::FeatureId plane = addPlane(world, "12");
    const core::FeatureId sketch = addSketchOn(world, plane);
    core::History history{std::move(world.document)};
    REQUIRE(history.execute(core::makeSetFeatureValue(plane, "distance", "30")));
    {
        const auto moved =
            core::recompute(history.document(), world.registry, *world.kernel, world.cache);
        CHECK(moved->sketches.at(sketch).plane->origin().z == Approx(30.0));
    }
    REQUIRE(history.undo());
    const auto back =
        core::recompute(history.document(), world.registry, *world.kernel, world.cache);
    CHECK(back->sketches.at(sketch).plane->origin().z == Approx(12.0));
}
