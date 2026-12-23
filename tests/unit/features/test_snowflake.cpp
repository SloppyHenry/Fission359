// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The snowflake generator (AP-4.8h): six equal arms, the seed, and the property test.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "fission/geo/error.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;
using namespace fission::tests;

TEST_CASE("snowflake: as large and as high as asked", "[generator]") {
    const Generated made = generate("snowflake", {{"diameter", 80}, {"height", 3}});
    REQUIRE(made.bodies.size() == 1);
    const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
    CHECK(report.valid);
    CHECK(report.boxMax.y - report.boxMin.y == Approx(80).margin(1e-6)); // from tip to tip
    CHECK(report.boxMax.x - report.boxMin.x < 80.0);
    CHECK(report.boxMax.z - report.boxMin.z == Approx(3).margin(1e-6));
}

TEST_CASE("snowflake: six equal arms, each the same on both sides", "[generator]") {
    const Generated made = generate("snowflake", {{"seed", 12}});
    REQUIRE(made.bodies.size() == 1);
    const geo::GeometryKernel& kernel = *made.kernel;
    const double whole = kernel.measure(made.bodies[0].solid).volume;
    const auto common = [&](const geo::NamedSolid& other) {
        return kernel
            .measure(kernel.boolean(geo::BooleanOp::intersect, made.bodies[0], {other}).solid)
            .volume;
    };
    CHECK(common(kernel.rotate(made.bodies[0], {0, 0, 0}, {0, 0, 60})) ==
          Approx(whole).epsilon(1e-6));
    // Turned over about the arm that points to the back.
    CHECK(common(kernel.rotate(made.bodies[0], {0, 0, 1.5}, {0, 180, 0})) ==
          Approx(whole).epsilon(1e-6));
}

TEST_CASE("snowflake: another seed is another flake, the same seed the same", "[generator]") {
    const auto volume = [](double seed) {
        const Generated made = generate("snowflake", {{"seed", seed}});
        REQUIRE(made.bodies.size() == 1);
        return made.kernel->measure(made.bodies[0].solid).volume;
    };
    const double one = volume(1);
    CHECK(volume(1) == one);
    CHECK(std::abs(volume(2) - one) > 1.0);
    CHECK(std::abs(volume(3) - one) > 1.0);
}

TEST_CASE("snowflake: every flake inside the limits can be printed", "[generator]") {
    checkGenerator("snowflake");
}
