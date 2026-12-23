// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The start page (AP-5.4): what its tiles lead to, the gallery of finished things, and what is
// shown of files that are gone or damaged and of the combinations the person kept.
//
// The hidden test "write the examples of the gallery" makes resources/inspiration/*/; the pictures
// are taken with scripts/tools/make_gallery_pictures.py.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/part.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/sketch/planegcs_solver.h"
#include "fission/io/fission_file.h"
#include "fission/services/kit_combinations.h"
#include "fission/services/recent_files.h"
#include "fission/ui/document_model.h"
#include "fission/ui/file_controller.h"
#include "fission/ui/kit_controller.h"
#include "fission/ui/part_controller.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/start_controller.h"

#include "../kit_world.h"
#include "../naming/refs_support.h"

namespace fs = std::filesystem;
namespace core = fission::core;
namespace geo = fission::geo;
using namespace fission::ui;
using Values = std::map<std::string, std::string>;

namespace {

void application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
}

geo::occt::KernelOptions withFonts() {
    geo::occt::KernelOptions options;
    for (const char* file :
         {"IBMPlexSans-Regular", "IBMPlexSans-Bold", "IBMPlexSans-Italic", "IBMPlexMono-Bold"}) {
        options.fontFiles.push_back(std::string(FISSION_APP_FONTS_DIR) + "/" + file + ".ttf");
    }
    return options;
}

/// The program without its window.
struct Program {
    explicit Program(const QString& data = {}) : kernel(geo::occt::makeKernel(withFonts())) {
        application();
        model = std::make_unique<DocumentModel>(
            kernel, nullptr,
            std::shared_ptr<const geo::SketchSolver>(geo::sketch::makePlaneGcsSolver()),
            std::shared_ptr<const geo::MeshKernel>(geo::mesh::makeMeshKernel()));
        parts = std::make_unique<PartController>(model.get());
        kits = std::make_unique<KitController>(model.get(), parts.get());
        if (!data.isEmpty()) {
            recent = std::make_unique<fission::services::RecentFiles>(data + "/recent.ini");
            kits->setCombinations(std::make_unique<fission::services::KitCombinations>(
                data + QStringLiteral("/combinations")));
        }
        files = std::make_unique<FileController>(model.get(), recent.get());
        start = std::make_unique<StartController>(
            files.get(), kits.get(), [this](const QString& type, const QString& id) {
                if (type == QLatin1String("kit")) {
                    return kits->knows(id) && !hidden.contains(id);
                }
                if (type == QLatin1String("generator")) {
                    return model->featureTypes().find(id.toStdString()) != nullptr;
                }
                if (type == QLatin1String("part")) {
                    return parts->part(id) != nullptr;
                }
                return type == QLatin1String("mission") && missions &&
                       QFile::exists(QStringLiteral(FISSION_APP_MISSIONS_DIR "/") + id + ".json");
            });
    }
    QVariantMap tile(const QString& id) const {
        for (const QVariant& tile : start->tiles()) {
            if (tile.toMap()["id"].toString() == id) {
                return tile.toMap();
            }
        }
        return {};
    }
    QStringList targets(const QString& id) const {
        QStringList names;
        for (const QVariant& target : tile(id)["targets"].toList()) {
            names << target.toMap()["type"].toString() + ':' + target.toMap()["id"].toString();
        }
        return names;
    }

    bool missions = true;
    std::shared_ptr<const geo::GeometryKernel> kernel;
    QStringList hidden;
    std::unique_ptr<DocumentModel> model;
    std::unique_ptr<PartController> parts;
    std::unique_ptr<KitController> kits;
    std::unique_ptr<fission::services::RecentFiles> recent;
    std::unique_ptr<FileController> files;
    std::unique_ptr<StartController> start;
};

// --- making the examples ---------------------------------------------------------------------

struct Maker {
    fission::test::RefWorld world;

