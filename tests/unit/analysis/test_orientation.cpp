// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Print orientation suggestions (AP-3.6): golden tests on small test bodies.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "fission/analysis/orientation.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/primitives.h"
#include "fission/io/export.h"

using namespace fission::analysis;
using Catch::Approx;
using fission::geo::Point3f;
using fission::geo::TriangleMesh;

namespace {

void tri(TriangleMesh& m, Point3f a, Point3f b, Point3f c) {
    const auto base = static_cast<std::uint32_t>(m.positions.size());
    m.positions.insert(m.positions.end(), {a, b, c});
    for (std::uint32_t k = 0; k < 3; ++k)
        m.indices.push_back(base + k);
}
void quad(TriangleMesh& m, Point3f a, Point3f b, Point3f c, Point3f d) {
    tri(m, a, b, c);
    tri(m, a, c, d);
}

// A polygon in the XZ plane (counter-clockwise seen from -Y) pulled along +Y by `depth`. It is
// given as convex pieces (for the caps); the side walls follow the outline.
TriangleMesh prism(const std::vector<std::vector<std::pair<float, float>>>& pieces,
                   const std::vector<std::pair<float, float>>& outline, float depth) {
    TriangleMesh m;
    auto P = [](std::pair<float, float> xz, float y) { return Point3f{xz.first, y, xz.second}; };
    for (const auto& piece : pieces) {
        for (std::size_t i = 1; i + 1 < piece.size(); ++i) {
            tri(m, P(piece[0], 0), P(piece[i], 0), P(piece[i + 1], 0)); // front, faces -Y
            tri(m, P(piece[0], depth), P(piece[i + 1], depth), P(piece[i], depth)); // back
        }
    }
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const auto a = outline[i], b = outline[(i + 1) % outline.size()];
        quad(m, P(a, 0), P(a, depth), P(b, depth), P(b, 0));
    }
    return m;
}

// An L: foot 60 along X, upright 60 along Z, 10 thick, 20 deep, standing as it is built.
TriangleMesh lBracket() {
    return prism({{{0, 0}, {60, 0}, {60, 10}, {0, 10}}, {{0, 10}, {10, 10}, {10, 60}, {0, 60}}},
                 {{0, 0}, {60, 0}, {60, 10}, {10, 10}, {10, 60}, {0, 60}}, 20);
}

const OrientationCandidate& best(const std::vector<OrientationCandidate>& c) {
    return c.front();
}

std::array<double, 3> apply(const std::array<double, 9>& r, const std::array<double, 3>& v) {
    return {r[0] * v[0] + r[1] * v[1] + r[2] * v[2], r[3] * v[0] + r[4] * v[1] + r[5] * v[2],
            r[6] * v[0] + r[7] * v[1] + r[8] * v[2]};
}

} // namespace

TEST_CASE("orientation: every turn brings the base face down", "[analysis][orientation]") {
    const auto result = suggestOrientations(lBracket());
    REQUIRE(result);
    REQUIRE(result->size() >= 6);
    for (const auto& c : *result) {
        const auto d = apply(c.rotation, c.down);
        CHECK(d[0] == Approx(0.0).margin(1e-9));
        CHECK(d[1] == Approx(0.0).margin(1e-9));
        CHECK(d[2] == Approx(-1.0));
    }
}

TEST_CASE("orientation: an L standing on its long leg is laid down", "[analysis][orientation]") {
    // Built with the long upright standing (height 60): it should lie on its side (height 20).
    const auto result = suggestOrientations(lBracket());
    REQUIRE(result);
    const auto& top = best(*result);
    CHECK_FALSE(top.isCurrent);
    CHECK(std::abs(top.down[1]) > 0.99); // a flat side (+-Y) goes down
    CHECK(top.height == Approx(20.0));
    CHECK(top.baseArea == Approx(1100.0)); // the L: 60*10 + 10*50
    CHECK(top.overhangArea == Approx(0.0).margin(1e-6));
    const auto has = [&](OrientationReason r) {
        return std::find(top.reasons.begin(), top.reasons.end(), r) != top.reasons.end();
    };
    CHECK(has(OrientationReason::lower));
    CHECK_FALSE(has(OrientationReason::bigBase)); // standing on the foot: 60 x 20 = 1200 mm2
}

TEST_CASE("orientation: the load decides, the layers must lie along it",
          "[analysis][orientation]") {
    // The bracket hangs on a wall: the weight pulls along Z (down the upright). Printed standing
    // the layers cut across that pull, so the suggestion must lie it on its side, with the reason
    // "stronger".
    OrientationOptions options;
    options.load = std::array<double, 3>{0.0, 0.0, -1.0};
    const auto result = suggestOrientations(lBracket(), options);
    REQUIRE(result);
    const auto& top = best(*result);
    CHECK(std::abs(top.down[1]) > 0.99);
    CHECK(top.loadAcross == Approx(0.0).margin(1e-9));
    CHECK(std::find(top.reasons.begin(), top.reasons.end(), OrientationReason::stronger) !=
          top.reasons.end());
    // The present position has the load straight across the layers.
    const auto current =
        std::find_if(result->begin(), result->end(), [](const auto& c) { return c.isCurrent; });
    REQUIRE(current != result->end());
    CHECK(current->loadAcross == Approx(1.0));
    CHECK(current->reasons.empty());
}

