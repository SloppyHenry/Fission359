// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Rounding and bevelling edges through the kernel interface (AP-2.5): volumes from the formula,
// the faces keep their names, the new ones are named after the edge, a size that is too large is
// an error that says so, and tangential edges are taken along.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <set>

#include "fission/geo/occt/kernel.h"

using Catch::Approx;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

// The edge along z at the corner (0, 0) of a box that has its corner there.
geo::BlendEdge verticalEdgeAtOrigin(const geo::GeometryKernel& kernel, const geo::NamedSolid& box) {
    const geo::BodySignatures looks = kernel.signatures(box.solid);
    for (const geo::ElementSignature& edge : looks.edges) {
        if (edge.id != 0 && std::abs(edge.centroid.x) < 1e-6 && std::abs(edge.centroid.y) < 1e-6 &&
            std::abs(edge.direction.z) > 0.9) {
            return {edge.id, "origin"};
        }
    }
    FAIL("no vertical edge at the origin");
    return {};
}

} // namespace

TEST_CASE("blend: rounding one edge of a cube takes the formula's volume", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);

    const geo::NamedSolid made =
        kernel->blendEdges(cube, {edge}, {geo::BlendKind::round, 3.0, 0.0}, "F2/fillet/round");
    const geo::SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(8000.0 - 9.0 * (1.0 - kPi / 4.0) * 20.0).epsilon(1e-6));
    CHECK(report.faces == 7);

    // Every face has a name once; the six old ones keep theirs, the new one belongs to the edge.
    REQUIRE(made.faces.size() == 7);
    std::set<std::string> roles;
    for (const geo::NamedFace& face : made.faces) {
        roles.insert(face.role);
    }
    CHECK(roles.size() == 7);
    CHECK(roles.count("top") == 1);
    CHECK(roles.count("F2/fillet/round[origin]") == 1);
}

TEST_CASE("blend: a bevel takes half the square of its distance", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);

    const geo::NamedSolid even =
        kernel->blendEdges(cube, {edge}, {geo::BlendKind::chamfer, 2.0, 0.0}, "F2/chamfer/bevel");
    CHECK(kernel->measure(even.solid).volume == Approx(8000.0 - 0.5 * 2.0 * 2.0 * 20.0));
    CHECK(kernel->measure(even.solid).faces == 7);

    const geo::NamedSolid uneven =
        kernel->blendEdges(cube, {edge}, {geo::BlendKind::chamfer, 2.0, 3.0}, "F2/chamfer/bevel");
    CHECK(kernel->measure(uneven.solid).volume == Approx(8000.0 - 0.5 * 2.0 * 3.0 * 20.0));
    CHECK(kernel->measure(uneven.solid).valid);
}

TEST_CASE("blend: a bevel with an angle takes the triangle of distance and angle",
          "[geometry][blend][golden]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);

    // 2 mm along one face, 30 degrees against it: the other leg is 2 tan 30 mm.
    const double other = 2.0 * std::tan(kPi / 6.0);
    const geo::NamedSolid made = kernel->blendEdges(
        cube, {edge}, {geo::BlendKind::chamfer, 2.0, 0.0, 30.0}, "F2/chamfer/bevel");
    const geo::SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(8000.0 - 0.5 * 2.0 * other * 20.0).epsilon(1e-6));
    CHECK(report.area ==
          Approx(2400.0 - (2.0 + other) * 20.0 + std::hypot(2.0, other) * 20.0 - 2.0 * other)
              .epsilon(1e-6));
    CHECK(report.faces == 7);
    CHECK(report.edges == 15);
    CHECK(report.vertices == 10);
    CHECK(report.boxMin.x == Approx(0.0).margin(1e-6));
    CHECK(report.boxMax.x == Approx(20.0));
    CHECK(made.faces.size() == 7);

    // 45 degrees is the even bevel.
    const geo::NamedSolid even = kernel->blendEdges(
        cube, {edge}, {geo::BlendKind::chamfer, 2.0, 0.0, 45.0}, "F2/chamfer/bevel");
    CHECK(kernel->measure(even.solid).volume == Approx(8000.0 - 0.5 * 4.0 * 20.0).epsilon(1e-6));

    // An angle of 90 degrees and more, below zero, or next to a second distance is refused.
    for (const geo::BlendSpec bad : {geo::BlendSpec{geo::BlendKind::chamfer, 2.0, 0.0, 90.0},
                                     geo::BlendSpec{geo::BlendKind::chamfer, 2.0, 0.0, -1.0},
                                     geo::BlendSpec{geo::BlendKind::chamfer, 2.0, 3.0, 30.0}}) {
        CHECK_THROWS_AS(kernel->blendEdges(cube, {edge}, bad, "x"), geo::GeometryError);
    }
}