    explicit Maker(std::uint64_t seed, const char* title) {
        world.kernel = geo::occt::makeKernel(withFonts());
        world.document = core::Document(seed);
        world.document.title = title;
    }
    core::FeatureId add(const char* type, const Values& values = {},
                        const std::vector<core::FeatureId>& inputs = {}, const Values& words = {}) {
        std::vector<core::BodyId> bodies;
        for (const core::FeatureId& input : inputs) {
            bodies.push_back(world.bodyOf(input));
        }
        return world.add(type, values, std::move(bodies), words);
    }
    /// A step on the face of `base` whose name ends in `face`.
    core::FeatureId decorate(const char* type, const core::FeatureId& base, const std::string& face,
                             const Values& values, const Values& words) {
        const auto result = world.run();
        core::FeatureDraft draft = core::defaultDraft(*world.registry.find(type));
        draft.inputs = {world.bodyOf(base)};
        for (const core::NamedLook& look : world.looksOf(result, base).faces) {
            if (look.name.ends_with(face) && draft.refs["face"].empty()) {
                draft.refs["face"] = {world.pick(result, base, core::ElementKind::face, look.name)};
            }
        }
        REQUIRE_FALSE(draft.refs["face"].empty());
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, word] : words) {
            draft.texts[name] = word;
        }
        return *world.document.addFeature(std::move(draft));
    }
    void colour(const core::FeatureId& step, core::Color color) {
        world.document.setBodyColor(world.bodyOf(step), color);
    }
};

constexpr core::Color kRed{214, 66, 56}, kBlue{70, 136, 206}, kGold{242, 183, 56},
    kTeal{52, 166, 160}, kWhite{238, 238, 232}, kIce{116, 176, 222}, kGrey{150, 156, 166},
    kGreen{66, 156, 96}, kWood{176, 124, 74}, kViolet{146, 112, 200};

void keep(const char* id, const core::Document& document) {
    INFO(id);
    const fs::path folder = fs::path(FISSION_INSPIRATION_DIR) / id;
    fs::create_directories(folder);
    REQUIRE(
        fission::io::save(document, folder / "model.fission", {{}, "0.1.0", "2026-12-23T12:00:00Z"})
            .ok);
}

void keepKit(const char* id, const std::map<std::string, std::string>& choices) {
    const fs::path folder = fs::path(FISSION_INSPIRATION_DIR) / id;
    fs::create_directories(folder);
    const fission::services::KitCombination combination{"combination-1", id, "nameSign", choices,
                                                        ""};
    QFile file(QString::fromStdString((folder / "combination.json").string()));
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(QByteArray::fromStdString(fission::services::kitCombinationJson(combination)));
}

/// A building block on the top of the plate `base`, off its middle.
void putBlock(Maker& maker, const core::FeatureId& base, const char* key, double along,
              double across, const Values& measures = {}) {
    static const fission::testing::Library library;
    const core::Part* part = library.fn()(key);
    REQUIRE(part != nullptr);
    core::Document& document = maker.world.document;
    // The body as it is now: with the blocks that are on it already.
    core::BodyId body = maker.world.bodyOf(base);
    while (const auto user = document.consumerOf(body)) {
        body = document.findFeature(*user)->outputs.front();
    }
    const auto result = maker.world.run();
    const core::BodyResult& found = result.bodies.at(body);
    const core::BodyLooks looks =
        core::describeBody(found.faces, maker.world.kernel->signatures(found.solid));
    core::PartPlace place;
    place.target.emplace();
    place.target->body = body;
    place.target->along = along;
    place.target->across = across;
    std::vector<geo::NamedFace> names;
    core::ResolvedRef ref;
    for (const core::NamedLook& look : looks.faces) {
        names.push_back({look.id, look.name});
        if (look.name.ends_with("/box/top") && place.target->ref.name.empty()) {
            place.target->ref = {core::ElementKind::face, look.name, look.look};
            ref = {core::ElementKind::face, look.name, look.id};
        }
    }
    REQUIRE_FALSE(place.target->ref.name.empty());
    place.target->frame = core::dockFrame(*maker.world.kernel, found.solid, names, ref);
    core::History history(document);
    const auto made = core::insertPart(history, maker.world.registry, *part, place, "en");
    REQUIRE(made);
    document = history.document();
    for (std::size_t i = 0; i < part->info.measures.size(); ++i) {
        const auto wanted = measures.find(part->info.measures[i].name);
        if (wanted != measures.end()) {
            const auto index = document.indexOfParameter(made->measures[i]);
            REQUIRE(index);
            REQUIRE(document.setParameterExpression(made->measures[i], wanted->second));
        }
    }
}

} // namespace

