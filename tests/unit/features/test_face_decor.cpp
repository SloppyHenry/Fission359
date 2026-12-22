// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The steps "perforate" and "knurl" (AP-4.7b, c) in the recipe: they follow the body, refuse thin
// bars with the value that works, and what they make can be printed (the print check is green).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

#include "fission/analysis/printcheck.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;
namespace geo = fission::geo;
namespace analysis = fission::analysis;

namespace {

using Values = std::map<std::string, std::string>;

struct Decorated {
    RefWorld world;
    core::FeatureId base;
    core::FeatureId step;
    core::RecomputeResult result;

    const core::FeatureState& state() { return *result.state(step); }
    geo::SolidReport report(const core::FeatureId& of) {
        return world.kernel->measure(result.bodies.at(world.bodyOf(of)).solid);
    }
    void set(const char* name, const char* text) {
        REQUIRE(world.document.setFeatureValue(step, name, text));
        result = world.run();
    }
};

std::string faceEnding(Decorated& d, const std::string& suffix) {
    for (const core::NamedLook& face : d.world.looksOf(d.result, d.base).faces) {
        if (face.name.ends_with(suffix)) {
            return face.name;
        }
    }
    FAIL("no face ending in " << suffix);
    return {};
}

void decorate(Decorated& d, const char* type, const std::string& suffix, const Values& values,
              const Values& words) {
    d.result = d.world.run();
    core::FeatureDraft draft = core::defaultDraft(*d.world.registry.find(type));
    draft.inputs = {d.world.bodyOf(d.base)};
    draft.refs["face"] = {
        d.world.pick(d.result, d.base, core::ElementKind::face, faceEnding(d, suffix))};
    for (const auto& [name, text] : values) {
        draft.params.at(name).expression = text;
    }
    for (const auto& [name, word] : words) {
        draft.texts[name] = word;
    }
    d.step = *d.world.document.addFeature(std::move(draft));
    d.result = d.world.run();
}

// The check of the program itself, on the mesh of the export "Normal".
void checkPrintable(Decorated& d) {
    const geo::TriangleMesh mesh = d.world.kernel->tessellate(
        d.result.bodies.at(d.world.bodyOf(d.step)).solid, geo::TessellationParams{});
    const auto report = analysis::checkPrintability(mesh, {});
    REQUIRE(report);
    for (const analysis::Finding& finding : report->findings) {
        UNSCOPED_INFO("finding " << static_cast<int>(finding.code) << " value " << finding.value
                                 << " at " << finding.where.x << ", " << finding.where.y << ", "
                                 << finding.where.z << ", " << finding.count << " triangles");
    }
    CHECK(report->traffic == analysis::Traffic::green);
}

} // namespace

TEST_CASE("perforate step: a Voronoi lid can be printed and follows the body",
          "[features][facedecor]") {
    Decorated d;
    d.base = d.world.add("cylinder", {{"radius", "30"}, {"height", "3"}});
    decorate(d, "perforate", "/cylinder/top", {}, {});
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    const geo::SolidReport lid = d.report(d.step);
    CHECK(lid.valid);
    CHECK(lid.solids == 1);
    checkPrintable(d);

    // The same seed gives the same body, another one another body.
    const double volume = lid.volume;
    CHECK(volume < 0.8 * d.report(d.base).volume);
    d.set("seed", "2");
    CHECK(d.report(d.step).volume != volume);
    d.set("seed", "1");
    CHECK(d.report(d.step).volume == volume);

    // Twice as thick: through all the same, the same openings.
    REQUIRE(d.world.document.setFeatureValue(d.base, "height", "6"));
    d.result = d.world.run();
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    CHECK(d.report(d.step).volume == Approx(2.0 * volume).epsilon(1e-7));
}

TEST_CASE("perforate step: bars thinner than the printer can do are refused with the value that "
          "works",
          "[features][facedecor]") {
    Decorated d;
    d.base = d.world.add("box", {{"width", "60"}, {"depth", "40"}, {"height", "3"}});
    decorate(d, "perforate", "/box/top", {{"web", "0.5"}}, {{"pattern", "honeycomb"}});
    REQUIRE(d.state().status == core::FeatureStatus::error);
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "web");
    CHECK(d.state().issue->numbers.at("minValue") == Approx(0.8));
    d.set("web", "0.8");
    CHECK(d.state().status == core::FeatureStatus::ok);

    d.set("margin", "0.2");
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "margin");
    d.set("margin", "3");
    d.set("cellSize", "1");
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "cellSize");
    CHECK(d.state().issue->numbers.at("minValue") == Approx(2.0));
    // As many as fit are not always reasonable: from this size on it works.
    d.set("minWeb", "0.1");
    d.set("web", "0.1");
    d.set("cellSize", "0.7");
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "tooManyOpenings");
    const double works = d.state().issue->numbers.at("minValue");
    CHECK(works > 1.0);
    CHECK(works < 2.0);
    d.set("cellSize", "100");
    d.set("margin", "21");
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "noOpenings");
}

