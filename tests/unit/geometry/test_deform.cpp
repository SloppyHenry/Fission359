// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Deforming meshes (AP-4.3a): refinement, golden volumes, and finding a surface that cuts itself.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "fission/geo/deform.h"
#include "fission/geo/mesh/manifold_kernel.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

// A prism with `sides` corners at distance `radius` round the z axis, from 0 to `height`.
TriangleSoup prism(int sides, double radius, double height) {
    TriangleSoup soup;
    for (const double z : {0.0, height}) {
        for (int i = 0; i < sides; ++i) {
            const double angle = 2.0 * std::numbers::pi * i / sides;
            soup.positions.push_back({radius * std::cos(angle), radius * std::sin(angle), z});
        }
    }
    const auto at = [sides](int i, int top) {
        return static_cast<std::uint32_t>(i % sides + top * sides);
    };
    for (int i = 1; i + 1 < sides; ++i) {
        soup.indices.insert(soup.indices.end(), {at(0, 0), at(i + 1, 0), at(i, 0)});
        soup.indices.insert(soup.indices.end(), {at(0, 1), at(i, 1), at(i + 1, 1)});
    }
    for (int i = 0; i < sides; ++i) {
        soup.indices.insert(soup.indices.end(), {at(i, 0), at(i + 1, 0), at(i + 1, 1)});
        soup.indices.insert(soup.indices.end(), {at(i, 0), at(i + 1, 1), at(i, 1)});
    }
    return soup;
}

double prismVolume(int sides, double radius, double height) {
    return 0.5 * sides * radius * radius * std::sin(2.0 * std::numbers::pi / sides) * height;
}

DeformFrame upright(const TriangleSoup& soup) {
    return deformFrame(soup, {}, {0, 0, 1}, {1, 0, 0});
}

RefinedMesh deformed(const TriangleSoup& soup, const PointMap& map) {
    RefineSpec spec;
    spec.map = map;
    spec.length = std::max(0.2, largestWay(soup, map) / 200.0);
    spec.coarsest = 10.0;
    return deformMesh(soup, spec);
}

MeshReport reportOf(const TriangleSoup& soup) {
    const auto kernel = mesh::makeMeshKernel();
    return kernel->report(kernel->fromTriangles(soup)); // throws when it is not closed
}

} // namespace

TEST_CASE("Refining splits long edges and leaves the shape alone", "[geometry][deform]") {
    RefineSpec spec;
    spec.length = 3.0;
    const RefinedMesh fine = refineMesh(prism(4, 10, 20), spec);
    CHECK_FALSE(fine.coarser);
    const MeshReport report = reportOf(fine.soup);
    CHECK(report.manifold);
    CHECK(report.volume == Approx(prismVolume(4, 10, 20)).epsilon(1e-9));
    for (std::size_t i = 0; i < fine.soup.indices.size(); i += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            const Point3d& a = fine.soup.positions[fine.soup.indices[i + k]];
            const Point3d& b = fine.soup.positions[fine.soup.indices[i + (k + 1) % 3]];
            REQUIRE(std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) <= 3.0 + 1e-9);
        }
    }
}

TEST_CASE("Refining stops at the triangle limit and says so", "[geometry][deform]") {
    RefineSpec spec;
    spec.length = 0.1;
    spec.maxTriangles = 5000;
    const RefinedMesh fine = refineMesh(prism(6, 10, 60), spec);
    CHECK(fine.coarser);
    CHECK(fine.longest > 0.1);
    CHECK(fine.soup.indices.size() / 3 <= 5000);
    CHECK(fine.soup.indices.size() / 3 > 4000);
    CHECK(reportOf(fine.soup).volume == Approx(prismVolume(6, 10, 60)).epsilon(1e-9));
}

TEST_CASE("Refining and searching stop when asked to", "[geometry][deform]") {
    RefineSpec spec;
    spec.length = 0.1;
    CHECK(refineMesh(prism(6, 10, 60), spec, [] { return true; }).soup.indices.empty());
}

TEST_CASE("Golden: a twisted prism keeps its volume and stays closed", "[geometry][deform]") {
    const TriangleSoup soup = prism(6, 20, 60);
    for (const double degrees : {90.0, -90.0, 360.0}) {
        CAPTURE(degrees);
        const RefinedMesh made = deformed(soup, twistMap(upright(soup), degrees));
        const MeshReport report = reportOf(made.soup);
        CHECK_FALSE(made.coarser);
        CHECK(report.manifold);
        CHECK(report.volume == Approx(prismVolume(6, 20, 60)).epsilon(0.005));
        CHECK(report.boxMin.z == Approx(0.0).margin(1e-9));
        CHECK(report.boxMax.z == Approx(60.0));
        CHECK_FALSE(cutsItself(made.soup));
    }
}

TEST_CASE("Golden: tapering to half gives the volume of a frustum", "[geometry][deform]") {
    const TriangleSoup soup = prism(6, 20, 60);
    const RefinedMesh made = deformed(soup, taperMap(upright(soup), 0.5));
    CHECK(reportOf(made.soup).volume ==
          Approx(prismVolume(6, 20, 60) * (1.0 + 0.5 + 0.25) / 3.0).epsilon(0.001));
}