TEST_CASE("write the examples of the gallery", "[.generate-gallery]") {
    keepKit("door-sign-wood", {{"shape", "rounded"},
                               {"rim", "wide"},
                               {"lettering", "raised"},
                               {"font", "bold"},
                               {"mount", "screws"},
                               {"colours", "wood"}});
    keepKit("star-sign", {{"shape", "star"},
                          {"rim", "narrow"},
                          {"lettering", "raised"},
                          {"font", "italic"},
                          {"mount", "hang"},
                          {"colours", "red"}});
    keepKit("engraved-sign", {{"shape", "hexagon"},
                              {"rim", "none"},
                              {"lettering", "engraved"},
                              {"font", "plain"},
                              {"mount", "glue"},
                              {"colours", "night"}});
    keepKit("round-sign", {{"shape", "round"},
                           {"rim", "wide"},
                           {"lettering", "raised"},
                           {"font", "typewriter"},
                           {"mount", "glue"},
                           {"colours", "mint"}});

    // Generators: one step each, every size stays a slider.
    const auto one = [](const char* id, std::uint64_t seed, const char* title, const char* type,
                        const Values& values, core::Color color, core::Color second) {
        INFO(id);
        Maker maker(seed, title);
        const core::FeatureId step = maker.add(type, values);
        const auto& outputs = maker.world.document.findFeature(step)->outputs;
        maker.world.document.setBodyColor(outputs.front(), color);
        if (outputs.size() > 1) {
            maker.world.document.setBodyColor(outputs[1], second);
        }
        keep(id, maker.world.document);
    };
    one("christmas-bauble", 5401, "Bauble", "bauble", {{"diameter", "64"}, {"rings", "2"}}, kRed,
        kGold);
    one("twisted-vase", 5402, "Twisted vase", "vase",
        {{"height", "140"}, {"corners", "8"}, {"fluting", "60"}, {"twist", "60"}, {"wall", "2"}},
        kTeal, kTeal);
    one("box-with-lid", 5403, "Box with a lid", "boxWithLid", {{"width", "90"}}, kBlue, kWhite);
    one("sliding-box", 5404, "Box with a sliding lid", "boxWithLid",
        {{"width", "100"}, {"depth", "60"}, {"height", "28"}, {"sliding", "1"}}, kViolet, kGold);
    one("snowflake", 5405, "Snowflake", "snowflake", {{"seed", "7"}, {"bore", "3"}}, kIce, kIce);
    one("snow-crystal", 5406, "Crystal pendant", "snowflake",
        {{"seed", "42"}, {"diameter", "60"}, {"branches", "2"}, {"web", "3"}, {"bore", "3"}},
        kWhite, kWhite);
    one("lucky-star", 5407, "Christmas star", "starGenerator", {{"outerDiameter", "90"}}, kGold,
        kGold);
    one("pen-cup", 5408, "Pen cup", "vase",
        {{"height", "95"},
         {"footDiameter", "76"},
         {"bellyDiameter", "76"},
         {"neckDiameter", "76"},
         {"rimDiameter", "76"},
         {"corners", "6"},
         {"wall", "2.4"}},
        kGreen, kGreen);
    one("flower-bowl", 5409, "Flower bowl", "vase",
        {{"height", "50"},
         {"footDiameter", "60"},
         {"bellyDiameter", "76"},
         {"neckDiameter", "90"},
         {"rimDiameter", "98"},
         {"corners", "8"},
         {"fluting", "50"},
         {"wall", "2.4"}},
        kViolet, kViolet);
    one("gear", 5410, "Gear", "gear",
        {{"teeth", "24"}, {"module", "2"}, {"hubHeight", "6"}, {"hubDiameter", "16"}}, kGrey,
        kGrey);

    { // Rings that cross each other on a disc with a rim.
        Maker maker(5411, "Mandala coaster");
        const auto disc = maker.add("cylinder", {{"radius", "46"}, {"height", "2.4"}});
        const auto petal = maker.add(
            "tube", {{"radius", "16"}, {"wall", "2"}, {"height", "4"}, {"x", "25"}, {"z", "1"}});
        const auto petals = maker.add("kaleidoscope", {{"count", "8"}, {"anchor", "6"}}, {petal});
        const auto rim = maker.add("tube", {{"radius", "46"}, {"wall", "3"}, {"height", "5"}});
        const auto whole = maker.add("combine", {}, {disc, petals, rim}, {{"mode", "merge"}});
        maker.colour(whole, kTeal);
        keep("mandala-coaster", maker.world.document);
    }
    {
        Maker maker(5412, "Honeycomb coaster");
        const auto disc = maker.add("prism", {{"sides", "6"}, {"radius", "50"}, {"height", "3.2"}});
        const auto open = maker.decorate("perforate", disc, "/top",
                                         {{"cellSize", "11"}, {"web", "2"}, {"margin", "5"}},
                                         {{"pattern", "honeycomb"}});
        maker.colour(open, kGold);
        keep("honeycomb-coaster", maker.world.document);
    }
    { // A tin with a lid that has a collar inside.
        Maker maker(5413, "Tin for scented herbs");
        const auto outer = maker.add("cylinder", {{"radius", "32"}, {"height", "34"}});
        const auto room = maker.add("cylinder", {{"radius", "29.6"}, {"height", "40"}, {"z", "2"}});
        const auto tin = maker.add("combine", {}, {outer, room}, {{"mode", "subtract"}});
        const auto plate =
            maker.add("cylinder", {{"radius", "32"}, {"height", "2.4"}, {"x", "76"}});
        const auto open = maker.decorate("perforate", plate, "/top",
                                         {{"cellSize", "9"}, {"web", "1.8"}, {"margin", "6"}}, {});
        const auto collar = maker.add(
            "tube", {{"radius", "29.3"}, {"wall", "2"}, {"height", "5"}, {"x", "76"}, {"z", "2"}});
        const auto lid = maker.add("combine", {}, {open, collar}, {{"mode", "merge"}});
        maker.colour(tin, kGreen);
        maker.colour(lid, kWhite);
        keep("voronoi-lid", maker.world.document);
    }
    {
        Maker maker(5414, "Knob with a good grip");
        const auto body = maker.add("cylinder", {{"radius", "18"}, {"height", "16"}});
        const auto grip = maker.decorate("knurl", body, "/side", {{"count", "36"}}, {});
        const auto bore = maker.add("cylinder", {{"radius", "3.1"}, {"height", "14"}, {"z", "-2"}});
        const auto knob = maker.add("combine", {}, {grip, bore}, {{"mode", "subtract"}});
        maker.colour(knob, kGrey);
        keep("desk-knob", maker.world.document);
    }
    { // The structure makes it a free-form body.
        Maker maker(5415, "Small tray with wood grain");
        const auto body = maker.add(
            "box", {{"width", "80"}, {"depth", "50"}, {"height", "18"}, {"cornerRadius", "6"}});
        const auto room = maker.add("box", {{"width", "74"},
                                            {"depth", "44"},
                                            {"height", "20"},
                                            {"cornerRadius", "3"},
                                            {"z", "3"}});
        const auto tray = maker.add("combine", {}, {body, room}, {{"mode", "subtract"}});
        const auto grain = maker.decorate("texture", tray, "/front",
                                          {{"structureSize", "6"}, {"pointSpacing", "0.4"}}, {});
        maker.colour(grain, kWood);
        keep("wood-tray", maker.world.document);
    }
    {
        Maker maker(5416, "Paperweight");
        const auto ball = maker.add("hemisphere", {{"radius", "30"}});
        const auto stone = maker.add("deform", {{"facets", "70"}}, {ball}, {{"kind", "lowPoly"}});
        maker.colour(stone, kViolet);
        keep("low-poly-stone", maker.world.document);
    }
    {
        Maker maker(5417, "Cloud");
        const auto left = maker.add("sphere", {{"radius", "14"}, {"x", "-20"}, {"z", "-6"}});
        const auto middle = maker.add("sphere", {{"radius", "20"}, {"z", "-8"}});
        const auto right = maker.add("sphere", {{"radius", "16"}, {"x", "22"}, {"z", "-7"}});
        const auto melted = maker.add("smoothCombine", {{"softness", "6"}}, {middle, left, right});
        // It stands on a flat side.
        const auto below =
            maker.add("box", {{"width", "120"}, {"depth", "80"}, {"height", "30"}, {"z", "-30"}});
        const auto cloud = maker.add("combine", {}, {melted, below}, {{"mode", "subtract"}});
        maker.colour(cloud, kIce);
        keep("cloud", maker.world.document);
    }
    {
        Maker maker(5418, "Keychain");
        const auto plate = maker.add(
            "box", {{"width", "64"}, {"depth", "22"}, {"height", "3"}, {"cornerRadius", "8"}});
        const auto eye =
            maker.add("cylinder", {{"radius", "3"}, {"height", "9"}, {"x", "-25"}, {"z", "-3"}});
        const auto base = maker.add("combine", {}, {plate, eye}, {{"mode", "subtract"}});
        const auto name =
            maker.add("text", {{"size", "13"}, {"height", "1.6"}, {"x", "5"}, {"z", "3"}}, {},
                      {{"text", "Mia"}, {"style", "bold"}});
        maker.colour(base, kRed);
        maker.colour(name, kWhite);
        keep("keychain", maker.world.document);
    }
    {
        Maker maker(5419, "House number");
        const auto plate = maker.add(
            "box", {{"width", "110"}, {"depth", "90"}, {"height", "4"}, {"cornerRadius", "10"}});
        const auto digits = maker.add("text", {{"size", "60"}, {"height", "4"}, {"z", "4"}}, {},
                                      {{"text", "12"}, {"style", "bold"}});
        maker.colour(plate, {38, 52, 86});
        maker.colour(digits, kWhite);
        keep("house-number", maker.world.document);
    }
    { // Printed lying on its back, the hooks up.
        Maker maker(5420, "Hook rail");
        const auto plate = maker.add(
            "box", {{"width", "150"}, {"depth", "44"}, {"height", "6"}, {"cornerRadius", "6"}});
        putBlock(maker, plate, "wallHook", -38, 0);
        putBlock(maker, plate, "wallHook", 38, 0);
        putBlock(maker, plate, "screwHoles", 0, 0,
                 {{"Columns", "2"}, {"Rows", "1"}, {"SpacingX", "130"}});
        core::Document& document = maker.world.document;
        document.setBodyColor(document.features().back().outputs.front(), kBlue);
        keep("hook-rail", document);
    }
    {
        Maker maker(5421, "Cable holder");
        const auto plate = maker.add(
            "box", {{"width", "90"}, {"depth", "26"}, {"height", "4"}, {"cornerRadius", "5"}});
        for (const double x : {-28.0, 0.0, 28.0}) {
            putBlock(maker, plate, "cableClip", x, 0);
        }
        core::Document& document = maker.world.document;
        document.setBodyColor(document.features().back().outputs.front(), kGreen);
        keep("cable-holder", document);
    }
    { // A house with a chimney.
        Program program;
        const std::vector<core::SketchPoint> corners = {{-25, 0}, {25, 0},  {25, 30},
                                                        {18, 37}, {18, 50}, {10, 50},
                                                        {10, 45}, {0, 55},  {-25, 30}};
        Maker maker(5422, "House cookie cutter");
        core::FeatureDraft draft = core::defaultDraft(*maker.world.registry.find("sketch"));
        QStringList region;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            region << QStringLiteral("L%1").arg(i + 1);
            draft.sketch->elements.push_back({region.back().toStdString(),
                                              core::SketchElementKind::line,
                                              {corners[i], corners[(i + 1) % corners.size()]}});
        }
        draft.sketch->lastNumber[static_cast<std::size_t>(core::SketchElementKind::line)] =
            static_cast<int>(corners.size());
        const auto sketch = maker.world.document.addFeature(std::move(draft));
        const QString id = QString::fromStdString(sketch->value);
        program.model->replaceDocument(maker.world.document);
        program.model->waitForCalculation();
        const QString made = program.model->addCookieCutter(id, region.join('+'));
        REQUIRE_FALSE(made.isEmpty());
        program.model->waitForCalculation();
        core::Document document = program.model->document();
        document.setBodyColor(core::BodyId{made.toStdString()}, kRed);
        keep("cookie-cutter", document);
    }
}

