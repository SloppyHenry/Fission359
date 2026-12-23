// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Patterns of openings (AP-4.7a): webs and margins hold, the same seed gives the same pattern.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <numbers>
#include <set>

#include "fission/geo/pattern2d.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

AreaLoops rectangle(double width, double depth) {
    return {{{0, 0}, {width, 0}, {width, depth}, {0, depth}}};
}

std::vector<Point2d> circle(Point2d middle, double radius, int points) {
    std::vector<Point2d> loop;
    for (int i = 0; i < points; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / points;
        loop.push_back({middle.x + radius * std::cos(angle), middle.y + radius * std::sin(angle)});
    }
    return loop;
}

void checkWebs(const std::vector<PatternCell>& cells, const AreaLoops& area,
               const OpeningSpec& spec) {
    std::set<std::string> names;
    double web = 1e9;
    double edge = 1e9;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        names.insert(cells[i].name);
        CHECK(cells[i].radius >= 0.5 * spec.web - 1e-12);
        edge = std::min(edge, webToEdge(cells[i], area));
        for (std::size_t k = i + 1; k < cells.size(); ++k) {
            web = std::min(web, webBetween(cells[i], cells[k]));
        }
    }
    CHECK(names.size() == cells.size());
    CHECK(web >= spec.web - 1e-6);
    CHECK(edge >= spec.margin - 1e-6);
}

} // namespace

TEST_CASE("openings: every web and margin holds in every pattern and on every area",
          "[pattern2d]") {
    const AreaLoops plate = rectangle(80, 50);
    AreaLoops ring{circle({0, 0}, 35, 200)};
    ring.push_back(circle({5, 3}, 9, 90));
    const AreaLoops corner{{{0, 0}, {60, 0}, {60, 20}, {20, 20}, {20, 60}, {0, 60}}};
    for (const OpeningPattern pattern : {OpeningPattern::voronoi, OpeningPattern::honeycomb,
                                         OpeningPattern::circles, OpeningPattern::diamonds}) {
        for (const AreaLoops& area : {plate, ring, corner}) {
            for (const double web : {0.8, 2.0}) {
                const OpeningSpec spec{pattern, 7.0, web, 2.5, 4};
                const std::vector<PatternCell> cells = patternOpenings(area, spec);
                INFO("pattern " << static_cast<int>(pattern) << ", web " << web);
                CHECK(cells.size() > 10);
                CHECK(cells.size() <= expectedOpenings(area, spec) * 5 / 4 + 4);
                checkWebs(cells, area, spec);
            }
        }
    }
}

TEST_CASE("openings: sides on one line do not count as crossing", "[pattern2d]") {
    // The sides of diamonds and honeycombs lie on common lines; with rounding (fused arithmetic on
    // arm64) they once counted as crossing, and openings far apart as overlapping.
    const AreaLoops plate = rectangle(80, 50);
    for (const OpeningPattern pattern : {OpeningPattern::honeycomb, OpeningPattern::diamonds}) {
        for (const double size : {5.0, 7.0, 8.0, 9.3}) {
            for (const double web : {0.8, 1.2, 2.0}) {
                const OpeningSpec spec{pattern, size, web, 2.5, 4};
                INFO("pattern " << static_cast<int>(pattern) << ", size " << size << ", web "
                                << web);
                checkWebs(patternOpenings(plate, spec), plate, spec);
            }
        }
    }
    // Segments that really cross still do.
    const PatternCell flat{"a", {{0, 0}, {10, 0}}, 0.0};
    const PatternCell upright{"b", {{5, -5}, {5, 5}}, 0.0};
    CHECK(webBetween(flat, upright) == 0.0);
}

TEST_CASE("openings: the seed decides the Voronoi pattern, nothing else does", "[pattern2d]") {
    const AreaLoops plate = rectangle(60, 40);
    OpeningSpec spec;
    const std::vector<PatternCell> first = patternOpenings(plate, spec);
    const std::vector<PatternCell> again = patternOpenings(plate, spec);
    REQUIRE(first.size() == again.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(first[i].core == again[i].core);
    }
    spec.seed = 2;
    const std::vector<PatternCell> other = patternOpenings(plate, spec);
    REQUIRE_FALSE(other.empty());
    CHECK(other.front().core != first.front().core);
}

TEST_CASE("openings: sizes of the regular patterns", "[pattern2d]") {
    const AreaLoops plate = rectangle(200, 200);
    OpeningSpec spec{OpeningPattern::circles, 10.0, 2.0, 3.0, 1};
    const std::vector<PatternCell> circles = patternOpenings(plate, spec);
    REQUIRE_FALSE(circles.empty());
    CHECK(circles.front().core.size() == 1);
    CHECK(openingArea(circles.front()) == Approx(std::numbers::pi * 16.0));

    spec.pattern = OpeningPattern::honeycomb;
    double largest = 0.0;
    for (const PatternCell& cell : patternOpenings(plate, spec)) {
        largest = std::max(largest, openingArea(cell));
    }
    // A hexagon 8 mm across flats, its corners rounded with 1 mm.
    const double tan30 = std::tan(std::numbers::pi / 6.0);
    CHECK(largest == Approx(6.0 * tan30 * 16.0 - (6.0 * tan30 - std::numbers::pi)).epsilon(1e-9));
}

TEST_CASE("openings: too small an area has none, and a stop is heard", "[pattern2d]") {
    CHECK(patternOpenings(rectangle(5, 5), OpeningSpec{}).empty());
    CHECK(patternOpenings({}, OpeningSpec{}).empty());
    CHECK(patternOpenings(rectangle(80, 50), OpeningSpec{}, [] { return true; }).empty());
}
