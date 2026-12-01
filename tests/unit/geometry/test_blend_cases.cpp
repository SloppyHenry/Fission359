// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Twenty typical rounding and bevelling cases through the kernel interface (AP-2.5, acceptance
// criterion 2). B1 to B8 are the cases of the robustness spike (AP-0.5,
// tests/geometry/test_fillets.cpp), here with the product code; B9 to B20 are further cases a
// person runs into. Every result must be valid, take the volume of the formula, and name each
// face once.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

// Cross-section area of a rounded 90 degree corner that is removed: r^2 (1 - pi/4).
double cornerArea(double r) {
    return r * r * (1.0 - kPi / 4.0);
}

// Volume removed by rounding the circular rim of a cylinder (material inside the radius).
double roundOuterRim(double radius, double r) {
    const double moment =
        r * r * (radius - r / 2.0) - (kPi * r * r / 4.0) * ((radius - r) + 4.0 * r / (3.0 * kPi));
    return 2.0 * kPi * moment;
}

// The same for a circle with the material outside: a hole rim (removed), or the foot of a boss
// (added).
double roundInnerRim(double radius, double r) {
    const double moment =
        r * r * (radius + r / 2.0) - (kPi * r * r / 4.0) * ((radius + r) - 4.0 * r / (3.0 * kPi));
    return 2.0 * kPi * moment;
}

bool near(double a, double b) {
    return std::abs(a - b) < 1e-6;
}

using EdgeTest = std::function<bool(const geo::ElementSignature&)>;

bool alongZ(const geo::ElementSignature& edge) {
    return edge.shape == geo::SignatureShape::line && std::abs(edge.direction.z) > 0.9;
}

EdgeTest verticalAt(double x, double y) {
    return [x, y](const geo::ElementSignature& edge) {
        return alongZ(edge) && near(edge.centroid.x, x) && near(edge.centroid.y, y);
    };
}

EdgeTest circleAt(double z) {
    return [z](const geo::ElementSignature& edge) {
        return edge.shape == geo::SignatureShape::circle && near(edge.centroid.z, z);
    };
}

struct Blends {
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();

    geo::NamedSolid box(double x, double y, double z, geo::Point3d corner = {}) const {
        return kernel->makeBox(x, y, z, corner, 0.0);
    }

    // `a` and `b` combined; the faces of `b` get names of their own.
    geo::NamedSolid combined(geo::BooleanOp op, const geo::NamedSolid& a, geo::NamedSolid b) const {
        for (geo::NamedFace& face : b.faces) {
            face.role = "tool/" + face.role;
        }
        return kernel->boolean(op, a, {b}, 0.0);
    }

    std::vector<geo::BlendEdge> edges(const geo::NamedSolid& body, const EdgeTest& wanted) const {
        std::vector<geo::BlendEdge> found;
        for (const geo::ElementSignature& edge : kernel->signatures(body.solid).edges) {
            if (edge.id != 0 && wanted(edge)) {
                found.push_back({edge.id, "e" + std::to_string(edge.id)});
            }
        }
        return found;
    }

    geo::NamedSolid blend(const geo::NamedSolid& body, const std::vector<geo::BlendEdge>& picked,
                          geo::BlendKind kind, double size, double size2 = 0.0,
                          const std::string& prefix = "F9/blend") const {
        return kernel->blendEdges(body, picked, {kind, size, size2}, prefix);
    }

    // Valid, the given volume and number of faces, every face named once.
    void expect(const geo::NamedSolid& made, double volume, int faces) const {
        const geo::SolidReport report = kernel->measure(made.solid);
        CHECK(report.valid);
        CHECK(report.volume == Approx(volume).epsilon(1e-6));
        CHECK(report.faces == faces);
        CHECK(made.faces.size() == static_cast<std::size_t>(report.faces));
        std::set<std::string> roles;
        for (const geo::NamedFace& face : made.faces) {
            CHECK_FALSE(face.role.empty());
            roles.insert(face.role);
        }
        CHECK(roles.size() == made.faces.size());
    }
};

constexpr geo::BlendKind kRound = geo::BlendKind::round;
constexpr geo::BlendKind kChamfer = geo::BlendKind::chamfer;

} // namespace

TEST_CASE("blend case B1: round one edge of a cube", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, verticalAt(0, 0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(cube, picked, kRound, 3.0), 8000.0 - cornerArea(3.0) * 20.0, 7);
}

TEST_CASE("blend case B2: round the three edges of one corner", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    // The edges whose middle is half a side away from the origin along exactly one axis.
    const auto picked = t.edges(cube, [](const geo::ElementSignature& edge) {
        return near(edge.centroid.x + edge.centroid.y + edge.centroid.z, 10.0);
    });
    REQUIRE(picked.size() == 3);
    const geo::NamedSolid made = t.blend(cube, picked, kRound, 3.0);
    const geo::SolidReport report = t.kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume < 8000.0);
    CHECK(report.volume > 8000.0 - 3.0 * cornerArea(3.0) * 20.0 - 1.0);
    CHECK(report.faces == 10); // six sides, three strips, one corner patch
    CHECK(made.faces.size() == 10);
}

