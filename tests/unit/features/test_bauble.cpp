// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The bauble (AP-4.8g): sizes, how the halves go together, and the property test.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "fission/geo/error.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;
using namespace fission::tests;

TEST_CASE("bauble: two halves that stand on the bed", "[generator]") {
    const Generated made = generate("bauble", {{"rings", 0}});
    REQUIRE(made.bodies.size() == 2);
    const geo::SolidReport upper = made.kernel->measure(made.bodies[0].solid);
    const geo::SolidReport lower = made.kernel->measure(made.bodies[1].solid);
    CHECK(upper.boxMax.x - upper.boxMin.x == Approx(60).margin(1e-5));
    CHECK(upper.boxMin.z == Approx(0).margin(1e-6));
    CHECK(upper.boxMax.z == Approx(30 + 1 + 3 + 1.8).margin(1e-6)); // with the knob
    CHECK(lower.boxMin.x > upper.boxMax.x + 5.0);
    CHECK(lower.boxMin.z == Approx(0).margin(1e-6));
    CHECK(lower.boxMax.z == Approx(32).margin(1e-6)); // half the ball and the rim
}

TEST_CASE("bauble: the halves go together with the play", "[generator]") {
    const double play = 0.2;
    const Generated made = generate("bauble", {{"clearance", play}});
    REQUIRE(made.bodies.size() == 2);
    const geo::GeometryKernel& kernel = *made.kernel;
    const double apart = 1.06 * 60 + 8;
    // Turned over about its seam, which then lies on the seam of the upper half.
    const geo::NamedSolid turned = kernel.rotate(made.bodies[1], {apart, 0, 2}, {180, 0, 0});
    const auto overlap = [&](double dx, double dz) {
        try {
            const geo::NamedSolid common =
                kernel.boolean(geo::BooleanOp::intersect, made.bodies[0],
                               {kernel.translate(turned, {dx - apart, 0, dz - 2.0})});
            return kernel.measure(common.solid).volume;
        } catch (const geo::GeometryError& error) {
            if (error.code() != geo::GeometryErrorCode::emptyResult) {
                throw;
            }
            return 0.0;
        }
    };
    CHECK(overlap(0, -0.001) == Approx(0).margin(1e-6));
    CHECK(overlap(play - 0.01, -0.001) == Approx(0).margin(1e-6));
    CHECK(overlap(play + 0.05, -0.001) > 0.01); // the rim touches the groove
    CHECK(overlap(0, 0.1) > 1.0);               // the seams lie on each other
}

TEST_CASE("bauble: every bauble inside the limits can be printed", "[generator]") {
    checkGenerator("bauble");
}
