// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Blending between sketch regions (AP-2.3, "Übergang"): a square to the same square moved is a
// prism, a circle to a circle of another size a truncated cone, a square to a circle a valid body,
// three profiles smooth or straight, and the requests that are refused. The profiles lie in planes
// parallel to XY.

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
std::vector<SketchCurve> rectangle(double x0, double y0, double x1, double y1) {
    return {line({x0, y0}, {x1, y0}), line({x1, y0}, {x1, y1}), line({x1, y1}, {x0, y1}),
            line({x0, y1}, {x0, y0})};
}
SketchFrame atHeight(double z) {
    return {{0, 0, z}, {1, 0, 0}, {0, 1, 0}};
}
LoftProfile square(double z, double shift = 0.0) {
    return {rectangle(-5 + shift, -5, 5 + shift, 5), {shift, 0}, atHeight(z)};
}
LoftProfile round(double z, double radius) {
    return {{circle({0, 0}, radius)}, {0, 0}, atHeight(z)};
}

// The names of the faces, checked to be one for every face.
std::set<std::string> uniqueRoles(const NamedSolid& named) {
    std::set<std::string> roles;
    for (const NamedFace& face : named.faces) {
        roles.insert(face.role);
    }
    CHECK(roles.size() == named.faces.size());
    return roles;
}

std::string refusedWith(const std::vector<LoftProfile>& profiles) {
    const auto k = occt::makeKernel();
    try {
        (void)k->loftRegions(profiles, false);
    } catch (const GeometryError& error) {
        return error.subject().empty()
                   ? std::string("<") + std::to_string(static_cast<int>(error.code())) + ">"
                   : error.subject();
    }
    return "";
}

} // namespace

TEST_CASE("loft: a square to the same square moved is a prism", "[geometry][loft][golden]") {
    const auto k = occt::makeKernel();
    for (const bool ruled : {false, true}) {
        const NamedSolid named = k->loftRegions({square(0), square(30, 5)}, ruled);
        const SolidReport report = k->measure(named.solid);
        CHECK(report.valid);
        CHECK(report.volume == Approx(10.0 * 10.0 * 30.0).epsilon(1e-6));
        // two caps of 100, two sides 10 x 30, two leaning sides 10 x sqrt(30² + 5²)
        CHECK(report.area ==
              Approx(200.0 + 600.0 + 2.0 * 10.0 * std::hypot(30.0, 5.0)).epsilon(1e-6));
        CHECK(named.faces.size() == 6);
        const std::set<std::string> roles = uniqueRoles(named);
        CHECK(roles == std::set<std::string>{"capStart", "capEnd", "side[c0]", "side[c1]",
                                             "side[c2]", "side[c3]"});
        const Bounds box = k->bounds(named.solid);
        CHECK(box.min.x == Approx(-5.0).margin(1e-6));
        CHECK(box.max.x == Approx(10.0).margin(1e-6));
        CHECK(box.max.z == Approx(30.0).margin(1e-6));
    }
}

TEST_CASE("loft: a circle to a circle of another size is a truncated cone",
          "[geometry][loft][golden]") {
    const auto k = occt::makeKernel();
    const double r = 10.0;
    const double big = 4.0;
    const double h = 20.0;
    const NamedSolid named = k->loftRegions({round(0, r), round(h, big)}, false);
    const SolidReport report = k->measure(named.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(kPi * h / 3.0 * (r * r + r * big + big * big)).epsilon(1e-6));
    CHECK(
        report.area ==
        Approx(kPi * (r * r + big * big) + kPi * (r + big) * std::hypot(h, r - big)).epsilon(1e-6));
    CHECK(named.faces.size() == 3);
    CHECK(uniqueRoles(named) == std::set<std::string>{"capStart", "capEnd", "side[c0]"});
}

TEST_CASE("loft: the start cap is the first profile, the end cap the last", "[geometry][loft]") {
    const auto k = occt::makeKernel();
    // Downwards: the first profile is the upper one.
    const NamedSolid named = k->loftRegions({round(20, 3), round(0, 10)}, false);
    CHECK(k->measure(named.solid).valid);
    CHECK(k->measure(named.solid).volume > 0.0);
    for (const NamedFace& face : named.faces) {
        if (face.role == "capStart") {
            const Measurement m =
                k->measureElements({ElementRef{named.solid, ElementKind::face, face.faceId}});
            CHECK(m.area == Approx(kPi * 9.0).epsilon(1e-6));
        }
    }
}