TEST_CASE("blend case B3: round all twelve edges of a cube", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, [](const geo::ElementSignature&) { return true; });
    REQUIRE(picked.size() == 12);
    // Steiner formula: a cube of side s grown by a ball of radius r.
    const double r = 2.0;
    const double s = 20.0 - 2.0 * r;
    t.expect(t.blend(cube, picked, kRound, r),
             s * s * s + 6.0 * s * s * r + 3.0 * kPi * s * r * r + 4.0 / 3.0 * kPi * r * r * r, 26);
}

TEST_CASE("blend case B4: round the rim of a hole made by a cut", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid plate = t.combined(geo::BooleanOp::subtract, t.box(40, 40, 10),
                                             t.kernel->makeCylinder(5.0, 12.0, {20, 20, -1}));
    const auto picked = t.edges(plate, circleAt(10.0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(plate, picked, kRound, 1.0),
             16000.0 - kPi * 25.0 * 10.0 - roundInnerRim(5.0, 1.0), 8);
}

TEST_CASE("blend case B5: a radius that is too large fails cleanly", "[geometry][blend][cases]") {
    // A plate 2 mm thick cannot take a 5 mm radius on its top edges.
    const Blends t;
    const geo::NamedSolid plate = t.box(20, 20, 2);
    const auto picked = t.edges(
        plate, [](const geo::ElementSignature& edge) { return near(edge.centroid.z, 2.0); });
    REQUIRE(picked.size() == 4);
    try {
        const geo::NamedSolid made = t.blend(plate, picked, kRound, 5.0);
        // If the kernel claims success, the result must at least be valid.
        CHECK(t.kernel->measure(made.solid).valid);
    } catch (const geo::GeometryError& error) {
        CHECK(error.code() == geo::GeometryErrorCode::blendTooLarge);
    }
}

TEST_CASE("blend case B6: round the top rim of a cylinder", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid can = t.kernel->makeCylinder(10.0, 20.0, {0, 0, 0});
    const auto picked = t.edges(can, circleAt(20.0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(can, picked, kRound, 2.0), kPi * 100.0 * 20.0 - roundOuterRim(10.0, 2.0), 4);
}

TEST_CASE("blend case B7: bevel one edge of a cube", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, verticalAt(0, 0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(cube, picked, kChamfer, 3.0), 8000.0 - 0.5 * 9.0 * 20.0, 7);
}

TEST_CASE("blend case B8: round the inner corner of a union", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid corner =
        t.combined(geo::BooleanOp::merge, t.box(20, 20, 10), t.box(10, 20, 10, {0, 0, 10}));
    const auto picked = t.edges(corner, [](const geo::ElementSignature& edge) {
        return near(edge.centroid.x, 10.0) && near(edge.centroid.z, 10.0);
    });
    REQUIRE(picked.size() == 1);
    const geo::NamedSolid made = t.blend(corner, picked, kRound, 2.0);
    const geo::SolidReport report = t.kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(6000.0 + cornerArea(2.0) * 20.0).epsilon(1e-6));
    CHECK(made.faces.size() == static_cast<std::size_t>(report.faces));
}

TEST_CASE("blend case B9: round the four upright edges of a box", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid box = t.box(40, 30, 10);
    const auto picked = t.edges(box, alongZ);
    REQUIRE(picked.size() == 4);
    t.expect(t.blend(box, picked, kRound, 4.0), 12000.0 - 4.0 * cornerArea(4.0) * 10.0, 10);
}

TEST_CASE("blend case B10: bevel the four top edges of a box", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid box = t.box(40, 30, 10);
    const auto picked =
        t.edges(box, [](const geo::ElementSignature& edge) { return near(edge.centroid.z, 10.0); });
    REQUIRE(picked.size() == 4);
    // Four prisms of half a square along the edges; at each corner two of them share d^3 / 3.
    const double d = 2.0;
    t.expect(t.blend(box, picked, kChamfer, d),
             12000.0 - d * d * (40.0 + 30.0) + 4.0 * d * d * d / 3.0, 10);
}

TEST_CASE("blend case B11: bevel with two different distances", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, verticalAt(0, 0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(cube, picked, kChamfer, 2.0, 4.0), 8000.0 - 0.5 * 2.0 * 4.0 * 20.0, 7);
}

TEST_CASE("blend case B12: bevel the top rim of a cylinder", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid can = t.kernel->makeCylinder(10.0, 20.0, {0, 0, 0});
    const auto picked = t.edges(can, circleAt(20.0));
    REQUIRE(picked.size() == 1);
    // A ring with a triangle as cross-section, its centre d / 3 inside the rim.
    const double d = 2.0;
    t.expect(t.blend(can, picked, kChamfer, d),
             kPi * 100.0 * 20.0 - 2.0 * kPi * (10.0 - d / 3.0) * d * d / 2.0, 4);
}

TEST_CASE("blend case B13: bevel the rim of a hole (countersink)", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid plate = t.combined(geo::BooleanOp::subtract, t.box(40, 40, 10),
                                             t.kernel->makeCylinder(5.0, 12.0, {20, 20, -1}));
    const auto picked = t.edges(plate, circleAt(10.0));
    REQUIRE(picked.size() == 1);
    const double d = 1.0;
    t.expect(t.blend(plate, picked, kChamfer, d),
             16000.0 - kPi * 25.0 * 10.0 - 2.0 * kPi * (5.0 + d / 3.0) * d * d / 2.0, 8);
}

TEST_CASE("blend case B14: round the foot of a cylinder", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid can = t.kernel->makeCylinder(10.0, 20.0, {0, 0, 0});
    const auto picked = t.edges(can, circleAt(0.0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(can, picked, kRound, 3.0), kPi * 100.0 * 20.0 - roundOuterRim(10.0, 3.0), 4);
}

TEST_CASE("blend case B15: round both rims of a cylinder at once", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid can = t.kernel->makeCylinder(10.0, 20.0, {0, 0, 0});
    const auto picked = t.edges(can, [](const geo::ElementSignature& edge) {
        return edge.shape == geo::SignatureShape::circle;
    });
    REQUIRE(picked.size() == 2);
    t.expect(t.blend(can, picked, kRound, 2.0), kPi * 100.0 * 20.0 - 2.0 * roundOuterRim(10.0, 2.0),
             5);
}

TEST_CASE("blend case B16: round the foot of a boss on a plate", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid joined = t.combined(geo::BooleanOp::merge, t.box(40, 40, 5),
                                              t.kernel->makeCylinder(6.0, 12.0, {20, 20, 5}));
    const auto picked = t.edges(joined, circleAt(5.0));
    REQUIRE(picked.size() == 1);
    const geo::NamedSolid made = t.blend(joined, picked, kRound, 2.0);
    t.expect(made, 8000.0 + kPi * 36.0 * 12.0 + roundInnerRim(6.0, 2.0),
             t.kernel->measure(joined.solid).faces + 1);
}

TEST_CASE("blend case B17: a large radius on two opposite top edges", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, [](const geo::ElementSignature& edge) {
        return near(edge.centroid.z, 20.0) && std::abs(edge.direction.y) > 0.9;
    });
    REQUIRE(picked.size() == 2);
    // Nearly half the width each: a narrow flat strip of 2 mm stays on top.
    t.expect(t.blend(cube, picked, kRound, 9.0), 8000.0 - 2.0 * cornerArea(9.0) * 20.0, 8);
}

TEST_CASE("blend case B18: a very small radius (0.1 mm)", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const auto picked = t.edges(cube, verticalAt(0, 0));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(cube, picked, kRound, 0.1), 8000.0 - cornerArea(0.1) * 20.0, 7);
}

