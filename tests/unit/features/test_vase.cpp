// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The vase generator (AP-4.8e): sizes, fit for the vase mode of a slicer, and the property test.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "fission/core/generator.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;
using namespace fission::tests;

namespace {

// The steepest lean of a side, as a part of its triangles' normals that points up or down. The
// underside and the top are left out.
double flattest(const geo::TriangleMesh& mesh, double height) {
    double found = 0.0;
    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        const auto& a = mesh.positions[mesh.indices[3 * t]];
        const auto& b = mesh.positions[mesh.indices[3 * t + 1]];
        const auto& c = mesh.positions[mesh.indices[3 * t + 2]];
        const double middle = (a.z + b.z + c.z) / 3.0;
        const geo::Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
        const geo::Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
        const geo::Point3d n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const double size = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (size > 1e-6 && middle > 0.001 && middle < height - 0.001) {
            found = std::max(found, std::abs(n.z) / size);
        }
    }
    return found;
}

} // namespace

TEST_CASE("vase: a straight one is a tube with a floor", "[generator]") {
    const Generated made = generate("vase", {{"height", 100},
                                             {"footDiameter", 60},
                                             {"bellyDiameter", 60},
                                             {"neckDiameter", 60},
                                             {"rimDiameter", 60},
                                             {"wall", 2}});
    REQUIRE(made.bodies.size() == 1);
    const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
    constexpr double kPi = std::numbers::pi;
    CHECK(report.volume == Approx(kPi * (30.0 * 30.0 * 100.0 - 28.0 * 28.0 * 98.0)));
    CHECK(report.faces == 5); // underside, side, rim, inside, floor
}

TEST_CASE("vase: an angular one keeps its corners and its wall", "[generator]") {
    // Four corners, straight and turned: the area of the outline stays the same.
    for (const double twist : {0.0, 45.0}) {
        CAPTURE(twist);
        const Generated made = generate("vase", {{"height", 100},
                                                 {"footDiameter", 60},
                                                 {"bellyDiameter", 60},
                                                 {"neckDiameter", 60},
                                                 {"rimDiameter", 60},
                                                 {"corners", 4},
                                                 {"twist", twist},
                                                 {"hollow", 0}});
        REQUIRE(made.bodies.size() == 1);
        const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
        CHECK(report.volume == Approx(60.0 * 60.0 / 2.0 * 100.0).epsilon(1e-5));
        CHECK(report.faces == 6);
    }
}

TEST_CASE("vase: fit for the vase mode, one wall without roofs", "[generator]") {
    // Whole vases: at every height there is one outline (they are one piece with every point seen
    // from the middle), and nothing lies flat but the underside and the top.
    core::GeneratorValues values;
    for (int i = 0; i < 12; ++i) {
        values = randomValues("vase", kGeneratorSeed + static_cast<std::uint64_t>(i));
        values["hollow"] = 0;
        const Generated made = generate("vase", values);
        CAPTURE(i);
        REQUIRE(made.bodies.size() == 1);
        const geo::TriangleMesh mesh = made.kernel->tessellate(made.bodies[0].solid, {0.02, 0.1});
        // 0.85: 58 degrees from upright; a line of 0.4 mm still lies on the one below it.
        CHECK(flattest(mesh, values.at("height")) < 0.85);
    }
}

TEST_CASE("vase: every vase inside the limits can be printed (1 of 2)", "[generator]") {
    checkGenerator("vase", 0, 2);
}

TEST_CASE("vase: every vase inside the limits can be printed (2 of 2)", "[generator]") {
    checkGenerator("vase", 1, 2);
}
