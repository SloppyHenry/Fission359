// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Test parts for printing (AP-2.7d/e, acceptance criterion 1): an M3 through hole, an M8 bolt and
// an M8 nut, each as `.fission` and as 3MF in `tests/fixtures/print/`. The hidden test writes them
// (`fission_unit_tests "[.generate-print-parts]"`); the visible one checks that the committed
// files still open and calculate to clean bodies. Whether the bolt fits the nut only a real print
// shows (docs/arbeitspakete/anleitungen/AP-2.7.md).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "fission/core/recompute.h"
#include "fission/io/export.h"
#include "fission/io/fission_file.h"

#include "../naming/refs_support.h"

using namespace fission::test;
namespace core = fission::core;
namespace io = fission::io;
namespace fs = std::filesystem;

namespace {

fs::path printFolder() {
    return fs::path(FISSION_TEST_FIXTURES_DIR) / "print";
}

std::string faceEnding(RefWorld& world, const core::RecomputeResult& result,
                       const core::FeatureId& step, const std::string& suffix) {
    for (const core::NamedLook& face : world.looksOf(result, step).faces) {
        if (face.name.size() >= suffix.size() &&
            face.name.compare(face.name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return face.name;
        }
    }
    FAIL("no face ending in " << suffix);
    return {};
}

core::FeatureId addOnFace(RefWorld& world, const char* type, const core::FeatureId& on,
                          const std::string& suffix,
                          const std::map<std::string, std::string>& values,
                          const std::map<std::string, std::string>& texts) {
    const core::RecomputeResult before = world.run();
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find(type));
    draft.inputs = {world.bodyOf(on)};
    draft.refs["face"] = {
        world.pick(before, on, core::ElementKind::face, faceEnding(world, before, on, suffix))};
    for (const auto& [name, expression] : values) {
        draft.params.at(name).expression = expression;
    }
    for (const auto& [name, text] : texts) {
        draft.texts[name] = text;
    }
    return *world.document.addFeature(std::move(draft));
}

void write(RefWorld& world, const std::string& name, const core::FeatureId& last) {
    world.document.title = "Print test " + name;
    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(last)->status == core::FeatureStatus::ok);
    const io::SaveExtras fixed{{}, "0.1.0", "2026-11-30T12:00:00Z"};
    REQUIRE(io::save(world.document, printFolder() / (name + ".fission"), fixed).ok);
    io::MeshForExport mesh;
    mesh.name = name;
    mesh.mesh = world.kernel->tessellate(result.bodies.at(world.bodyOf(last)).solid,
                                         io::exportTessellation(io::ExportQuality::normal));
    REQUIRE(io::export3mf({mesh}, printFolder() / (name + ".3mf")));
}

} // namespace

TEST_CASE("write the print test parts", "[.generate-print-parts]") {
    fs::create_directories(printFolder());
    {
        // A 20 x 20 x 5 plate with a through hole for an M3 screw (ISO 273 medium: 3.4 mm).
        RefWorld world;
        const core::FeatureId plate = world.add(
            "box", {{"width", "20"}, {"depth", "20"}, {"height", "5"}, {"x", "0"}, {"y", "0"}});
        const core::FeatureId hole =
            addOnFace(world, "hole", plate, "/box/top", {{"diameter", "3.4"}, {"depth", "6"}}, {});
        write(world, "m3-through-hole", hole);
    }
    {
        // An M8 bolt, 20 mm long, 0.2 mm play.
        RefWorld world;
        const core::FeatureId pin = world.add("cylinder", {{"radius", "4"}, {"height", "20"}});
        const core::FeatureId thread =
            addOnFace(world, "thread", pin, "/cylinder/side", {}, {{"threadSize", "M8"}});
        write(world, "m8-bolt", thread);
    }
    {
        // An M8 nut: a 16 x 16 x 8 block with a 6.8 mm core hole and the thread in it.
        RefWorld world;
        const core::FeatureId block = world.add(
            "box", {{"width", "16"}, {"depth", "16"}, {"height", "8"}, {"x", "0"}, {"y", "0"}});
        const core::FeatureId hole =
            addOnFace(world, "hole", block, "/box/top", {{"diameter", "6.8"}, {"depth", "9"}}, {});
        const core::FeatureId thread =
            addOnFace(world, "thread", hole, "wall", {}, {{"threadSize", "M8"}});
        write(world, "m8-nut", thread);
    }
}

TEST_CASE("the print test parts open and calculate to clean bodies", "[fission-file][thread]") {
    RefWorld world;
    for (const char* name : {"m3-through-hole", "m8-bolt", "m8-nut"}) {
        INFO(name);
        const fs::path file = printFolder() / (std::string(name) + ".fission");
        REQUIRE(fs::exists(file));
        CHECK(fs::exists(printFolder() / (std::string(name) + ".3mf")));
        const io::OpenResult opened = io::open(file);
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        core::RecomputeCache cache;
        const auto result = core::recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        const core::Feature& last = opened.document->features().back();
        REQUIRE(result->state(last.id) != nullptr);
        CHECK(result->state(last.id)->status == core::FeatureStatus::ok);
        for (const auto& [body, made] : result->bodies) {
            CHECK(world.kernel->measure(made.solid).valid);
        }
    }
}
