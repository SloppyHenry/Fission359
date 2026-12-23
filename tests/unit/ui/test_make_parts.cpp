// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Writes the parts the program brings along (resources/parts/, AP-5.3). Hidden: run it after a
// change here with `fission_unit_tests "write the parts of the library"` and commit the files.
//
// How a part is built: its docking point is the origin, +Z leads away from the body it is put on.
// On an edge or a tip +X runs along it.

#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QColor>
#include <QImage>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/part_file.h"
#include "fission/ui/shape_previews.h"

using namespace fission::core;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

struct Workshop {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();

    Workshop() { fission::features::registerBuiltinFeatures(registry); }

    BodyId step(Document& document, const char* type, const Values& values,
                std::vector<BodyId> inputs = {}, const Values& texts = {}) const {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : texts) {
            draft.texts.at(name) = text;
        }
        draft.inputs = std::move(inputs);
        document.addFeature(std::move(draft));
        return document.features().back().outputs.front();
    }

    void measure(Part& part, const char* name, const char* value, LocalText label,
                 LocalText comment, SliderRange range, QuantityKind kind = QuantityKind::length,
                 const char* fit = "", double fitLess = 0.0) const {
        part.document.addParameter({name, value, kind, ""});
        part.info.measures.push_back(
            {name, std::move(label), std::move(comment), range, fit, fitLess});
    }

    void finish(Part& part, const QColor& color, bool hole) const {
        RecomputeCache cache;
        const auto result = recompute(part.document, registry, *kernel, cache);
        REQUIRE(result);
        const auto body = bodyOf(part.document);
        REQUIRE(body);
        const QImage picture = fission::ui::drawShapePicture(
            kernel->tessellate(result->bodies.at(*body).solid, {0.05, 0.26}), color, hole,
            QSize(186, 156));
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        REQUIRE(picture.save(&buffer, "PNG"));
        part.previewPng.assign(png.begin(), png.end());
        REQUIRE(partIsUsable(part));
        const std::filesystem::path folder = FISSION_PARTS_DIR;
        std::filesystem::create_directories(folder);
        REQUIRE(fission::io::savePart(part, folder / (part.info.key + ".fissionpart"), "0.1.0").ok);
    }
};

Part named(const char* key, unsigned seed, LocalText name, LocalText description,
           LocalText keywords, PartUse use) {
    Part part;
    part.document = Document(seed);
    part.document.title = name.at("en");
    part.info.key = key;
    part.info.name = std::move(name);
    part.info.description = std::move(description);
    part.info.keywords = std::move(keywords);
    part.info.author = "Fission359";
    part.info.license = "CC0-1.0";
    part.info.use = use;
    return part;
}

} // namespace

