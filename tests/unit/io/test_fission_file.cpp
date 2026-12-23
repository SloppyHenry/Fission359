// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The .fission container (AP-1.10b): save, open, crash during saving, damaged files.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <unistd.h>
#include <vector>

#include "fission/core/body_looks.h"
#include "fission/core/commands.h"
#include "fission/core/datum_ref.h"
#include "fission/core/docking.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/kit.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/features/motif_step.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/fission_file.h"

#include "../features/motif_sample.h"
#include "../kit_world.h"

using Catch::Approx;
using namespace fission::core;
using namespace fission::io;
namespace fs = std::filesystem;

namespace {

/// A folder of its own for one test, removed afterwards.
struct TempFolder {
    fs::path path;
    TempFolder() {
        static int counter = 0;
        // The process number alone is not enough: under WebAssembly (Node) every test process
        // has the same one, and tests running side by side removed each other's folder.
        static const unsigned salt = std::random_device{}();
        path =
            fs::temp_directory_path() / ("fission-file-test-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(salt) + "-" + std::to_string(++counter));
        fs::create_directories(path);
    }
    ~TempFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    std::size_t fileCount() const {
        return static_cast<std::size_t>(std::distance(fs::directory_iterator(path), {}));
    }
};

std::string slurp(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void spit(const fs::path& path, const std::string& data) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream << data;
}

struct World {
    FeatureRegistry registry;
    std::unique_ptr<fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();

    World() { fission::features::registerBuiltinFeatures(registry); }

    Document model() {
        Document document(9);
        document.title = "Testst\xC3\xBC"
                         "ck";
        document.addParameter({"Breite", "30", QuantityKind::length, ""});
        FeatureDraft box = defaultDraft(*registry.find("box"));
        box.params.at("width").expression = "Breite";
        document.addFeature(std::move(box));
        FeatureDraft cylinder = defaultDraft(*registry.find("cylinder"));
        document.addFeature(std::move(cylinder));
        document.setBodyColor(document.bodies().at(0).id, {200, 30, 40});
        return document;
    }

    std::map<BodyId, double> volumes(const Document& document) {
        RecomputeCache cache;
        auto result = recompute(document, registry, *kernel, cache);
        REQUIRE(result.has_value());
        std::map<BodyId, double> volumes;
        for (const auto& [id, body] : result->bodies) {
            volumes[id] = kernel->measure(body.solid).volume;
        }
        return volumes;
    }
};

SaveExtras extras() {
    return {{0x89, 'P', 'N', 'G', 1, 2, 3}, "0.1.0", ""};
}

} // namespace

TEST_CASE("saving and opening gives the same document", "[fission-file]") {
    World world;
    TempFolder folder;
    const Document original = world.model();
    const fs::path file = folder.path / "model.fission";

    REQUIRE(save(original, file, extras()).ok);
    const OpenResult opened = open(file);

    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.document->sameContentAs(original));
    CHECK(opened.info.formatVersion == currentFormatVersion);
    CHECK(opened.info.appVersion == "0.1.0");
    CHECK_FALSE(opened.info.created.empty());
    CHECK(opened.previewPng == extras().previewPng);
    CHECK(folder.fileCount() == 1); // no temporary file left
}

TEST_CASE("the geometry after opening has the same volumes", "[fission-file]") {
    World world;
    TempFolder folder;
    const Document original = world.model();
    const fs::path file = folder.path / "model.fission";
    REQUIRE(save(original, file, extras()).ok);

    const auto before = world.volumes(original);
    const auto after = world.volumes(*open(file).document);
    REQUIRE(before.size() == 2);
    REQUIRE(after.size() == before.size());
    for (const auto& [id, volume] : before) {
        CHECK(after.at(id) == Approx(volume).epsilon(1e-9));
    }
}

TEST_CASE("saving over a file keeps the creation time that was handed in", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    SaveExtras first = extras();
    first.created = "2020-01-02T03:04:05Z";
    REQUIRE(save(world.model(), file, first).ok);
    CHECK(open(file).info.created == "2020-01-02T03:04:05Z");
}

TEST_CASE("a crash while saving leaves the old file untouched", "[fission-file]") {
    World world;
    TempFolder folder;
    const Document old = world.model();
    const fs::path file = folder.path / "model.fission";
    REQUIRE(save(old, file, extras()).ok);
    const std::string before = slurp(file);

    Document changed = old;
    changed.title = "Neu";
    changed.addParameter({"Mehr", "1", QuantityKind::plain, ""});

    for (const std::size_t cut :
         {std::size_t{0}, std::size_t{1}, before.size() / 2, before.size() - 1}) {
        SaveOptions crash;
        crash.failAfterBytes = cut;
        const SaveResult result = save(changed, file, extras(), crash);
        INFO("cut after " << cut << " bytes");
        CHECK_FALSE(result.ok);
        CHECK(slurp(file) == before);   // byte for byte the old file
        CHECK(folder.fileCount() == 1); // and no temporary file
        const OpenResult opened = open(file);
        REQUIRE(opened.document);
        CHECK(opened.document->sameContentAs(old));
    }
}

TEST_CASE("a crash on a first save leaves nothing behind", "[fission-file]") {
    World world;
    TempFolder folder;
    SaveOptions crash;
    crash.failAfterBytes = 10;
    CHECK_FALSE(save(world.model(), folder.path / "new.fission", extras(), crash).ok);
    CHECK(folder.fileCount() == 0);
}

TEST_CASE("saving into a folder that is not there fails cleanly", "[fission-file]") {
    World world;
    TempFolder folder;
    const SaveResult result = save(world.model(), folder.path / "nope" / "a.fission", extras());
    CHECK_FALSE(result.ok);
    REQUIRE(result.problem);
    CHECK(result.problem->code == FileProblemCode::cannotWrite);
}

TEST_CASE("files that are not .fission files are refused", "[fission-file]") {
    TempFolder folder;
    const fs::path file = folder.path / "x.fission";

    CHECK(open(folder.path / "missing.fission").problems.at(0).code == FileProblemCode::cannotRead);
    for (const std::string& content : {std::string(), std::string("hello"),
                                       std::string("PK\x03\x04 broken"), std::string(1000, 'x')}) {
        spit(file, content);
        const OpenResult opened = open(file);
        CHECK_FALSE(opened.document);
        CHECK(opened.problems.at(0).code == FileProblemCode::notAFissionFile);
    }
}

TEST_CASE("cut-off files are refused, never crash", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    REQUIRE(save(world.model(), file, extras()).ok);
    const std::string whole = slurp(file);
    for (std::size_t length = 0; length < whole.size(); length += 13) {
        spit(file, whole.substr(0, length));
        CHECK_FALSE(open(file).document);
    }
}

TEST_CASE("a wrong checksum is found, with an offer to open anyway", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    const Document original = world.model();
    SaveOptions damaged;
    damaged.wrongChecksum = true;
    REQUIRE(save(original, file, extras(), damaged).ok);

    const OpenResult refused = open(file);
    CHECK_FALSE(refused.document);
    REQUIRE(refused.problems.size() == 1);
    CHECK(refused.problems[0].code == FileProblemCode::damaged);
    CHECK(refused.problems[0].readableAnyway);

    const OpenResult forced = open(file, {true});
    REQUIRE(forced.document);
    CHECK(forced.document->sameContentAs(original));
    CHECK(forced.problems.at(0).code == FileProblemCode::damaged);
}

TEST_CASE("a flipped byte anywhere never opens a wrong document", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    const Document original = world.model();
    REQUIRE(save(original, file, extras()).ok);
    const std::string whole = slurp(file);
    for (std::size_t at = 0; at < whole.size(); at += 7) {
        std::string copy = whole;
        copy[at] ^= 0x10;
        spit(file, copy);
        const OpenResult opened = open(file);
        // Either refused, or (a byte the ZIP does not use) exactly the original.
        if (opened.document) {
            CHECK(opened.document->sameContentAs(original));
        }
    }
}

// --- old files (tests/fixtures/files/v1) ---------------------------------------------------
// Written once by the hidden test below and NEVER changed again: every later format must still
// open them. If a change breaks these tests, write a migration, do not touch the files.

