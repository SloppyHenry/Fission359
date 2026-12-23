// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Cutting patterns of openings and knurling (AP-4.7b, c): exact volumes, valid bodies, unique
// names, and how long the big ones take.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <numbers>
#include <set>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/pattern2d.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

#ifdef NDEBUG
#ifdef __EMSCRIPTEN__
// WebAssembly under Node, several test programs in parallel: the native budget does not apply.
constexpr double kLongestCut = 20.0; // s
#else
constexpr double kLongestCut = 5.0; // s
#endif
#endif

std::uint32_t faceOf(const NamedSolid& solid, const std::string& role) {
    for (const NamedFace& face : solid.faces) {
        if (face.role == role) {
            return face.faceId;
        }
    }
    FAIL("no face " << role);
    return 0;
}

double openArea(const std::vector<PatternCell>& cells) {
    double sum = 0.0;
    for (const PatternCell& cell : cells) {
        sum += openingArea(cell);
    }
    return sum;
}

void checkNames(const NamedSolid& solid, int faces) {
    std::set<std::string> names;
    for (const NamedFace& face : solid.faces) {
        names.insert(face.role);
    }
    CHECK(static_cast<int>(names.size()) == faces);
}

double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

TEST_CASE("perforate: every pattern takes exactly its openings out of a plate",
          "[openings][occt]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid plate = kernel->makeBox(60, 40, 3, {0, 0, 0}, 4.0);
    const SketchFrame frame{{0, 0, 3}, {1, 0, 0}, {0, 1, 0}};
    const AreaLoops area = kernel->faceLoops(plate.solid, faceOf(plate, "top"), frame, 0.005);
    REQUIRE(area.size() == 1);
    for (const OpeningPattern pattern : {OpeningPattern::voronoi, OpeningPattern::honeycomb,
                                         OpeningPattern::circles, OpeningPattern::diamonds}) {
        PerforateSpec spec;
        spec.frame = frame;
        spec.cells = patternOpenings(area, {pattern, 8.0, 1.6, 3.0, 1});
        INFO("pattern " << static_cast<int>(pattern));
        REQUIRE(spec.cells.size() > 10);
        const NamedSolid through = kernel->perforate(plate, spec);
        const SolidReport report = kernel->measure(through.solid);
        CHECK(report.valid);
        const double before = kernel->measure(plate.solid).volume;
        CHECK(report.volume == Approx(before - 3.0 * openArea(spec.cells)).epsilon(1e-7));
        checkNames(through, report.faces);

        spec.depth = 1.0; // blind: every opening has a floor
        const NamedSolid blind = kernel->perforate(plate, spec);
        CHECK(kernel->measure(blind.solid).volume ==
              Approx(before - openArea(spec.cells)).epsilon(1e-7));
        CHECK(blind.faces.size() == through.faces.size() + spec.cells.size());
    }
}

TEST_CASE("perforate: only the wall behind the face is opened, not the far side",
          "[openings][occt]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid box = kernel->makeBox(40, 40, 30, {0, 0, 0}, 0.0);
    const NamedSolid hollow = kernel->hollow(box, {}, 2.0, false, "inner");
    const SketchFrame frame{{0, 0, 30}, {1, 0, 0}, {0, 1, 0}};
    PerforateSpec spec;
    spec.frame = frame;
    spec.cells =
        patternOpenings(kernel->faceLoops(hollow.solid, faceOf(hollow, "top"), frame, 0.01),
                        {OpeningPattern::honeycomb, 8.0, 2.0, 4.0, 1});
    const NamedSolid made = kernel->perforate(hollow, spec);
    const double before = kernel->measure(hollow.solid).volume;
    CHECK(kernel->measure(made.solid).volume ==
          Approx(before - 2.0 * openArea(spec.cells)).epsilon(1e-7));
}

