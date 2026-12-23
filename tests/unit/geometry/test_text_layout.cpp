// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where the letters of a text stand (AP-4.4a), checked with numbers.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

#include "fission/geo/text_layout.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

using Advances = std::vector<std::vector<double>>;

// The middle of a letter: half its width along its own direction.
Point2d middleOf(const GlyphPlace& place, double advance) {
    const double angle = place.degrees * std::numbers::pi / 180.0;
    return {place.at.x + advance / 2.0 * std::cos(angle),
            place.at.y + advance / 2.0 * std::sin(angle)};
}

} // namespace

TEST_CASE("text layout: one line, its middle at zero", "[geometry][text-layout]") {
    const auto places = layOutText({{4.0, 6.0, 2.0}}, {});
    REQUIRE(places);
    REQUIRE(places->size() == 3);
    CHECK((*places)[0].at.x == Approx(-6.0));
    CHECK((*places)[1].at.x == Approx(-2.0));
    CHECK((*places)[2].at.x == Approx(4.0));
    for (const GlyphPlace& place : *places) {
        CHECK(place.at.y == Approx(0.0).margin(1e-12));
        CHECK(place.degrees == 0.0);
    }
}

TEST_CASE("text layout: spacing goes between the letters, not behind the last one",
          "[geometry][text-layout]") {
    TextLayoutSpec spec;
    spec.letterSpacing = 1.0;
    const auto places = layOutText({{4.0, 6.0, 2.0}}, spec); // 14 mm wide
    REQUIRE(places);
    CHECK((*places)[0].at.x == Approx(-7.0));
    CHECK((*places)[1].at.x == Approx(-2.0));
    CHECK((*places)[2].at.x == Approx(5.0));
}

TEST_CASE("text layout: lines go down and are aligned to the longest", "[geometry][text-layout]") {
    const Advances lines{{5.0, 5.0}, {}, {4.0}};
    for (const auto& [align, start] :
         {std::pair{TextAlign::left, -5.0}, {TextAlign::centre, -2.0}, {TextAlign::right, 1.0}}) {
        TextLayoutSpec spec;
        spec.align = align;
        spec.lineHeight = 8.0;
        const auto places = layOutText(lines, spec);
        REQUIRE(places);
        REQUIRE(places->size() == 3); // the empty line only takes room
        CHECK(places->front().at.x == Approx(-5.0));
        CHECK(places->back().at.x == Approx(start));
        CHECK(places->back().at.y == Approx(-16.0));
        CHECK(places->back().line == 2);
        CHECK(places->back().column == 0);
    }
}

TEST_CASE("text layout: a bent line lies on its circle", "[geometry][text-layout]") {
    const Advances lines{{10.0, 10.0, 10.0}, {10.0}};
    for (const double bend : {90.0, -90.0}) {
        CAPTURE(bend);
        TextLayoutSpec spec;
        spec.bend = bend;
        spec.lineHeight = 5.0;
        const auto places = layOutText(lines, spec);
        REQUIRE(places);
        const double radius = 30.0 / (std::numbers::pi / 2.0);
        const double side = bend > 0.0 ? 1.0 : -1.0;
        const Point2d centre{0.0, -side * radius};
        for (std::size_t i = 0; i < 4; ++i) {
            const Point2d middle = middleOf((*places)[i], 10.0);
            CHECK(std::hypot(middle.x - centre.x, middle.y - centre.y) ==
                  Approx(i < 3 ? radius : radius - side * 5.0));
        }
        // 10 mm of a 30 mm line that bends by 90 degrees: 30 degrees from letter to letter.
        CHECK((*places)[0].degrees == Approx(side * 30.0));
        CHECK((*places)[1].degrees == Approx(0.0).margin(1e-9));
        CHECK((*places)[2].degrees == Approx(-side * 30.0));
        CHECK(middleOf((*places)[1], 10.0).y == Approx(0.0).margin(1e-9));
        CHECK(middleOf((*places)[3], 10.0).y == Approx(-5.0));
    }
}