namespace {

fs::path fixtureFolder(const char* version) {
    return fs::path(FISSION_TEST_FIXTURES_DIR) / "files" / version;
}

using Content = std::vector<std::uint8_t>;

/// The small STEP file of tests/fixtures/step, as text.
const std::string& blockStep() {
    static const std::string text = [] {
        std::ifstream stream(fs::path(FISSION_TEST_FIXTURES_DIR) / "step" / "block-with-hole.step",
                             std::ios::binary);
        REQUIRE(stream);
        return std::string(std::istreambuf_iterator<char>(stream),
                           std::istreambuf_iterator<char>());
    }();
    return text;
}

/// One document per feature type: the type alone, with what it needs to work on.
Document fixtureDocument(World& world, const std::string& type) {
    Document document(1000);
    document.title = "Fixture " + type;
    document.addParameter({"Breite", "25,5 mm", QuantityKind::length, "ein Ma\xC3\x9F"});
    std::vector<BodyId> bodies;
    const auto add = [&](const std::string& id, std::vector<BodyId> inputs) {
        FeatureDraft draft = defaultDraft(*world.registry.find(id));
        draft.inputs = std::move(inputs);
        const auto made = document.addFeature(std::move(draft));
        REQUIRE(made);
        return document.findFeature(*made)->outputs;
    };
    // Steps that work on a face or an edge of a body: the slot of their reference.
    static const std::map<std::string, std::pair<std::string, ElementKind>> onElement{
        {"fillet", {"edges", ElementKind::edge}},
        {"chamfer", {"edges", ElementKind::edge}},
        {"pushFace", {"face", ElementKind::face}},
        {"stretch", {"face", ElementKind::face}},
        {"tiltFace", {"face", ElementKind::face}},
        {"removeFaces", {"faces", ElementKind::face}},
        {"offsetFaces", {"faces", ElementKind::face}},
        {"hole", {"face", ElementKind::face}},
        {"draft", {"faces", ElementKind::face}},
        {"shell", {"openFaces", ElementKind::face}}};
    if (const auto slot = onElement.find(type); slot != onElement.end()) {
        bodies = add("box", {});
        RecomputeCache cache;
        const auto result = recompute(document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        const BodyResult& box = result->bodies.at(bodies.front());
        const BodyLooks looks = describeBody(box.faces, world.kernel->signatures(box.solid));
        const ElementKind kind = slot->second.second;
        const auto& list = kind == ElementKind::edge ? looks.edges : looks.faces;
        REQUIRE_FALSE(list.empty());
        const auto ref =
            makeRef(looks, kind, list.front().id,
                    placementOf(document, world.registry, result->features, list.front().name));
        REQUIRE(ref.has_value());
        FeatureDraft draft = defaultDraft(*world.registry.find(type));
        draft.inputs = {bodies.front()};
        draft.refs[slot->second.first] = {*ref};
        REQUIRE(document.addFeature(std::move(draft)));
    } else if (type == "import") { // carries its file, a small STEP block
        const std::string name =
            document.addAsset("block.step", Content(blockStep().begin(), blockStep().end()));
        FeatureDraft draft = defaultDraft(*world.registry.find("import"));
        draft.texts["asset"] = name;
        const auto made = document.addFeature(std::move(draft));
        REQUIRE(made);
    } else if (type == "sketch") { // makes no body: a box before it gives the file one
        add("box", {});
        FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
        REQUIRE(document.addFeature(std::move(draft)));
    } else if (type == "combine" || type == "split" || type == "place") {
        bodies = add("box", {});
        const auto second = add("cylinder", {});
        bodies.insert(bodies.end(), second.begin(), second.end());
        add(type, type == "combine" ? bodies : std::vector<BodyId>{bodies.front()});
    } else {
        add(type, {});
    }
    document.setBodyColor(document.bodies().front().id, {12, 200, 99});
    return document;
}

} // namespace

TEST_CASE("write the version 1 fixture files", "[.generate-fixtures]") {
    World world;
    fs::create_directories(fixtureFolder("v1"));
    for (const std::string& type : world.registry.ids()) {
        if (type == "helperPlane" || type == "helperAxis" || type == "helperPoint" ||
            type == "pattern" || type == "mirror" || type == "kaleidoscope" || type == "extrude" ||
            type == "revolve" || type == "sweep" || type == "loft" || type == "thread" ||
            type == "fit" || type == "heightmap" || type == "perforate" || type == "knurl" ||
            type == "deform" || type == "texture" || type == "emboss" || type == "smoothCombine" ||
            type == "motif") {
            continue; // came after format 1 (extrude: its file lives in v4/)
        }
        const fs::path target = fixtureFolder("v1") / (type + ".fission");
        if (fs::exists(target)) {
            continue; // a fixture is written once and never changed
        }
        SaveExtras fixed{{}, "0.1.0", "2026-10-26T12:00:00Z"};
        REQUIRE(save(fixtureDocument(world, type), target, fixed).ok);
    }
}

TEST_CASE("every version 1 fixture file still opens and calculates", "[fission-file]") {
    World world;
    std::size_t count = 0;
    for (const auto& entry : fs::directory_iterator(fixtureFolder("v1"))) {
        if (entry.path().extension() != ".fission") {
            continue;
        }
        ++count;
        INFO(entry.path().filename().string());
        const OpenResult opened = open(entry.path());
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        const std::string type = entry.path().stem().string();
        // `hole` came with format 4 (AP-2.7b2) and was written by that program, unchanged.
        CHECK(opened.info.formatVersion == (type == "hole" ? 4 : 1));
        CHECK(opened.document->title == "Fixture " + type);
        CHECK(opened.document->features().back().type == type);
        CHECK(opened.document->findParameter("Breite")->expression == "25,5 mm");
        CHECK(opened.document->bodies().front().color == Color{12, 200, 99});

        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        if (type != "text") { // needs a font that the test machine may not have
            CHECK_FALSE(result->bodies.empty());
        }
        if (type == "sketch") { // format 1 did not know the field; the step is an empty sketch
            REQUIRE(result->sketches.size() == 1);
            CHECK(result->sketches.begin()->second.plane.has_value());
            CHECK(result->sketches.begin()->second.data.elements.empty());
        }
    }
    // Step types that came after format 1 and have no artificial version 1 file (see the README
    // of the fixtures); their files live in the folder of their own format.
    // pattern (AP-2.8b), mirror (AP-2.8c), extrude (AP-2.3b), helperPlane (AP-2.12b), revolve
    // (AP-2.3c), sweep (AP-2.3, "Entlang Pfad"), loft (AP-2.3, "Übergang"), thread (AP-2.7e, its
    // files are the print test parts in tests/fixtures/print/), fit (AP-3.3)
    // + helperAxis, helperPoint (AP-2.12d), importMesh (AP-4.1b1), kaleidoscope (AP-4.9d),
    // heightmap (AP-4.6), perforate, knurl and texture (AP-4.7), deform (AP-4.3),
    // starGenerator, gear, boxWithLid, vase, bauble, snowflake (AP-4.8), emboss (AP-4.4),
    // smoothCombine (AP-4.2), dock (AP-5.3), cookieCutter (AP-4.5d), motif (AP-5.9)
    const std::size_t newer = 29;
    CHECK(count + newer == world.registry.ids().size());
}

// The first file that has a sketch with elements (format 3, AP-2.1a). Written once, never changed.
TEST_CASE("write the version 3 fixture file", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v3") / "sketch.fission";
    fs::create_directories(fixtureFolder("v3"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture sketch v3";
    FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
    draft.texts["basePlane"] = "xz";
    const FeatureId sketch = *document.addFeature(std::move(draft));
    document.addSketchElement(sketch, SketchElementKind::line, {{0, 0}, {10, 5}});
    document.addSketchElement(sketch, SketchElementKind::circle, {{4, 4}, {4, 7}}, true);
    document.addSketchElement(sketch, SketchElementKind::arc, {{0, 0}, {5, 0}, {0, 5}});
    document.addSketchElement(sketch, SketchElementKind::spline, {{0, 0}, {1, 2}, {3, 1}});
    document.addSketchElement(sketch, SketchElementKind::point, {{2, 2}});
    document.takeSketchElement(sketch, "L1");
    document.addSketchElement(sketch, SketchElementKind::line, {{1, 1}, {2, 3}});
    SaveExtras fixed{{}, "0.1.0", "2026-11-06T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 3 fixture file with a sketch still opens and calculates", "[fission-file]") {
    World world;
    const OpenResult opened = open(fixtureFolder("v3") / "sketch.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 3);
    const SketchData& sketch = *opened.document->features().front().sketch;
    REQUIRE(sketch.elements.size() == 5);
    CHECK(sketch.elements.back().id == "L2"); // L1 was removed before saving; its number stays used
    CHECK(sketch.find("C1")->construction);
    CHECK_FALSE(sketch.find("L1"));
    CHECK(sketch.find("A1")->points[2] == SketchPoint{0, 5});

    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->sketches.size() == 1);
    CHECK(result->sketches.begin()->second.plane->normal().y == -1.0);
}

// The first file with an extrude step (format 4, AP-2.3b). Written once, never changed.
TEST_CASE("write the version 4 fixture file with an extrude", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v4") / "extrude.fission";
    fs::create_directories(fixtureFolder("v4"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture extrude v4";
    FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
    draft.texts["basePlane"] = "xy";
    const FeatureId sketch = *document.addFeature(std::move(draft));
    document.addSketchElement(sketch, SketchElementKind::line, {{0, 0}, {60, 0}});
    document.addSketchElement(sketch, SketchElementKind::line, {{60, 0}, {60, 40}});
    document.addSketchElement(sketch, SketchElementKind::line, {{60, 40}, {0, 40}});
    document.addSketchElement(sketch, SketchElementKind::line, {{0, 40}, {0, 0}});
    FeatureDraft pull = defaultDraft(*world.registry.find("extrude"));
    pull.texts["sketch"] = sketch.value;
    pull.texts["region"] = "L1+L2+L3+L4";
    pull.params.at("distance").expression = "25";
    pull.params.at("insideU").expression = "30";
    pull.params.at("insideV").expression = "20";
    document.addFeature(std::move(pull));
    SaveExtras fixed{{}, "0.1.0", "2026-11-11T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 4 fixture file with an extrude still opens and calculates",
          "[fission-file][extrude]") {
    World world;
    const OpenResult opened = open(fixtureFolder("v4") / "extrude.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 4);
    REQUIRE(opened.document->features().size() >= 2);
    CHECK(opened.document->features().back().type == "extrude");
    CHECK(opened.document->features().back().texts.at("region") == "L1+L2+L3+L4");
    CHECK(opened.document->features().back().texts.at("mode") == "new");

    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
          Approx(60000.0).epsilon(1e-9));
}

// The first file with variants (format 10, AP-5.7b). Written once, never changed.
TEST_CASE("write the version 10 fixture file with variants", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v10") / "variants.fission";
    fs::create_directories(fixtureFolder("v10"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture variants v10";
    document.addParameter({"Breite", "30", QuantityKind::length, ""});
    document.addParameter({"Halb", "Breite / 2", QuantityKind::length, ""});
    FeatureDraft box = defaultDraft(*world.registry.find("box"));
    box.params.at("width").expression = "Breite";
    box.params.at("depth").expression = "Halb";
    box.params.at("height").expression = "10";
    document.addFeature(std::move(box));
    REQUIRE(document.addVariant("Groß", "Klein"));
    document.setParameterExpression("Breite", "80");
    document.setParameterExpression("Halb", "Breite / 4");
    SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 10 fixture file with variants still opens and calculates",
          "[fission-file][variants]") {
    World world;
    OpenResult opened = open(fixtureFolder("v10") / "variants.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 10);
    REQUIRE(opened.document->variants().size() == 2);
    CHECK(opened.document->variants()[1].name == "Groß");
    CHECK(opened.document->activeVariant() == 1);
    const auto volume = [&] {
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 1);
        return world.kernel->measure(result->bodies.begin()->second.solid).volume;
    };
    CHECK(volume() == Approx(80.0 * 20.0 * 10.0).epsilon(1e-9));
    REQUIRE(opened.document->activateVariant(0));
    CHECK(volume() == Approx(30.0 * 15.0 * 10.0).epsilon(1e-9));
}

// The first file with named filaments and materials (format 11, AP-5.5). Written once, never
// changed.
TEST_CASE("write the version 11 fixture file with filaments", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v11") / "filaments.fission";
    fs::create_directories(fixtureFolder("v11"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture filaments v11";
    document.addFeature(defaultDraft(*world.registry.find("box")));
    DocumentSettings settings = document.settings();
    settings.palette = {{"red", {217, 63, 54}, false, "Rot PLA", FilamentMaterial::plaMatte},
                        {"custom", {10, 20, 30}, true, "Silber Silk", FilamentMaterial::silk},
                        {"custom", {40, 50, 60}, true, "", FilamentMaterial::wood}};
    document.setSettings(settings);
    SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 11 fixture file with filaments still opens", "[fission-file][filament]") {
    OpenResult opened = open(fixtureFolder("v11") / "filaments.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    const auto& palette = opened.document->settings().palette;
    REQUIRE(palette.size() == 3);
    CHECK(palette[0].name == "Rot PLA");
    CHECK(palette[1].material == FilamentMaterial::silk);
    CHECK(palette[2].name.empty());
    CHECK(palette[2].material == FilamentMaterial::wood);
    CHECK(opened.document->features().size() == 1);
}

// A star and a ball that flow into each other (format 11, AP-4.2). Written once, never changed.
TEST_CASE("write the version 11 fixture file with a soft merge", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v11") / "melted.fission";
    fs::create_directories(fixtureFolder("v11"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture melted v11";
    FeatureDraft star = defaultDraft(*world.registry.find("star"));
    star.params.at("points").expression = "8";
    const FeatureId first = *document.addFeature(std::move(star));
    const FeatureId second = *document.addFeature(defaultDraft(*world.registry.find("sphere")));
    FeatureDraft melt = defaultDraft(*world.registry.find("smoothCombine"));
    melt.inputs = {document.findFeature(first)->outputs.front(),
                   document.findFeature(second)->outputs.front()};
    melt.newBodies = 1;
    melt.params.at("softness").expression = "2.5";
    document.addFeature(std::move(melt));
    SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 11 fixture file with a soft merge still opens", "[fission-file][melt]") {
    OpenResult opened = open(fixtureFolder("v11") / "melted.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    REQUIRE(opened.document->features().size() == 3);
    const Feature& melt = opened.document->features().back();
    CHECK(melt.type == "smoothCombine");
    CHECK(melt.inputs.size() == 2);
    CHECK(melt.texts.at("mode") == "union");
    CHECK(melt.params.at("softness").expression == "2.5");
    CHECK(melt.params.at("fineness").expression == "1");
}

// The first file with a surface structure (AP-4.7d): its height functions must never change.
// Written once, never changed.
TEST_CASE("write the version 11 fixture file with a surface structure", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v11") / "texture.fission";
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture texture v11";
    FeatureDraft box = defaultDraft(*world.registry.find("box"));
    const BodyId body = document.findFeature(*document.addFeature(std::move(box)))->outputs.front();
    RecomputeCache cache;
    const auto made = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(made.has_value());
    const BodyResult& solid = made->bodies.at(body);
    const BodyLooks looks = describeBody(solid.faces, world.kernel->signatures(solid.solid));
    const auto top = std::find_if(looks.faces.begin(), looks.faces.end(),
                                  [](const NamedLook& f) { return f.name.ends_with("/box/top"); });
    REQUIRE(top != looks.faces.end());
    FeatureDraft draft = defaultDraft(*world.registry.find("texture"));
    draft.inputs = {body};
    draft.refs["face"] = {
        *makeRef(looks, ElementKind::face, top->id,
                 placementOf(document, world.registry, made->features, top->name))};
    draft.texts["textureStyle"] = "leather";
    draft.params.at("depth").expression = "0,5 mm";
    draft.params.at("structureSize").expression = "3";
    draft.params.at("direction").expression = "15";
    draft.params.at("seed").expression = "42";
    document.addFeature(std::move(draft));
    SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 11 fixture file with a surface structure still opens and looks the same",
          "[fission-file][texture]") {
    World world;
    OpenResult opened = open(fixtureFolder("v11") / "texture.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    const Feature& step = opened.document->features().back();
    CHECK(step.type == "texture");
    CHECK(step.texts.at("textureStyle") == "leather");
    CHECK(step.params.at("depth").expression == "0,5 mm");
    CHECK(step.params.at("structureSize").expression == "3");
    CHECK(step.params.at("direction").expression == "15");
    CHECK(step.params.at("seed").expression == "42");
    CHECK(step.refs.at("face").size() == 1);
    const auto meshes = fission::geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache, {},
                                  nullptr, meshes.get());
    REQUIRE(result.has_value());
    REQUIRE(result->state(step.id)->status == FeatureStatus::ok);
    const auto report = meshes->report(result->bodies.at(step.outputs.front()).mesh);
    CHECK(report.manifold);
    CHECK(report.volume == Approx(7936.9932).epsilon(2e-5));
}

// The first file with engraved lettering (AP-4.4b; the format stays 11). Written once, never
// changed.
TEST_CASE("write the version 11 fixture file with lettering on a face", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v11") / "emboss.fission";
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture emboss v11";
    FeatureDraft box = defaultDraft(*world.registry.find("box"));
    box.params.at("width").expression = "60";
    const BodyId body = document.findFeature(*document.addFeature(std::move(box)))->outputs.front();
    RecomputeCache cache;
    const auto made = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(made.has_value());
    const BodyResult& solid = made->bodies.at(body);
    const BodyLooks looks = describeBody(solid.faces, world.kernel->signatures(solid.solid));
    const auto top = std::find_if(looks.faces.begin(), looks.faces.end(),
                                  [](const NamedLook& f) { return f.name.ends_with("/box/top"); });
    REQUIRE(top != looks.faces.end());
    FeatureDraft draft = defaultDraft(*world.registry.find("emboss"));
    draft.inputs = {body};
    draft.refs["face"] = {
        *makeRef(looks, ElementKind::face, top->id,
                 placementOf(document, world.registry, made->features, top->name))};
    draft.texts["text"] = "Größe\n12";
    draft.texts["mode"] = "engrave";
    draft.texts["align"] = "left";
    draft.params.at("height").expression = "0,4 mm";
    draft.params.at("size").expression = "5";
    draft.params.at("textBend").expression = "30";
    document.addFeature(std::move(draft));
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 11 fixture file with lettering on a face still opens",
          "[fission-file][emboss]") {
    World world;
    OpenResult opened = open(fixtureFolder("v11") / "emboss.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    const Feature& step = opened.document->features().back();
    CHECK(step.type == "emboss");
    CHECK(step.texts.at("text") == "Größe\n12");
    CHECK(step.texts.at("mode") == "engrave");
    CHECK(step.texts.at("align") == "left");
    CHECK(step.params.at("height").expression == "0,4 mm");
    CHECK(step.params.at("size").expression == "5");
    CHECK(step.params.at("textBend").expression == "30");
    CHECK(step.refs.at("face").size() == 1);
}

// The first file with a logo on a face (AP-4.4e; the format stays 11). Written once, never changed.
TEST_CASE("write the version 11 fixture file with a logo on a face", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v11") / "logo.fission";
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture logo v11";
    FeatureDraft box = defaultDraft(*world.registry.find("box"));
    box.params.at("width").expression = "60";
    const BodyId body = document.findFeature(*document.addFeature(std::move(box)))->outputs.front();
    RecomputeCache cache;
    const auto made = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(made.has_value());
    const BodyResult& solid = made->bodies.at(body);
    const BodyLooks looks = describeBody(solid.faces, world.kernel->signatures(solid.solid));
    const auto top = std::find_if(looks.faces.begin(), looks.faces.end(),
                                  [](const NamedLook& f) { return f.name.ends_with("/box/top"); });
    REQUIRE(top != looks.faces.end());
    FeatureDraft draft = defaultDraft(*world.registry.find("emboss"));
    draft.inputs = {body};
    draft.refs["face"] = {
        *makeRef(looks, ElementKind::face, top->id,
                 placementOf(document, world.registry, made->features, top->name))};
    const std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 40 20'>"
                            "<rect width='40' height='20'/>"
                            "<circle cx='20' cy='10' r='5' fill='#fff'/></svg>";
    draft.texts["asset"] = document.addAsset("ring.svg", {svg.begin(), svg.end()});
    draft.params.at("height").expression = "1";
    draft.params.at("size").expression = "30";
    document.addFeature(std::move(draft));
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 11 fixture file with a logo on a face still opens",
          "[fission-file][emboss]") {
    World world;
    OpenResult opened = open(fixtureFolder("v11") / "logo.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 11);
    const Feature& step = opened.document->features().back();
    CHECK(step.type == "emboss");
    CHECK(step.texts.at("asset") == "ring.svg");
    CHECK(opened.document->assets().contains("ring.svg"));
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->state(step.id)->status == FeatureStatus::ok);
    // 60 x 20 x 20 and the logo at 30/40 of its size.
    const double ink = (800.0 - 25.0 * 3.14159265358979) * 9.0 / 16.0;
    CHECK(world.kernel->measure(result->bodies.at(step.outputs.front()).solid).volume ==
          Approx(24000.0 + ink).epsilon(1e-6));
}

// The first file with a motif on a face (AP-5.9; the format stays 13), with the colours of its
// layers. Written once, never changed.
TEST_CASE("write the version 13 fixture file with a motif", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v13") / "motif.fission";
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture motif v13";
    FeatureDraft box = defaultDraft(*world.registry.find("box"));
    box.params.at("width").expression = "60";
    const BodyId body = document.findFeature(*document.addFeature(std::move(box)))->outputs.front();
    RecomputeCache cache;
    const auto made = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(made.has_value());
    const BodyResult& solid = made->bodies.at(body);
    const BodyLooks looks = describeBody(solid.faces, world.kernel->signatures(solid.solid));
    const auto top = std::find_if(looks.faces.begin(), looks.faces.end(),
                                  [](const NamedLook& f) { return f.name.ends_with("/box/top"); });
    REQUIRE(top != looks.faces.end());
    FeatureDraft draft = defaultDraft(*world.registry.find("motif"));
    draft.inputs = {body};
    draft.refs["face"] = {
        *makeRef(looks, ElementKind::face, top->id,
                 placementOf(document, world.registry, made->features, top->name))};
    draft.texts["asset"] = document.addAsset("steps.svg", sampleMotif());
    draft.texts["mode"] = "engraved";
    draft.texts["nameDe"] = "Stufen";
    draft.texts["nameEn"] = "Steps";
    draft.params.at("width").expression = "20 mm";
    draft.params.at("layer3").expression = "0,5";
    const Feature& step = *document.findFeature(*document.addFeature(std::move(draft)));
    const std::string painted = fission::features::motifLayerFaces(step, 1);
    const BodyId result = step.outputs.front();
    document.setFaceColor(result, painted, Color{47, 116, 181});
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 13 fixture file with a motif still opens", "[fission-file][motif]") {
    World world;
    OpenResult opened = open(fixtureFolder("v13") / "motif.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 13);
    const Feature& step = opened.document->features().back();
    CHECK(step.type == "motif");
    CHECK(step.texts.at("asset") == "steps.svg");
    CHECK(step.texts.at("mode") == "engraved");
    CHECK(step.texts.at("nameDe") == "Stufen");
    CHECK(step.params.at("width").expression == "20 mm");
    CHECK(step.params.at("layer3").expression == "0,5");
    const Body* body = opened.document->findBody(step.outputs.front());
    REQUIRE(body->faceColors.size() == 1);
    CHECK(body->faceColors.front().face == "F2/motif/layer2/*");
    CHECK(body->faceColors.front().color == Color{47, 116, 181});
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->state(step.id)->status == FeatureStatus::ok);
    // 60 x 20 x 20 without the motif at half its size.
    const double cut = (kSampleGround * 1.4 + kSampleMiddle * 1.0 + kSampleTip * 0.5) / 4.0;
    CHECK(world.kernel->measure(result->bodies.at(step.outputs.front()).solid).volume ==
          Approx(24000.0 - cut).epsilon(1e-7));
}

// The first files with a step of each generator (AP-4.8; the format stays 11). Written once, never
// changed.
TEST_CASE("write the version 11 fixture files with generators", "[.generate-fixtures]") {
    World world;
    fs::create_directories(fixtureFolder("v11"));
    for (const auto& [type, name, value] : {std::tuple{"starGenerator", "points", "6"},
                                            {"gear", "teeth", "24"},
                                            {"boxWithLid", "sliding", "1"},
                                            {"vase", "corners", "6"},
                                            {"bauble", "rings", "2"},
                                            {"snowflake", "seed", "12"}}) {
        const fs::path target = fixtureFolder("v11") / (std::string(type) + ".fission");
        if (fs::exists(target)) {
            continue;
        }
        Document document(1000);
        document.title = std::string("Fixture ") + type + " v11";
        FeatureDraft draft = defaultDraft(*world.registry.find(type));
        draft.params.at(name).expression = value;
        document.addFeature(std::move(draft));
        SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
        REQUIRE(save(document, target, fixed).ok);
    }
}

TEST_CASE("the version 11 fixture files with generators still open", "[fission-file][generator]") {
    World world;
    // With the sizes they had when they were written.
    for (const auto& [type, across, height] : {std::tuple{"starGenerator", 70.0, 6.0},
                                               {"gear", 26.0, 6.0},
                                               {"boxWithLid", 50.0, 35.0},
                                               {"vase", 80.0 * std::sqrt(0.75), 120.0},
                                               {"bauble", 60.0, 30.0 + 1.0 + 3.0 + 1.8},
                                               {"snowflake", 80.0, 3.0}}) {
        CAPTURE(type);
        OpenResult opened = open(fixtureFolder("v11") / (std::string(type) + ".fission"));
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.info.formatVersion == 11);
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        const auto& outputs = opened.document->features().front().outputs;
        REQUIRE(result->bodies.size() == outputs.size());
        CHECK(outputs.size() ==
              (std::string(type) == "boxWithLid" || std::string(type) == "bauble" ? 2U : 1U));
        const auto report = world.kernel->measure(result->bodies.at(outputs.front()).solid);
        CHECK(report.valid);
        // A twisted or ringed one may stand out a little.
        const double slack =
            std::string(type) == "vase" || std::string(type) == "bauble" ? 2.0 : 1e-5;
        CHECK(report.boxMax.y - report.boxMin.y == Approx(across).margin(slack));
        CHECK(report.boxMax.z - report.boxMin.z == Approx(height).margin(1e-6));
    }
}

// The first files with a pattern step and a revolve step (format 5, AP-2.8b and AP-2.3c). Written
// once, never changed.
namespace {

// A helper plane 12 mm above the ground with a 20 x 10 rectangle sketched on it (AP-2.12c: the
// sketch stores the helper plane as a reference, no coordinates), pulled 15 mm up.
void addHelperPlaneExample(Document& document, World& world) {
    FeatureDraft plane = defaultDraft(*world.registry.find("helperPlane"));
    plane.params.at("distance").expression = "12";
    const FeatureId helper = *document.addFeature(std::move(plane));
    FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
    draft.refs[std::string(kDatumSlot)] = {datumRefTo(*document.findFeature(helper))};
    const FeatureId sketch = *document.addFeature(std::move(draft));
    document.addSketchElement(sketch, SketchElementKind::line, {{0, 0}, {20, 0}});
    document.addSketchElement(sketch, SketchElementKind::line, {{20, 0}, {20, 10}});
    document.addSketchElement(sketch, SketchElementKind::line, {{20, 10}, {0, 10}});
    document.addSketchElement(sketch, SketchElementKind::line, {{0, 10}, {0, 0}});
    FeatureDraft pull = defaultDraft(*world.registry.find("extrude"));
    pull.texts["sketch"] = sketch.value;
    pull.texts["region"] = "L1+L2+L3+L4";
    pull.params.at("distance").expression = "15";
    pull.params.at("insideU").expression = "10";
    pull.params.at("insideV").expression = "5";
    document.addFeature(std::move(pull));
}

// Two circles (radius 10 on the ground, radius 4 on a plane 20 mm above it) blended into a
// truncated cone.
void addLoftExample(Document& document, World& world) {
    std::string sections;
    for (const auto& [height, radius] : {std::pair{"0 mm", 10.0}, std::pair{"20 mm", 4.0}}) {
        FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
        draft.texts["basePlane"] = "xy";
        draft.params.at("z").expression = height;
        const FeatureId sketch = *document.addFeature(std::move(draft));
        document.addSketchElement(sketch, SketchElementKind::circle, {{0, 0}, {radius, 0}});
        sections += (sections.empty() ? "" : ";") + sketch.value + ":C1:0:0";
    }
    FeatureDraft loft = defaultDraft(*world.registry.find("loft"));
    loft.texts["sections"] = sections;
    loft.texts["ruled"] = "true";
    document.addFeature(std::move(loft));
}

constexpr double kLoftExampleVolume = 3.14159265358979 * 20.0 / 3.0 * (100.0 + 40.0 + 16.0);

} // namespace

TEST_CASE("write the version 5 fixture files", "[.generate-fixtures]") {
    World world;
    fs::create_directories(fixtureFolder("v5"));
    const fs::path patternTarget = fixtureFolder("v5") / "pattern.fission";
    if (!fs::exists(patternTarget)) {
        Document document(1000);
        document.title = "Fixture pattern v5";
        FeatureDraft box = defaultDraft(*world.registry.find("box"));
        box.params.at("width").expression = "10";
        box.params.at("depth").expression = "10";
        box.params.at("height").expression = "10";
        box.newBodies = 1;
        const FeatureId first = *document.addFeature(std::move(box));
        FeatureDraft row = defaultDraft(*world.registry.find("pattern"));
        row.inputs = {document.findFeature(first)->outputs.front()};
        row.newBodies = 1;
        row.texts["mode"] = "linear";
        row.texts["skip"] = "2";
        row.params.at("count").expression = "4";
        row.params.at("spacing").expression = "20";
        document.addFeature(std::move(row));
        SaveExtras fixed{{}, "0.1.0", "2026-11-24T12:00:00Z"};
        REQUIRE(save(document, patternTarget, fixed).ok);
    }
    const fs::path mirrorTarget = fixtureFolder("v5") / "mirror.fission";
    if (!fs::exists(mirrorTarget)) {
        Document document(1000);
        document.title = "Fixture mirror v5";
        FeatureDraft box = defaultDraft(*world.registry.find("box"));
        box.params.at("width").expression = "10";
        box.params.at("depth").expression = "10";
        box.params.at("height").expression = "10";
        box.newBodies = 1;
        const FeatureId first = *document.addFeature(std::move(box));
        FeatureDraft image = defaultDraft(*world.registry.find("mirror"));
        image.inputs = {document.findFeature(first)->outputs.front()};
        image.newBodies = 2;
        image.texts["mode"] = "copy";
        image.params.at("planeX").expression = "30";
        document.addFeature(std::move(image));
        SaveExtras fixed{{}, "0.1.0", "2026-11-24T12:00:00Z"};
        REQUIRE(save(document, mirrorTarget, fixed).ok);
    }
    const fs::path revolveTarget = fixtureFolder("v5") / "revolve.fission";
    if (!fs::exists(revolveTarget)) {
        Document document(1000);
        document.title = "Fixture revolve v5";
        FeatureDraft draft = defaultDraft(*world.registry.find("sketch"));
        draft.texts["basePlane"] = "xy";
        const FeatureId sketch = *document.addFeature(std::move(draft));
        document.addSketchElement(sketch, SketchElementKind::line, {{10, 0}, {20, 0}});
        document.addSketchElement(sketch, SketchElementKind::line, {{20, 0}, {20, 30}});
        document.addSketchElement(sketch, SketchElementKind::line, {{20, 30}, {10, 30}});
        document.addSketchElement(sketch, SketchElementKind::line, {{10, 30}, {10, 0}});
        FeatureDraft turn = defaultDraft(*world.registry.find("revolve"));
        turn.texts["sketch"] = sketch.value;
        turn.texts["region"] = "L1+L2+L3+L4";
        turn.params.at("angle").expression = "360";
        turn.params.at("insideU").expression = "15";
        turn.params.at("insideV").expression = "15";
        document.addFeature(std::move(turn));
        SaveExtras fixed{{}, "0.1.0", "2026-11-24T12:00:00Z"};
        REQUIRE(save(document, revolveTarget, fixed).ok);
    }
    const fs::path sweepTarget = fixtureFolder("v5") / "sweep.fission";
    if (!fs::exists(sweepTarget)) {
        Document document(1002);
        document.title = "Fixture sweep v5";
        FeatureDraft profileDraft = defaultDraft(*world.registry.find("sketch"));
        profileDraft.texts["basePlane"] = "xy";
        const FeatureId profile = *document.addFeature(std::move(profileDraft));
        document.addSketchElement(profile, SketchElementKind::line, {{-5, -2}, {5, -2}});
        document.addSketchElement(profile, SketchElementKind::line, {{5, -2}, {5, 2}});
        document.addSketchElement(profile, SketchElementKind::line, {{5, 2}, {-5, 2}});
        document.addSketchElement(profile, SketchElementKind::line, {{-5, 2}, {-5, -2}});
        FeatureDraft pathDraft = defaultDraft(*world.registry.find("sketch"));
        pathDraft.texts["basePlane"] = "xz";
        const FeatureId path = *document.addFeature(std::move(pathDraft));
        document.addSketchElement(path, SketchElementKind::line, {{0, 0}, {0, 30}});
        document.addSketchElement(path, SketchElementKind::line, {{0, 30}, {20, 30}});
        FeatureDraft sweep = defaultDraft(*world.registry.find("sweep"));
        sweep.texts["sketch"] = profile.value;
        sweep.texts["region"] = "L1+L2+L3+L4";
        sweep.texts["path"] = path.value;
        sweep.texts["pathElements"] = "L1,L2";
        document.addFeature(std::move(sweep));
        SaveExtras fixed{{}, "0.1.0", "2026-11-25T12:00:00Z"};
        REQUIRE(save(document, sweepTarget, fixed).ok);
    }
    const fs::path helperTarget = fixtureFolder("v5") / "helper_plane_use.fission";
    if (!fs::exists(helperTarget)) {
        Document document(1006);
        document.title = "Fixture helper plane use v5";
        addHelperPlaneExample(document, world);
        SaveExtras fixed{{}, "0.1.0", "2026-11-29T12:00:00Z"};
        REQUIRE(save(document, helperTarget, fixed).ok);
    }
    const fs::path loftTarget = fixtureFolder("v5") / "loft.fission";
    if (!fs::exists(loftTarget)) {
        Document document(1004);
        document.title = "Fixture loft v5";
        addLoftExample(document, world);
        SaveExtras fixed{{}, "0.1.0", "2026-11-29T12:00:00Z"};
        REQUIRE(save(document, loftTarget, fixed).ok);
    }
}

TEST_CASE("the version 5 fixture files with a pattern and a revolve still open and calculate",
          "[fission-file][pattern]") {
    World world;
    {
        const OpenResult opened = open(fixtureFolder("v5") / "pattern.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.info.formatVersion == 5);
        CHECK(opened.document->features().back().type == "pattern");
        CHECK(opened.document->features().back().texts.at("skip") == "2");
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 2); // the box and the row
        double most = 0.0;
        for (const auto& [id, body] : result->bodies) {
            most = std::max(most, world.kernel->measure(body.solid).volume);
        }
        CHECK(most == Approx(3000.0).epsilon(1e-9)); // four places, the third left out
    }
    {
        const OpenResult opened = open(fixtureFolder("v5") / "mirror.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.info.formatVersion == 5);
        CHECK(opened.document->features().back().type == "mirror");
        CHECK(opened.document->features().back().outputs.size() == 2);
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 3); // the box, the box again and its mirror image
        for (const auto& [id, body] : result->bodies) {
            const auto report = world.kernel->measure(body.solid);
            CHECK(report.valid);
            CHECK(report.volume == Approx(1000.0).epsilon(1e-9));
        }
    }
    {
        const OpenResult opened = open(fixtureFolder("v5") / "revolve.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.info.formatVersion == 5);
        CHECK(opened.document->features().back().type == "revolve");
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 1);
        CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
              Approx(3.14159265358979 * (400.0 - 100.0) * 30.0).epsilon(1e-6));
    }
    {
        // The first file with a sweep step: a 10 x 4 bar along two legs of 30 and 20 mm.
        const OpenResult opened = open(fixtureFolder("v5") / "sweep.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.document->features().back().type == "sweep");
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 1);
        CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
              Approx(10.0 * 4.0 * 50.0).epsilon(1e-6));
    }
    {
        // The first file with a sketch on a helper plane (AP-2.12c): the sketch holds the helper
        // plane as a reference in the slot `datum`.
        const OpenResult opened = open(fixtureFolder("v5") / "helper_plane_use.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        const Feature& sketch = opened.document->features().at(1);
        REQUIRE(datumRefOf(sketch) != nullptr);
        CHECK(datumRefOf(sketch)->name == "F1/helperPlane/plane");
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 1);
        const auto& body = result->bodies.begin()->second;
        CHECK(world.kernel->bounds(body.solid).min.z == Approx(12.0));
        CHECK(world.kernel->measure(body.solid).volume == Approx(20.0 * 10.0 * 15.0).epsilon(1e-6));
    }
    {
        // The first file with a loft step: a truncated cone between two circles.
        const OpenResult opened = open(fixtureFolder("v5") / "loft.fission");
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        CHECK(opened.documentProblems.empty());
        CHECK(opened.document->features().back().type == "loft");
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        REQUIRE(result->bodies.size() == 1);
        CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
              Approx(kLoftExampleVolume).epsilon(1e-6));
    }
}

TEST_CASE("a revolve step with a chosen axis survives saving and opening", "[io][revolve]") {
    World world;
    TempFolder folder;
    Document document(1001);
    FeatureDraft sketchDraft = defaultDraft(*world.registry.find("sketch"));
    sketchDraft.texts["basePlane"] = "xy";
    const FeatureId sketch = *document.addFeature(std::move(sketchDraft));
    document.addSketchElement(sketch, SketchElementKind::line, {{10, 0}, {20, 0}});
    document.addSketchElement(sketch, SketchElementKind::line, {{20, 0}, {20, 30}});
    document.addSketchElement(sketch, SketchElementKind::line, {{20, 30}, {10, 30}});
    document.addSketchElement(sketch, SketchElementKind::line, {{10, 30}, {10, 0}});
    document.addSketchElement(sketch, SketchElementKind::line, {{5, 0}, {5, 50}});
    FeatureDraft turn = defaultDraft(*world.registry.find("revolve"));
    turn.texts["sketch"] = sketch.value;
    turn.texts["region"] = "L1+L2+L3+L4";
    turn.texts["axis"] = "line:L5";
    turn.params.at("insideU").expression = "15";
    turn.params.at("insideV").expression = "15";
    document.addFeature(std::move(turn));
    const fs::path file = folder.path / "axis.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-25T12:00:00Z"}).ok);

    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    const Feature& step = opened.document->features().back();
    CHECK(step.texts.at("axis") == "line:L5");
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
          Approx(3.14159265358979 * (15.0 * 15.0 - 5.0 * 5.0) * 30.0).epsilon(1e-6));
}

// AP-2.6b: the neutral plane of a draft is a reference, to a helper plane or to a face. Files
// written before have neither and open as they were.
TEST_CASE("the neutral plane of a draft survives saving and opening", "[io][draft]") {
    World world;
    TempFolder folder;
    Document document(1008);
    FeatureDraft plane = defaultDraft(*world.registry.find("helperPlane"));
    const FeatureId helper = *document.addFeature(std::move(plane));
    const FeatureId box = *document.addFeature(defaultDraft(*world.registry.find("box")));
    FeatureDraft draft = defaultDraft(*world.registry.find("draft"));
    draft.inputs = {document.findFeature(box)->outputs.front()};
    draft.newBodies = 1;
    draft.refs[std::string(kDatumSlot)] = {datumRefTo(*document.findFeature(helper))};
    const FeatureId onPlane = *document.addFeature(std::move(draft));
    const fs::path file = folder.path / "draft.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-30T12:00:00Z"}).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    const Feature* again = opened.document->findFeature(onPlane);
    REQUIRE(again != nullptr);
    CHECK(again->refs == document.findFeature(onPlane)->refs);

    PersistentRef face = datumRefTo(*document.findFeature(helper));
    face.name = "F2/box/top";
    REQUIRE(document.setFeatureRefs(onPlane, std::string(kDatumSlot), {}));
    REQUIRE(document.setFeatureRefs(onPlane, "neutral", {face}));
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-30T12:00:00Z"}).ok);
    const OpenResult withFace = open(file);
    REQUIRE(withFace.document);
    CHECK(withFace.document->findFeature(onPlane)->refs == document.findFeature(onPlane)->refs);
    CHECK(datumRefOf(*withFace.document->findFeature(onPlane)) == nullptr);
}

TEST_CASE("a sketch on a helper plane survives saving and opening", "[io][helperplane]") {
    World world;
    TempFolder folder;
    Document document(1007);
    addHelperPlaneExample(document, world);
    const fs::path file = folder.path / "helper.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-29T12:00:00Z"}).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    const Feature& sketch = opened.document->features().at(1);
    REQUIRE(datumRefOf(sketch) != nullptr);
    CHECK(*datumRefOf(sketch) == *datumRefOf(document.features().at(1)));
    // The plane is not in the file as numbers: moving the helper plane after opening moves the
    // sketch and the body.
    Document moved = *opened.document;
    REQUIRE(moved.setFeatureValue(moved.features().front().id, "distance", "30"));
    RecomputeCache cache;
    const auto result = recompute(moved, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    CHECK(world.kernel->bounds(result->bodies.begin()->second.solid).min.z == Approx(30.0));
}

TEST_CASE("the angle of a bevel survives saving and opening", "[io][blend]") {
    World world;
    TempFolder folder;
    Document document(1008);
    const FeatureId box = *document.addFeature(defaultDraft(*world.registry.find("box")));
    RecomputeCache cache;
    const auto first = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(first.has_value());
    const BodyId body = document.findFeature(box)->outputs.front();
    const BodyResult& made = first->bodies.at(body);
    const BodyLooks looks = describeBody(made.faces, world.kernel->signatures(made.solid));
    const auto ref =
        makeRef(looks, ElementKind::edge, looks.edges.front().id,
                placementOf(document, world.registry, first->features, looks.edges.front().name));
    REQUIRE(ref.has_value());
    FeatureDraft draft = defaultDraft(*world.registry.find("chamfer"));
    draft.inputs = {body};
    draft.refs["edges"] = {*ref};
    draft.params.at("angle").expression = "30";
    REQUIRE(document.addFeature(std::move(draft)));

    const fs::path file = folder.path / "bevel.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-30T12:00:00Z"}).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.document->features().back().params.at("angle").expression == "30");
    RecomputeCache again;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, again);
    REQUIRE(result.has_value());
    // A cube of 20 mm, cut 2 mm along one face at 30 degrees along one of its edges.
    const BodyId bevelled = opened.document->features().back().outputs.front();
    CHECK(world.kernel->measure(result->bodies.at(bevelled).solid).volume ==
          Approx(8000.0 - 0.5 * 2.0 * 2.0 * std::tan(std::numbers::pi / 6.0) * 20.0));
}

TEST_CASE("a loft step survives saving and opening", "[io][loft]") {
    World world;
    TempFolder folder;
    Document document(1005);
    addLoftExample(document, world);
    const fs::path file = folder.path / "loft.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-29T12:00:00Z"}).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    const Feature& step = opened.document->features().back();
    CHECK(step.texts.at("sections") == document.features().back().texts.at("sections"));
    CHECK(step.texts.at("ruled") == "true");
    CHECK(step.texts.at("mode") == "new");
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
          Approx(kLoftExampleVolume).epsilon(1e-6));
}