TEST_CASE("perforate: 200 Voronoi cells in the time a person waits, and it can be stopped",
          "[openings][occt][performance]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid lid = kernel->makeCylinder(60.0, 3.0, {0, 0, 0});
    const SketchFrame frame{{0, 0, 3}, {1, 0, 0}, {0, 1, 0}};
    const AreaLoops area = kernel->faceLoops(lid.solid, faceOf(lid, "top"), frame, 0.005);
    PerforateSpec spec;
    spec.frame = frame;
    auto start = std::chrono::steady_clock::now();
    spec.cells = patternOpenings(area, {OpeningPattern::voronoi, 8.0, 1.6, 3.0, 1});
    WARN(spec.cells.size() << " cells planned in " << secondsSince(start) << " s");
    REQUIRE(spec.cells.size() > 150);
    start = std::chrono::steady_clock::now();
    const NamedSolid made = kernel->perforate(lid, spec);
    const double cutting = secondsSince(start);
    WARN("cut in " << cutting << " s");
    CHECK(kernel->measure(made.solid).valid);
#ifdef NDEBUG
    CHECK(cutting < kLongestCut);
#endif
    std::atomic<int> asked{0};
    spec.stop = [&asked] { return ++asked > 230; }; // in the middle of the cut
    start = std::chrono::steady_clock::now();
    CHECK_THROWS_AS(kernel->perforate(lid, spec), GeometryError);
    WARN("stopped after " << secondsSince(start) << " s");
}

TEST_CASE("knurl: straight grooves have their exact volume", "[openings][occt]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid knob = kernel->makeCylinder(12.0, 15.0, {3, 4, 5});
    KnurlSpec spec;
    spec.count = 48;
    spec.depth = 0.6;
    const NamedSolid made = kernel->knurl(knob, faceOf(knob, "side"), spec);
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    checkNames(made, report.faces);
    CHECK(report.faces == 2 + 48 * 3);
    // Half the width w of the groove where it meets the circle: w = sqrt(R² - w²) - (R - d).
    const double tip = 12.0 - 0.6;
    const double w = 0.5 * (-tip + std::sqrt(2.0 * 144.0 - tip * tip));
    const double angle = std::asin(w / 12.0);
    const double area = 144.0 * angle - tip * w; // two halves: the slice less the triangle
    CHECK(kernel->measure(knob.solid).volume - report.volume ==
          Approx(48 * 15.0 * area).epsilon(1e-6));
    CHECK(report.boxMin.z == Approx(5.0).margin(1e-5));
}

TEST_CASE("knurl: diamonds", "[openings][occt][performance]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid knob = kernel->makeCylinder(12.0, 15.0, {0, 0, 0});
    KnurlSpec spec;
    spec.count = 36;
    spec.depth = 0.6;
    spec.diamond = true;
    const auto start = std::chrono::steady_clock::now();
    const NamedSolid made = kernel->knurl(knob, faceOf(knob, "side"), spec);
    const double cutting = secondsSince(start);
    WARN("36 x 36 grooves in " << cutting << " s");
#ifdef NDEBUG
    CHECK(cutting < kLongestCut);
#endif
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    CHECK(report.solids == 1);
    checkNames(made, report.faces);
    spec.diamond = false;
    const double straight =
        kernel->measure(knob.solid).volume -
        kernel->measure(kernel->knurl(knob, faceOf(knob, "side"), spec).solid).volume;
    const double taken = kernel->measure(knob.solid).volume - report.volume;
    // Twice the grooves, each a little wider across, less what they share where they cross.
    CHECK(taken > 1.5 * straight);
    CHECK(taken < 2.0 * straight / std::cos(kPi / 6.0));
}