TEST_CASE("blend: four vertical edges at once, corner patches stay named", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    std::vector<geo::BlendEdge> edges;
    const geo::BodySignatures looks = kernel->signatures(cube.solid);
    for (const geo::ElementSignature& edge : looks.edges) {
        if (edge.id != 0 && std::abs(edge.direction.z) > 0.9) {
            edges.push_back({edge.id, "v" + std::to_string(edge.id)});
        }
    }
    REQUIRE(edges.size() == 4);
    const geo::NamedSolid made =
        kernel->blendEdges(cube, edges, {geo::BlendKind::round, 2.0, 0.0}, "F2/fillet/round");
    const geo::SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(8000.0 - 4.0 * 4.0 * (1.0 - kPi / 4.0) * 20.0).epsilon(1e-6));
    CHECK(report.faces == 10);
    CHECK(made.faces.size() == 10);
}

TEST_CASE("blend: a size that is too large is an error that says so", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);
    try {
        (void)kernel->blendEdges(cube, {edge}, {geo::BlendKind::round, 60.0, 0.0},
                                 "F2/fillet/round");
        FAIL("a rounding of 60 mm on a 20 mm cube cannot work");
    } catch (const geo::GeometryError& error) {
        CHECK(error.code() == geo::GeometryErrorCode::blendTooLarge);
    }
    CHECK_THROWS_AS(kernel->blendEdges(cube, {edge}, {geo::BlendKind::round, 0.0, 0.0}, "x"),
                    geo::GeometryError);
    CHECK_THROWS_AS(
        kernel->blendEdges(cube, {{999, "none"}}, {geo::BlendKind::round, 1.0, 0.0}, "x"),
        geo::GeometryError);
    CHECK_THROWS_AS(kernel->blendEdges(cube, {}, {geo::BlendKind::round, 1.0, 0.0}, "x"),
                    geo::GeometryError);
}

TEST_CASE("blend: edges that run on tangentially are taken along", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    // Rounded corners: the outline of the top face is straight pieces and quarter circles that
    // run into each other without a corner: eight edges in one chain.
    const geo::NamedSolid soft = kernel->makeBox(40, 40, 10, {0, 0, 0}, 5.0);
    const geo::BodySignatures looks = kernel->signatures(soft.solid);
    std::uint32_t onTop = 0;
    for (const geo::ElementSignature& edge : looks.edges) {
        if (edge.id != 0 && std::abs(edge.centroid.z - 10.0) < 1e-6 &&
            edge.shape == geo::SignatureShape::line) {
            onTop = edge.id;
            break;
        }
    }
    REQUIRE(onTop != 0);
    const std::vector<std::uint32_t> chain = kernel->tangentChain(soft.solid, onTop);
    CHECK(chain.size() == 8);
    CHECK(std::count(chain.begin(), chain.end(), onTop) == 1);

    // A box edge has no tangent neighbours.
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);
    CHECK(kernel->tangentChain(cube.solid, edge.id) == std::vector<std::uint32_t>{edge.id});
}

