// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Sweeping a sketch region along a path of a second sketch (AP-2.3, "Entlang Pfad"): a circle on a
// straight line is a cylinder, on a quarter circle a quarter of a torus, a rectangle round a
// corner keeps the volume of the two legs, a closed path makes a torus, and the requests that are
// refused. The profile lies in the XY plane; the path is drawn on the XZ plane (u = x, v = z).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

SketchCurve line(Point2d a, Point2d b) {
    return {SketchCurveKind::line, {a, b}};
}
SketchCurve circle(Point2d middle, double radius) {
    return {SketchCurveKind::circle, {middle, {middle.x + radius, middle.y}}};
}
SketchCurve arc(Point2d middle, double radius, double from, double to) {
    const double a = from * kPi / 180.0;
    const double b = to * kPi / 180.0;
    return {SketchCurveKind::arc,
            {middle,
             {middle.x + radius * std::cos(a), middle.y + radius * std::sin(a)},
             {middle.x + radius * std::cos(b), middle.y + radius * std::sin(b)}}};
}
std::vector<SketchCurve> rectangle(double x0, double y0, double x1, double y1) {
    return {line({x0, y0}, {x1, y0}), line({x1, y0}, {x1, y1}), line({x1, y1}, {x0, y1}),
            line({x0, y1}, {x0, y0})};
}

const SketchFrame kProfileFrame{}; // the XY plane
// The XZ plane: u = x, v = z.
const SketchFrame kPathFrame{{0, 0, 0}, {1, 0, 0}, {0, 0, 1}};

std::set<std::string> rolesOf(const NamedSolid& named, std::size_t& count) {
    std::set<std::string> roles;
    count = named.faces.size();
    for (const NamedFace& face : named.faces) {
        roles.insert(face.role);
    }
    return roles;
}

std::string refusedWith(const std::vector<SketchCurve>& profile, Point2d inside,
                        const std::vector<SketchCurve>& path) {
    const auto k = occt::makeKernel();
    try {
        (void)k->sweepRegion(profile, inside, kProfileFrame, path, kPathFrame);
    } catch (const GeometryError& error) {
        return error.subject().empty()
                   ? std::string("<") + std::to_string(static_cast<int>(error.code())) + ">"
                   : error.subject();
    }
    return "";
}

} // namespace

TEST_CASE("sweep: a circle along a straight line is a cylinder", "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    const NamedSolid named = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                            {line({0, 0}, {0, 30})}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * 25.0 * 30.0).epsilon(1e-6));
    CHECK(report.area == Approx(2.0 * kPi * 25.0 + 2.0 * kPi * 5.0 * 30.0).epsilon(1e-6));
    const Bounds box = k->bounds(named.solid);
    CHECK(box.min.z == Approx(0.0).margin(1e-6));
    CHECK(box.max.z == Approx(30.0).margin(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(roles.contains("side[c0]"));
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.size() == count); // no name twice
    CHECK(count == 3);
}

TEST_CASE("sweep: a path given the other way round and in pieces gives the same body",
          "[geometry][sweep]") {
    const auto k = occt::makeKernel();
    // Pieces in the wrong order, one of them drawn backwards.
    const NamedSolid named =
        k->sweepRegion(rectangle(-5, -2, 5, 2), {0, 0}, kProfileFrame,
                       {line({0, 30}, {20, 30}), line({0, 30}, {0, 0})}, kPathFrame);
    CHECK(k->measure(named.solid).valid);
    CHECK(k->measure(named.solid).volume == Approx(10.0 * 4.0 * 50.0).epsilon(1e-6));
}

TEST_CASE("sweep: a circle along a quarter circle is a quarter of a torus",
          "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    // The quarter circle of radius 10 starts at the origin and runs on (down along -z, towards +x).
    const NamedSolid named = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                            {arc({10, 0}, 10, 180, 270)}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * 25.0 * (kPi / 2.0 * 10.0)).epsilon(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.size() == count);
}