TEST_CASE("a sweep step survives saving and opening", "[io][sweep]") {
    World world;
    TempFolder folder;
    Document document(1003);
    FeatureDraft profileDraft = defaultDraft(*world.registry.find("sketch"));
    profileDraft.texts["basePlane"] = "xy";
    const FeatureId profile = *document.addFeature(std::move(profileDraft));
    document.addSketchElement(profile, SketchElementKind::circle, {{0, 0}, {5, 0}});
    FeatureDraft pathDraft = defaultDraft(*world.registry.find("sketch"));
    pathDraft.texts["basePlane"] = "xz";
    const FeatureId path = *document.addFeature(std::move(pathDraft));
    document.addSketchElement(path, SketchElementKind::line, {{0, 0}, {0, 30}});
    FeatureDraft sweep = defaultDraft(*world.registry.find("sweep"));
    sweep.texts["sketch"] = profile.value;
    sweep.texts["region"] = "C1";
    sweep.texts["path"] = path.value;
    sweep.texts["pathElements"] = "L1";
    document.addFeature(std::move(sweep));
    const fs::path file = folder.path / "sweep.fission";
    REQUIRE(save(document, file, SaveExtras{{}, "0.1.0", "2026-11-25T12:00:00Z"}).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    const Feature& step = opened.document->features().back();
    CHECK(step.texts.at("path") == path.value);
    CHECK(step.texts.at("pathElements") == "L1");
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    CHECK(world.kernel->measure(result->bodies.begin()->second.solid).volume ==
          Approx(3.14159265358979 * 25.0 * 30.0).epsilon(1e-6));
}

// --- the examples that come with the program (AP-1.11d) -------------------------------------

namespace {

FeatureId addStep(Document& document, World& world, const char* type,
                  std::map<std::string, std::string> values = {}, std::vector<BodyId> inputs = {},
                  std::map<std::string, std::string> words = {}) {
    FeatureDraft draft = defaultDraft(*world.registry.find(type));
    for (const auto& [name, expression] : values) {
        draft.params.at(name).expression = expression;
    }
    for (const auto& [name, text] : words) {
        draft.texts[name] = text;
    }
    draft.inputs = std::move(inputs);
    return *document.addFeature(std::move(draft));
}

} // namespace

TEST_CASE("write the example files", "[.generate-examples]") {
    World world;
    const fs::path folder = fs::path(FISSION_APP_EXAMPLES_DIR);
    fs::create_directories(folder);
    const SaveExtras fixed{{}, "0.1.0", "2026-10-27T12:00:00Z"};

    Document dose(2001);
    dose.title = "Box with a hole";
    const FeatureId box =
        addStep(dose, world, "box", {{"width", "40"}, {"depth", "40"}, {"height", "20"}});
    const FeatureId hole =
        addStep(dose, world, "cylinder", {{"radius", "8"}, {"height", "30"}, {"z", "-5"}});
    addStep(dose, world, "combine", {},
            {dose.findFeature(box)->outputs.at(0), dose.findFeature(hole)->outputs.at(0)},
            {{"mode", "subtract"}});
    dose.setBodyColor(dose.bodies().front().id, {60, 140, 220});
    REQUIRE(save(dose, folder / "box-with-hole.fission", fixed).ok);

    Document keychain(2002);
    keychain.title = "Keychain";
    const FeatureId plate =
        addStep(keychain, world, "box",
                {{"width", "60"}, {"depth", "25"}, {"height", "4"}, {"cornerRadius", "8"}});
    const FeatureId eye = addStep(keychain, world, "cylinder",
                                  {{"radius", "4"}, {"height", "10"}, {"x", "-22"}, {"z", "-3"}});
    addStep(keychain, world, "combine", {},
            {keychain.findFeature(plate)->outputs.at(0), keychain.findFeature(eye)->outputs.at(0)},
            {{"mode", "subtract"}});
    keychain.setBodyColor(keychain.bodies().front().id, {230, 90, 60});
    REQUIRE(save(keychain, folder / "keychain.fission", fixed).ok);

    Document star(2003);
    star.title = "Star";
    addStep(star, world, "star");
    star.setBodyColor(star.bodies().front().id, {240, 190, 40});
    REQUIRE(save(star, folder / "star.fission", fixed).ok);
}

TEST_CASE("the examples open, calculate and are valid solids", "[fission-file]") {
    World world;
    std::size_t count = 0;
    for (const auto& entry : fs::directory_iterator(fs::path(FISSION_APP_EXAMPLES_DIR))) {
        if (entry.path().extension() != ".fission") {
            continue;
        }
        ++count;
        INFO(entry.path().filename().string());
        const OpenResult opened = open(entry.path());
        REQUIRE(opened.document);
        CHECK(opened.problems.empty());
        RecomputeCache cache;
        const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
        REQUIRE(result.has_value());
        bool anyShown = false;
        for (const auto& [id, body] : result->bodies) {
            const auto report = world.kernel->measure(body.solid);
            CHECK(report.valid);
            anyShown = anyShown || report.volume > 0.0;
        }
        CHECK(anyShown);
        for (const FeatureState& state : result->features) {
            CHECK(state.status == FeatureStatus::ok);
        }
    }
    CHECK(count == 4);
}

TEST_CASE("the preview of a file can be read alone", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "a.fission";
    REQUIRE(save(world.model(), file, extras()).ok);
    CHECK(readPreview(file) == extras().previewPng);
    REQUIRE(save(world.model(), file, SaveExtras{{}, "0.1.0", ""}).ok);
    CHECK(readPreview(file).empty());
    CHECK(readPreview(folder.path / "missing.fission").empty());
}

// --- embedded files (assets/) --------------------------------------------------------------

namespace {

Content bytesOfText(const std::string& text) {
    return {text.begin(), text.end()};
}

/// The model with a step that names each of the files, as an import does.
Document withAssets(World& world, const std::map<std::string, Content>& files) {
    Document document = world.model();
    for (const auto& [name, content] : files) {
        const std::string given = document.addAsset(name, content);
        REQUIRE(given == name);
        FeatureDraft draft = defaultDraft(*world.registry.find("import"));
        draft.texts["asset"] = given;
        REQUIRE(document.addFeature(std::move(draft)));
    }
    return document;
}

const std::map<std::string, Content>& someFiles() {
    static const std::map<std::string, Content> files = {
        {"part.step", bytesOfText("ISO-10303-21;\nDATA;\nENDSEC;\n")},
        {"binary.bin", {0, 1, 2, 255, 254, 0, 0, 7}},
        {"empty.txt", {}},
    };
    return files;
}

} // namespace

TEST_CASE("embedded files come back byte for byte after saving and opening", "[fission-file]") {
    World world;
    TempFolder folder;
    const Document original = withAssets(world, someFiles());
    const fs::path file = folder.path / "model.fission";

    REQUIRE(save(original, file, extras()).ok);
    const OpenResult opened = open(file);

    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.document->sameContentAs(original));
    REQUIRE(opened.document->assets().size() == someFiles().size());
    for (const auto& [name, content] : someFiles()) {
        REQUIRE(opened.document->assets().contains(name));
        CHECK(*opened.document->assets().at(name) == content);
    }
    CHECK(opened.previewPng == extras().previewPng);
}

