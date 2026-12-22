// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Repairing meshes from files (AP-4.1c): what is put right, what is counted, and what is not
// touched or refused.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <utility>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_healing.h"
#include "fission/geo/mesh_repair.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

// A cube with corner (x, x, x); `inwards`: with inside and outside swapped.
TriangleSoup cube(double size, double x = 0.0, bool inwards = false) {
    TriangleSoup soup;
    for (int i = 0; i < 8; ++i) {
        soup.positions.push_back({x + ((i & 1) != 0 ? size : 0.0), x + ((i & 2) != 0 ? size : 0.0),
                                  x + ((i & 4) != 0 ? size : 0.0)});
    }
    soup.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                    2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    if (inwards) {
        for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
            std::swap(soup.indices[t + 1], soup.indices[t + 2]);
        }
    }
    return soup;
}

TriangleSoup both(TriangleSoup a, const TriangleSoup& b) {
    const auto first = static_cast<std::uint32_t>(a.positions.size());
    a.positions.insert(a.positions.end(), b.positions.begin(), b.positions.end());
    for (const std::uint32_t index : b.indices) {
        a.indices.push_back(first + index);
    }
    return a;
}

void dropTriangle(TriangleSoup& soup, std::size_t t) {
    const auto at = soup.indices.begin() + static_cast<std::ptrdiff_t>(t * 3);
    soup.indices.erase(at, at + 3);
}

double volume(const MeshHealing& healed) {
    const auto kernel = mesh::makeMeshKernel();
    return kernel->report(kernel->fromTriangles(healed.soup)).volume;
}

// A tube along z with `sides` sides, open at both ends.
TriangleSoup tube(int sides) {
    TriangleSoup soup;
    for (int i = 0; i < sides; ++i) {
        const double angle = 2.0 * 3.14159265358979323846 * i / sides;
        soup.positions.push_back({10 * std::cos(angle), 10 * std::sin(angle), 0});
        soup.positions.push_back({10 * std::cos(angle), 10 * std::sin(angle), 5});
    }
    for (int i = 0; i < sides; ++i) {
        const auto a = static_cast<std::uint32_t>(2 * i);
        const auto b = static_cast<std::uint32_t>(2 * ((i + 1) % sides));
        soup.indices.insert(soup.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
    }
    return soup;
}

} // namespace

TEST_CASE("mesh healing: a good mesh is not changed", "[mesh][healing]") {
    const TriangleSoup good = cube(10.0);
    const MeshHealing healed = healMesh(good);
    CHECK(healed.closed());
    CHECK_FALSE(healed.changed());
    CHECK(healed.pieces == 1);
    CHECK(healed.soup.indices.size() == good.indices.size());
    CHECK(volume(healed) == Approx(1000.0));
}

TEST_CASE("mesh healing: gaps are closed", "[mesh][healing]") {
    SECTION("one triangle") {
        TriangleSoup soup = cube(10.0);
        dropTriangle(soup, 5);
        const MeshHealing healed = healMesh(soup);
        CHECK(healed.closed());
        CHECK(healed.closedGaps == 1);
        CHECK(volume(healed) == Approx(1000.0));
    }
    SECTION("a whole side, and a triangle on the other") {
        TriangleSoup soup = cube(10.0);
        dropTriangle(soup, 2);
        dropTriangle(soup, 2);
        dropTriangle(soup, 0);
        const MeshHealing healed = healMesh(soup);
        CHECK(healed.closed());
        CHECK(healed.closedGaps == 2);
        CHECK(volume(healed) == Approx(1000.0));
    }
    SECTION("64 sides are closed, 65 are not") {
        const MeshHealing healed = healMesh(tube(64));
        CHECK(healed.closed());
        CHECK(healed.closedGaps == 2);
        CHECK(volume(healed) == Approx(5 * 0.5 * 64 * 100 * std::sin(2 * 3.14159265358979 / 64)));
        const MeshHealing open = healMesh(tube(65));
        CHECK_FALSE(open.closed());
        CHECK(open.openGaps == 2);
    }
}

TEST_CASE("mesh healing: a corner in the middle of a side leaves no gap", "[mesh][healing]") {
    // The edge 0-1 of the cube has an extra point on one side only.
    TriangleSoup soup = cube(10.0);
    soup.positions.push_back({5, 0, 0});
    dropTriangle(soup, 4); // 0 1 5
    soup.indices.insert(soup.indices.end(), {0, 8, 5, 8, 1, 5});
    const MeshHealing healed = healMesh(soup);
    CHECK(healed.closed());
    CHECK(volume(healed) == Approx(1000.0));
}

