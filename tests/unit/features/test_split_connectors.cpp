// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Splitting for the printer with pegs or pin holes (AP-3.7): golden volumes, the bounds of the
// parts (they fit a 256 mm bed) and errors that help.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

struct World {
    Document document{5};
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    RecomputeCache cache;

    World() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId add(const char* type, std::map<std::string, std::string> values,
                  std::vector<BodyId> inputs = {}, std::map<std::string, std::string> words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts[name] = text;
        }
        draft.inputs = std::move(inputs);
        return *document.addFeature(std::move(draft));
    }

    BodyId bodyOf(const FeatureId& id, std::size_t index = 0) const {
        return document.findFeature(id)->outputs.at(index);
    }

    RecomputeResult run() {
        auto result = recompute(document, registry, *kernel, cache);
        REQUIRE(result.has_value());
        return std::move(*result);
    }

    double volume(const RecomputeResult& result, const BodyId& body) {
        const geo::SolidReport report = kernel->measure(result.bodies.at(body).solid);
        CHECK(report.valid);
        return report.volume;
    }
};

// A bar of 400 x 40 x 20 along x (centred on x and y), cut across its length at `at`.
FeatureId bar(World& world, const char* axis, const char* at, const char* connector,
              std::map<std::string, std::string> more = {}) {
    const bool x = std::string(axis) == "0";
    const FeatureId box = world.add("box", {{"width", x ? "400" : "40"},
                                            {"depth", x ? "40" : "400"},
                                            {"height", "20"},
                                            {"x", "0"},
                                            {"y", "0"}});
    more["axis"] = axis;
    more["position"] = at;
    return world.add("split", more, {world.bodyOf(box)}, {{"connector", connector}});
}

} // namespace

TEST_CASE("split with pegs: 400 mm bar for a 256 mm bed, two pegs of 6 mm with 0.2 mm air",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "0", "0", "pegs");
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    const double whole = 400.0 * 40.0 * 20.0;
    const double pegs = 2.0 * kPi * 3.0 * 3.0 * 8.0;
    const double holes = 2.0 * kPi * 3.2 * 3.2 * 8.2;
    const double a = world.volume(result, world.bodyOf(split, 0));
    const double b = world.volume(result, world.bodyOf(split, 1));
    CHECK(a == Approx(whole / 2.0 + pegs).epsilon(1e-6));
    CHECK(b == Approx(whole / 2.0 - holes).epsilon(1e-6));
    // Pieces together: the original plus the pegs minus the holes.
    CHECK(a + b == Approx(whole + pegs - holes).epsilon(1e-6));
    // Each part fits a bed of 256 mm; the pegs reach 8 mm over the plane.
    const geo::Bounds boxA =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 0)).solid);
    const geo::Bounds boxB =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 1)).solid);
    CHECK(boxA.max.x == Approx(8.0).margin(1e-6));
    CHECK(boxA.max.x - boxA.min.x <= 256.0);
    CHECK(boxB.max.x - boxB.min.x <= 256.0);
}

TEST_CASE("split with pegs: along y the pegs reach into the other part too",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "1", "0", "pegs");
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    const double whole = 400.0 * 40.0 * 20.0;
    const geo::Bounds boxA =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 0)).solid);
    CHECK(boxA.max.y == Approx(8.0).margin(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 0)) +
              world.volume(result, world.bodyOf(split, 1)) ==
          Approx(whole + 2.0 * kPi * 9.0 * 8.0 - 2.0 * kPi * 3.2 * 3.2 * 8.2).epsilon(1e-6));
}

TEST_CASE("split with pin holes: both parts get a hole, half as deep each", "[split][connectors]") {
    World world;
    const FeatureId split = bar(world, "0", "10", "pinHoles", {{"pegCount", "1"}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    // A hole of 6.4 mm; the pin is 8 mm long, so each part takes 4.2 mm.
    const double hole = kPi * 3.2 * 3.2 * 4.2;
    CHECK(world.volume(result, world.bodyOf(split, 0)) ==
          Approx(210.0 * 40.0 * 20.0 - hole).epsilon(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 1)) ==
          Approx(190.0 * 40.0 * 20.0 - hole).epsilon(1e-6));
}

TEST_CASE("split: no connector is the plain split, a bad connector is refused",
          "[split][connectors]") {
    World world;
    const FeatureId plain = bar(world, "0", "0", "none");
    const RecomputeResult result = world.run();
    CHECK(world.volume(result, world.bodyOf(plain, 0)) == Approx(160000.0).epsilon(1e-9));

    World wide;
    const FeatureId big = bar(wide, "0", "0", "pegs", {{"pegDiameter", "15"}});
    const RecomputeResult tooWide = wide.run();
    REQUIRE(tooWide.state(big)->issue.has_value()); // 15 mm pegs do not fit a 20 mm side

    World odd;
    const FeatureId unknown = bar(odd, "0", "0", "zigzag");
    CHECK(odd.run().state(unknown)->status != FeatureStatus::ok);

    World count;
    const FeatureId five = bar(count, "0", "0", "pegs", {{"pegCount", "5"}});
    REQUIRE(count.run().state(five)->issue.has_value());
}

TEST_CASE("split with dovetails: a trapezoid peg into a slightly larger hole",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "0", "0", "dovetail", {{"pegCount", "1"}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    // Section of the peg: 6 wide far, 3.6 wide near, 6 deep = 28.8 mm2, 8 mm long.
    const double peg = 0.5 * (6.0 + 3.6) * 6.0 * 8.0;
    // The hole is 0.2 mm larger on every side and 0.2 mm deeper: 6.4 / 4.0 wide, 6.4 deep.
    const double hole = 0.5 * (6.4 + 4.0) * 6.4 * 8.2;
    CHECK(world.volume(result, world.bodyOf(split, 0)) == Approx(160000.0 + peg).epsilon(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 1)) == Approx(160000.0 - hole).epsilon(1e-6));
}
