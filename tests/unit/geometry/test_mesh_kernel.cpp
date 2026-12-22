// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Mesh bodies (AP-4.1a): building from triangles, moving, combining, golden "cube minus sphere".

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "fission/geo/mesh/manifold_kernel.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

TriangleSoup cube(double size, Point3d corner = {}) {
    TriangleSoup soup;
    for (int i = 0; i < 8; ++i) {
        soup.positions.push_back({corner.x + ((i & 1) != 0 ? size : 0.0),
                                  corner.y + ((i & 2) != 0 ? size : 0.0),
                                  corner.z + ((i & 4) != 0 ? size : 0.0)});
    }
    soup.indices = {0, 2, 3, 0, 3, 1,  // bottom (-z)
                    4, 5, 7, 4, 7, 6,  // top (+z)
                    0, 1, 5, 0, 5, 4,  // front (-y)
                    2, 6, 7, 2, 7, 3,  // back (+y)
                    0, 4, 6, 0, 6, 2,  // left (-x)
                    1, 3, 7, 1, 7, 5}; // right (+x)
    return soup;
}

// A UV sphere with `rings` and `segments`; poles are single points.
TriangleSoup sphere(double radius, Point3d centre, int rings, int segments) {
    TriangleSoup soup;
    soup.positions.push_back({centre.x, centre.y, centre.z + radius}); // north pole: 0
    for (int r = 1; r < rings; ++r) {
        const double phi = std::numbers::pi * r / rings;
        for (int s = 0; s < segments; ++s) {
            const double theta = 2.0 * std::numbers::pi * s / segments;
            soup.positions.push_back({centre.x + radius * std::sin(phi) * std::cos(theta),
                                      centre.y + radius * std::sin(phi) * std::sin(theta),
                                      centre.z + radius * std::cos(phi)});
        }
    }
    soup.positions.push_back({centre.x, centre.y, centre.z - radius}); // south pole
    const auto south = static_cast<std::uint32_t>(soup.positions.size() - 1);
    const auto ring = [&](int r, int s) {
        return static_cast<std::uint32_t>(1 + (r - 1) * segments + (s % segments));
    };
    for (int s = 0; s < segments; ++s) {
        soup.indices.insert(soup.indices.end(), {0, ring(1, s), ring(1, s + 1)});
    }
    for (int r = 1; r < rings - 1; ++r) {
        for (int s = 0; s < segments; ++s) {
            soup.indices.insert(soup.indices.end(),
                                {ring(r, s), ring(r + 1, s), ring(r + 1, s + 1)});
            soup.indices.insert(soup.indices.end(),
                                {ring(r, s), ring(r + 1, s + 1), ring(r, s + 1)});
        }
    }
    for (int s = 0; s < segments; ++s) {
        soup.indices.insert(soup.indices.end(),
                            {ring(rings - 1, s), south, ring(rings - 1, s + 1)});
    }
    return soup;
}

} // namespace

TEST_CASE("a cube mesh has the right volume, area and box", "[mesh]") {
    const auto kernel = mesh::makeMeshKernel();
    const MeshBody body = kernel->fromTriangles(cube(10.0, {1, 2, 3}));
    const MeshReport report = kernel->report(body);
    CHECK(report.manifold);
    CHECK(report.volume == Approx(1000.0));
    CHECK(report.area == Approx(600.0));
    CHECK(report.boxMin.x == Approx(1.0));
    CHECK(report.boxMax.z == Approx(13.0));
    CHECK(report.triangles == 12);
    CHECK(report.vertices == 8);
}

TEST_CASE("unusable triangles are refused", "[mesh]") {
    const auto kernel = mesh::makeMeshKernel();
    const auto refusedWith = [&](const TriangleSoup& soup) {
        try {
            kernel->fromTriangles(soup);
        } catch (const GeometryError& error) {
            return error.code();
        }
        return GeometryErrorCode::kernelFailure; // "not refused"
    };
    CHECK(refusedWith({}) == GeometryErrorCode::invalidInput);

    TriangleSoup open = cube(10.0); // one face missing: not closed
    open.indices.resize(open.indices.size() - 6);
    try {
        kernel->fromTriangles(open);
        FAIL("an open surface was accepted");
    } catch (const GeometryError& error) {
        CHECK(error.code() == GeometryErrorCode::invalidInput);
        CHECK(error.subject() == "notManifold");
    }

    TriangleSoup outside = cube(10.0);
    outside.indices.back() = 99;
    CHECK(refusedWith(outside) == GeometryErrorCode::invalidInput);
    TriangleSoup notNumber = cube(10.0);
    notNumber.positions[0].x = std::nan("");
    CHECK(refusedWith(notNumber) == GeometryErrorCode::invalidInput);
}

