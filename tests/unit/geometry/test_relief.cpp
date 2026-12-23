// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Drawings with a height for each layer (AP-5.9b), on shapes whose volume is known.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/relief.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

std::vector<LogoSegment> rectangle(double x, double y, double wide, double high) {
    const std::vector<Point2d> p{{x, y}, {x + wide, y}, {x + wide, y + high}, {x, y + high}};
    std::vector<LogoSegment> loop;
    for (std::size_t i = 0; i < 4; ++i) {
        loop.push_back({LogoSegment::Kind::line, {p[i], p[(i + 1) % 4]}});
    }
    return loop;
}

std::vector<LogoSegment> circle(double x, double y, double r) {
    const auto at = [&](int sixteenth) {
        const double angle = sixteenth * kPi / 8.0;
        return Point2d{x + r * std::cos(angle), y + r * std::sin(angle)};
    };
    std::vector<LogoSegment> loop;
    for (int i = 0; i < 16; i += 2) {
        loop.push_back({LogoSegment::Kind::arc, {at(i), at(i + 1), at((i + 2) % 16)}});
    }
    return loop;
}

// A plate of 20 x 10, on it a disc of radius 3 and a square of 2 that ends at the plate's edge.
ReliefSpec badge(double first, double second, double third) {
    ReliefSpec spec;
    spec.layers = {
        {{rectangle(-10, -5, 20, 10)}}, {{circle(-4, 0, 3)}}, {{rectangle(8, -1, 2, 2)}}};
    spec.heights = {first, second, third};
    spec.width = 20.0;
    spec.prefix = "m/";
    return spec;
}
constexpr double kDisc = 9.0 * kPi;
constexpr double kPlate = 200.0 - kDisc - 4.0;

NamedSolid block(const GeometryKernel& kernel) {
    return kernel.makeBox(40, 30, 10, {}, 0.0);
}
std::uint32_t faceOf(const NamedSolid& solid, const std::string& role) {
    const auto at = std::ranges::find(solid.faces, role, &NamedFace::role);
    REQUIRE(at != solid.faces.end());
    return at->faceId;
}
std::set<std::string> rolesOf(const NamedSolid& solid) {
    std::set<std::string> roles;
    for (const NamedFace& face : solid.faces) {
        roles.insert(face.role);
    }
    return roles;
}
void onTop(ReliefSpec& spec) {
    spec.frame.origin = {20, 15, 10};
}

ReliefSpec roundPin(ReliefSpec spec, double radius) { // on a pin that stands on the origin
    spec.round = radius;
    spec.frame.origin = {std::abs(radius), 0, 20};
    spec.frame.u = {0, radius > 0.0 ? 1.0 : -1.0, 0};
    spec.frame.v = {0, 0, 1};
    return spec;
}

// The volume from a very fine mesh. The kernel's own integration is off by up to half a percent of
// a relief whose lines run in curves over a round face; the faces themselves are exact.
double meshVolume(const GeometryKernel& kernel, const Solid& solid) {
    const TriangleMesh mesh = kernel.tessellate(solid, {2e-5, 0.005});
    double volume = 0.0;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const auto& a = mesh.positions[mesh.indices[i]];
        const auto& b = mesh.positions[mesh.indices[i + 1]];
        const auto& c = mesh.positions[mesh.indices[i + 2]];
        volume += (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) +
                   a.z * (b.x * c.y - b.y * c.x)) /
                  6.0;
    }
    return volume;
}

} // namespace

TEST_CASE("relief: layers lie on each other or side by side", "[geo][relief]") {
    CHECK(layerLevels(badge(1, 1, 1).layers) == std::vector<int>{0, 1, 1});
    CHECK(layerLevels({{{rectangle(0, 0, 4, 4)}},
                       {{rectangle(5, 0, 4, 4)}},
                       {{rectangle(6, 1, 1, 1)}},
                       {{circle(6.5, 1.5, 0.3)}}}) == std::vector<int>{0, 0, 1, 2});
}