TEST_CASE("write the parts of the library", "[.generate-parts]") {
    const Workshop shop;
    using On = PartDock::On;
    constexpr auto kPlain = QuantityKind::plain;
    constexpr auto kLength = QuantityKind::length;

    // A ring on a foot. On an edge or a tip the foot reaches round it.
    Part eyelet =
        named("eyelet", 5301, {{"de", "Aufhänger-Öse"}, {"en", "Hanging loop"}},
              {{"de", "Ein Ring für Band oder Haken."}, {"en", "A ring for a ribbon or a hook."}},
              {{"de", "Öse Ring Haken Band Faden aufhängen Anhänger Weihnachten"},
               {"en", "eyelet ring hook ribbon thread hang pendant christmas"}},
              PartUse::merge);
    shop.measure(eyelet, "Hole", "5", {{"de", "Ösenloch"}, {"en", "Loop_hole"}},
                 {{"de", "Durchmesser des Lochs"}, {"en", "Diameter of the hole"}}, {2, 20, 0.5});
    shop.measure(eyelet, "Rim", "2.5", {{"de", "Ösenrand"}, {"en", "Loop_rim"}},
                 {{"de", "Breite des Rings um das Loch"}, {"en", "Width of the ring"}},
                 {1.5, 8, 0.5});
    shop.measure(eyelet, "Thickness", "3", {{"de", "Ösendicke"}, {"en", "Loop_thickness"}},
                 {{"de", "Dicke des Rings"}, {"en", "Thickness of the ring"}}, {1, 12, 0.5});
    {
        Document& document = eyelet.document;
        const std::string low = "Hole / 2 + 2 * Rim - Thickness / 2";
        const BodyId ring = shop.step(
            document, "cylinder",
            {{"radius", "Hole / 2 + Rim"}, {"height", "Thickness"}, {"z", low}, {"rotY", "90"}});
        const BodyId foot = shop.step(document, "box",
                                      {{"width", "Thickness"},
                                       {"depth", "Hole / 2 + Rim"},
                                       {"height", "Hole / 2 + 2 * Rim"}});
        const BodyId whole = shop.step(document, "combine", {}, {ring, foot}, {{"mode", "merge"}});
        const BodyId hole = shop.step(
            document, "cylinder",
            {{"radius", "Hole / 2"}, {"height", "Thickness"}, {"z", low}, {"rotY", "90"}});
        shop.step(document, "combine", {}, {whole, hole}, {{"mode", "subtract"}});
    }
    eyelet.info.docks = {{{On::tip}, {{"away", "-Rim"}, {"along", "Thickness / 2"}}, "start"},
                         {{On::edge}, {{"away", "-Rim"}}, "middle"},
                         {{On::face}, {}, "middle"}};
    shop.finish(eyelet, QColor(242, 183, 56), false);

    // Screw holes for countersunk heads, in rows.
    Part holes = named("screwHoles", 5302, {{"de", "Schraubenlöcher"}, {"en", "Screw holes"}},
                       {{"de", "Löcher mit Senkung für Senkkopf-Schrauben, in Reihen."},
                        {"en", "Holes for countersunk screws, in rows."}},
                       {{"de", "Schraube Schraubenloch Bohrung Senkung Loch befestigen Wand"},
                        {"en", "screw hole bore countersink drill mount wall"}},
                       PartUse::subtract);
    shop.measure(holes, "Diameter", "4.5", {{"de", "Lochdurchmesser"}, {"en", "Hole_diameter"}},
                 {{"de", "Durchmesser der Schraubenlöcher"}, {"en", "Diameter of the screw holes"}},
                 {2, 8, 0.1});
    shop.measure(holes, "Sink", "2.2", {{"de", "Senkung"}, {"en", "Countersink"}},
                 {{"de", "So weit ragt der Schraubenkopf über das Loch hinaus"},
                  {"en", "How far the screw head reaches beyond the hole"}},
                 {0.5, 4, 0.1});
    shop.measure(holes, "Depth", "20", {{"de", "Lochtiefe"}, {"en", "Hole_depth"}},
                 {{"de", "Tiefe der Schraubenlöcher"}, {"en", "Depth of the screw holes"}},
                 {5, 100, 1});
    shop.measure(holes, "Columns", "2", {{"de", "Löcher_längs"}, {"en", "Holes_along"}},
                 {{"de", "Anzahl längs"}, {"en", "Number lengthwise"}}, {1, 6, 1}, kPlain);
    shop.measure(holes, "Rows", "2", {{"de", "Löcher_quer"}, {"en", "Holes_across"}},
                 {{"de", "Anzahl quer"}, {"en", "Number crosswise"}}, {1, 6, 1}, kPlain);
    shop.measure(holes, "SpacingX", "30",
                 {{"de", "Lochabstand_längs"}, {"en", "Hole_spacing_along"}},
                 {{"de", "Von Mitte zu Mitte, längs"}, {"en", "From middle to middle, lengthwise"}},
                 {17, 300, 1}, kLength, "along", 16);
    shop.measure(holes, "SpacingY", "30",
                 {{"de", "Lochabstand_quer"}, {"en", "Hole_spacing_across"}},
                 {{"de", "Von Mitte zu Mitte, quer"}, {"en", "From middle to middle, crosswise"}},
                 {17, 300, 1}, kLength, "across", 16);
    const Values grid{{"count", "Columns"},
                      {"spacing", "SpacingX"},
                      {"countB", "Rows"},
                      {"spacingB", "SpacingY"},
                      {"dirX", "1"}};
    const std::string firstX = "-(Columns - 1) * SpacingX / 2";
    const std::string firstY = "-(Rows - 1) * SpacingY / 2";
    {
        Document& document = holes.document;
        const BodyId shaft = shop.step(document, "cylinder",
                                       {{"radius", "Diameter / 2"},
                                        {"height", "Depth"},
                                        {"x", firstX},
                                        {"y", firstY},
                                        {"z", "-Depth"}});
        const BodyId head = shop.step(document, "cone",
                                      {{"radius", "Diameter / 2"},
                                       {"topRadius", "Diameter / 2 + Sink"},
                                       {"height", "Sink"},
                                       {"x", firstX},
                                       {"y", firstY},
                                       {"z", "-Sink"}});
        const BodyId one = shop.step(document, "combine", {}, {shaft, head}, {{"mode", "merge"}});
        shop.step(document, "pattern", grid, {one}, {{"mode", "grid"}});
    }
    holes.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(holes, QColor(116, 176, 222), true);

    // Feet, narrower towards the ground.
    Part feet = named("feet", 5303, {{"de", "Füße"}, {"en", "Feet"}},
                      {{"de", "Runde Füße, auf denen etwas steht."},
                       {"en", "Round feet for something to stand on."}},
                      {{"de", "Fuß Standfuß Abstandhalter Noppen stehen Gehäuse"},
                       {"en", "foot stand standoff bumper case"}},
                      PartUse::merge);
    shop.measure(feet, "Diameter", "12", {{"de", "Fußdurchmesser"}, {"en", "Foot_diameter"}},
                 {{"de", "Durchmesser eines Fußes am Körper"},
                  {"en", "Diameter of a foot where it meets the body"}},
                 {4, 30, 1});
    shop.measure(feet, "Height", "5", {{"de", "Fußhöhe"}, {"en", "Foot_height"}},
                 {{"de", "Höhe der Füße"}, {"en", "Height of the feet"}}, {1, 40, 0.5});
    shop.measure(feet, "Columns", "2", {{"de", "Füße_längs"}, {"en", "Feet_along"}},
                 {{"de", "Anzahl längs"}, {"en", "Number lengthwise"}}, {1, 4, 1}, kPlain);
    shop.measure(feet, "Rows", "2", {{"de", "Füße_quer"}, {"en", "Feet_across"}},
                 {{"de", "Anzahl quer"}, {"en", "Number crosswise"}}, {1, 4, 1}, kPlain);
    shop.measure(feet, "SpacingX", "40", {{"de", "Fußabstand_längs"}, {"en", "Foot_spacing_along"}},
                 {{"de", "Von Mitte zu Mitte, längs"}, {"en", "From middle to middle, lengthwise"}},
                 {5, 300, 1}, kLength, "along", 14);
    shop.measure(feet, "SpacingY", "30", {{"de", "Fußabstand_quer"}, {"en", "Foot_spacing_across"}},
                 {{"de", "Von Mitte zu Mitte, quer"}, {"en", "From middle to middle, crosswise"}},
                 {5, 300, 1}, kLength, "across", 14);
    {
        Document& document = feet.document;
        const BodyId foot = shop.step(document, "cone",
                                      {{"radius", "Diameter / 2"},
                                       {"topRadius", "Diameter / 2 * 0.8"},
                                       {"height", "Height"},
                                       {"x", firstX},
                                       {"y", firstY}});
        shop.step(document, "pattern", grid, {foot}, {{"mode", "grid"}});
    }
    feet.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(feet, QColor(150, 156, 166), false);
}
