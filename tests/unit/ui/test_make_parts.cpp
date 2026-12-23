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

    // A hinge that comes out of the printer ready to move: two leaves on the same axis, held by
    // cones of 45 degrees. The leaf at the bottom grows out of the body.
    Part hinge = named("hinge", 5304, {{"de", "Scharnier"}, {"en", "Hinge"}},
                       {{"de", "Ein bewegliches Scharnier, in einem Stück gedruckt."},
                        {"en", "A hinge that moves, printed in one piece."}},
                       {{"de", "Scharnier Gelenk Klappe Deckel Tür beweglich klappen"},
                        {"en", "hinge joint flap lid door movable fold"}},
                       PartUse::merge);
    shop.measure(hinge, "Width", "40", {{"de", "Scharnierbreite"}, {"en", "Hinge_width"}},
                 {{"de", "Länge der Drehachse"}, {"en", "Length of the axis"}}, {24, 150, 1});
    shop.measure(hinge, "Leaf", "18", {{"de", "Flügellänge"}, {"en", "Leaf_length"}},
                 {{"de", "Von der Achse bis zum Rand eines Flügels"},
                  {"en", "From the axis to the end of a leaf"}},
                 {12, 80, 1});
    shop.measure(hinge, "Thickness", "3", {{"de", "Flügeldicke"}, {"en", "Leaf_thickness"}},
                 {{"de", "Dicke der Flügel; das Gelenk ist doppelt so dick"},
                  {"en", "Thickness of the leaves; the joint is twice as thick"}},
                 {2.5, 6, 0.5});
    shop.measure(hinge, "Gap", "0.3", {{"de", "Scharnierspalt"}, {"en", "Hinge_gap"}},
                 {{"de", "Luft im Gelenk: zu wenig, und es klebt fest"},
                  {"en", "Air in the joint: too little and it sticks"}},
                 {0.2, 0.6, 0.05}, kLength, "clearance", -0.1);
    {
        Document& document = hinge.document;
        const auto box = [&](const std::string& width, const std::string& height,
                             const std::string& x, const std::string& z) {
            return shop.step(document, "box",
                             {{"width", width},
                              {"depth", "Thickness"},
                              {"height", height},
                              {"x", x},
                              {"y", "Thickness / 2"},
                              {"z", z}});
        };
        const auto knuckle = [&](const std::string& length, const std::string& x) {
            return shop.step(document, "cylinder",
                             {{"radius", "Thickness"},
                              {"height", length},
                              {"x", x},
                              {"y", "Thickness"},
                              {"z", "Leaf - (" + length + ") / 2"},
                              {"rotY", "90"}});
        };
        const auto cone = [&](const std::string& radius, const std::string& base, bool right) {
            const std::string sign = right ? "" : "-";
            return shop.step(document, "cone",
                             {{"radius", radius},
                              {"topRadius", "0"},
                              {"height", radius},
                              {"x", sign + "(" + base + " + (" + radius + ") / 2)"},
                              {"y", "Thickness"},
                              {"z", "Leaf - (" + radius + ") / 2"},
                              {"rotY", sign + "90"}});
        };
        const std::string outer = "Width / 4 - Gap";
        const std::string beside = "(3 * Width / 8 + Gap / 2)";
        const std::string pin = "0.6 * Thickness";
        const std::string socket = "0.6 * Thickness + 0.4143 * Gap";
        const BodyId fixed = shop.step(document, "combine", {},
                                       {box("Width", "Leaf - Thickness - Gap", "0", "0"),
                                        box(outer, "Leaf - Thickness / 2", beside, "0"),
                                        box(outer, "Leaf - Thickness / 2", "-" + beside, "0"),
                                        knuckle(outer, beside), knuckle(outer, "-" + beside)},
                                       {{"mode", "merge"}});
        const BodyId sockets = shop.step(
            document, "combine", {},
            {fixed, cone(socket, "Width / 4 + Gap", true), cone(socket, "Width / 4 + Gap", false)},
            {{"mode", "subtract"}});
        const BodyId moving =
            shop.step(document, "combine", {},
                      {box("Width", "Leaf - Thickness - Gap", "0", "Leaf + Thickness + Gap"),
                       box("Width / 2", "Leaf - Thickness / 2", "0", "Leaf + Thickness / 2"),
                       knuckle("Width / 2", "0"), cone(pin, "Width / 4", true),
                       cone(pin, "Width / 4", false)},
                      {{"mode", "merge"}});
        shop.step(document, "combine", {}, {sockets, moving}, {{"mode", "merge"}});
    }
    hinge.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(hinge, QColor(96, 165, 120), false);

    // A round pocket a magnet is pressed or glued into, level with the face.
    Part magnet = named("magnetPocket", 5305, {{"de", "Magnettasche"}, {"en", "Magnet pocket"}},
                        {{"de", "Eine runde Vertiefung für einen Scheibenmagneten."},
                         {"en", "A round recess for a disc magnet."}},
                        {{"de", "Magnet Tasche Vertiefung Verschluss haften Scheibe"},
                         {"en", "magnet pocket recess closure hold disc"}},
                        PartUse::subtract);
    shop.measure(magnet, "Diameter", "8", {{"de", "Magnetdurchmesser"}, {"en", "Magnet_diameter"}},
                 {{"de", "Durchmesser des Magneten"}, {"en", "Diameter of the magnet"}},
                 {2, 40, 0.5});
    shop.measure(magnet, "Height", "3", {{"de", "Magnethöhe"}, {"en", "Magnet_height"}},
                 {{"de", "Dicke des Magneten"}, {"en", "Thickness of the magnet"}}, {0.5, 20, 0.5});
    shop.measure(magnet, "Play", "0.2", {{"de", "Magnetspiel"}, {"en", "Magnet_play"}},
                 {{"de", "Luft rundum und darüber, damit der Magnet hineinpasst"},
                  {"en", "Air around and above, so that the magnet fits in"}},
                 {0.05, 0.5, 0.05}, kLength, "clearance");
    shop.step(magnet.document, "cylinder",
              {{"radius", "Diameter / 2 + Play"},
               {"height", "Height + Play"},
               {"z", "-(Height + Play)"}});
    magnet.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(magnet, QColor(116, 176, 222), true);

    // A ring with an opening narrower than the cable, which snaps in.
    Part clip = named("cableClip", 5306, {{"de", "Kabelclip"}, {"en", "Cable clip"}},
                      {{"de", "Hält ein Kabel, das von vorn einrastet."},
                       {"en", "Holds a cable that snaps in from the front."}},
                      {{"de", "Kabel Clip Kabelhalter Halter Klemme Leitung Schlauch"},
                       {"en", "cable clip holder clamp wire lead hose"}},
                      PartUse::merge);
    shop.measure(clip, "Cable", "6", {{"de", "Kabeldurchmesser"}, {"en", "Cable_diameter"}},
                 {{"de", "Durchmesser des Kabels"}, {"en", "Diameter of the cable"}}, {2, 40, 0.5});
    shop.measure(clip, "Wall", "2", {{"de", "Clipwand"}, {"en", "Clip_wall"}},
                 {{"de", "Wie kräftig der Clip ist"}, {"en", "How strong the clip is"}},
                 {1.2, 6, 0.2});
    shop.measure(
        clip, "Length", "8", {{"de", "Clipbreite"}, {"en", "Clip_width"}},
        {{"de", "Breite des Clips längs am Kabel"}, {"en", "Width of the clip along the cable"}},
        {3, 60, 1});
    {
        Document& document = clip.document;
        const std::string middle = "Cable / 2 + 1.5 * Wall";
        const Values across{{"height", "Length"}, {"z", middle + " - Length / 2"}, {"rotY", "90"}};
        Values ring = across;
        ring["radius"] = "Cable / 2 + Wall";
        Values cable = across;
        cable["radius"] = "Cable / 2";
        const BodyId round = shop.step(document, "cylinder", ring);
        const BodyId foot =
            shop.step(document, "box",
                      {{"width", "Length"}, {"depth", "Cable / 2 + Wall"}, {"height", middle}});
        const BodyId whole = shop.step(document, "combine", {}, {round, foot}, {{"mode", "merge"}});
        const BodyId inside = shop.step(document, "cylinder", cable);
        const BodyId opening = shop.step(document, "box",
                                         {{"width", "Length"},
                                          {"depth", "0.7 * Cable"},
                                          {"height", "Cable / 2 + 2 * Wall"},
                                          {"z", middle}});
        shop.step(document, "combine", {}, {whole, inside, opening}, {{"mode", "subtract"}});
    }
    clip.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(clip, QColor(236, 122, 82), false);

    // An arm with a lip, supported from below. +Y points up when it hangs on a wall.
    Part hook = named("wallHook", 5307, {{"de", "Wandhaken"}, {"en", "Wall hook"}},
                      {{"de", "Ein kräftiger Haken an einer senkrechten Fläche."},
                       {"en", "A strong hook on an upright face."}},
                      {{"de", "Haken Wand aufhängen Garderobe Halter Schlüssel Tasche"},
                       {"en", "hook wall hang coat holder keys bag"}},
                      PartUse::merge);
    shop.measure(hook, "Width", "12", {{"de", "Hakenbreite"}, {"en", "Hook_width"}},
                 {{"de", "Breite des Hakens"}, {"en", "Width of the hook"}}, {4, 60, 1});
    shop.measure(
        hook, "Depth", "20", {{"de", "Hakentiefe"}, {"en", "Hook_depth"}},
        {{"de", "Platz zwischen Wand und Hakennase"}, {"en", "Room between the wall and the lip"}},
        {5, 100, 1});
    shop.measure(hook, "Thickness", "5", {{"de", "Hakendicke"}, {"en", "Hook_thickness"}},
                 {{"de", "Wie dick Arm und Nase sind"}, {"en", "How thick arm and lip are"}},
                 {2, 15, 0.5});
    shop.measure(hook, "Lip", "8", {{"de", "Nasenhöhe"}, {"en", "Lip_height"}},
                 {{"de", "So weit ragt die Nase über den Arm hinaus"},
                  {"en", "How far the lip rises above the arm"}},
                 {1, 40, 1});
    {
        Document& document = hook.document;
        const BodyId arm = shop.step(document, "box",
                                     {{"width", "Width"},
                                      {"depth", "Thickness"},
                                      {"height", "Depth + Thickness"},
                                      {"y", "Thickness / 2"}});
        const BodyId lip = shop.step(document, "box",
                                     {{"width", "Width"},
                                      {"depth", "Thickness + Lip"},
                                      {"height", "Thickness"},
                                      {"y", "(Thickness + Lip) / 2"},
                                      {"z", "Depth"}});
        // Its upright side lies in the middle of the arm.
        const BodyId support = shop.step(document, "wedge",
                                         {{"width", "Width"},
                                          {"depth", "1.5 * Thickness"},
                                          {"height", "Depth"},
                                          {"y", "-Thickness / 4"}});
        shop.step(document, "combine", {}, {arm, lip, support}, {{"mode", "merge"}});
    }
    hook.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(hook, QColor(205, 84, 96), false);

    // A post for a threaded insert that is melted in, with a slope that leads it.
    Part boss =
        named("screwBoss", 5308, {{"de", "Schraubdom"}, {"en", "Screw boss"}},
              {{"de", "Ein Zapfen mit Loch für einen Gewindeeinsatz zum Einschmelzen."},
               {"en", "A post with a hole for a threaded insert that is melted in."}},
              {{"de", "Schraubdom Gewindeeinsatz Einschmelzmutter Gewinde Schraube Gehäuse"},
               {"en", "boss threaded heat insert standoff screw case"}},
              PartUse::merge);
    shop.measure(boss, "Hole", "4", {{"de", "Einsatzloch"}, {"en", "Insert_hole"}},
                 {{"de", "Loch für den Gewindeeinsatz, z. B. 4 mm bei M3"},
                  {"en", "Hole for the threaded insert, e.g. 4 mm for M3"}},
                 {2, 12, 0.1});
    shop.measure(boss, "Wall", "2", {{"de", "Domwand"}, {"en", "Boss_wall"}},
                 {{"de", "Material rund um das Loch"}, {"en", "Material around the hole"}},
                 {1.2, 8, 0.2});
    shop.measure(boss, "Height", "8", {{"de", "Domhöhe"}, {"en", "Boss_height"}},
                 {{"de", "Höhe des Zapfens; das Loch endet 1 mm über seinem Fuß"},
                  {"en", "Height of the post; the hole ends 1 mm above its foot"}},
                 {3, 80, 0.5});
    {
        Document& document = boss.document;
        const BodyId post =
            shop.step(document, "cylinder", {{"radius", "Hole / 2 + Wall"}, {"height", "Height"}});
        const BodyId hole = shop.step(
            document, "cylinder", {{"radius", "Hole / 2"}, {"height", "Height - 1"}, {"z", "1"}});
        const BodyId slope = shop.step(document, "cone",
                                       {{"radius", "Hole / 2"},
                                        {"topRadius", "Hole / 2 + 0.5"},
                                        {"height", "0.5"},
                                        {"z", "Height - 0.5"}});
        shop.step(document, "combine", {}, {post, hole, slope}, {{"mode", "subtract"}});
    }
    boss.info.docks = {{{On::face}, {}, "middle"}};
    shop.finish(boss, QColor(150, 156, 166), false);
}