TEST_CASE("relief: raised layers have their own heights and names", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    ReliefSpec spec = badge(0.6, 1.0, 1.4);
    onTop(spec);
    const NamedSolid made = kernel->relief(box, faceOf(box, "top"), spec);
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.solids == 1);
    CHECK(report.volume - 12000.0 == Approx(kPlate * 0.6 + kDisc * 1.0 + 4.0 * 1.4).epsilon(1e-6));
    CHECK(report.boxMax.z == Approx(11.4));
    const auto roles = rolesOf(made);
    CHECK(roles.contains("top")); // the face of the body keeps its name
    CHECK(roles.contains("m/layer1/top1"));
    CHECK(roles.contains("m/layer2/top1"));
    CHECK(roles.contains("m/layer3/top1"));
    CHECK(roles.contains("m/layer2/side2")); // a round wall in two halves

    // The names stay when size, place and heights change.
    ReliefSpec other = badge(0.8, 2.0, 0.4); // the square lies lower than the plate
    onTop(other);
    other.width = 13.0;
    other.degrees = 30.0;
    other.at = {3.0, -2.0};
    const NamedSolid moved = kernel->relief(box, faceOf(box, "top"), other);
    CHECK(kernel->measure(moved.solid).valid);
    CHECK(kernel->measure(moved.solid).volume - 12000.0 ==
          Approx(0.4225 * (kPlate * 0.8 + kDisc * 2.0 + 4.0 * 0.4)).epsilon(1e-6));
    CHECK(rolesOf(moved).contains("m/layer3/top1"));
}

TEST_CASE("relief: layers of one height stay two faces", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    ReliefSpec spec = badge(0.6, 0.6, 0.6);
    onTop(spec);
    const NamedSolid made = kernel->relief(box, faceOf(box, "top"), spec);
    CHECK(kernel->measure(made.solid).valid);
    CHECK(kernel->measure(made.solid).volume - 12000.0 == Approx(120.0).epsilon(1e-6));
    CHECK(rolesOf(made).contains("m/layer2/top1"));
    CHECK_FALSE(rolesOf(made).contains("m/layer2/side1"));
}

TEST_CASE("relief: engraved, the lowest layer lies deepest", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    ReliefSpec spec = badge(-1.4, -1.0, -0.6);
    onTop(spec);
    const NamedSolid made = kernel->relief(box, faceOf(box, "top"), spec);
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(12000.0 - report.volume == Approx(kPlate * 1.4 + kDisc * 1.0 + 4.0 * 0.6).epsilon(1e-6));
    CHECK(report.boxMax.z == Approx(10.0));
    CHECK(rolesOf(made).contains("m/layer1/floor1"));
    CHECK(rolesOf(made).contains("m/wall1"));

    spec.heights = {-12.0, -1.0, -0.6};
    try {
        kernel->relief(box, faceOf(box, "top"), spec);
        FAIL("deeper than the body");
    } catch (const GeometryError& error) {
        CHECK(error.subject() == "layer1");
        CHECK(error.numbers().at("maxValue") == Approx(9.6));
    }
}

TEST_CASE("relief: turned over it is the mirror image", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    ReliefSpec spec = badge(2.0, 2.6, 3.2);
    spec.mirrored = true;
    const NamedSolid made = kernel->reliefBody(spec);
    CHECK(kernel->measure(made.solid).volume ==
          Approx(kPlate * 2.0 + kDisc * 2.6 + 4.0 * 3.2).epsilon(1e-6));
    const auto looks = kernel->signatures(made.solid);
    for (const ElementSignature& face : looks.faces) {
        if (face.id == faceOf(made, "m/layer2/top1")) {
            CHECK(face.centroid.x == Approx(4.0).margin(1e-6));
        }
    }
}

TEST_CASE("relief: a body of its own, also in several parts", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid made = kernel->reliefBody(badge(2.0, 2.6, 3.2));
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.solids == 1);
    CHECK(report.boxMin.z == Approx(0.0).margin(1e-9));
    CHECK(report.boxMax.z == Approx(3.2));
    CHECK(rolesOf(made).contains("m/bottom1"));

    ReliefSpec two;
    two.layers = {{{rectangle(0, 0, 5, 5), circle(20, 2, 3)}}};
    two.heights = {2.0};
    two.width = 23.0;
    const NamedSolid parts = kernel->reliefBody(two);
    CHECK(kernel->measure(parts.solid).solids == 2);
    CHECK(kernel->measure(parts.solid).volume == Approx(50.0 + 2.0 * kDisc).epsilon(1e-6));
}