TEST_CASE("a file without embedded files opens with none", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    REQUIRE(save(world.model(), file, extras()).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.document->assets().empty());
}

TEST_CASE("a file that no step names any more is not saved", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    Document document = withAssets(world, someFiles());
    document.addAsset("forgotten.step", bytesOfText("no step uses me"));
    REQUIRE(save(document, file, extras()).ok);
    const OpenResult opened = open(file);
    REQUIRE(opened.document);
    CHECK(opened.document->assets().size() == someFiles().size());
    CHECK_FALSE(opened.document->assets().contains("forgotten.step"));
}

TEST_CASE("names that could leave the assets folder are refused", "[fission-file]") {
    const std::vector<std::string> badNames = {"",          "../evil", "a/b.step",
                                               "a\\b.step", ".hidden", std::string("x\0y", 3)};
    for (const std::string& name : badNames) {
        CAPTURE(name);
        CHECK_FALSE(isValidAssetName(name));
    }
    CHECK(isValidAssetName("part 1 (final).step"));

    // The document makes names safe itself, so a bad name never reaches the file.
    World world;
    Document document = world.model();
    CHECK(document.addAsset("../evil/part.step", {1}) == "_evil_part.step");
    CHECK(document.addAsset(".hidden", {1}) == "hidden");
    CHECK(document.addAsset("", {1}) == "file");
}

