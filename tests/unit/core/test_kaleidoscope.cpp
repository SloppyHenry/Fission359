// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The data of the kaleidoscope mode (AP-4.9a): the setting of a sketch, the derived copies (a pure
// function), turning a point back into the first segment.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/core/kaleidoscope.h"
#include "fission/core/sketch.h"

using Catch::Approx;
using namespace fission::core;

namespace {

constexpr double kPi = std::numbers::pi;

SketchData withLine(int n, bool mirror) {
    SketchData sketch;
    // One line in the first segment: from (10, 2) to (20, 4).
    const std::string id = sketch.allocateId(SketchElementKind::line);
    sketch.elements.push_back({id, SketchElementKind::line, {{10.0, 2.0}, {20.0, 4.0}}});
    sketch.kaleidoscope = SketchKaleidoscope{n, mirror, {0.0, 0.0}};
    return sketch;
}

double angleOf(const SketchPoint& p, const SketchPoint& centre = {}) {
    return std::atan2(p.v - centre.v, p.u - centre.u);
}

} // namespace

TEST_CASE("kaleidoscope: n = 6 gives five copies turned by 60 degrees", "[kaleidoscope]") {
    const SketchData sketch = withLine(6, false);
    const std::vector<SketchElement> copies = kaleidoscopeCopies(sketch);
    REQUIRE(copies.size() == 5);
    const SketchElement& first = sketch.elements.front();
    for (int k = 1; k <= 5; ++k) {
        const SketchElement& copy = copies[static_cast<std::size_t>(k - 1)];
        CHECK(copy.id == "L1@" + std::to_string(k));
        REQUIRE(copy.points.size() == 2);
        for (std::size_t p = 0; p < 2; ++p) {
            // The same distance from the centre, turned by k * 60 degrees.
            CHECK(std::hypot(copy.points[p].u, copy.points[p].v) ==
                  Approx(std::hypot(first.points[p].u, first.points[p].v)));
            double turned = angleOf(copy.points[p]) - angleOf(first.points[p]);
            turned = std::fmod(turned + 4.0 * kPi, 2.0 * kPi);
            CHECK(turned == Approx(k * kPi / 3.0));
        }
    }
}

TEST_CASE("kaleidoscope: mirrored doubles the segments", "[kaleidoscope]") {
    const SketchData sketch = withLine(6, true);
    const std::vector<SketchElement> copies = kaleidoscopeCopies(sketch);
    REQUIRE(copies.size() == 11);
    // Copy 1 is the mirror image at the u axis (turn 0): v changes sign.
    CHECK(copies[0].id == "L1@0m");
    CHECK(copies[1].id == "L1@1"); // the same id as without mirroring
    CHECK(copies[2].id == "L1@1m");
    CHECK(copies[0].points[0].u == Approx(10.0));
    CHECK(copies[0].points[0].v == Approx(-2.0));
    // Copy 2 is the original turned by 60 degrees, copy 3 its mirror image at the turned line.
    CHECK(angleOf(copies[1].points[0]) == Approx(angleOf({10.0, 2.0}) + kPi / 3.0));
    CHECK(angleOf(copies[2].points[0]) == Approx(angleOf({10.0, -2.0}) + kPi / 3.0));
    // The copy ids are unique.
    std::set<std::string> ids;
    for (const SketchElement& copy : copies) {
        ids.insert(copy.id);
    }
    CHECK(ids.size() == copies.size());
}