TEST_CASE("points that coincide are merged", "[mesh]") {
    // Twelve triangles with 36 own points each: the usual STL layout.
    const auto kernel = mesh::makeMeshKernel();
    const TriangleSoup shared = cube(10.0);
    TriangleSoup loose;
    for (const std::uint32_t index : shared.indices) {
        loose.indices.push_back(static_cast<std::uint32_t>(loose.positions.size()));
        loose.positions.push_back(shared.positions[index]);
    }
    const MeshReport report = kernel->report(kernel->fromTriangles(loose));
    CHECK(report.vertices == 8);
    CHECK(report.volume == Approx(1000.0));
}

TEST_CASE("moving and mirroring keep volume and outward direction", "[mesh]") {
    const auto kernel = mesh::makeMeshKernel();
    const MeshBody body = kernel->fromTriangles(cube(10.0));
    Transform3 move;
    move.t = {5, 0, -2};
    const MeshReport moved = kernel->report(kernel->transformed(body, move));
    CHECK(moved.volume == Approx(1000.0));
    CHECK(moved.boxMin.x == Approx(5.0));
    CHECK(moved.boxMin.z == Approx(-2.0));

    Transform3 turn; // 90 degrees about z
    turn.r[0][0] = 0;
    turn.r[0][1] = -1;
    turn.r[1][0] = 1;
    turn.r[1][1] = 0;
    const MeshReport turned = kernel->report(kernel->transformed(body, turn));
    CHECK(turned.boxMin.x == Approx(-10.0));
    CHECK(turned.boxMax.y == Approx(10.0));

    Transform3 mirror; // x -> -x: the winding flips, the volume must stay positive
    mirror.r[0][0] = -1;
    const MeshReport mirrored = kernel->report(kernel->transformed(body, mirror));
    CHECK(mirrored.volume == Approx(1000.0));
    CHECK(mirrored.manifold);
}

TEST_CASE("golden: cube minus sphere", "[mesh][golden]") {
    const auto kernel = mesh::makeMeshKernel();
    constexpr double edge = 20.0;
    constexpr double radius = 6.0; // fully inside the cube: a cavity
    const MeshBody cubeBody = kernel->fromTriangles(cube(edge));
    const MeshBody ball = kernel->fromTriangles(sphere(radius, {10, 10, 10}, 48, 96));

    const double ballVolume = kernel->report(ball).volume;
    const double exactBall = 4.0 / 3.0 * std::numbers::pi * radius * radius * radius;
    CHECK(ballVolume == Approx(exactBall).epsilon(0.01)); // a mesh sphere is slightly smaller
    CHECK(ballVolume < exactBall);

    const MeshBody cut = kernel->boolean(BooleanOp::subtract, cubeBody, ball);
    const MeshReport report = kernel->report(cut);
    CHECK(report.manifold);
    CHECK(report.volume == Approx(edge * edge * edge - ballVolume).epsilon(1e-9));
    CHECK(report.volume == Approx(edge * edge * edge - exactBall).epsilon(0.01));
    CHECK(report.area > 6.0 * edge * edge); // the cavity adds surface
    CHECK(report.boxMax.x == Approx(edge));

    // A sphere that sticks out of the cube: a dent from outside.
    const MeshBody dent = kernel->boolean(
        BooleanOp::subtract, cubeBody, kernel->fromTriangles(sphere(radius, {10, 10, 20}, 48, 96)));
    CHECK(kernel->report(dent).volume < kernel->report(cubeBody).volume);
    CHECK(kernel->report(dent).volume > kernel->report(cut).volume);
}