TEST_CASE("mesh healing: triangles are turned the right way", "[mesh][healing]") {
    SECTION("a few") {
        TriangleSoup soup = cube(10.0);
        std::swap(soup.indices[1], soup.indices[2]);
        std::swap(soup.indices[16], soup.indices[17]);
        const MeshHealing healed = healMesh(soup);
        CHECK(healed.closed());
        CHECK(healed.turned == 2);
        CHECK(volume(healed) == Approx(1000.0));
    }
    SECTION("all") {
        const MeshHealing healed = healMesh(cube(10.0, 0.0, true));
        CHECK(healed.turned == 12);
        CHECK(volume(healed) == Approx(1000.0));
    }
}

TEST_CASE("mesh healing: hollows stay hollows", "[mesh][healing]") {
    SECTION("right from the start") {
        const MeshHealing healed = healMesh(both(cube(10.0), cube(4.0, 3.0, true)));
        CHECK(healed.closed());
        CHECK_FALSE(healed.changed());
        CHECK(healed.pieces == 1);
        CHECK(volume(healed) == Approx(1000.0 - 64.0));
    }
    SECTION("the whole file is inside out") {
        const MeshHealing healed = healMesh(both(cube(10.0, 0.0, true), cube(4.0, 3.0)));
        CHECK(healed.turned == 24);
        CHECK(volume(healed) == Approx(1000.0 - 64.0));
    }
    SECTION("a ball in a hollow") {
        const MeshHealing healed =
            healMesh(both(both(cube(10.0), cube(6.0, 2.0, true)), cube(2.0, 4.0)));
        CHECK(healed.pieces == 2);
        CHECK_FALSE(healed.changed());
        CHECK(volume(healed) == Approx(1000.0 - 216.0 + 8.0));
    }
    SECTION("a separate one that faces inwards is a body") {
        const MeshHealing healed = healMesh(both(cube(10.0), cube(4.0, 30.0, true)));
        CHECK(healed.turned == 12);
        CHECK(healed.pieces == 2);
        CHECK_FALSE(healed.mayOverlap);
        CHECK(volume(healed) == Approx(1064.0));
    }
}

TEST_CASE("mesh healing: doubled triangles go away", "[mesh][healing]") {
    TriangleSoup soup = cube(10.0);
    soup.indices.insert(soup.indices.end(), {0, 2, 3, 3, 2, 0});
    const MeshHealing healed = healMesh(soup);
    CHECK(healed.closed());
    CHECK(healed.removed == 2);
    CHECK(volume(healed) == Approx(1000.0));
}

TEST_CASE("mesh healing: points that nearly meet are joined", "[mesh][healing]") {
    TriangleSoup soup = cube(10.0);
    soup.positions.push_back({10.00001, 10, 10});
    soup.indices[8] = 8; // one triangle uses its own copy of the corner
    const MeshHealing healed = healMesh(soup);
    CHECK(healed.closed());
    CHECK(healed.joinedPoints == 1);
    CHECK(healed.closedGaps == 0);
    CHECK(volume(healed) == Approx(1000.0));
}

TEST_CASE("mesh healing: what has no clear inside is refused", "[mesh][healing]") {
    SECTION("a wing that stands on an edge") {
        TriangleSoup soup = cube(10.0);
        soup.positions.push_back({0, -5, -5});
        soup.indices.insert(soup.indices.end(), {0, 1, 8});
        CHECK_FALSE(healMesh(soup).closed());
    }
    SECTION("faces that do not touch each other") {
        TriangleSoup loose;
        const TriangleSoup whole = cube(10.0);
        for (std::size_t i = 0; i < whole.indices.size(); ++i) {
            Point3d p = whole.positions[whole.indices[i]];
            p.x += static_cast<double>(i / 3); // each triangle a millimetre further
            loose.positions.push_back(p);
            loose.indices.push_back(static_cast<std::uint32_t>(i));
        }
        const MeshHealing healed = healMesh(loose);
        CHECK_FALSE(healed.closed());
        CHECK(healed.openGaps > 0);
    }
    SECTION("nothing") {
        CHECK_FALSE(healMesh({}).closed());
    }
}

TEST_CASE("mesh healing: pieces that run through each other are told", "[mesh][healing]") {
    const MeshHealing healed = healMesh(both(cube(10.0), cube(10.0, 5.0)));
    CHECK(healed.pieces == 2);
    CHECK(healed.mayOverlap);
    CHECK_FALSE(healed.changed());
}

TEST_CASE("mesh healing: the same mesh gives the same result", "[mesh][healing]") {
    TriangleSoup soup = both(tube(40), cube(3.0, 20.0, true));
    dropTriangle(soup, 7);
    CHECK(healMesh(soup).soup.indices == healMesh(soup).soup.indices);
}