TEST_CASE("kaleidoscope: a centre away from the origin, arcs keep counter-clockwise",
          "[kaleidoscope]") {
    SketchData sketch;
    const std::string id = sketch.allocateId(SketchElementKind::arc);
    // A quarter arc about (5, 0): from (8, 0) to (5, 3), counter-clockwise.
    sketch.elements.push_back({id, SketchElementKind::arc, {{5.0, 0.0}, {8.0, 0.0}, {5.0, 3.0}}});
    sketch.kaleidoscope = SketchKaleidoscope{4, true, {1.0, 1.0}};
    const std::vector<SketchElement> copies = kaleidoscopeCopies(sketch);
    REQUIRE(copies.size() == 7);
    // Copy 1 is mirrored: its start and end swapped, so that it still runs counter-clockwise.
    const SketchElement& mirrored = copies[0];
    CHECK(mirrored.points[1].u == Approx(5.0)); // the old end, mirrored at v = 1: (5, 3) -> (5, -1)
    CHECK(mirrored.points[1].v == Approx(-1.0));
    CHECK(mirrored.points[2].u == Approx(8.0)); // the old start: (8, 0) -> (8, 2)
    CHECK(mirrored.points[2].v == Approx(2.0));
    const auto sense = [](const SketchElement& arc) {
        const SketchPoint& m = arc.points[0];
        const double a = angleOf(arc.points[1], m);
        const double b = angleOf(arc.points[2], m);
        return std::fmod(b - a + 4.0 * kPi, 2.0 * kPi); // counter-clockwise sweep
    };
    for (const SketchElement& copy : copies) {
        CHECK(sense(copy) == Approx(kPi / 2.0)); // a quarter, whatever the copy
    }
}

TEST_CASE("kaleidoscope: off, empty and unusable give no copies", "[kaleidoscope]") {
    SketchData off = withLine(6, false);
    off.kaleidoscope.reset();
    CHECK(kaleidoscopeCopies(off).empty());
    CHECK(kaleidoscopeElements(off).size() == 1);

    SketchData empty;
    empty.kaleidoscope = SketchKaleidoscope{6, false, {}};
    CHECK(kaleidoscopeCopies(empty).empty());

    for (const int n : {0, 1, 33, -3}) {
        SketchData bad = withLine(n, false);
        CHECK(kaleidoscopeCopies(bad).empty());
        CHECK_FALSE(bad.consistent());
    }
    SketchData nan = withLine(6, false);
    nan.kaleidoscope->centre.u = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(nan.consistent());
    CHECK(withLine(2, false).consistent());
    CHECK(withLine(32, true).consistent());
    CHECK(kaleidoscopeElements(withLine(6, true)).size() == 12);
}

TEST_CASE("kaleidoscope: the setting is part of the fingerprint", "[kaleidoscope]") {
    const SketchData a = withLine(6, false);
    SketchData b = withLine(6, false);
    CHECK(a.fingerprint() == b.fingerprint());
    b.kaleidoscope->n = 5;
    CHECK(a.fingerprint() != b.fingerprint());
    b = withLine(6, true);
    CHECK(a.fingerprint() != b.fingerprint());
    b = withLine(6, false);
    b.kaleidoscope->centre.v = 1.0;
    CHECK(a.fingerprint() != b.fingerprint());
    b.kaleidoscope.reset();
    CHECK(a.fingerprint() != b.fingerprint());
}

TEST_CASE("kaleidoscope: a point outside the first segment is turned back into it",
          "[kaleidoscope]") {
    const SketchKaleidoscope six{6, false, {0.0, 0.0}};
    // 70 degrees is in the second turn (60 to 120): back to 10 degrees, same distance.
    const SketchPoint at70{10.0 * std::cos(70.0 * kPi / 180.0),
                           10.0 * std::sin(70.0 * kPi / 180.0)};
    const SketchPoint folded = kaleidoscopeFold(six, at70);
    CHECK(std::hypot(folded.u, folded.v) == Approx(10.0));
    CHECK(angleOf(folded) == Approx(10.0 * kPi / 180.0));
    // A point that is inside stays where it is; the centre stays.
    const SketchPoint inside{10.0, 2.0};
    CHECK(kaleidoscopeFold(six, inside).u == Approx(10.0));
    CHECK(kaleidoscopeFold(six, inside).v == Approx(2.0));
    CHECK(kaleidoscopeFold(six, {0.0, 0.0}) == SketchPoint{0.0, 0.0});

    // Mirrored: a segment is 30 degrees and a turn holds two of them (0 to 60).
    const SketchKaleidoscope mirrored{6, true, {0.0, 0.0}};
    const SketchPoint at50{10.0 * std::cos(50.0 * kPi / 180.0),
                           10.0 * std::sin(50.0 * kPi / 180.0)};
    // 50 degrees is past 30, so it folds to 60 - 50 = 10 degrees.
    CHECK(angleOf(kaleidoscopeFold(mirrored, at50)) == Approx(10.0 * kPi / 180.0));
    // The result lies in the first segment (0 to 30 degrees) and is a fixed point of the fold.
    const SketchPoint again = kaleidoscopeFold(mirrored, kaleidoscopeFold(mirrored, at50));
    CHECK(angleOf(again) == Approx(10.0 * kPi / 180.0));
}