TEST_CASE("loft: a square to a circle is a valid body with every face named",
          "[geometry][loft][golden]") {
    const auto k = occt::makeKernel();
    for (const bool ruled : {false, true}) {
        const NamedSolid named = k->loftRegions({square(0), round(20, 4)}, ruled);
        const SolidReport report = k->measure(named.solid);
        CHECK(report.valid);
        // between the prisms of the smaller and the larger profile
        CHECK(report.volume > kPi * 16.0 * 20.0);
        CHECK(report.volume < 100.0 * 20.0);
        const std::set<std::string> roles = uniqueRoles(named);
        CHECK(roles.contains("capStart"));
        CHECK(roles.contains("capEnd"));
        CHECK(roles.contains("side[c0]"));
        CHECK(roles.contains("side[c3]"));
    }
    // The other way round the sides are the pieces of the circle.
    const NamedSolid named = k->loftRegions({round(0, 4), square(20)}, false);
    CHECK(k->measure(named.solid).valid);
    const std::set<std::string> roles = uniqueRoles(named);
    CHECK(roles.contains("side[c0]"));
    CHECK(roles.contains("side[c0:4]"));
}

TEST_CASE("loft: three profiles, smooth or straight", "[geometry][loft][golden]") {
    const auto k = occt::makeKernel();
    const std::vector<LoftProfile> profiles{round(0, 10), round(10, 5), round(20, 10)};
    const NamedSolid straight = k->loftRegions(profiles, true);
    CHECK(k->measure(straight.solid).valid);
    // two truncated cones
    CHECK(k->measure(straight.solid).volume ==
          Approx(2.0 * kPi * 10.0 / 3.0 * (100.0 + 50.0 + 25.0)).epsilon(1e-6));
    const std::set<std::string> roles = uniqueRoles(straight);
    CHECK(roles.contains("side[c0]"));
    CHECK(roles.contains("side[c0:2]"));
    const NamedSolid smooth = k->loftRegions(profiles, false);
    CHECK(k->measure(smooth.solid).valid);
    CHECK(k->measure(smooth.solid).volume != Approx(k->measure(straight.solid).volume));
    uniqueRoles(smooth);
}

TEST_CASE("loft: a profile whose plane faces the other way gives the same body",
          "[geometry][loft]") {
    const auto k = occt::makeKernel();
    LoftProfile flipped = square(30);
    flipped.frame.v = {0, -1, 0};
    const NamedSolid named = k->loftRegions({square(0), flipped}, false);
    CHECK(k->measure(named.solid).valid);
    CHECK(k->measure(named.solid).volume == Approx(3000.0).epsilon(1e-6));
    uniqueRoles(named);
}

TEST_CASE("loft: profiles in the same plane are refused", "[geometry][loft]") {
    CHECK(refusedWith({square(0), square(0, 30)}) == "loftSamePlane");
    CHECK(refusedWith({square(0), round(0, 3), round(10, 3)}) == "loftSamePlane");
    // The same plane seen from the other side.
    LoftProfile flipped = square(0, 30);
    flipped.frame.v = {0, -1, 0};
    CHECK(refusedWith({square(0), flipped}) == "loftSamePlane");
}

TEST_CASE("loft: too few profiles, holes and missing regions are refused", "[geometry][loft]") {
    CHECK(refusedWith({square(0)}) == "loftTooFew");
    const LoftProfile ring{{circle({0, 0}, 5), circle({0, 0}, 2)}, {3.5, 0}, atHeight(10)};
    CHECK(refusedWith({square(0), ring}) == "regionHole");
    LoftProfile missing = round(10, 3);
    missing.inside = {50, 50};
    CHECK(refusedWith({square(0), missing}) == "region");
}

TEST_CASE("loft: profiles that make the body cut itself are refused", "[geometry][loft]") {
    // Up and then back down through the first profile.
    const std::string subject = refusedWith({round(0, 5), round(10, 5), round(-10, 3)});
    INFO("subject: " << subject);
    CHECK(subject == "loftFailed");
}