// --- the gallery -----------------------------------------------------------------------------

TEST_CASE("start page: every example of the gallery opens, is valid and can be printed",
          "[ui][start][gallery]") {
    Program program;
    const QVariantList gallery = program.start->gallery();
    REQUIRE(gallery.size() >= 20);
    std::set<QString> kinds; // what they are made with: no 20 signs
    int kits = 0;
    for (const QVariant& entry : gallery) {
        const QString id = entry.toMap()["id"].toString();
        INFO(id.toStdString());
        CHECK_FALSE(entry.toMap()["name"].toString().isEmpty());
        REQUIRE(program.start->openExample(id));
        program.model->waitForCalculation();
        // A copy: it belongs to no file, so that saving asks where to.
        CHECK(program.files->filePath().isEmpty());
        CHECK(program.kits->isOpen() == entry.toMap()["kit"].toBool());
        kits += entry.toMap()["kit"].toBool() ? 1 : 0;
        for (const QVariant& step : program.model->recipe()) {
            INFO(QJsonDocument::fromVariant(step).toJson().toStdString());
            CHECK(step.toMap()["state"].toString() == "ok");
            kinds.insert(step.toMap()["type"].toString());
        }
        const auto result = program.model->result();
        REQUIRE(result);
        std::size_t shown = 0;
        for (const core::Body& body : program.model->document().bodies()) {
            const auto made = result->bodies.find(body.id);
            if (made == result->bodies.end() || program.model->document().consumerOf(body.id)) {
                continue;
            }
            ++shown;
            CHECK((made->second.isFree() || program.kernel->measure(made->second.solid).valid));
        }
        CHECK(shown > 0);
        PrintCheckController check(program.model.get(), program.kernel);
        check.setEnabled(true);
        REQUIRE(check.waitUntilIdle(120000));
        for (const QVariant& finding : check.findings()) {
            UNSCOPED_INFO(finding.toMap()["code"].toString().toStdString()
                          << " " << finding.toMap()["value"].toDouble());
        }
        CHECK(check.traffic() != "red");
        program.kits->close();
    }
    CHECK(kits * 3 < gallery.size());
    for (const char* kind : {"kaleidoscope", "perforate", "knurl", "texture", "text", "dock",
                             "vase", "cookieCutter", "smoothCombine"}) {
        INFO(kind);
        CHECK(kinds.contains(QString::fromLatin1(kind)));
    }
}