TEST_CASE("kaleidoscope: copies in the same place count once", "[kaleidoscope]") {
    SketchData sketch;
    sketch.kaleidoscope = SketchKaleidoscope{6, true, {3.0, 1.0}};
    const auto add = [&](SketchElementKind kind, std::vector<SketchPoint> points) {
        sketch.elements.push_back({sketch.allocateId(kind), kind, std::move(points)});
    };
    add(SketchElementKind::circle, {{3.0, 1.0}, {8.0, 1.0}}); // about the centre: only itself
    add(SketchElementKind::line, {{5.0, 1.0}, {9.0, 1.0}});   // on the border: six, not twelve
    add(SketchElementKind::circle, {{9.0, 2.0}, {9.5, 2.0}}); // anywhere: all twelve
    std::set<std::string> ids;
    for (const SketchElement& element : kaleidoscopeElements(sketch)) {
        ids.insert(element.id);
    }
    CHECK(ids.size() == 1 + 6 + 12);
    CHECK(ids.contains("L1@5"));
    CHECK_FALSE(ids.contains("L1@0m")); // the turned copies are the ones that stay
    CHECK(ids.contains("C2@5m"));
}

TEST_CASE("kaleidoscope: points on a border stay when they are folded", "[kaleidoscope]") {
    for (const bool mirror : {false, true}) {
        const SketchKaleidoscope mode{6, mirror, {2.0, 3.0}};
        const double width = kaleidoscopeSegmentWidth(mode);
        for (const double radius : {0.5, 10.0, 180.0}) {
            for (const double off : {-1e-9, 0.0, 1e-9}) {
                const SketchPoint second{2.0 + radius * std::cos(width) - off * std::sin(width),
                                         3.0 + radius * std::sin(width) + off * std::cos(width)};
                CHECK(kaleidoscopeFold(mode, second) == second);
                const SketchPoint first{2.0 + radius, 3.0 + off};
                CHECK(kaleidoscopeFold(mode, first) == first);
            }
        }
    }
}

TEST_CASE("kaleidoscope: 200 curves in 12 mirrored segments follow in under 50 ms",
          "[kaleidoscope][performance]") {
    SketchData sketch;
    sketch.kaleidoscope = SketchKaleidoscope{12, true, {}};
    for (int i = 0; i < 200; ++i) {
        const double r = 10.0 + 0.4 * i;
        const std::string id = sketch.allocateId(SketchElementKind::line);
        sketch.elements.push_back({id, SketchElementKind::line, {{r, 0.5}, {r + 0.3, 1.0}}});
    }
    double best = 1e9;
    std::size_t count = 0;
    for (int run = 0; run < 5; ++run) {
        const auto begin = std::chrono::steady_clock::now();
        count = kaleidoscopeElements(sketch).size();
        const std::chrono::duration<double, std::milli> took =
            std::chrono::steady_clock::now() - begin;
        best = std::min(best, took.count());
    }
    CHECK(count == 200 * 24);
    UNSCOPED_INFO("best of 5: " << best << " ms");
#ifdef NDEBUG // the budget is for the program as people get it
    CHECK(best < 50.0);
#else
    CHECK(best < 1000.0);
#endif
}