TEST_CASE("text layout: a bend that leaves no room is refused", "[geometry][text-layout]") {
    TextLayoutSpec spec;
    spec.bend = 341.0;
    CHECK_FALSE(layOutText({{10.0}}, spec));
    spec.bend = 300.0; // the radius is 1.9 mm: the second line would be beyond the middle
    spec.lineHeight = 5.0;
    CHECK_FALSE(layOutText({{10.0}, {10.0}}, spec));
    CHECK(layOutText({{10.0}}, spec));
    spec.bend = -300.0; // the other way the lines get longer
    CHECK(layOutText({{10.0}, {10.0}}, spec));
    CHECK_FALSE(layOutText({{std::nan("")}}, {}));
    CHECK(layOutText({}, {})->empty());
}

TEST_CASE("text layout: along a path", "[geometry][text-layout]") {
    // 20 mm to the right, then 20 mm up.
    const std::vector<Point2d> corner{{0, 0}, {20, 0}, {20, 20}};
    TextLayoutSpec spec;
    spec.align = TextAlign::left;
    spec.lineHeight = 3.0;
    auto places = layOutTextOnPath({{4.0}, {4.0}}, spec, corner);
    REQUIRE(places);
    CHECK((*places)[0].at.x == Approx(0.0).margin(1e-9));
    CHECK((*places)[0].at.y == Approx(0.0).margin(1e-9));
    CHECK((*places)[1].at.y == Approx(-3.0)); // on the right side of the way
    spec.align = TextAlign::right;
    places = layOutTextOnPath({{4.0}, {4.0}}, spec, corner);
    REQUIRE(places);
    CHECK((*places)[0].degrees == Approx(90.0));
    CHECK((*places)[0].at.x == Approx(20.0));
    CHECK((*places)[0].at.y == Approx(16.0));
    CHECK((*places)[1].at.x == Approx(23.0));
    spec.align = TextAlign::centre; // across the corner
    places = layOutTextOnPath({{4.0}}, spec, corner);
    REQUIRE(places);
    CHECK((*places)[0].degrees == Approx(45.0));

    CHECK_FALSE(layOutTextOnPath({{41.0}}, spec, corner)); // longer than the way
    CHECK_FALSE(layOutTextOnPath({{1.0}}, spec, {}));
    CHECK_FALSE(layOutTextOnPath({{1.0}}, spec, {{1, 1}, {1, 1}}));
}

TEST_CASE("text layout: a circle as a path is the same as a bend", "[geometry][text-layout]") {
    constexpr double kRadius = 20.0;
    std::vector<Point2d> arch; // half a circle from the left over the top to the right
    for (int i = 0; i <= 2000; ++i) {
        const double angle = std::numbers::pi * (1.0 - i / 2000.0);
        arch.push_back({kRadius * std::cos(angle), kRadius * std::sin(angle) - kRadius});
    }
    const Advances line{{5.0, 3.0, 7.0, 4.0}};
    TextLayoutSpec spec;
    const auto along = layOutTextOnPath(line, spec, arch);
    spec.bend = 19.0 / kRadius * 180.0 / std::numbers::pi;
    const auto bent = layOutText(line, spec);
    REQUIRE(along);
    REQUIRE(bent);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK((*along)[i].at.x == Approx((*bent)[i].at.x).margin(1e-3));
        CHECK((*along)[i].at.y == Approx((*bent)[i].at.y).margin(1e-3));
        CHECK((*along)[i].degrees == Approx((*bent)[i].degrees).margin(1e-2));
    }
}

TEST_CASE("text layout: the words for the alignment", "[geometry][text-layout]") {
    CHECK(parseTextAlign("left") == TextAlign::left);
    CHECK(parseTextAlign("centre") == TextAlign::centre);
    CHECK(parseTextAlign("right") == TextAlign::right);
    CHECK_FALSE(parseTextAlign("middle"));
}