TEST_CASE("merge and intersect of cubes", "[mesh]") {
    const auto kernel = mesh::makeMeshKernel();
    const MeshBody a = kernel->fromTriangles(cube(10.0));
    const MeshBody b = kernel->fromTriangles(cube(10.0, {5, 0, 0}));
    CHECK(kernel->report(kernel->boolean(BooleanOp::merge, a, b)).volume == Approx(1500.0));
    CHECK(kernel->report(kernel->boolean(BooleanOp::intersect, a, b)).volume == Approx(500.0));

    const MeshBody far = kernel->fromTriangles(cube(10.0, {50, 0, 0}));
    try {
        kernel->boolean(BooleanOp::intersect, a, far);
        FAIL("an empty result was accepted");
    } catch (const GeometryError& error) {
        CHECK(error.code() == GeometryErrorCode::emptyResult);
    }
}

TEST_CASE("the display mesh has flat normals pointing outwards", "[mesh]") {
    const auto kernel = mesh::makeMeshKernel();
    const MeshBody body = kernel->fromTriangles(cube(10.0, {-5, -5, -5})); // centred on the origin
    const TriangleMesh display = kernel->tessellate(body);
    REQUIRE(display.triangleCount() == 12);
    CHECK(display.positions.size() == 36);
    CHECK(display.faceIds.size() == 12);
    for (std::size_t i = 0; i < display.indices.size(); ++i) {
        const Point3f& p = display.positions[display.indices[i]];
        const Point3f& n = display.normals[display.indices[i]];
        CHECK(std::hypot(n.x, n.y, n.z) == Approx(1.0F));
        CHECK(p.x * n.x + p.y * n.y + p.z * n.z > 0.0F); // away from the centre
    }
}

TEST_CASE("the cut face of a mesh: exact area, holes stay holes", "[mesh][section]") {
    const auto kernel = mesh::makeMeshKernel();
    const MeshBody outer = kernel->fromTriangles(cube(20.0, {0, 0, 0}));
    const MeshBody body =
        kernel->boolean(BooleanOp::subtract, outer, kernel->fromTriangles(cube(6.0, {7, 7, 7})));
    const auto areaOf = [](const SectionMesh& cut, const Point3d& n) { // seen against the normal
        double area = 0.0;
        for (std::size_t i = 0; i + 2 < cut.indices.size(); i += 3) {
            const Point3d& a = cut.positions[cut.indices[i]];
            const Point3d& b = cut.positions[cut.indices[i + 1]];
            const Point3d& c = cut.positions[cut.indices[i + 2]];
            const Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
            const Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
            area += 0.5 * ((u.y * v.z - u.z * v.y) * n.x + (u.z * v.x - u.x * v.z) * n.y +
                           (u.x * v.y - u.y * v.x) * n.z);
        }
        return area;
    };
    for (const Point3d& n : {Point3d{1, 0, 0}, Point3d{0, 1, 0}, Point3d{0, 0, 1},
                             Point3d{-1, 0, 0}, Point3d{0, -1, 0}, Point3d{0, 0, -1}}) {
        const SectionMesh cut = kernel->section(body, {10, 10, 10}, n);
        CHECK(cut.area == Approx(400.0 - 36.0));
        CHECK(areaOf(cut, n) == Approx(400.0 - 36.0));
        for (const Point3d& p : cut.positions) {
            CHECK((p.x - 10) * n.x + (p.y - 10) * n.y + (p.z - 10) * n.z ==
                  Approx(0.0).margin(1e-9));
        }
    }
    // Slanted: the diagonal plane through the solid cube, 20 x 20 * sqrt(2); any length of normal.
    const SectionMesh slanted = kernel->section(outer, {10, 10, 10}, {3, 3, 0});
    CHECK(slanted.area == Approx(400.0 * std::sqrt(2.0)));
    // Beside the body, and on its outer faces: no cut face.
    CHECK(kernel->section(outer, {30, 0, 0}, {1, 0, 0}).empty());
    CHECK(kernel->section(outer, {20, 0, 0}, {1, 0, 0}).empty());
    CHECK(kernel->section(outer, {0, 0, 0}, {1, 0, 0}).empty());
    CHECK_THROWS_AS(kernel->section(outer, {0, 0, 0}, {0, 0, 0}), GeometryError);
    CHECK_THROWS_AS(kernel->section(outer, {std::nan(""), 0, 0}, {0, 0, 1}), GeometryError);
    CHECK_THROWS_AS(kernel->section(MeshBody{}, {0, 0, 0}, {0, 0, 1}), GeometryError);
}