TEST_CASE("relief: on a pin and in a hole", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid pin = kernel->makeCylinder(15.0, 40.0, {});
    const auto side = faceOf(pin, "side");
    const auto ring = [](double area, double height) {
        return area * height * (1.0 + 0.5 * height / 15.0);
    };
    const double before = meshVolume(*kernel, pin.solid);
    // Also across the line where the surface begins and ends.
    for (const double at : {0.0, 20.0, 47.1, 60.0}) {
        for (const double degrees : {0.0, 25.0}) {
            INFO(at << " mm round, " << degrees << " degrees");
            ReliefSpec spec = roundPin(badge(0.6, 1.0, 1.4), 15.0);
            spec.at = {at, 1.0};
            spec.degrees = degrees;
            const NamedSolid made = kernel->relief(pin, side, spec);
            const SolidReport report = kernel->measure(made.solid);
            CHECK(report.valid);
            CHECK(meshVolume(*kernel, made.solid) - before ==
                  Approx(ring(kPlate, 0.6) + ring(kDisc, 1.0) + ring(4.0, 1.4)).epsilon(1e-4));
            CHECK(rolesOf(made).contains("m/layer3/top1"));
            CHECK(rolesOf(made).contains("side"));

            spec.heights = {-1.4, -1.0, -0.6};
            const NamedSolid cut = kernel->relief(pin, side, spec);
            CHECK(kernel->measure(cut.solid).valid);
            CHECK(meshVolume(*kernel, cut.solid) - before ==
                  Approx(ring(kPlate, -1.4) + ring(kDisc, -1.0) + ring(4.0, -0.6)).epsilon(1e-4));
        }
    }
    const NamedSolid drill = kernel->makeCylinder(15.0, 60.0, {0, 0, -10});
    const NamedSolid pipe =
        kernel->boolean(BooleanOp::subtract, kernel->makeCylinder(20.0, 40.0, {}), {drill});
    std::uint32_t wall = 0;
    for (const NamedFace& face : pipe.faces) {
        try {
            wall = kernel->roundFace(pipe.solid, face.faceId).outside ? wall : face.faceId;
        } catch (const GeometryError&) {
        }
    }
    ReliefSpec spec = roundPin(badge(0.6, 1.0, 1.4), -15.0);
    const NamedSolid made = kernel->relief(pipe, wall, spec);
    CHECK(kernel->measure(made.solid).valid);
    const auto inwards = [](double area, double height) {
        return area * height * (1.0 - 0.5 * height / 15.0);
    };
    CHECK(meshVolume(*kernel, made.solid) - meshVolume(*kernel, pipe.solid) ==
          Approx(inwards(kPlate, 0.6) + inwards(kDisc, 1.0) + inwards(4.0, 1.4)).epsilon(1e-4));
}

TEST_CASE("relief: a circle on a pin is not taken for a lost part", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    for (const double radius : {15.0, 60.0}) {
        const NamedSolid pin = kernel->makeCylinder(radius, 40.0, {});
        const double before = meshVolume(*kernel, pin.solid);
        for (const double at : {0.0, 20.0}) { // the first one across the seam
            for (const double r : {1.5, 3.0, 8.0}) {
                CAPTURE(radius, at, r);
                ReliefSpec spec;
                spec.prefix = "m/";
                spec.layers = {{{circle(0, 0, r)}}};
                spec.heights = {1.0};
                spec.width = 2.0 * r;
                spec = roundPin(spec, radius);
                spec.at = {at, 1.0};
                const NamedSolid made = kernel->relief(pin, faceOf(pin, "side"), spec);
                CHECK(kernel->measure(made.solid).valid);
                if (radius < 20.0 && r > 2.0) { // where the mesh is fine enough to tell
                    CHECK(meshVolume(*kernel, made.solid) - before ==
                          Approx(kPi * r * r * (1.0 + 0.5 / radius)).epsilon(2e-3));
                }
            }
        }
    }
}