TEST_CASE("start page: the pictures of the gallery are there and small", "[ui][start][gallery]") {
    Program program;
    std::uintmax_t all = 0;
    for (const QVariant& entry : program.start->gallery()) {
        const QString id = entry.toMap()["id"].toString();
        INFO(id.toStdString());
        const fs::path file = fs::path(FISSION_INSPIRATION_DIR) / id.toStdString() / "preview.png";
        REQUIRE(fs::exists(file));
        all += fs::file_size(file);
        const QImage picture(QString::fromStdString(file.string()));
        CHECK(picture.width() >= 360);
        CHECK(picture.hasAlphaChannel()); // it lies on the light and the dark page
    }
    CHECK(all <= 3U * 1024U * 1024U);
}

TEST_CASE("start page: an example of a kit opens with exactly its options", "[ui][start]") {
    Program program;
    REQUIRE(program.start->openExample("round-sign"));
    program.model->waitForCalculation();
    REQUIRE(program.kits->isOpen());
    const auto wanted = fission::services::parseKitCombination(fission::testing::textOfFile(
        fs::path(FISSION_INSPIRATION_DIR) / "round-sign" / "combination.json"));
    REQUIRE(wanted);
    const auto& groups = program.model->document().groups();
    REQUIRE(groups.size() == 1);
    REQUIRE(groups.front().kit);
    CHECK(groups.front().kit->choices == wanted->choices);
    CHECK_FALSE(program.start->openExample("nothing"));
    // One step back: the empty project.
    REQUIRE(program.model->undo());
    CHECK(program.model->recipe().isEmpty());
}

