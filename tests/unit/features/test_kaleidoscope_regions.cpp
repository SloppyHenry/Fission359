// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The areas of a sketch with the kaleidoscope on (AP-4.9c): curves that end on a border of the
// segment meet their copies, the areas have ids that stay or go but never move to another area,
// and an area can be pulled into a body.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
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
#include "fission/features/sketch_regions.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
using fission::features::computeSketchRegions;
using fission::features::SketchRegionInfo;
using fission::features::SketchRegionSet;

namespace {

constexpr double kPi = std::numbers::pi;

SketchPoint polar(double radius, double degrees) {
    return {radius * std::cos(degrees * kPi / 180.0), radius * std::sin(degrees * kPi / 180.0)};
}

void add(SketchData& sketch, SketchElementKind kind, std::vector<SketchPoint> points) {
    sketch.elements.push_back({sketch.allocateId(kind), kind, std::move(points)});
}

SketchData drawing(int n, bool mirror) {
    SketchData sketch;
    sketch.kaleidoscope = SketchKaleidoscope{n, mirror, {}};
    return sketch;
}

// One line from border to border of a mirrored segment of 30 degrees: a star with six points,
// 20 mm and 10 mm from the centre. Its area is 12 triangles of 20 * 10 * sin(30°) / 2.
SketchData star() {
    SketchData sketch = drawing(6, true);
    add(sketch, SketchElementKind::line, {polar(20, 0), polar(10, 30)});
    return sketch;
}

const SketchRegionInfo* named(const SketchRegionSet& set, const std::string& id) {
    const auto found = std::ranges::find(set.regions, id, &SketchRegionInfo::id);
    return found == set.regions.end() ? nullptr : &*found;
}

struct PullWorld {
    PullWorld() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId addSketch(const SketchData& data) {
        FeatureDraft draft = defaultDraft(*registry.find("sketch"));
        draft.texts["basePlane"] = "xy";
        const FeatureId id = *history.addFeature(std::move(draft));
        for (const SketchElement& element : data.elements) {
            history.execute(
                std::make_unique<AddSketchElementCommand>(id, element.kind, element.points));
        }
        history.execute(makeSetSketchKaleidoscope(id, data.kaleidoscope));
        return id;
    }
    FeatureId addPull(const FeatureId& sketch, const std::string& region, SketchPoint inside) {
        FeatureDraft draft = defaultDraft(*registry.find("extrude"));
        draft.texts["sketch"] = sketch.value;
        draft.texts["region"] = region;
        draft.params.at("distance").expression = "5";
        draft.params.at("insideU").expression = std::to_string(inside.u);
        draft.params.at("insideV").expression = std::to_string(inside.v);
        return *history.addFeature(std::move(draft));
    }
    RecomputeResult run() {
        auto result = recompute(history.document(), registry, *kernel, cache);
        REQUIRE(result.has_value());
        return *result;
    }
    fission::geo::SolidReport report(const RecomputeResult& result) {
        return kernel->measure(result.bodies.at(history.document().bodies().front().id).solid);
    }

    FeatureRegistry registry;
    std::unique_ptr<fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    RecomputeCache cache;
    History history{Document(49)};
};

} // namespace

TEST_CASE("kaleidoscope regions: curves that end on the borders close with their copies",
          "[kaleidoscope][regions]") {
    const auto kernel = fission::geo::occt::makeKernel();
    const SketchRegionSet mirrored = computeSketchRegions(*kernel, star());
    REQUIRE(mirrored.regions.size() == 1);
    CHECK(mirrored.rejected == 0);
    CHECK(mirrored.regions[0].shape.area == Approx(600.0).epsilon(1e-6));
    CHECK(mirrored.regions[0].elements.size() == 12);
    CHECK(mirrored.regions[0].id == "L1@*");

    SketchData hexagon = drawing(6, false); // only turned: from one border to the other
    add(hexagon, SketchElementKind::line, {polar(10, 0), polar(10, 60)});
    const SketchRegionSet turned = computeSketchRegions(*kernel, hexagon);
    REQUIRE(turned.regions.size() == 1);
    CHECK(turned.regions[0].shape.area == Approx(150.0 * std::sqrt(3.0)).epsilon(1e-6));

    SketchData off = star(); // without the kaleidoscope the line encloses nothing
    off.kaleidoscope.reset();
    CHECK(computeSketchRegions(*kernel, off).regions.empty());
}

