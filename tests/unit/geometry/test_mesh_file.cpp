// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The project's own mesh file in assets/ (AP-4.1b1): lossless round trip, same bytes for the same
// mesh, damaged files are refused with a code.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>

#include "fission/geo/error.h"
#include "fission/geo/mesh_file.h"

using namespace fission::geo;

namespace {

TriangleSoup tetrahedron() {
    TriangleSoup soup;
    soup.positions = {{0, 0, 0}, {10.123456789012345, 0, 0}, {0, 7.5, 0}, {0, 0, -3.25}};
    soup.indices = {0, 2, 1, 0, 1, 3, 1, 2, 3, 0, 3, 2};
    return soup;
}

bool refused(const std::vector<std::uint8_t>& bytes) {
    try {
        decodeMeshFile(bytes);
    } catch (const GeometryError& error) {
        return error.code() == GeometryErrorCode::importUnreadable;
    }
    return false;
}

} // namespace

TEST_CASE("mesh file: points and corners survive exactly", "[mesh][file]") {
    const TriangleSoup soup = tetrahedron();
    const TriangleSoup back = decodeMeshFile(encodeMeshFile(soup));
    REQUIRE(back.positions.size() == soup.positions.size());
    for (std::size_t i = 0; i < soup.positions.size(); ++i) {
        CHECK(back.positions[i] == soup.positions[i]); // bit for bit, not "about"
    }
    CHECK(back.indices == soup.indices);
}

TEST_CASE("mesh file: the same mesh gives the same bytes", "[mesh][file]") {
    CHECK(encodeMeshFile(tetrahedron()) == encodeMeshFile(tetrahedron()));
    CHECK(encodeMeshFile(tetrahedron()).size() == 16 + 4 * 24 + 12 * 4);
}

TEST_CASE("mesh file: damaged files are refused", "[mesh][file]") {
    const std::vector<std::uint8_t> good = encodeMeshFile(tetrahedron());
    CHECK(refused({}));
    CHECK(refused({'F', 'M', 'S'}));

    auto wrongMagic = good;
    wrongMagic[0] = 'X';
    CHECK(refused(wrongMagic));

    auto newer = good;
    newer[4] = 2; // a version this program does not know
    CHECK(refused(newer));

    auto cutOff = good;
    cutOff.pop_back();
    CHECK(refused(cutOff));

    auto extra = good;
    extra.push_back(0);
    CHECK(refused(extra));

    auto outside = good;
    outside[outside.size() - 4] = 99; // a corner that points to a missing point
    CHECK(refused(outside));

    TriangleSoup notANumber = tetrahedron();
    notANumber.positions[1].x = std::numeric_limits<double>::quiet_NaN();
    CHECK(refused(encodeMeshFile(notANumber)));

    TriangleSoup twoCorners = tetrahedron();
    twoCorners.indices.pop_back();
    CHECK(refused(encodeMeshFile(twoCorners)));
}