TEST_CASE("knurl: a knob with a flange and a bevel keeps both, a drilled one is cut as well",
          "[openings][occt]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid pin = kernel->makeCylinder(10.0, 10.0, {0, 0, 0});
    const NamedSolid plate = kernel->makeBox(40, 40, 4, {-20, -20, -4}, 0.0);
    const NamedSolid both = kernel->boolean(BooleanOp::merge, pin, {plate}, 0.0);
    const BodySignatures looks = kernel->signatures(both.solid);
    std::uint32_t rim = 0;
    for (const ElementSignature& edge : looks.edges) {
        if (edge.shape == SignatureShape::circle && edge.centroid.z > 9.0) {
            rim = edge.id;
        }
    }
    REQUIRE(rim > 0);
    BlendSpec bevel;
    bevel.kind = BlendKind::chamfer;
    bevel.size = 1.0;
    const NamedSolid knob = kernel->blendEdges(both, {{rim, {}}}, bevel, "bevel");
    KnurlSpec spec;
    spec.count = 24;
    spec.depth = 0.5;
    for (const bool diamond : {false, true}) {
        INFO("diamond " << diamond);
        spec.diamond = diamond;
        const NamedSolid made = kernel->knurl(knob, faceOf(knob, "side"), spec);
        const SolidReport report = kernel->measure(made.solid);
        CHECK(report.valid);
        CHECK(report.solids == 1);
        checkNames(made, report.faces);
        const double taken = kernel->measure(knob.solid).volume - report.volume;
        CHECK(taken > 24 * 9.0 * 0.5 * 0.5 * 0.7);
        CHECK(taken < 2 * 24 * 9.0 * 0.5 * 0.5 * 1.3);
        CHECK(report.boxMax.z == Approx(10.0).margin(1e-5));
    }
    // A hole for a set screw goes through the round face.
    HoleToolSpec hole;
    hole.diameter = 3.0;
    hole.depth = 8.0;
    hole.at = {0, -10, 5};
    hole.up = {0, -1, 0};
    const NamedSolid drilled =
        kernel->boolean(BooleanOp::subtract, knob, {kernel->makeHoleTool(hole)}, 0.0);
    spec.diamond = false;
    const NamedSolid made = kernel->knurl(drilled, faceOf(drilled, "side"), spec);
    CHECK(kernel->measure(made.solid).valid);
    CHECK(kernel->measure(made.solid).volume < kernel->measure(drilled.solid).volume - 50.0);
}

TEST_CASE("perforate: openings over the wall of a cup and over a rib end where the wall ends",
          "[openings][occt]") {
    // A cup upside down, with a rib under its top: cells beside the rib, over it and over the wall.
    const auto kernel = occt::makeKernel();
    const NamedSolid block = kernel->makeBox(60, 60, 20, {0, 0, 0}, 0.0);
    const NamedSolid left = kernel->makeBox(26, 56, 18, {2, 2, 0}, 0.0);
    const NamedSolid right = kernel->makeBox(26, 56, 18, {32, 2, 0}, 0.0);
    const NamedSolid cup = kernel->boolean(BooleanOp::subtract, block, {left, right}, 0.0);
    PerforateSpec spec;
    spec.frame = {{0, 0, 20}, {1, 0, 0}, {0, 1, 0}};
    spec.cells = {{"free", {{15, 30}}, 3.0}, {"rib", {{30, 30}}, 4.0}, {"wall", {{4, 10}}, 3.0}};
    const NamedSolid made = kernel->perforate(cup, spec);
    const SolidReport report = kernel->measure(made.solid);
    CHECK(report.valid);
    checkNames(made, report.faces);
    // Every opening goes 2 mm down and not into the rib or the wall.
    CHECK(kernel->measure(cup.solid).volume - report.volume ==
          Approx(2.0 * kPi * (9.0 + 16.0 + 9.0)).epsilon(0.03));
}

TEST_CASE("knurl: refuses what it cannot hold", "[openings][occt]") {
    const auto kernel = occt::makeKernel();
    const NamedSolid knob = kernel->makeCylinder(12.0, 15.0, {0, 0, 0});
    KnurlSpec spec;
    spec.depth = 2.0;
    try {
        (void)kernel->knurl(knob, faceOf(knob, "side"), spec);
        FAIL("too deep");
    } catch (const GeometryError& error) {
        CHECK(error.subject() == "depth");
        CHECK(error.numbers().at("maxValue") == Approx(0.4 * 2.0 * kPi * 12.0 / 40.0));
    }
    const NamedSolid rounded = kernel->makeBox(20, 20, 10, {0, 0, 0}, 4.0);
    spec.depth = 0.3;
    CHECK_THROWS_AS(kernel->knurl(rounded, faceOf(rounded, "cornerFrontLeft"), spec),
                    GeometryError);
    CHECK_THROWS_AS(kernel->knurl(knob, faceOf(knob, "top"), spec), GeometryError);
}