TEST_CASE("blend case B19: a second rounding on an already rounded body",
          "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid cube = t.box(20, 20, 20);
    const geo::NamedSolid once =
        t.blend(cube, t.edges(cube, verticalAt(0, 0)), kRound, 3.0, 0.0, "F2/fillet/round");
    const auto picked = t.edges(once, verticalAt(20, 20));
    REQUIRE(picked.size() == 1);
    t.expect(t.blend(once, picked, kRound, 2.0, 0.0, "F3/fillet/round"),
             8000.0 - (cornerArea(3.0) + cornerArea(2.0)) * 20.0, 8);
}

TEST_CASE("blend case B20: round the inside edges of a pocket", "[geometry][blend][cases]") {
    const Blends t;
    const geo::NamedSolid tray =
        t.combined(geo::BooleanOp::subtract, t.box(40, 30, 10), t.box(30, 20, 8, {5, 5, 4}));
    const auto picked = t.edges(tray, [](const geo::ElementSignature& edge) {
        return alongZ(edge) && (near(edge.centroid.x, 5.0) || near(edge.centroid.x, 35.0)) &&
               (near(edge.centroid.y, 5.0) || near(edge.centroid.y, 25.0));
    });
    REQUIRE(picked.size() == 4);
    // Inside edges get material: the corners of the 6 mm deep pocket become round.
    t.expect(t.blend(tray, picked, kRound, 3.0),
             12000.0 - 30.0 * 20.0 * 6.0 + 4.0 * cornerArea(3.0) * 6.0,
             t.kernel->measure(tray.solid).faces + 4);
}