TEST_CASE("kaleidoscope regions: the area round the centre keeps its id when n or the mirror "
          "changes, a copy keeps its own",
          "[kaleidoscope][regions]") {
    const auto kernel = fission::geo::occt::makeKernel();
    SketchData sketch = drawing(6, false);
    add(sketch, SketchElementKind::circle, {{0, 0}, {30, 0}});
    add(sketch, SketchElementKind::circle, {polar(20, 20), {polar(20, 20).u + 2, polar(20, 20).v}});
    const SketchRegionSet six = computeSketchRegions(*kernel, sketch);
    REQUIRE(six.regions.size() == 7);
    const SketchRegionInfo* plate = named(six, "C1+C2@*"); // the big circle with the six holes
    REQUIRE(plate != nullptr);
    CHECK(plate->shape.holes.size() == 6);
    const SketchRegionInfo* copy = named(six, "C2@1");
    REQUIRE(copy != nullptr);

    sketch.kaleidoscope->mirror = true;
    const SketchRegionSet mirrored = computeSketchRegions(*kernel, sketch);
    CHECK(mirrored.regions.size() == 13);
    CHECK(named(mirrored, "C1+C2@*") != nullptr);
    const SketchRegionInfo* same = named(mirrored, "C2@1");
    REQUIRE(same != nullptr); // still the one turned by 60 degrees, not the mirror image
    CHECK(same->shape.centroid.x == Approx(copy->shape.centroid.x));
    CHECK(same->shape.centroid.y == Approx(copy->shape.centroid.y));

    sketch.kaleidoscope = SketchKaleidoscope{4, false, {}};
    const SketchRegionSet four = computeSketchRegions(*kernel, sketch);
    CHECK(named(four, "C1+C2@*") != nullptr);
    CHECK(named(four, "C2@5") == nullptr); // gone, and nothing else took its id
}

TEST_CASE("kaleidoscope regions: areas with the same curves have different ids",
          "[kaleidoscope][regions]") {
    const auto kernel = fission::geo::occt::makeKernel();
    SketchData sketch = drawing(2, false);
    add(sketch, SketchElementKind::circle, {{5, 0}, {15, 0}}); // overlaps its copy: a lens
    const SketchRegionSet set = computeSketchRegions(*kernel, sketch);
    REQUIRE(set.regions.size() == 3);
    std::set<std::string> ids;
    for (const SketchRegionInfo& info : set.regions) {
        ids.insert(info.id);
        // only the lens surrounds the centre
        CHECK((info.id == "C1@*") == (std::abs(info.shape.centroid.x) < 1.0));
    }
    CHECK(ids.size() == 3);

    SketchData halves = drawing(2, false); // a line through the centre: two halves
    add(halves, SketchElementKind::circle, {{0, 0}, {10, 0}});
    add(halves, SketchElementKind::line, {{-10, 0}, {10, 0}});
    const SketchRegionSet two = computeSketchRegions(*kernel, halves);
    REQUIRE(two.regions.size() == 2);
    CHECK(two.regions[0].id != two.regions[1].id);
}