// --- the tiles -------------------------------------------------------------------------------

TEST_CASE("start page: tiles only lead to what is there", "[ui][start]") {
    Program program;
    program.start->setLanguage("de");
    CHECK(program.targets("sign") == QStringList{"kit:nameSign"});
    CHECK(program.targets("christmas") == QStringList{"generator:bauble", "generator:snowflake",
                                                      "generator:starGenerator",
                                                      "mission:christmas-star"});
    CHECK(program.targets("holder") ==
          QStringList{"mission:wall-bracket", "part:wallHook", "part:screwHoles"});
    CHECK(program.targets("box") == QStringList{"generator:boxWithLid", "mission:box-with-lid"});
    CHECK(program.targets("empty") == QStringList{"do:empty"});
    CHECK(program.tile("sign")["name"].toString() == "Schild");
    program.start->setLanguage("en");
    CHECK(program.tile("sign")["name"].toString() == "Sign");
    // A kit that comes later brings its tile along; until then nothing announces it.
    for (const auto& [tile, kit] : {std::pair{"card", "cards"}, std::pair{"figure", "figures"}}) {
        CHECK(program.tile(tile).isEmpty() != program.kits->knows(kit));
    }
    CHECK(program.targets("vase") ==
          QStringList{program.kits->knows("vases") ? "kit:vases" : "generator:vase"});
    // Without the missions the others stay.
    program.missions = false;
    CHECK(program.targets("box") == QStringList{"generator:boxWithLid"});
    program.hidden << "nameSign";
    CHECK(program.tile("sign").isEmpty());
}

