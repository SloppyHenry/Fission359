// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The choice of paths for a sweep (AP-2.3f): the chains of a sketch (forks separate them, nothing
// is guessed), and which of them the kernel takes for a profile on the XY plane.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/features/sketch_regions.h"
#include "fission/features/sweep_paths.h"
#include "fission/geo/occt/kernel.h"

using namespace fission::core;
using namespace fission::features;

namespace {

SketchElement line(const std::string& id, SketchPoint a, SketchPoint b, bool construction = false) {
    return SketchElement(id, SketchElementKind::line, {a, b}, construction);
}

SketchResult sketchOn(const char* plane, std::vector<SketchElement> elements) {
    SketchResult result;
    const bool upright = std::string(plane) == "xz";
    result.plane = upright ? SketchPlane({0, 0, 0}, {1, 0, 0}, {0, 0, 1})
                           : SketchPlane({0, 0, 0}, {1, 0, 0}, {0, 1, 0});
    result.data.elements = std::move(elements);
    return result;
}

bool hasChain(const std::vector<SketchChain>& chains, std::vector<std::string> ids, bool closed) {
    std::ranges::sort(ids);
    for (const SketchChain& chain : chains) {
        std::vector<std::string> mine = chain.elements;
        std::ranges::sort(mine);
        if (mine == ids && chain.closed == closed) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("sweep paths: lines that meet end to end are one chain, in any order and direction",
          "[sweep][paths]") {
    const auto chains = sketchChains({line("L1", {0, 0}, {0, 30}), line("L3", {20, 30}, {0, 30}),
                                      line("L2", {20, 30}, {20, 50})});
    REQUIRE(chains.size() == 1);
    CHECK(hasChain(chains, {"L1", "L2", "L3"}, false));
    // The elements follow each other: L1, L3, L2 (or the other way round).
    CHECK((chains[0].elements.front() == "L1" || chains[0].elements.back() == "L1"));
    CHECK(chains[0].elements[1] == "L3");
}

TEST_CASE("sweep paths: a fork ends the chains, nothing is guessed", "[sweep][paths]") {
    // A T: three lines meet at (0, 30).
    const auto chains = sketchChains({line("L1", {0, 0}, {0, 30}), line("L2", {0, 30}, {20, 30}),
                                      line("L3", {0, 30}, {-20, 30})});
    CHECK(chains.size() == 3);
    CHECK(hasChain(chains, {"L1"}, false));
    CHECK(hasChain(chains, {"L2"}, false));
    CHECK(hasChain(chains, {"L3"}, false));
}

TEST_CASE("sweep paths: a loop is a closed chain, a circle too", "[sweep][paths]") {
    const auto square = sketchChains({line("L1", {0, 0}, {10, 0}), line("L2", {10, 0}, {10, 10}),
                                      line("L3", {10, 10}, {0, 10}), line("L4", {0, 10}, {0, 0})});
    REQUIRE(square.size() == 1);
    CHECK(hasChain(square, {"L1", "L2", "L3", "L4"}, true));
    const auto circle =
        sketchChains({SketchElement("C1", SketchElementKind::circle, {{0, 0}, {5, 0}})});
    REQUIRE(circle.size() == 1);
    CHECK(hasChain(circle, {"C1"}, true));
}

TEST_CASE("sweep paths: helper lines and points are no part of a path", "[sweep][paths]") {
    const auto chains = sketchChains({line("L1", {0, 0}, {0, 30}),
                                      line("L2", {0, 30}, {20, 30}, /*construction=*/true),
                                      SketchElement("P1", SketchElementKind::point, {{5, 5}})});
    REQUIRE(chains.size() == 1);
    CHECK(hasChain(chains, {"L1"}, false));
}

TEST_CASE("sweep paths: only chains the kernel takes are offered", "[sweep][paths]") {
    const auto kernel = fission::geo::occt::makeKernel();
    const std::vector<fission::geo::SketchCurve> profile = {
        {fission::geo::SketchCurveKind::circle, {{0, 0}, {5, 0}}}};
    const fission::geo::SketchFrame frame{}; // the XY plane
    const FeatureId good{"good"};
    const FeatureId high{"high"};
    const FeatureId flat{"flat"};
    const FeatureId backwards{"backwards"};
    const FeatureId ring{"ring"};
    const FeatureId fork{"fork"};
    const std::vector<std::pair<FeatureId, SketchResult>> candidates = {
        {good, sketchOn("xz", {line("L1", {0, 0}, {0, 30}), line("L2", {0, 30}, {20, 30})})},
        // wrong plane: starts 5 mm above the profile
        {high, sketchOn("xz", {line("L1", {0, 5}, {0, 30})})},
        // parallel: runs along the plane of the profile
        {flat, sketchOn("xz", {line("L1", {0, 0}, {30, 0})})},
        // drawn the other way round: its last end is in the plane
        {backwards, sketchOn("xz", {line("L1", {0, 30}, {0, 0})})},
        // a closed path through the plane
        {ring,
         sketchOn("xz", {SketchElement("C1", SketchElementKind::circle, {{10, 0}, {20, 0}})})},
        // a fork at the top: the piece from the plane up to the fork is a chain of its own
        {fork, sketchOn("xz", {line("L1", {0, 0}, {0, 30}), line("L2", {0, 30}, {20, 30}),
                               line("L3", {0, 30}, {-20, 30})})}};
    const auto options = sweepPathOptions(*kernel, profile, {0, 0}, frame, candidates);
    const auto count = [&](const FeatureId& sketch) {
        return std::ranges::count_if(options,
                                     [&](const SweepPathOption& o) { return o.sketch == sketch; });
    };
    CHECK(count(good) == 1);
    CHECK(count(high) == 0);
    CHECK(count(flat) == 0);
    CHECK(count(backwards) == 1);
    CHECK(count(ring) == 1);
    CHECK(count(fork) == 1); // only the piece that starts in the plane
    for (const SweepPathOption& option : options) {
        if (option.sketch == good) {
            CHECK(option.elements.size() == 2);
            CHECK_FALSE(option.closed);
        }
        if (option.sketch == ring) {
            CHECK(option.closed);
        }
        if (option.sketch == fork) {
            CHECK(option.elements == std::vector<std::string>{"L1"});
        }
    }
}