TEST_CASE("kaleidoscope regions: a snowflake is pulled into a body and follows the sketch",
          "[kaleidoscope][extrude][feature]") {
    PullWorld world;
    const FeatureId sketch = world.addSketch(star());
    const FeatureId pull = world.addPull(sketch, "L1@*", {0.0, 0.0});
    RecomputeResult result = world.run();
    REQUIRE(result.state(pull)->status == FeatureStatus::ok);
    const fission::geo::SolidReport flake = world.report(result);
    CHECK(flake.valid);
    CHECK(flake.volume == Approx(3000.0).epsilon(1e-6));
    CHECK(flake.faces == 14); // twelve sides, top and bottom
    std::set<std::string> names;
    for (const BodyFace& face : result.bodies.begin()->second.faces) {
        names.insert(face.name);
    }
    CHECK(names.size() == 14);
    CHECK(std::ranges::any_of(
        names, [](const std::string& name) { return name.ends_with("side[L1@2m]"); }));

    // Eight segments: the line crosses its mirror image, the area is still closed.
    REQUIRE(
        world.history.execute(makeSetSketchKaleidoscope(sketch, SketchKaleidoscope{8, true, {}})));
    result = world.run();
    CHECK(result.state(pull)->status == FeatureStatus::ok);
    CHECK(world.report(result).valid);

    // Four: the line ends before the border, nothing is closed. The step says so (rule 6).
    REQUIRE(
        world.history.execute(makeSetSketchKaleidoscope(sketch, SketchKaleidoscope{4, true, {}})));
    result = world.run();
    CHECK(result.state(pull)->status == FeatureStatus::error);
    REQUIRE(result.state(pull)->issue);
    CHECK(result.state(pull)->issue->subject == "region");

    REQUIRE(world.history.undo());
    REQUIRE(world.history.undo());
    result = world.run();
    CHECK(world.report(result).volume == Approx(3000.0).epsilon(1e-6));
}

TEST_CASE("sketch regions: loose ends inside an area do not become walls of the body",
          "[regions][extrude][feature]") {
    PullWorld world;
    SketchData data;
    add(data, SketchElementKind::circle, {{0, 0}, {20, 0}});
    add(data, SketchElementKind::circle, {{0, 0}, {5, 0}});
    add(data, SketchElementKind::line, {{30, 0}, {15, 0}});  // through the outer circle
    add(data, SketchElementKind::line, {{0, 0}, {0, 10}});   // through the hole
    add(data, SketchElementKind::line, {{-10, 3}, {-8, 9}}); // on its own
    const auto set = computeSketchRegions(*world.kernel, data);
    const auto ring = std::ranges::find_if(
        set.regions, [](const SketchRegionInfo& info) { return info.shape.holes.size() == 1; });
    REQUIRE(ring != set.regions.end());
    const FeatureId pull = world.addPull(world.addSketch(data), ring->id, {0, -12});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(pull)->status == FeatureStatus::ok);
    const fission::geo::SolidReport made = world.report(result);
    CHECK(made.valid);
    CHECK(made.volume == Approx(375.0 * kPi * 5.0).epsilon(1e-6));
}

TEST_CASE("kaleidoscope regions: one copy of an area can be pulled, too",
          "[kaleidoscope][extrude][feature]") {
    PullWorld world;
    SketchData data = drawing(6, false);
    const SketchPoint middle = polar(20, 20);
    add(data, SketchElementKind::circle, {middle, {middle.u + 2, middle.v}});
    const FeatureId sketch = world.addSketch(data);
    const FeatureId pull = world.addPull(sketch, "C1@1", polar(20, 80));
    const RecomputeResult result = world.run();
    REQUIRE(result.state(pull)->status == FeatureStatus::ok);
    const auto& solid = result.bodies.begin()->second.solid;
    CHECK(world.kernel->measure(solid).volume == Approx(4.0 * kPi * 5.0).epsilon(1e-6));
    const fission::geo::Bounds box = world.kernel->exactBounds(solid);
    CHECK((box.min.x + box.max.x) / 2.0 == Approx(polar(20, 80).u).margin(1e-3));
    CHECK((box.min.y + box.max.y) / 2.0 == Approx(polar(20, 80).v).margin(1e-3));
}

// In the background thread of the sketch mode; the number is for the report, the limit is wide.
TEST_CASE("kaleidoscope regions: 200 curves in 12 segments", "[kaleidoscope][performance]") {
    const auto kernel = fission::geo::occt::makeKernel();
    SketchData sketch = drawing(12, false);
    for (int i = 0; i < 200; ++i) {
        const double r = 10.0 + 0.5 * i;
        add(sketch, SketchElementKind::line, {polar(r, 0), polar(r, 30)});
    }
    const auto begin = std::chrono::steady_clock::now();
    const SketchRegionSet set = computeSketchRegions(*kernel, sketch);
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - begin;
    CHECK(set.regions.size() == 200); // a twelve-sided plate and 199 rings
    WARN("regions of 200 curves x 12: " << took.count() << " ms");
    CHECK(took.count() < 60000.0);
}