TEST_CASE("blend: the top circle of a cylinder takes the volume of a rounded rim",
          "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid can = kernel->makeCylinder(10.0, 20.0, {0, 0, 0});
    const geo::BodySignatures looks = kernel->signatures(can.solid);
    geo::BlendEdge rim;
    for (const geo::ElementSignature& edge : looks.edges) {
        if (edge.id != 0 && edge.shape == geo::SignatureShape::circle &&
            std::abs(edge.centroid.z - 20.0) < 1e-6) {
            rim = {edge.id, "rim"};
        }
    }
    REQUIRE(rim.id != 0);
    const double r = 2.0;
    const double outer = 10.0;
    // The ring that is cut away: the corner profile r²(1 - π/4) turned about the axis.
    const double moment =
        r * r * (outer - r / 2.0) - (kPi * r * r / 4.0) * ((outer - r) + 4.0 * r / (3.0 * kPi));
    const geo::NamedSolid made =
        kernel->blendEdges(can, {rim}, {geo::BlendKind::round, r, 0.0}, "F2/fillet/round");
    const geo::SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * 100.0 * 20.0 - 2.0 * kPi * moment).epsilon(1e-6));
    CHECK(made.faces.size() == static_cast<std::size_t>(report.faces));
}

TEST_CASE("blend: all twelve edges of a cube, rounded or bevelled, stay valid and named",
          "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    std::vector<geo::BlendEdge> all;
    for (const geo::ElementSignature& edge : kernel->signatures(cube.solid).edges) {
        if (edge.id != 0) {
            all.push_back({edge.id, "e" + std::to_string(edge.id)});
        }
    }
    REQUIRE(all.size() == 12);
    for (const geo::BlendKind kind : {geo::BlendKind::round, geo::BlendKind::chamfer}) {
        const geo::NamedSolid made = kernel->blendEdges(cube, all, {kind, 2.0, 0.0}, "F2/blend");
        const geo::SolidReport report = kernel->measure(made.solid);
        CHECK(report.valid);
        CHECK(report.faces == 26); // 6 sides, 12 strips, 8 corner patches
        CHECK(made.faces.size() == 26);
        std::set<std::string> roles;
        for (const geo::NamedFace& face : made.faces) {
            roles.insert(face.role);
        }
        CHECK(roles.size() == 26);
    }
}

TEST_CASE("blend: a variable radius takes the volume of its linear change",
          "[geometry][blend][golden]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);

    geo::BlendSpec spec{geo::BlendKind::round, 1.0, 0.0};
    spec.endSize = 4.0;
    const geo::NamedSolid made = kernel->blendEdges(cube, {edge}, spec, "F2/fillet/round");
    const geo::SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.faces == 7);
    // The removed strip has the area (1 - pi/4) r(z)^2 at every height; r goes from 1 to 4 (or
    // from 4 to 1, the sum is the same) along 20 mm: the integral of r^2 is L (a^2 + ab + b^2) / 3.
    const double removed = (1.0 - kPi / 4.0) * 20.0 * (1.0 + 4.0 + 16.0) / 3.0;
    CHECK(report.volume == Approx(8000.0 - removed).epsilon(5e-3));
    // The faces keep their names, the new one belongs to the edge.
    std::set<std::string> roles;
    for (const geo::NamedFace& face : made.faces) {
        roles.insert(face.role);
    }
    CHECK(roles.size() == 7);
    CHECK(roles.count("F2/fillet/round[origin]") == 1);
}

TEST_CASE("blend: a variable radius with the same ends is the constant radius",
          "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);
    geo::BlendSpec spec{geo::BlendKind::round, 3.0, 0.0};
    spec.endSize = 3.0;
    const geo::NamedSolid made = kernel->blendEdges(cube, {edge}, spec, "F2/fillet/round");
    CHECK(kernel->measure(made.solid).volume ==
          Approx(8000.0 - 9.0 * (1.0 - kPi / 4.0) * 20.0).epsilon(1e-6));
}

TEST_CASE("blend: only a rounding can have an end radius", "[geometry][blend]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid cube = kernel->makeBox(20, 20, 20, {0, 0, 0}, 0.0);
    const geo::BlendEdge edge = verticalEdgeAtOrigin(*kernel, cube);
    geo::BlendSpec bevel{geo::BlendKind::chamfer, 2.0, 0.0};
    bevel.endSize = 3.0;
    CHECK_THROWS_AS(kernel->blendEdges(cube, {edge}, bevel, "F2/chamfer/bevel"),
                    geo::GeometryError);
}