TEST_CASE("perforate step: a depth leaves a floor, a later step still finds its face",
          "[features][facedecor]") {
    Decorated d;
    d.base = d.world.add("box", {{"width", "40"}, {"depth", "40"}, {"height", "10"}});
    decorate(d, "perforate", "/box/top", {{"depth", "2"}},
             {{"pattern", "circles"}, {"cutThrough", "depth"}});
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    CHECK(d.report(d.step).boxMin.z == Approx(0.0).margin(1e-6));
    CHECK(d.report(d.step).volume > 40.0 * 40.0 * 8.0);

    core::FeatureDraft push = core::defaultDraft(*d.world.registry.find("pushFace"));
    push.inputs = {d.world.bodyOf(d.step)};
    push.refs["face"] = {
        d.world.pick(d.result, d.step, core::ElementKind::face, faceEnding(d, "/box/right"))};
    push.params.at("distance").expression = "5";
    const core::FeatureId pushed = *d.world.document.addFeature(std::move(push));
    d.result = d.world.run();
    CHECK(d.result.state(pushed)->status == core::FeatureStatus::ok);
}

TEST_CASE("knurl step: straight and crossed grip grooves can be printed", "[features][facedecor]") {
    for (const char* style : {"straight", "diamond"}) {
        INFO(style);
        Decorated d;
        d.base = d.world.add("cylinder", {{"radius", "12"}, {"height", "15"}});
        decorate(d, "knurl", "/cylinder/side", {{"count", "38"}, {"depth", "0.6"}},
                 {{"knurlStyle", style}});
        REQUIRE(d.state().status == core::FeatureStatus::ok);
        const geo::SolidReport knob = d.report(d.step);
        CHECK(knob.valid);
        CHECK(knob.solids == 1);
        CHECK(knob.volume < 0.99 * d.report(d.base).volume);
        CHECK(knob.volume > 0.9 * d.report(d.base).volume);
        checkPrintable(d);

        d.set("depth", "5");
        REQUIRE(d.state().issue);
        CHECK(d.state().issue->subject == "depth");
        CHECK(d.state().issue->numbers.at("maxValue") < 1.0);
    }
}

TEST_CASE("knurl step: a hole is refused", "[features][facedecor]") {
    Decorated d;
    d.base = d.world.add("tube", {{"radius", "10"}, {"wall", "2"}, {"height", "10"}});
    decorate(d, "knurl", "/tube/inner", {}, {});
    REQUIRE(d.state().issue);
    CHECK(d.state().issue->subject == "round");
}

TEST_CASE("decor steps: several on one body keep every face name apart", "[features][facedecor]") {
    Decorated d;
    d.base = d.world.add("cylinder", {{"radius", "20"}, {"height", "10"}});
    const Values blind{{"depth", "1"}};
    const Values words{{"pattern", "circles"}, {"cutThrough", "depth"}};
    decorate(d, "perforate", "/cylinder/top", blind, words);
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    d.base = d.step; // the next one works on what this one made
    decorate(d, "perforate", "/cylinder/bottom", blind, words);
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    d.base = d.step; // the next one works on what this one made
    decorate(d, "knurl", "/cylinder/side", {}, {{"knurlStyle", "diamond"}});
    REQUIRE(d.state().status == core::FeatureStatus::ok);
    const geo::SolidReport report = d.report(d.step);
    CHECK(report.valid);
    std::map<std::string, int> names;
    for (const core::NamedLook& face : d.world.looksOf(d.result, d.step).faces) {
        CHECK(++names[face.name] == 1);
    }
    int openings = 0;
    for (const auto& [name, count] : names) {
        openings += name.find("cell[") != std::string::npos ? 1 : 0;
    }
    CHECK(openings > 20); // of both patterns
    CHECK(names.size() == static_cast<std::size_t>(report.faces));
}