TEST_CASE("a flipped byte never hands out a wrong embedded file silently", "[fission-file]") {
    World world;
    TempFolder folder;
    const fs::path file = folder.path / "model.fission";
    const Document original = withAssets(world, someFiles());
    REQUIRE(save(original, file, extras()).ok);
    const std::string whole = slurp(file);
    for (std::size_t at = 0; at < whole.size(); at += 5) {
        std::string copy = whole;
        copy[at] ^= 0x10;
        spit(file, copy);
        const OpenResult opened = open(file);
        if (opened.document) {
            CHECK(opened.document->sameContentAs(original));
        }
    }
}

// The first file with a group and a step `dock` (format 12, AP-5.3): a ball on tip 2 of a star.
// Written once, never changed.
TEST_CASE("write the version 12 fixture file with a group", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v12") / "docked.fission";
    fs::create_directories(fixtureFolder("v12"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture docked v12";
    const FeatureId star = *document.addFeature(defaultDraft(*world.registry.find("star")));
    const FeatureId ball = *document.addFeature(defaultDraft(*world.registry.find("sphere")));
    const BodyId on = document.findFeature(star)->outputs.front();
    FeatureDraft dock = defaultDraft(*world.registry.find(std::string(kDockType)));
    dock.inputs = {document.findFeature(ball)->outputs.front(), on};
    dock.params.at("away").expression = "1,5";
    const FeatureId docked = *document.addFeature(std::move(dock));

    RecomputeCache cache;
    const auto result = recompute(document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    const BodyResult& body = result->bodies.at(on);
    const BodyLooks looks = describeBody(body.faces, world.kernel->signatures(body.solid));
    for (const FoundTip& tip : tipsOf(document, world.registry, *result, looks)) {
        if (tip.number == 2) {
            REQUIRE(document.setFeatureRefs(docked, std::string(kDockSlot), {tip.ref}));
        }
    }
    History history(std::move(document));
    REQUIRE(history.execute(makeAddGroup("Öse", {ball, docked}, "eyelet", 3)));
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(history.document(), target, fixed).ok);
}

TEST_CASE("the version 12 fixture file with a group still opens and calculates",
          "[fission-file][dock]") {
    World world;
    OpenResult opened = open(fixtureFolder("v12") / "docked.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 12);
    REQUIRE(opened.document->groups().size() == 1);
    const StepGroup& group = opened.document->groups().front();
    CHECK(group.name == "Öse");
    CHECK(group.part == "eyelet");
    CHECK(group.partVersion == 3);
    REQUIRE(group.steps.size() == 2);
    const Feature& dock = opened.document->features().back();
    CHECK(dock.type == kDockType);
    REQUIRE(dock.refs.at(std::string(kDockSlot)).size() == 1);

    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    for (const FeatureState& state : result->features) {
        CHECK(state.status == FeatureStatus::ok);
    }
}

TEST_CASE("write the version 13 fixture file with a kit", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v13") / "kit.fission";
    fs::create_directories(fixtureFolder("v13"));
    if (fs::exists(target)) {
        return;
    }
    History history{Document(1000)};
    const Kit kit = fission::testing::kitOf("tag", true);
    const KitTools tools{world.registry, {}, {}, "de"};
    KitRequest request;
    request.choices = {{"base", "disc"}};
    const KitOutcome made = applyKit(history, kit, tools, request, {"startKit", {}});
    REQUIRE(made.state == KitOutcome::State::done);
    // Adapted by the person: the drill stands off the middle.
    const auto& steps = history.document().features();
    REQUIRE(history.execute(makeSetFeatureValue(steps.at(1).id, "x", "3")));
    Document document = history.document();
    document.title = "Fixture kit v13";
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 13 fixture file with a kit still opens and goes on", "[fission-file]") {
    World world;
    OpenResult opened = open(fixtureFolder("v13") / "kit.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    const StepGroup group = opened.document->groups().at(0);
    REQUIRE(group.kit);
    CHECK(group.kit->kit == "tag");
    CHECK(group.kit->choices.at("base") == "disc");
    CHECK(changedRoles(*opened.document, world.registry, group) == std::set<std::string>{"drill"});
    History history{std::move(*opened.document)};
    KitRequest request;
    request.group = group.id;
    request.choices = {{"base", "square"}};
    CHECK(applyKit(history, fission::testing::kitOf("tag", true), {world.registry, {}, {}, "de"},
                   request, {"kitOption", {}})
              .state == KitOutcome::State::done);
    CHECK(history.document().features().at(0).type == "box");
    CHECK(history.document().features().at(1).params.at("x").expression == "3");
}

// The first file with a cookie cutter (AP-4.5d; a new kind of step, no new format). Written once,
// never changed.
TEST_CASE("write the version 12 fixture file with a cookie cutter", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v12") / "cookie-cutter.fission";
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture cookie cutter v12";
    FeatureDraft drawing = defaultDraft(*world.registry.find("sketch"));
    drawing.sketch->elements = {
        {"L1", SketchElementKind::line, {{0, 0}, {40, 0}}},
        {"S1", SketchElementKind::spline, {{40, 0}, {48, 20}, {25, 32}, {20, 24}}},
        {"L2", SketchElementKind::line, {{20, 24}, {0, 0}}}};
    drawing.sketch->lastNumber[static_cast<std::size_t>(SketchElementKind::line)] = 2;
    drawing.sketch->lastNumber[static_cast<std::size_t>(SketchElementKind::spline)] = 1;
    const FeatureId sketch = *document.addFeature(std::move(drawing));
    FeatureDraft cutter = defaultDraft(*world.registry.find("cookieCutter"));
    cutter.texts["sketch"] = sketch.value;
    cutter.texts["region"] = "L1+L2+S1";
    cutter.params.at("height").expression = "15";
    cutter.params.at("blade").expression = "1,2 mm";
    cutter.params.at("sharpen").expression = "1";
    document.addFeature(std::move(cutter));
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 12 fixture file with a cookie cutter still opens and looks the same",
          "[fission-file][cutter]") {
    World world;
    OpenResult opened = open(fixtureFolder("v12") / "cookie-cutter.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 12);
    const Feature& step = opened.document->features().back();
    CHECK(step.type == "cookieCutter");
    CHECK(step.texts.at("region") == "L1+L2+S1");
    CHECK(step.params.at("blade").expression == "1,2 mm");
    CHECK(step.params.at("rim").expression == "6");
    CHECK(step.params.at("sharpen").expression == "1");
    const auto meshes = fission::geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache, {},
                                  nullptr, meshes.get());
    REQUIRE(result.has_value());
    REQUIRE(result->state(step.id)->status == FeatureStatus::ok);
    const auto report = world.kernel->measure(result->bodies.at(step.outputs.front()).solid);
    CHECK(report.valid);
    CHECK(report.boxMax.z == Approx(15.0).margin(1e-4));
    CHECK(report.boxMin.x == Approx(-6.0).margin(1e-3));
}

TEST_CASE("write the version 14 fixture file with a vase", "[.generate-fixtures]") {
    World world;
    const fs::path target = fixtureFolder("v14") / "vase.fission";
    fs::create_directories(fixtureFolder("v14"));
    if (fs::exists(target)) {
        return;
    }
    Document document(1000);
    document.title = "Fixture vase v14";
    FeatureDraft draft = defaultDraft(*world.registry.find("vase"));
    for (const auto& [name, value] :
         {std::pair{"bellyHeight", "30"}, std::pair{"neckHeight", "70"}, std::pair{"topOwn", "1"},
          std::pair{"topCorners", "6"}, std::pair{"topFluting", "50"}, std::pair{"floorOwn", "1"},
          std::pair{"floor", "3"}, std::pair{"waves", "0"}, std::pair{"lip", "2"}}) {
        draft.params.at(name).expression = value;
    }
    document.addFeature(std::move(draft));
    SaveExtras fixed{{}, "0.1.0", "2026-12-23T12:00:00Z"};
    REQUIRE(save(document, target, fixed).ok);
}

TEST_CASE("the version 14 fixture file with a vase still opens", "[fission-file][generator]") {
    World world;
    OpenResult opened = open(fixtureFolder("v14") / "vase.fission");
    REQUIRE(opened.document);
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 14);
    CHECK(opened.document->features().front().params.at("lip").expression == "2");
    RecomputeCache cache;
    const auto result = recompute(*opened.document, world.registry, *world.kernel, cache);
    REQUIRE(result.has_value());
    REQUIRE(result->bodies.size() == 1);
    const auto report = world.kernel->measure(result->bodies.begin()->second.solid);
    CHECK(report.valid);
    CHECK(report.boxMax.z - report.boxMin.z == Approx(120.0).margin(1e-6));
}