TEST_CASE("start page: a kit takes the place of the generator once it is there", "[ui][start]") {
    Program program;
    const auto tiles = [](const char* kit) {
        return QByteArray(R"({"format":1,"tiles":[{"id":"a","picture":"icon:kit",
            "name":{"en":"A"},"text":{"en":"a"},"targets":[{"type":"kit","id":")") +
               kit + R"(","name":{"en":"K"},"instead":
            {"type":"generator","id":"vase","name":{"en":"G"}}}]}]})";
    };
    REQUIRE(program.start->setTiles(tiles("nameSign")));
    CHECK(program.targets("a") == QStringList{"kit:nameSign"});
    REQUIRE(program.start->setTiles(tiles("notThereYet")));
    CHECK(program.targets("a") == QStringList{"generator:vase"});
    // A damaged file leaves the tiles as they are.
    CHECK_FALSE(program.start->setTiles("{ cut off"));
    CHECK_FALSE(program.start->setTiles(R"({"format":2,"tiles":[]})"));
    CHECK(program.start->tiles().size() == 1);
}

// --- the files opened last and the combinations ----------------------------------------------

TEST_CASE("start page: files that are gone or damaged are told apart", "[ui][start]") {
    application();
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const fs::path place = folder.path().toStdString();
    const auto example = [&](const char* name) {
        fs::copy_file(fs::path(FISSION_APP_EXAMPLES_DIR) / "star.fission", place / name);
        return QString::fromStdString((place / name).string());
    };
    const QString fine = example("fine.fission");
    const QString gone = example("gone.fission");
    const QString cut = example("cut.fission");
    const QString notOne = example("notOne.fission");
    Program program(folder.path());
    for (const QString& path : {fine, gone, cut, notOne}) {
        REQUIRE(program.files->openPath(path));
    }
    fs::remove(gone.toStdString());
    fs::resize_file(cut.toStdString(), fs::file_size(cut.toStdString()) / 2);
    {
        QFile file(notOne);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("a shopping list");
    }
    program.start->lookAgain();
    const QVariantList recent = program.start->recent();
    REQUIRE(recent.size() == 4); // the one that is gone is named, not hidden
    CHECK(recent.at(0).toMap()["name"].toString() == "notOne");
    const auto state = [&](const QString& path) {
        return program.start->look(path)["state"].toString();
    };
    CHECK(state(fine) == "waiting"); // never in the interface thread
    for (const QString& path : {gone, cut, notOne}) {
        CHECK(state(path) == "waiting");
    }
    REQUIRE(program.start->waitUntilIdle(20000));
    CHECK(state(fine) == "fine");
    CHECK(state(gone) == "missing");
    CHECK(state(cut) == "damaged");
    CHECK(state(notOne) == "damaged");
    program.start->forget(gone);
    CHECK(program.start->recent().size() == 3);
}