TEST_CASE("Golden: bending keeps volume and length of the middle line", "[geometry][deform]") {
    const TriangleSoup soup = prism(4, 5, 60);
    const DeformFrame frame = upright(soup);
    for (const double degrees : {90.0, -90.0, 180.0}) {
        CAPTURE(degrees);
        const RefinedMesh made = deformed(soup, bendMap(frame, degrees, 0.0, 1.0, 0.0));
        CHECK(reportOf(made.soup).volume == Approx(prismVolume(4, 5, 60)).epsilon(0.005));
        CHECK_FALSE(cutsItself(made.soup));
    }
    // The middle of the top after a quarter circle: one radius along and one aside.
    const double radius = 60.0 / (std::numbers::pi / 2.0);
    const Point3d top = bendMap(frame, 90.0, 0.0, 1.0, 0.0)({0, 0, 60});
    CHECK(top.x == Approx(radius));
    CHECK(top.z == Approx(radius));
    // Only a part of it: what lies below and at the fixed place stays.
    const PointMap part = bendMap(frame, 45.0, 0.5, 0.75, 0.0);
    CHECK(part({3, 1, 12}).x == Approx(3.0));
    CHECK(part({3, 1, 12}).z == Approx(12.0));
    const PointMap held = bendMap(frame, 90.0, 0.0, 1.0, 0.5);
    CHECK(held({0, 0, 30}).x == Approx(0.0).margin(1e-9));
    CHECK(held({4, 0, 30}).x == Approx(4.0));
    CHECK(largestBend(frame, 0.0, 1.0, true) == Approx(60.0 / 5.0 * 180.0 / std::numbers::pi));
}

TEST_CASE("Waves, bumps and roundness stay closed and in bounds", "[geometry][deform]") {
    const TriangleSoup soup = prism(6, 20, 60);
    const DeformFrame frame = upright(soup);
    const MeshReport waves = reportOf(deformed(soup, waveMap(frame, 2.0, 15.0)).soup);
    CHECK(waves.manifold);
    CHECK(waves.boxMax.x == Approx(22.0).margin(0.05));
    const PointMap bumps = noiseMap(frame, 1.0, 10.0, 1);
    const RefinedMesh rough = deformed(soup, bumps);
    CHECK(reportOf(rough.soup).volume == Approx(prismVolume(6, 20, 60)).epsilon(0.05));
    CHECK(largestWay(rough.soup, bumps) > 0.3);
    CHECK_FALSE(cutsItself(rough.soup));
    const Point3d once = bumps({1.0, 2.0, 3.0});
    const Point3d other = noiseMap(frame, 1.0, 10.0, 2)({1.0, 2.0, 3.0});
    CHECK(once.x != other.x);
    CHECK(once.x == noiseMap(frame, 1.0, 10.0, 1)({1.0, 2.0, 3.0}).x);

    const TriangleSoup cube = prism(4, 20, 28.284271247461902);
    const DeformFrame box = upright(cube);
    const MeshReport ball = reportOf(deformed(cube, spherizeMap(box, 1.0)).soup);
    const double radius = (40.0 + 40.0 + 28.284271247461902) / 6.0;
    CHECK(ball.volume ==
          Approx(4.0 / 3.0 * std::numbers::pi * radius * radius * radius).epsilon(0.01));
}

TEST_CASE("A surface that cuts itself is found", "[geometry][deform]") {
    const TriangleSoup soup = prism(4, 5, 60);
    const DeformFrame frame = upright(soup);
    CHECK_FALSE(cutsItself(soup));
    // More than once round: the end runs into the beginning.
    CHECK(cutsItself(deformed(soup, bendMap(frame, 400.0, 0.0, 1.0, 0.0)).soup));

    // Two bodies in one mesh that already overlap: that is not the doing of a deformation.
    TriangleSoup two = prism(4, 5, 20);
    const TriangleSoup more = prism(6, 4, 30);
    const auto offset = static_cast<std::uint32_t>(two.positions.size());
    for (const Point3d& p : more.positions) {
        two.positions.push_back({p.x + 3.0, p.y + 0.5, p.z + 1.0});
    }
    for (const std::uint32_t index : more.indices) {
        two.indices.push_back(index + offset);
    }
    CHECK(cutsItself(two));
    CHECK_FALSE(cutsItself(two, &two));
}

TEST_CASE("Distorting stretches each way on its own", "[geometry][deform]") {
    const TriangleSoup soup = prism(4, 10, 20);
    const RefinedMesh made = deformed(soup, distortMap({0, 0, 0}, {2.0, 1.0, 0.5}));
    CHECK(made.soup.indices.size() / 3 < 200); // straight stays straight: nothing much to refine
    const MeshReport report = reportOf(made.soup);
    CHECK(report.volume == Approx(prismVolume(4, 10, 20)));
    CHECK(report.boxMax.x == Approx(20.0));
    CHECK(report.boxMax.z == Approx(10.0));
}
