// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The example "Box with a lid" (AP-3.3): the box takes the lid, the four inner walls get 0.2 mm
// air by a snap fit. The hidden test writes the file; the visible ones check that it opens to clean
// bodies and that the air between plug and box is really 0.2 mm (kernel measurement, AP-2.11).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "fission/core/recompute.h"
#include "fission/io/fission_file.h"

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;
namespace io = fission::io;
namespace geo = fission::geo;
namespace fs = std::filesystem;

namespace {

// A box 60 x 40 x 30, open on top, wall 2: its cavity is 56 x 36 (the cavity tool is "F2" in the
// names). The four walls of the cavity get a snap fit.
core::FeatureId boxWithFit(RefWorld& world) {
    const core::FeatureId outer = world.add(
        "box", {{"width", "60"}, {"depth", "40"}, {"height", "30"}, {"x", "0"}, {"y", "0"}});
    const core::FeatureId cavity = world.add(
        "box",
        {{"width", "56"}, {"depth", "36"}, {"height", "30"}, {"x", "0"}, {"y", "0"}, {"z", "2"}});
    const core::FeatureId box = world.add(
        "combine", {}, {world.bodyOf(outer), world.bodyOf(cavity)}, {{"mode", "subtract"}});
    const core::RecomputeResult first = world.run();
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("fit"));
    draft.inputs = {world.bodyOf(box)};
    for (const char* side : {"front", "right", "back", "left"}) {
        draft.refs["faces"].push_back(
            world.pick(first, box, core::ElementKind::face, std::string("F2/box/") + side));
    }
    draft.params.at("clearance").expression = "0.2";
    draft.texts["fitKind"] = "snap";
    return *world.document.addFeature(std::move(draft));
}

fs::path exampleFile() {
    return fs::path(FISSION_APP_EXAMPLES_DIR) / "box-with-lid.fission";
}

} // namespace

TEST_CASE("write the lid example", "[.generate-lid]") {
    RefWorld world;
    const core::FeatureId fitted = boxWithFit(world);
    // The lid beside the box, rim up, for printing: a plate with a rim of exactly the cavity size.
    const core::FeatureId plate = world.add(
        "box", {{"width", "60"}, {"depth", "40"}, {"height", "2"}, {"x", "70"}, {"y", "0"}});
    const core::FeatureId rim = world.add(
        "box",
        {{"width", "56"}, {"depth", "36"}, {"height", "3"}, {"x", "70"}, {"y", "0"}, {"z", "1.5"}});
    const core::FeatureId lid =
        world.add("combine", {}, {world.bodyOf(plate), world.bodyOf(rim)}, {{"mode", "merge"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(fitted)->status == core::FeatureStatus::ok);
    REQUIRE(result.state(lid)->status == core::FeatureStatus::ok);
    world.document.title = "Box with a lid";
    fs::create_directories(exampleFile().parent_path());
    const io::SaveExtras fixed{{}, "0.1.0", "2026-12-03T12:00:00Z"};
    REQUIRE(io::save(world.document, exampleFile(), fixed).ok);
}

TEST_CASE("the lid example opens and calculates to clean bodies", "[fission-file][fit]") {
    RefWorld world;
    REQUIRE(fs::exists(exampleFile()));
    const io::OpenResult opened = io::open(exampleFile());
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    core::RecomputeCache cache;
    const auto result = core::recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    for (const core::FeatureState& state : result->features) {
        CHECK(state.status == core::FeatureStatus::ok);
    }
    std::size_t shown = 0;
    for (const auto& [id, made] : result->bodies) {
        const geo::SolidReport report = world.kernel->measure(made.solid);
        CHECK(report.valid);
        shown += report.volume > 0.0 ? 1 : 0;
    }
    CHECK(shown >= 2);
}

TEST_CASE("fit: the air between a plug and the fitted cavity is the play", "[fit]") {
    RefWorld world;
    const core::FeatureId fitted = boxWithFit(world);
    // A plug exactly the size of the cavity, standing in it (as the rim of the lid does).
    const core::FeatureId plug = world.add(
        "box",
        {{"width", "56"}, {"depth", "36"}, {"height", "3"}, {"x", "0"}, {"y", "0"}, {"z", "27"}});
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(fitted)->status == core::FeatureStatus::ok);
    const core::BodyResult& box = result.bodies.at(world.bodyOf(fitted));
    const core::BodyResult& peg = result.bodies.at(world.bodyOf(plug));
    const core::BodyLooks boxLooks = world.looksOf(result, fitted);
    const core::BodyLooks pegLooks = world.looksOf(result, plug);
    const auto number = [](const core::BodyLooks& looks, const std::string& name) {
        for (const core::NamedLook& face : looks.faces) {
            const bool suffix = name[0] == '/';
            if (suffix
                    ? face.name.size() > name.size() &&
                          face.name.compare(face.name.size() - name.size(), name.size(), name) == 0
                    : face.name == name) {
                return face.id;
            }
        }
        return std::uint32_t{0};
    };
    // Each wall of the plug against the wall of the cavity opposite.
    const std::pair<const char*, const char*> pairs[] = {{"F2/box/left", "/box/left"},
                                                         {"F2/box/right", "/box/right"},
                                                         {"F2/box/front", "/box/front"},
                                                         {"F2/box/back", "/box/back"}};
    for (const auto& [cavityWall, plugWall] : pairs) {
        INFO(cavityWall);
        const std::uint32_t a = number(boxLooks, cavityWall);
        const std::uint32_t b = number(pegLooks, plugWall);
        REQUIRE(a != 0);
        REQUIRE(b != 0);
        const geo::Measurement air = world.kernel->measureElements(
            {{box.solid, geo::ElementKind::face, a}, {peg.solid, geo::ElementKind::face, b}});
        REQUIRE(air.distance.has_value());
        CHECK(*air.distance == Approx(0.2).margin(1e-6));
    }
    const geo::SolidReport report = world.kernel->measure(box.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(60.0 * 40.0 * 30.0 - 56.4 * 36.4 * 28.0).epsilon(1e-9));
}