TEST_CASE("start page: combinations of all kits with a picture, each opens a new project",
          "[ui][start]") {
    application();
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString place = folder.path() + QStringLiteral("/combinations");
    {
        fission::services::KitCombinations kept(place);
        REQUIRE_FALSE(
            kept.add({{}, "Round one", "nameSign", {{"shape", "round"}}, "7K3QX2"}).empty());
        REQUIRE_FALSE(kept.add({{}, "Of another time", "goneKit", {}, ""}).empty());
        QFile damaged(place + QStringLiteral("/combination-9.json"));
        REQUIRE(damaged.open(QIODevice::WriteOnly));
        damaged.write("{ cut off");
    }
    Program program(folder.path());
    const QVariantList all = program.start->combinations();
    REQUIRE(all.size() == 2);
    CHECK_FALSE(all.at(0).toMap()["kit"].toString().isEmpty());
    CHECK(all.at(1).toMap()["kit"].toString().isEmpty());
    CHECK(program.start->unreadableCombinations() == QStringList{"combination-9.json"});
    const QString first = all.at(0).toMap()["id"].toString();
    const QString other = all.at(1).toMap()["id"].toString();
    CHECK(program.start->pictureOf(first)["state"].toString() == "waiting");
    CHECK(program.start->pictureOf(other)["state"].toString() == "waiting");
    REQUIRE(program.start->waitUntilIdle(120000));
    CHECK(program.start->pictureOf(first)["state"].toString() == "fine");
    CHECK(program.start->pictureOf(first)["picture"].toString().size() > 1000);
    CHECK(program.start->pictureOf(other)["state"].toString() == "none");
    CHECK(program.model->recipe().isEmpty()); // the picture is not made in the person's project

    REQUIRE(program.kits->startCombination(first));
    const auto& group = program.model->document().groups().front();
    REQUIRE(group.kit);
    CHECK(group.kit->choices.at("shape") == "round");
    CHECK(group.kit->choices.at("rim") == "narrow"); // what it does not say is the usual
    CHECK(program.kits->seed() == "7K3QX2");
    CHECK_FALSE(program.kits->startCombination(other));
}
