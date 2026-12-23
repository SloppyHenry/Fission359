// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Low poly (AP-4.3b): few flat pieces, still closed, with the holes the body had.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "fission/geo/low_poly.h"
#include "fission/geo/mesh/manifold_kernel.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

// A ring round the z axis; with `tube` == 0 a ball of `radius` instead.
TriangleSoup ring(double radius, double tube, int around, int across) {
    TriangleSoup soup;
    for (int i = 0; i < around; ++i) {
        const double a = 2.0 * std::numbers::pi * i / around;
        for (int j = 0; j < across; ++j) {
            const double b = 2.0 * std::numbers::pi * j / across;
            const double r = radius + tube * std::cos(b);
            soup.positions.push_back({r * std::cos(a), r * std::sin(a), tube * std::sin(b)});
        }
    }
    const auto at = [&](int i, int j) {
        return static_cast<std::uint32_t>((i % around) * across + j % across);
    };
    for (int i = 0; i < around; ++i) {
        for (int j = 0; j < across; ++j) {
            soup.indices.insert(soup.indices.end(), {at(i, j), at(i + 1, j), at(i + 1, j + 1)});
            soup.indices.insert(soup.indices.end(), {at(i, j), at(i + 1, j + 1), at(i, j + 1)});
        }
    }
    return soup;
}

TriangleSoup ball(double radius, int rings, int segments) {
    TriangleSoup soup;
    soup.positions.push_back({0, 0, radius});
    for (int r = 1; r < rings; ++r) {
        const double phi = std::numbers::pi * r / rings;
        for (int s = 0; s < segments; ++s) {
            const double theta = 2.0 * std::numbers::pi * s / segments;
            soup.positions.push_back({radius * std::sin(phi) * std::cos(theta),
                                      radius * std::sin(phi) * std::sin(theta),
                                      radius * std::cos(phi)});
        }
    }
    soup.positions.push_back({0, 0, -radius});
    const auto south = static_cast<std::uint32_t>(soup.positions.size() - 1);
    const auto at = [segments](int r, int s) {
        return static_cast<std::uint32_t>(1 + (r - 1) * segments + s % segments);
    };
    for (int s = 0; s < segments; ++s) {
        soup.indices.insert(soup.indices.end(), {0U, at(1, s), at(1, s + 1)});
        soup.indices.insert(soup.indices.end(), {south, at(rings - 1, s + 1), at(rings - 1, s)});
        for (int r = 1; r + 1 < rings; ++r) {
            soup.indices.insert(soup.indices.end(), {at(r, s), at(r + 1, s), at(r + 1, s + 1)});
            soup.indices.insert(soup.indices.end(), {at(r, s), at(r + 1, s + 1), at(r, s + 1)});
        }
    }
    return soup;
}

MeshReport reportOf(const TriangleSoup& soup) {
    const auto kernel = mesh::makeMeshKernel();
    return kernel->report(kernel->fromTriangles(soup));
}

} // namespace

TEST_CASE("Golden: a low-poly ball has at most the wanted facets", "[geometry][lowpoly]") {
    const TriangleSoup soup = ball(20, 48, 96);
    const double whole = 4.0 / 3.0 * std::numbers::pi * 8000.0;
    for (const std::size_t facets : {4U, 20U, 30U, 100U, 500U}) {
        CAPTURE(facets);
        const LowPolyMesh made = lowPolyMesh(soup, facets);
        CHECK(made.pieces <= facets);
        CHECK(made.pieces == flatPieces(made.soup));
        CHECK(made.pieces * 2 >= facets);
        const MeshReport report = reportOf(made.soup);
        CHECK(report.manifold);
        if (facets >= 20) {
            CHECK(report.volume > 0.75 * whole);
            CHECK(report.volume < 1.1 * whole);
        }
    }
}

TEST_CASE("Low poly keeps the hole of a ring", "[geometry][lowpoly]") {
    const LowPolyMesh made = lowPolyMesh(ring(20, 6, 64, 32), 40);
    CHECK(made.pieces <= 40);
    const MeshReport report = reportOf(made.soup);
    CHECK(report.manifold);
    // Corners minus edges plus triangles: 0 for a ring, 2 without the hole.
    CHECK(static_cast<int>(made.soup.positions.size()) -
              static_cast<int>(made.soup.indices.size() / 6) ==
          0);
}

TEST_CASE("Low poly stops when asked to and is the same every time", "[geometry][lowpoly]") {
    const TriangleSoup soup = ball(20, 24, 48);
    CHECK(lowPolyMesh(soup, 20, [] { return true; }).soup.indices.empty());
    const LowPolyMesh one = lowPolyMesh(soup, 20);
    const LowPolyMesh two = lowPolyMesh(soup, 20);
    CHECK(one.soup.indices == two.soup.indices);
}