TEST_CASE("orientation: the wall bracket is laid on its side, for its strength",
          "[analysis][orientation][bracket]") {
    // The bracket of the UX concept (section 15 B): an L of 60 x 40 mm, 5 mm thick and 30 mm wide,
    // with two countersunk holes of 4 mm in its back. It hangs as it is built: the back against the
    // wall, the load on the arm.
    const auto kernel = fission::geo::occt::makeKernel();
    using fission::geo::BooleanOp;
    const auto lying = [&](const fission::geo::NamedSolid& solid) { // from +z to +x
        return kernel->rotate(solid, {0, 0, 0}, fission::geo::Angles{0, 90, 0});
    };
    std::vector<fission::geo::NamedSolid> holes;
    for (const double z : {15.0, 45.0}) {
        holes.push_back(
            kernel->translate(lying(kernel->makeCylinder(2.0, 7.0, {0, 0, -1})), {0, 15, z}));
        holes.push_back(kernel->translate(
            lying(kernel->makePrimitive(fission::geo::ConeSpec{2.0, 4.5, 2.5}, {0, 0, 2.5})),
            {0, 15, z}));
    }
    const auto angle = kernel->boolean(BooleanOp::merge, kernel->makeBox(5, 30, 60, {0, 0, 0}, 0.0),
                                       {kernel->makeBox(40, 30, 5, {0, 0, 0}, 0.0)});
    const auto bracket = kernel->boolean(BooleanOp::subtract, angle, holes);
    const TriangleMesh mesh = kernel->tessellate(
        bracket.solid, fission::io::exportTessellation(fission::io::ExportQuality::normal));

    OrientationOptions options;
    options.load = std::array<double, 3>{0.0, 0.0, -1.0};
    options.loadAt = std::array<double, 3>{22.5, 15.0, 5.0}; // the middle of the arm's upper face
    const auto result = suggestOrientations(mesh, options);
    REQUIRE(result);
    // On its back the load would lie along the layers too, but the arm would stand upright.
    for (const auto& c : *result) {
        if (c.down[0] < -0.99) {
            CHECK(c.loadAcross > 0.9);
        }
    }
    const auto& top = best(*result);
    CHECK_FALSE(top.isCurrent);
    CHECK(std::abs(top.down[1]) > 0.99); // on its side
    CHECK(top.height == Approx(30.0));
    CHECK(top.loadAcross == Approx(0.0).margin(1e-9));
    CHECK(std::find(top.reasons.begin(), top.reasons.end(), OrientationReason::stronger) !=
          top.reasons.end());
}

TEST_CASE("orientation: a slanted face is tried as the base", "[analysis][orientation]") {
    // A wedge: a 20 x 20 x 10 block whose top is cut at 30 degrees (a ramp). Lying on the ramp is
    // a candidate and has no overhang at all.
    TriangleMesh m;
    const float h0 = 10, h1 = 21.547F; // 20 * tan(30 degrees) = 11.547 higher on the far side
    const Point3f a{0, 0, 0}, b{20, 0, 0}, c{20, 20, 0}, d{0, 20, 0};
    const Point3f e{0, 0, h0}, f{20, 0, h0}, g{20, 20, h1}, i{0, 20, h1};
    quad(m, a, d, c, b);
    quad(m, a, b, f, e);
    quad(m, b, c, g, f);
    quad(m, c, d, i, g);
    quad(m, d, a, e, i);
    quad(m, e, f, g, i);
    const auto result = suggestOrientations(m);
    REQUIRE(result);
    bool found = false;
    for (const auto& cand : *result) {
        // A face normal 30 degrees off vertical.
        if (std::abs(cand.down[2]) > 0.8 && std::abs(cand.down[2]) < 0.9 &&
            std::abs(cand.down[1]) > 0.4)
            found = true;
    }
    CHECK(found);
}

TEST_CASE("orientation: a plain cube keeps its place", "[analysis][orientation]") {
    TriangleMesh m;
    const Point3f p000{0, 0, 0}, p100{20, 0, 0}, p110{20, 20, 0}, p010{0, 20, 0};
    const Point3f p001{0, 0, 20}, p101{20, 0, 20}, p111{20, 20, 20}, p011{0, 20, 20};
    quad(m, p000, p010, p110, p100);
    quad(m, p001, p101, p111, p011);
    quad(m, p000, p100, p101, p001);
    quad(m, p100, p110, p111, p101);
    quad(m, p110, p010, p011, p111);
    quad(m, p010, p000, p001, p011);
    const auto result = suggestOrientations(m);
    REQUIRE(result);
    // All six ways are the same: nothing beats the present one by more than a rounding error.
    for (const auto& c : *result) {
        CHECK(c.reasons.empty());
        CHECK(c.height == Approx(20.0));
        CHECK(c.baseArea == Approx(400.0));
    }
}

TEST_CASE("orientation: cancelling gives nothing back, an empty mesh gives no ideas",
          "[analysis][orientation]") {
    fission::core::CancelSource source;
    source.request_stop();
    CHECK_FALSE(suggestOrientations(lBracket(), {}, source.token()));
    const auto none = suggestOrientations(TriangleMesh{});
    REQUIRE(none);
    CHECK(none->empty());
}