TEST_CASE("sweep: a rectangle round a corner of the path keeps the volume of both legs",
          "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    // 10 wide (in the plane of the bend) and 4 high; legs of 30 and 20 mm; mitred corner.
    const NamedSolid named =
        k->sweepRegion(rectangle(-5, -2, 5, 2), {0, 0}, kProfileFrame,
                       {line({0, 0}, {0, 30}), line({0, 30}, {20, 30})}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(10.0 * 4.0 * 50.0).epsilon(1e-6));
    const Bounds box = k->bounds(named.solid);
    CHECK(box.min.x == Approx(-5.0).margin(1e-6));
    CHECK(box.max.x == Approx(20.0).margin(1e-6));
    CHECK(box.max.z == Approx(35.0).margin(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.contains("side[c0]"));
    CHECK(roles.size() == count); // no name twice
}

TEST_CASE("sweep: a circle along a closed circle is a torus without caps",
          "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    // The ring of radius 10 passes through the origin, where the profile lies.
    const NamedSolid named = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                            {circle({10, 0}, 10)}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(2.0 * kPi * kPi * 10.0 * 25.0).epsilon(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(!roles.contains("capStart"));
    CHECK(!roles.contains("capEnd"));
    CHECK(roles.size() == count);
}

TEST_CASE("sweep: a path that does not start in the plane of the profile is refused",
          "[geometry][sweep]") {
    CHECK(refusedWith({circle({0, 0}, 5)}, {0, 0}, {line({0, 5}, {0, 30})}) == "pathStart");
}

TEST_CASE("sweep: a path that runs along the plane of the profile is refused",
          "[geometry][sweep]") {
    CHECK(refusedWith({circle({0, 0}, 5)}, {0, 0}, {line({0, 0}, {30, 0})}) == "pathParallel");
}

TEST_CASE("sweep: curves that are not one chain are refused", "[geometry][sweep]") {
    CHECK(refusedWith({circle({0, 0}, 5)}, {0, 0},
                      {line({0, 0}, {0, 30}), line({5, 40}, {5, 60})}) == "pathBroken");
}

TEST_CASE("sweep: a body that would cut itself is refused", "[geometry][sweep]") {
    // A U turn whose two legs lie closer together than the thickness of the profile.
    const std::string subject =
        refusedWith({circle({0, 0}, 5)}, {0, 0},
                    {line({0, 0}, {0, 30}), line({0, 30}, {4, 30}), line({4, 30}, {4, 0})});
    INFO("subject: " << subject);
    CHECK(subject == "pathSelfCross");
}

TEST_CASE("sweep: an area with a hole and a missing region are refused", "[geometry][sweep]") {
    std::vector<SketchCurve> ring = {circle({0, 0}, 5), circle({0, 0}, 2)};
    CHECK(refusedWith(ring, {3.5, 0}, {line({0, 0}, {0, 30})}) == "regionHole");
    CHECK(refusedWith({circle({0, 0}, 5)}, {50, 50}, {line({0, 0}, {0, 30})}) == "region");
}

TEST_CASE("sweep: a circle along a half circle is half a torus with both caps named",
          "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    // The half circle leaves the plane of the profile and comes back to it: both caps lie in it.
    const NamedSolid named = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                            {arc({10, 0}, 10, 180, 360)}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * 25.0 * (kPi * 10.0)).epsilon(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.size() == count);
    CHECK(count == 3);
}

TEST_CASE("sweep: a U of three lines is one body with both caps named",
          "[geometry][sweep][golden]") {
    const auto k = occt::makeKernel();
    const NamedSolid named = k->sweepRegion(
        {circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
        {line({0, 0}, {0, 30}), line({0, 30}, {30, 30}), line({30, 30}, {30, 0})}, kPathFrame);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * 25.0 * 90.0).epsilon(1e-6));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(named, count);
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.size() == count);
}

TEST_CASE("sweep: a path drawn the other way round (its last end in the plane) gives the same body",
          "[geometry][sweep]") {
    const auto k = occt::makeKernel();
    const NamedSolid forward = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                              {line({0, 0}, {0, 30})}, kPathFrame);
    const NamedSolid backward = k->sweepRegion({circle({0, 0}, 5)}, {0, 0}, kProfileFrame,
                                               {line({0, 30}, {0, 0})}, kPathFrame);
    CHECK(k->measure(backward.solid).valid);
    CHECK(k->measure(backward.solid).volume ==
          Approx(k->measure(forward.solid).volume).epsilon(1e-9));
    std::size_t count = 0;
    const std::set<std::string> roles = rolesOf(backward, count);
    CHECK(roles.contains("capStart"));
    CHECK(roles.contains("capEnd"));
    CHECK(roles.size() == count);
    // The start cap lies where the profile is: the bottom (z = 0), whichever way the path is drawn.
    const Bounds box = k->bounds(backward.solid);
    CHECK(box.min.z == Approx(0.0).margin(1e-6));
    CHECK(box.max.z == Approx(30.0).margin(1e-6));
}