TEST_CASE("relief: too large for the face names a width that fits", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    ReliefSpec spec = badge(0.6, 1.0, 1.4);
    onTop(spec);
    spec.width = 60.0;
    try {
        kernel->relief(box, faceOf(box, "top"), spec);
        FAIL("larger than the face");
    } catch (const GeometryError& error) {
        CHECK(error.subject() == "size");
        CHECK(error.numbers().at("maxValue") == Approx(39.9).margin(0.15));
        spec.width = error.numbers().at("maxValue");
    }
    CHECK(kernel->measure(kernel->relief(box, faceOf(box, "top"), spec).solid).valid);
}

TEST_CASE("relief: next to a wall it is joined with it", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    // A bar that lies 0.5 mm above the face, over a part of the relief.
    NamedSolid bar = kernel->makeBox(4, 30, 5, {15, 0, 10.5}, 0.0);
    NamedSolid post = kernel->makeBox(4, 2, 0.5, {15, 0, 10}, 0.0);
    for (NamedFace& face : bar.faces) {
        face.role = "bar/" + face.role;
    }
    for (NamedFace& face : post.faces) {
        face.role = "post/" + face.role;
    }
    const NamedSolid body = kernel->boolean(BooleanOp::merge, box, {bar, post});
    ReliefSpec spec = badge(0.6, 1.0, 1.4);
    onTop(spec);
    const NamedSolid made = kernel->relief(body, faceOf(body, "top"), spec);
    CHECK(kernel->measure(made.solid).valid);
    CHECK(kernel->measure(made.solid).solids == 1);
    CHECK(rolesOf(made).contains("m/layer3/top1"));
}

TEST_CASE("relief: cut through", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = block(*kernel);
    ReliefSpec spec = badge(1, 1, 1);
    onTop(spec);
    const NamedSolid made = kernel->cutThrough(box, faceOf(box, "top"), spec);
    CHECK(kernel->measure(made.solid).valid);
    CHECK(12000.0 - kernel->measure(made.solid).volume == Approx(2000.0).epsilon(1e-6));
    CHECK(rolesOf(made).contains("m/cut1/side1"));

    SECTION("what a ring surrounds falls out") {
        spec.layers = {{{circle(0, 0, 8), circle(0, 0, 4)}, true}};
        spec.heights = {1.0};
        spec.width = 16.0;
        const NamedSolid two = kernel->cutThrough(box, faceOf(box, "top"), spec);
        CHECK(kernel->measure(two.solid).solids == 2);
        CHECK(kernel->measure(two.solid).valid);
    }
    SECTION("only the near wall of a pipe") {
        const NamedSolid pipe =
            kernel->boolean(BooleanOp::subtract, kernel->makeCylinder(20.0, 40.0, {}),
                            {kernel->makeCylinder(17.0, 60.0, {0, 0, -10})});
        std::uint32_t outside = 0;
        for (const NamedFace& face : pipe.faces) {
            try {
                outside =
                    kernel->roundFace(pipe.solid, face.faceId).outside ? face.faceId : outside;
            } catch (const GeometryError&) {
            }
        }
        const NamedSolid lamp = kernel->cutThrough(pipe, outside, roundPin(badge(1, 1, 1), 20.0));
        CHECK(kernel->measure(lamp.solid).valid);
        // Between two circles, 20 mm wide and 10 mm high.
        const auto under = [](double r) {
            return 10.0 * std::sqrt(r * r - 100.0) + r * r * std::asin(10.0 / r);
        };
        CHECK(kernel->measure(pipe.solid).volume - kernel->measure(lamp.solid).volume ==
              Approx(10.0 * (under(20.0) - under(17.0))).epsilon(1e-3));
    }
}

TEST_CASE("relief: the steps for a mesh", "[geo][relief]") {
    const auto kernel = occt::makeKernel();
    const AreaLoops area{{{-20, -20}, {20, -20}, {20, 20}, {-20, 20}}};
    const auto steps = kernel->reliefSteps(area, badge(0.6, 1.0, 1.0));
    REQUIRE(steps.size() == 2);
    CHECK(steps[0].height == 0.6);
    CHECK(steps[0].areas.size() == 1);
    CHECK(steps[1].height == 1.0);
    CHECK(steps[1].areas.size() == 2);
}
