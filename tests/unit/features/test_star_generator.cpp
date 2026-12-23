// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The star generator (AP-4.8b): golden values and the property test of all generators.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>
#include <numbers>
#include <string>

#include "fission/core/document.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;

namespace {

struct Made {
    geo::SolidReport report;
    std::vector<std::string> roles;
    std::optional<core::FeatureIssue> issue;
};

Made star(const std::map<std::string, std::string>& values) {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    core::Document document;
    core::FeatureDraft draft = core::defaultDraft(*registry.find("starGenerator"));
    for (const auto& [name, value] : values) {
        draft.params[name].expression = value;
    }
    document.addFeature(std::move(draft));
    const auto kernel = geo::occt::makeKernel();
    core::RecomputeCache cache;
    const auto result = core::recompute(document, registry, *kernel, cache);
    REQUIRE(result);
    Made made;
    made.issue = result->features.front().issue;
    if (!made.issue) {
        const auto& body = result->bodies.begin()->second;
        made.report = kernel->measure(body.solid);
        for (const core::BodyFace& face : body.faces) {
            made.roles.push_back(face.name);
        }
    }
    return made;
}

} // namespace

TEST_CASE("star generator: the star of flow C has the asked sizes") {
    const Made made = star({}); // 8 points, 70, 35, 6, pointed
    REQUIRE_FALSE(made.issue);
    CHECK(made.report.valid);
    CHECK(made.report.boxMax.y - made.report.boxMin.y == Approx(70.0).margin(1e-6));
    CHECK(made.report.boxMax.x - made.report.boxMin.x == Approx(70.0).margin(1e-6));
    CHECK(made.report.boxMin.z == Approx(0.0).margin(1e-6));
    CHECK(made.report.boxMax.z == Approx(6.0).margin(1e-6));
    CHECK(made.report.faces == 1 + 5 * 8); // the bottom, and three sides and two roofs a point
    CHECK(made.roles.size() == 41);
}

TEST_CASE("star generator: flat and pointed stars have the volume of their outline") {
    const Made flat = star({{"tapered", "0"}});
    const Made pointed = star({{"tapered", "1"}});
    REQUIRE_FALSE(flat.issue);
    REQUIRE_FALSE(pointed.issue);
    const double outline = flat.report.volume / 6.0;
    // A pointed star is a slab of the rim's height with a pyramid on top. The pyramid stands on the
    // star as it is without the roundings, so it holds a little more than one on the outline.
    const double rim = 1.5;
    const double least = outline * (rim + (6.0 - rim) / 3.0);
    CHECK(pointed.report.volume > least);
    CHECK(pointed.report.volume < 1.02 * least);
    CHECK(flat.report.faces == 2 + 3 * 8);
    // The sides touch the roundings instead of running to the middle of the tip: a little more
    // than the star with 2 n straight lines between its notches and its tips.
    const double sharp = 8.0 * 35.0 * 17.5 * std::sin(std::numbers::pi / 8.0);
    CHECK(outline > sharp);
    CHECK(outline < 1.05 * sharp);
}

TEST_CASE("star generator: an inner diameter that is too large names the largest that works") {
    const Made made = star({{"innerDiameter", "80"}});
    REQUIRE(made.issue);
    CHECK(made.issue->subject == "innerDiameter");
    CHECK(made.issue->numbers.at("maxValue") == Approx(59.5));
}

TEST_CASE("star generator: every star inside the limits can be printed", "[property]") {
    tests::checkGenerator("starGenerator");
}
