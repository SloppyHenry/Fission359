// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The box with a lid (AP-4.8d): sizes, how the lid fits, and the property test.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "fission/geo/error.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;
using namespace fission::tests;

namespace {

// How much of the lid is inside the material of the box (mm³).
double overlap(const geo::GeometryKernel& kernel, const geo::NamedSolid& box,
               const geo::NamedSolid& lid) {
    try {
        return kernel.measure(kernel.boolean(geo::BooleanOp::intersect, box, {lid}).solid).volume;
    } catch (const geo::GeometryError& error) {
        if (error.code() != geo::GeometryErrorCode::emptyResult) {
            throw;
        }
        return 0.0;
    }
}

} // namespace

TEST_CASE("box with lid: outside sizes and the two parts", "[generator]") {
    const Generated made = generate("boxWithLid", {});
    REQUIRE(made.bodies.size() == 2);
    const geo::SolidReport box = made.kernel->measure(made.bodies[0].solid);
    CHECK(box.boxMax.x - box.boxMin.x == Approx(80).margin(1e-6));
    CHECK(box.boxMax.y - box.boxMin.y == Approx(50).margin(1e-6));
    CHECK(box.boxMax.z - box.boxMin.z == Approx(35).margin(1e-6));
    constexpr double kCorner = 4.0 - 3.14159265358979; // what a rounding of 1 mm takes away
    CHECK(box.volume == Approx((80 * 50 - 25 * kCorner) * 35 - (76 * 46 - 9 * kCorner) * 33));
    // The lid lies beside the box: as large as the box, its rim 4 mm high.
    const geo::SolidReport lid = made.kernel->measure(made.bodies[1].solid);
    CHECK(lid.boxMin.x > box.boxMax.x + 5.0);
    CHECK(lid.boxMax.x - lid.boxMin.x == Approx(80).margin(1e-6));
    CHECK(lid.boxMin.z == Approx(0).margin(1e-6));
    CHECK(lid.boxMax.z == Approx(6).margin(1e-6));
}

TEST_CASE("box with lid: the lid goes on with the play and no further", "[generator]") {
    const double play = 0.2;
    const Generated made = generate("boxWithLid", {{"clearance", play}});
    REQUIRE(made.bodies.size() == 2);
    const geo::GeometryKernel& kernel = *made.kernel;
    // Turned over and put on: the plate lies on the edge of the box.
    const geo::NamedSolid turned = kernel.rotate(made.bodies[1], {88, 0, 0}, {180, 0, 0});
    const auto put = [&](double dx, double dy, double dz) {
        return overlap(kernel, made.bodies[0],
                       kernel.translate(turned, {-88.0 + dx, dy, 35.0 + 2.0 + dz}));
    };
    CHECK(put(0, 0, 0.001) == Approx(0).margin(1e-6));
    CHECK(put(play - 0.01, 0, 0.001) == Approx(0).margin(1e-6));
    CHECK(put(0, play - 0.01, 0.001) == Approx(0).margin(1e-6));
    CHECK(put(play + 0.05, 0, 0.001) > 0.1); // then it touches the wall
    CHECK(put(0, -play - 0.05, 0.001) > 0.1);
    CHECK(put(0, 0, -0.1) > 1.0);
}

TEST_CASE("box with lid: the sliding lid slides and cannot be lifted off", "[generator]") {
    const Generated made = generate("boxWithLid", {{"sliding", 1}, {"wall", 2.4}});
    REQUIRE(made.bodies.size() == 2);
    const geo::GeometryKernel& kernel = *made.kernel;
    // The groove: 1.6 mm of lip above it, as high as the lid and twice the play.
    const double level = 35.0 - 1.6 - 2.4 - 0.4;
    const auto put = [&](double dy, double dz) {
        return overlap(kernel, made.bodies[0],
                       kernel.translate(made.bodies[1], {-88.0, dy, level + dz}));
    };
    for (const double out : {0.0, 10.0, 30.0}) { // all the way in from the front
        CAPTURE(out);
        CHECK(put(-out, 0.2) == Approx(0).margin(1e-6));
    }
    CHECK(put(0, 0.6) > 1.0);   // the lip holds it down
    CHECK(put(0.6, 0.2) > 1.0); // the end of the groove
}

TEST_CASE("box with lid: every box inside the limits can be printed", "[generator]") {
    checkGenerator("boxWithLid");
}
