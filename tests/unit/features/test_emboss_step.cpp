// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "emboss" (AP-4.4b): raised and engraved lettering on a flat face, its volume and its
// names, and the values it refuses with one that works.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/core/sketch.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

std::unique_ptr<geo::GeometryKernel> kernelWithFonts() {
    geo::occt::KernelOptions options;
    const std::string dir = FISSION_APP_FONTS_DIR;
    options.fontFiles = {dir + "/IBMPlexSans-Regular.ttf", dir + "/IBMPlexSans-Bold.ttf"};
    return geo::occt::makeKernel(options);
}

// A plate 80 x 30 x 4 with a lettering on its top.
struct Plate {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = kernelWithFonts();
    RecomputeCache cache;
    Document document{44};
    FeatureId base;
    FeatureId step;
    RecomputeResult result;

    explicit Plate(const Values& values, const Values& words, const std::string& faceName = "/top",
                   const Values& plate = {{"width", "80"}, {"depth", "30"}, {"height", "4"}},
                   const char* baseType = "box", const std::string& svg = {}) {
        fission::features::registerBuiltinFeatures(registry);
        FeatureDraft box = defaultDraft(*registry.find(baseType));
        for (const auto& [name, text] : plate) {
            box.params.at(name).expression = text;
        }
        base = *document.addFeature(std::move(box));
        run();
        const BodyId body = document.findFeature(base)->outputs.front();
        const BodyResult& made = result.bodies.at(body);
        const BodyLooks looks = describeBody(made.faces, kernel->signatures(made.solid));
        const auto face = std::ranges::find_if(
            looks.faces, [&](const NamedLook& look) { return look.name.ends_with(faceName); });
        REQUIRE(face != looks.faces.end());
        FeatureDraft draft = defaultDraft(*registry.find("emboss"));
        draft.inputs = {body};
        draft.refs["face"] = {
            *makeRef(looks, ElementKind::face, face->id,
                     placementOf(document, registry, result.features, face->name))};
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, word] : words) {
            draft.texts[name] = word;
        }
        if (!svg.empty()) {
            draft.texts["asset"] = document.addAsset("logo.svg", {svg.begin(), svg.end()});
        }
        step = *document.addFeature(std::move(draft));
        run();
    }

    void run() {
        auto made = recompute(document, registry, *kernel, cache);
        REQUIRE(made.has_value());
        result = std::move(*made);
    }
    void set(const char* name, const char* text) {
        REQUIRE(document.setFeatureValue(step, name, text));
        run();
    }
    void word(const char* name, const char* text) {
        REQUIRE(document.setFeatureText(step, name, text));
        run();
    }
    const FeatureState& state() const { return *result.state(step); }
    bool ok() const {
        if (state().issue) {
            UNSCOPED_INFO("issue: " << state().issue->subject << " / " << state().issue->detail);
        }
        return state().status == FeatureStatus::ok;
    }
    const BodyResult& body() const {
        return result.bodies.at(document.findFeature(step)->outputs.front());
    }
    geo::SolidReport report() const { return kernel->measure(body().solid); }
    std::set<std::string> names() const {
        std::set<std::string> all;
        for (const auto& face : body().faces) {
            all.insert(face.name);
        }
        return all;
    }
    // The same words as a body of their own, 1 mm tall: what area the letters cover.
    geo::SolidReport ink(const std::string& text, double size) const {
        return kernel->measure(
            kernel->makePrimitive(geo::TextSpec{text, "IBM Plex Sans", size, 1.0}, {}).solid);
    }
    // Refused, with this value named and, if there is one, a largest value that then works.
    void checkRefused(const char* field, bool solution) {
        REQUIRE(state().status == FeatureStatus::error);
        REQUIRE(state().issue);
        CHECK(state().issue->subject == field);
        CHECK((state().issue->numbers.count("maxValue") == 1) == solution);
        if (solution) {
            set(field, std::to_string(state().issue->numbers.at("maxValue")).c_str());
            CHECK(ok());
        }
    }
};

const Values kBlock = {{"width", "80"}, {"depth", "30"}, {"height", "4"}};
constexpr double kPlate = 80.0 * 30.0 * 4.0;

} // namespace

TEST_CASE("emboss: LENA stands 1.5 mm on a plate", "[emboss][golden]") {
    Plate plate({{"height", "1,5"}, {"size", "12"}}, {{"text", "LENA"}});
    REQUIRE(plate.ok());
    const geo::SolidReport ink = plate.ink("LENA", 12.0);
    const geo::SolidReport made = plate.report();
    CHECK(made.valid);
    CHECK(made.solids == 1);
    CHECK(made.volume == Approx(kPlate + ink.volume * 1.5).epsilon(1e-6));
    // The walls of the letters are new, their tops only take the place of the plate.
    const double walls = ink.area - 2.0 * ink.volume;
    CHECK(made.area ==
          Approx(2.0 * (80.0 * 30.0 + 80.0 * 4.0 + 30.0 * 4.0) + 1.5 * walls).epsilon(1e-6));
    CHECK(made.boxMax.z - made.boxMin.z == Approx(5.5).margin(1e-6));
    // Without the undersides of the four letters; the plate also shows inside the A.
    CHECK(made.faces == 6 + ink.faces - 4 + 1);
    const std::set<std::string> names = plate.names();
    CHECK(names.size() == static_cast<std::size_t>(made.faces));
    for (const char* top : {"F2/emboss/glyph0Top", "F2/emboss/glyph1Top", "F2/emboss/glyph2Top",
                            "F2/emboss/glyph3Top"}) {
        CHECK(names.contains(top)); // each letter can be coloured
    }
    CHECK(names.contains("F1/box/bottom"));
}

TEST_CASE("emboss: LENA engraved 0.4 mm deep", "[emboss][golden]") {
    Plate plate({{"height", "0,4"}, {"size", "12"}}, {{"text", "LENA"}, {"mode", "engrave"}});
    REQUIRE(plate.ok());
    const geo::SolidReport made = plate.report();
    CHECK(made.valid);
    CHECK(made.solids == 1);
    CHECK(made.volume == Approx(kPlate - plate.ink("LENA", 12.0).volume * 0.4).epsilon(1e-6));
    CHECK(made.boxMax.z - made.boxMin.z == Approx(4.0).margin(1e-6));
    CHECK(plate.names().contains("F2/emboss/glyph3Floor"));
}

TEST_CASE("emboss: letters with holes, dots, spaces and several lines", "[emboss]") {
    Plate plate({{"height", "1"}, {"size", "7"}}, {{"text", "Bö i\n8%"}});
    REQUIRE(plate.ok());
    CHECK(plate.report().valid);
    CHECK(plate.names().contains("F2/emboss/glyph1p2Top")); // a dot of the o
    CHECK(plate.names().contains("F2/emboss/glyph3Top"));   // the 8, spaces do not count
    const double centred = plate.report().volume;
    plate.word("align", "left");
    REQUIRE(plate.ok());
    CHECK(plate.report().volume == Approx(centred).epsilon(1e-6));
    plate.set("lineSpacing", "4");
    CHECK_FALSE(plate.ok()); // the lines leave the plate
}

TEST_CASE("emboss: moved, turned, bent and spaced letters keep their size", "[emboss]") {
    Plate plate({{"height", "1"}, {"size", "5"}}, {{"text", "Lampe"}});
    REQUIRE(plate.ok());
    const double volume = plate.report().volume;
    for (const auto& [name, value] : {std::pair{"u", "12"},
                                      {"v", "-3"},
                                      {"angle", "20"},
                                      {"textBend", "90"},
                                      {"letterSpacing", "0,6"}}) {
        CAPTURE(name);
        plate.set(name, value);
        REQUIRE(plate.ok());
        CHECK(plate.report().valid);
        CHECK(plate.report().volume == Approx(volume).epsilon(1e-6));
    }
}

TEST_CASE("emboss: letters that overlap become one", "[emboss]") {
    for (const char* mode : {"emboss", "engrave"}) {
        CAPTURE(mode);
        Plate plate({{"height", "0,8"}, {"size", "12"}, {"letterSpacing", "-2,5"}},
                    {{"text", "HOH"}, {"mode", mode}});
        REQUIRE(plate.ok());
        CHECK(plate.report().valid);
        CHECK(std::abs(plate.report().volume - kPlate) < plate.ink("HOH", 12.0).volume * 0.8);
        CHECK(std::abs(plate.report().volume - kPlate) > 10.0);
    }
}

TEST_CASE("emboss: text on the side of a body reads the same way", "[emboss]") {
    Plate plate({{"height", "0,8"}, {"size", "10"}}, {{"text", "OK"}}, "/front",
                {{"width", "50"}, {"depth", "20"}, {"height", "20"}});
    REQUIRE(plate.ok());
    CHECK(plate.report().volume ==
          Approx(20000.0 + 0.8 * plate.ink("OK", 10.0).volume).epsilon(1e-6));
    CHECK(plate.report().boxMax.y - plate.report().boxMin.y == Approx(20.8).margin(1e-6));
}

TEST_CASE("emboss: too large or too deep names a value that works", "[emboss]") {
    SECTION("the text is wider than the plate") {
        Plate plate({{"size", "40"}}, {{"text", "LENA"}});
        plate.checkRefused("size", true);
        CHECK(plate.report().valid);
    }
    SECTION("it stands outside") {
        Plate plate({{"size", "5"}, {"u", "60"}}, {{"text", "LENA"}});
        plate.checkRefused("outside", false);
    }
    SECTION("deeper than the plate is thick") {
        Plate plate({{"size", "10"}, {"height", "4"}}, {{"text", "LENA"}, {"mode", "engrave"}});
        plate.checkRefused("height", true);
        CHECK(plate.state().params.at("height").value == Approx(3.6).margin(1e-3));
    }
    SECTION("a second line has no room inside the bend") {
        Plate plate({{"size", "4"}, {"textBend", "300"}}, {{"text", "Lampe\nLampe\nLampe"}});
        plate.checkRefused("textBend", false);
    }
    SECTION("numbers that mean nothing") {
        Plate plate({{"height", "0"}}, {});
        CHECK(plate.state().issue->subject == "height");
        plate.set("height", "1");
        CHECK(plate.ok());
        plate.set("textBend", "350");
        CHECK(plate.state().issue->subject == "textBend");
        CHECK(plate.state().issue->numbers.at("highest") == 340.0);
    }
}

TEST_CASE("emboss: the hole in a ring keeps the text away", "[emboss]") {
    Plate plate({{"size", "5"}}, {{"text", "O"}}, "/top", {}, "tube");
    CHECK(plate.state().status == FeatureStatus::error);
    CHECK(plate.state().issue->subject == "outside");
}

TEST_CASE("emboss: the words of the font errors reach the step", "[emboss]") {
    Plate plate({}, {{"text", " "}});
    CHECK(plate.state().status == FeatureStatus::error);
    plate.word("text", "Ab");
    CHECK(plate.ok());
    plate.word("font", "No Such Font");
    CHECK(plate.state().issue->code == FeatureIssueCode::fontNotFound);
}

TEST_CASE("emboss: strokes thinner than the nozzle are a hint, no error", "[emboss]") {
    Plate plate({{"size", "2"}}, {{"text", "LENA"}});
    REQUIRE(plate.ok());
    REQUIRE(plate.state().hint);
    CHECK(plate.state().hint->numbers.at("stroke") < 0.4);
    plate.set("size", "10");
    CHECK_FALSE(plate.state().hint);
}

TEST_CASE("emboss: the text follows a change of the plate", "[emboss]") {
    Plate plate({{"size", "10"}}, {{"text", "LENA"}});
    REQUIRE(plate.ok());
    REQUIRE(plate.document.setFeatureValue(plate.base, "height", "9"));
    plate.run();
    REQUIRE(plate.ok());
    CHECK(plate.report().volume ==
          Approx(80.0 * 30.0 * 9.0 + 0.8 * plate.ink("LENA", 10.0).volume).epsilon(1e-6));
}

TEST_CASE("emboss: the largest size that fits", "[emboss]") {
    const Plate plate({}, {{"text", "LENA"}});
    const BodyResult& box =
        plate.result.bodies.at(plate.document.findFeature(plate.base)->outputs.front());
    const auto top = std::ranges::find_if(
        box.faces, [](const auto& face) { return face.name.ends_with("/top"); });
    const geo::FlatFace face = plate.kernel->flatFace(box.solid, top->faceId);
    const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
    geo::EmbossSpec spec;
    spec.lettering.text = "I";
    spec.lettering.font = "IBM Plex Sans";
    spec.frame = {plane.origin(), plane.uAxis(), plane.vAxis()};
    CHECK(plate.kernel->textRoom(box.solid, top->faceId, spec, 2.0, false).size ==
          Approx(26.0).epsilon(0.01)); // 30 mm less 2 mm at both ends
    spec.at = {100.0, 0.0};
    CHECK(plate.kernel->textRoom(box.solid, top->faceId, spec, 2.0, false).size == 0.0);
}

namespace {

constexpr double kPi = 3.14159265358979323846;

// How much a letter raised by `height` (negative: cut in) round an axis changes the volume, for
// each mm² it covers: its walls run straight to the axis.
double roundInk(double height, double radius) {
    return std::abs(height) * (1.0 + height / (2.0 * radius));
}

const Values kCup{{"radius", "40"}, {"height", "90"}};

} // namespace

TEST_CASE("emboss round: an I on a cylinder has the volume of the formula", "[emboss][golden]") {
    Plate cup({{"height", "1,5"}, {"size", "20"}, {"around", "-90"}}, {{"text", "I"}}, "/side",
              kCup, "cylinder");
    REQUIRE(cup.ok());
    const double before = kPi * 40.0 * 40.0 * 90.0;
    const geo::SolidReport ink = cup.ink("I", 20.0); // 1 mm tall: its volume is its area
    const geo::SolidReport made = cup.report();
    CHECK(made.valid);
    CHECK(made.solids == 1);
    CHECK(made.volume - before == Approx(ink.volume * roundInk(1.5, 40.0)).epsilon(1e-5));
    CHECK(made.boxMin.y == Approx(-41.5).margin(1e-5)); // in front
    CHECK(made.boxMax.y == Approx(40.0).margin(1e-5));
    CHECK(made.faces == 3 + ink.faces - 1);
    CHECK(cup.names().contains("F2/emboss/glyph0Top"));
    CHECK(cup.names().contains("F1/cylinder/side"));

    cup.word("mode", "engrave");
    cup.set("height", "0,5");
    REQUIRE(cup.ok());
    CHECK(cup.report().valid);
    CHECK(before - cup.report().volume == Approx(ink.volume * roundInk(-0.5, 40.0)).epsilon(1e-5));
    CHECK(cup.names().contains("F2/emboss/glyph0Floor"));
}

TEST_CASE("emboss round: letters with curves, holes and dots, moved, turned and bent",
          "[emboss][golden]") {
    for (const char* mode : {"emboss", "engrave"}) {
        CAPTURE(mode);
        const double height = std::string(mode) == "emboss" ? 0.8 : -0.8;
        Plate cup({{"height", "0,8"}, {"size", "10"}, {"around", "-90"}},
                  {{"text", "Bö 2026"}, {"mode", mode}}, "/side", kCup, "cylinder");
        REQUIRE(cup.ok());
        const double before = kPi * 40.0 * 40.0 * 90.0;
        const double expected = cup.ink("Bö 2026", 10.0).volume * roundInk(height, 40.0);
        const auto check = [&] {
            REQUIRE(cup.ok());
            CHECK(cup.report().valid);
            CHECK(cup.report().solids == 1);
            CHECK(std::abs(cup.report().volume - before) == Approx(expected).epsilon(1e-4));
        };
        check();
        cup.set("v", "20");
        check();
        cup.set("u", "80"); // across where the round face begins and ends
        check();
        cup.set("u", "10");
        cup.set("angle", "30");
        check();
        cup.set("textBend", "60");
        check();
    }
}

TEST_CASE("emboss round: a letter inside another one stands on the island", "[emboss]") {
    // The dots of a % lie beside each other; the a of an @ stands in its ring.
    Plate cup({{"height", "0,8"}, {"size", "20"}, {"around", "10"}}, {{"text", "@%8"}}, "/side",
              kCup, "cylinder");
    REQUIRE(cup.ok());
    CHECK(cup.report().valid);
    CHECK(cup.report().solids == 1);
    CHECK(cup.report().volume - kPi * 1600.0 * 90.0 ==
          Approx(cup.ink("@%8", 20.0).volume * roundInk(0.8, 40.0)).epsilon(1e-4));
}

TEST_CASE("emboss round: letters that overlap become one", "[emboss]") {
    for (const char* mode : {"emboss", "engrave"}) {
        // At 0 degrees the middle of the O lies where the round face begins and ends.
        for (const char* around : {"-90", "0"}) {
            for (const char* spacing : {"0", "-3", "-4"}) {
                CAPTURE(mode, around, spacing);
                Plate cup({{"height", "0,8"},
                           {"size", "12"},
                           {"letterSpacing", spacing},
                           {"around", around}},
                          {{"text", "HOH"}, {"mode", mode}}, "/side", kCup, "cylinder");
                REQUIRE(cup.ok());
                CHECK(cup.report().valid);
                CHECK(cup.report().solids == 1);
                const double change = std::abs(cup.report().volume - kPi * 1600.0 * 90.0);
                CHECK(change < cup.ink("HOH", 12.0).volume * 0.8 * 1.02);
                CHECK(change > cup.ink("HOH", 12.0).volume * 0.8 * 0.7);
            }
        }
    }
}

TEST_CASE("emboss round: strokes that lie exactly where the round face begins", "[emboss]") {
    // The I is moved so that its middle, then its left side runs along the seam.
    for (const char* u : {"0", "1", "0,5"}) {
        for (const char* text : {"I", "O", "T"}) {
            CAPTURE(u, text);
            Plate cup({{"height", "0,8"}, {"size", "12"}, {"u", u}}, {{"text", text}}, "/side",
                      kCup, "cylinder");
            REQUIRE(cup.ok());
            CHECK(cup.report().volume - kPi * 1600.0 * 90.0 ==
                  Approx(cup.ink(text, 12.0).volume * roundInk(0.8, 40.0)).epsilon(1e-4));
        }
    }
}

TEST_CASE("emboss round: the wall of a pipe, inside and outside", "[emboss]") {
    const Values pipe{{"radius", "30"}, {"wall", "3"}, {"height", "40"}};
    const double before = kPi * (900.0 - 729.0) * 40.0;
    SECTION("inside, raised and engraved") {
        Plate hole({{"height", "1"}, {"size", "8"}}, {{"text", "OK"}}, "/inner", pipe, "tube");
        REQUIRE(hole.ok());
        CHECK(hole.report().valid);
        const double ink = hole.ink("OK", 8.0).volume;
        CHECK(hole.report().volume - before == Approx(ink * roundInk(1.0, -27.0)).epsilon(1e-4));
        hole.word("mode", "engrave");
        REQUIRE(hole.ok());
        CHECK(before - hole.report().volume == Approx(ink * roundInk(-1.0, -27.0)).epsilon(1e-4));
        hole.word("mode", "emboss");
        hole.set("height", "26");
        hole.checkRefused("height", true);
    }
    SECTION("outside, never through the wall") {
        Plate cup({{"height", "3"}, {"size", "8"}}, {{"text", "OK"}, {"mode", "engrave"}}, "/outer",
                  pipe, "tube");
        cup.checkRefused("height", true);
        CHECK(cup.state().params.at("height").value == Approx(2.6).margin(1e-3));
        CHECK(cup.report().valid);
    }
}

TEST_CASE("emboss round: as wide as the way round, not wider", "[emboss]") {
    Plate cup({{"size", "10"}}, {{"text", "Einmal ganz um den Becher herum und noch weiter"}},
              "/side", kCup, "cylinder");
    cup.checkRefused("size", true);
    const double size = cup.state().params.at("size").value;
    CHECK(size > 5.0);
    CHECK(size < 10.0);
    CHECK(cup.report().valid);
    cup.set("size", "3");
    cup.set("v", "60"); // over the rim
    cup.checkRefused("outside", false);
}

TEST_CASE("emboss round: the text stays where it is when the cylinder grows", "[emboss][naming]") {
    Plate cup({{"height", "1"}, {"size", "10"}, {"around", "-90"}}, {{"text", "2026"}}, "/side",
              kCup, "cylinder");
    REQUIRE(cup.ok());
    const std::set<std::string> names = cup.names();
    REQUIRE(cup.document.setFeatureValue(cup.base, "radius", "60"));
    REQUIRE(cup.document.setFeatureValue(cup.base, "height", "140"));
    cup.run();
    REQUIRE(cup.ok());
    CHECK(cup.report().valid);
    CHECK(cup.names() == names);
    CHECK(cup.report().boxMin.y == Approx(-61.0).margin(0.02)); // still in front
    CHECK(cup.report().volume - kPi * 3600.0 * 140.0 ==
          Approx(cup.ink("2026", 10.0).volume * roundInk(1.0, 60.0)).epsilon(1e-4));
}

TEST_CASE("emboss round: a cone and a ball are refused", "[emboss]") {
    Plate ball({}, {{"text", "O"}}, "/surface", {}, "sphere");
    CHECK(ball.state().status == FeatureStatus::error);
}

TEST_CASE("emboss: a face with a hole in its middle has room beside it", "[emboss]") {
    Plate ring({{"size", "2"}, {"u", "19"}}, {{"text", "I"}}, "/top",
               {{"radius", "25"}, {"wall", "12"}, {"height", "5"}}, "tube");
    REQUIRE(ring.ok());
    const auto& tube = ring.result.bodies.at(ring.document.findFeature(ring.base)->outputs.front());
    const auto top = std::ranges::find_if(
        tube.faces, [](const auto& face) { return face.name.ends_with("/top"); });
    const geo::FlatFace face = ring.kernel->flatFace(tube.solid, top->faceId);
    const SketchPlane plane = planeOnFace(face.centre, face.normal, face.longestEdge);
    geo::EmbossSpec spec;
    spec.lettering.text = "OK";
    spec.lettering.font = "IBM Plex Sans";
    spec.frame = {plane.origin(), plane.uAxis(), plane.vAxis()};
    CHECK(ring.kernel->textRoom(tube.solid, top->faceId, spec, 1.0, false).size == 0.0);
    const geo::TextRoom room = ring.kernel->textRoom(tube.solid, top->faceId, spec, 1.0, true);
    CHECK(room.size > 4.0);
    CHECK(std::hypot(room.at.x, room.at.y) == Approx(19.0).margin(4.0));
}

TEST_CASE("emboss: what turned the text upright counts like the angle", "[emboss]") {
    const std::pair<const char*, const char*> faces[] = {{"box", "/top"}, {"cylinder", "/side"}};
    for (const auto& [shape, face] : faces) {
        for (const char* turn : {"90", "-90", "180"}) {
            CAPTURE(shape, turn);
            const Values look{{"height", "0,8"}, {"size", "8"}, {"u", "0"}, {"v", "0"}};
            Values angled = look;
            angled["angle"] = turn;
            Values upright = look;
            upright["upright"] = turn;
            const bool box = std::string(shape) == "box";
            Plate one(angled, {{"text", "L"}}, face, box ? kBlock : kCup, shape);
            Plate other(upright, {{"text", "L"}}, face, box ? kBlock : kCup, shape);
            REQUIRE(one.ok());
            REQUIRE(other.ok());
            CHECK(one.report().volume == Approx(other.report().volume).epsilon(1e-9));
            CHECK(one.report().boxMax.x == Approx(other.report().boxMax.x).margin(1e-6));
            CHECK(one.report().boxMin.y == Approx(other.report().boxMin.y).margin(1e-6));
        }
    }
}

// Letters taller than the room above the face run into the body again. That is allowed: only what
// is new counts.
TEST_CASE("emboss: raised in a groove that is lower than the letters", "[emboss][golden]") {
    const auto kernel = kernelWithFonts();
    // A tunnel 20 wide and 3 high through a block of 80 x 30 x 20; its floor is at z = 4.
    const geo::NamedSolid body =
        kernel->boolean(geo::BooleanOp::subtract, kernel->makeBox(80, 30, 20, {-40, -15, 0}, 0.0),
                        {kernel->makeBox(90, 20, 3, {-45, -10, 4}, 0.0)});
    const auto faces = kernel->signatures(body.solid).faces;
    const auto floor = std::ranges::find_if(faces, [](const geo::ElementSignature& face) {
        return face.shape == geo::SignatureShape::plane && std::abs(face.centroid.z - 4.0) < 1e-6 &&
               face.direction.z > 0.5;
    });
    REQUIRE(floor != faces.end());

    // A square of 10 with a hole of 4, and a bar beside it: 84 + 20 mm², 14 wide.
    const auto square = [](double x0, double y0, double x1, double y1) {
        const std::array<geo::Point2d, 4> p{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}};
        std::vector<geo::LogoSegment> loop;
        for (std::size_t i = 0; i < 4; ++i) {
            loop.push_back({geo::LogoSegment::Kind::line, {p[i], p[(i + 1) % 4]}});
        }
        return loop;
    };
    auto logo = std::make_shared<geo::LogoDrawing>();
    logo->shapes.push_back({{square(0, 0, 10, 10), square(3, 3, 7, 7)}, true, true});
    logo->shapes.push_back({{square(12, 0, 14, 10)}, false, true});

    geo::EmbossSpec text;
    text.lettering.text = "LENA";
    text.lettering.size = 10.0;
    text.frame.origin = {0, 0, 4};
    geo::EmbossSpec drawing = text;
    drawing.lettering.logo = logo;
    drawing.lettering.size = 14.0;
    const double letters =
        kernel
            ->measure(
                kernel->makePrimitive(geo::TextSpec{"LENA", "IBM Plex Sans", 10.0, 1.0}, {}).solid)
            .volume;
    const double before = kernel->measure(body.solid).volume;
    for (auto& [spec, area] : {std::pair{text, letters}, std::pair{drawing, 104.0}}) {
        for (const double height : {2.0, 5.0}) {
            CAPTURE(area, height);
            geo::EmbossSpec raised = spec;
            raised.height = height;
            const geo::SolidReport made =
                kernel->measure(kernel->emboss(body, floor->id, raised).solid);
            CHECK(made.valid);
            CHECK(made.solids == 1);
            CHECK(made.volume - before == Approx(area * std::min(height, 3.0)).epsilon(1e-5));
        }
    }
}

// --- logos (AP-4.4e)

namespace {

std::string drawing(const std::string& shapes) {
    return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>" + shapes + "</svg>";
}

// 40 x 20 with a white disc of radius 5 on it, and a square of 4 on that.
const std::string kBadge = drawing("<rect width='40' height='20'/>"
                                   "<circle cx='20' cy='10' r='5' fill='#fff'/>"
                                   "<rect x='18' y='8' width='4' height='4' fill='#c00'/>");
const double kBadgeInk = 800.0 - kPi * 25.0 + 16.0;

} // namespace

TEST_CASE("emboss logo: the areas seen as ink stand on a plate", "[emboss][golden]") {
    for (const char* mode : {"emboss", "engrave"}) {
        CAPTURE(mode);
        const double sign = std::string(mode) == "emboss" ? 1.0 : -1.0;
        Plate plate({{"height", "1"}, {"size", "40"}}, {{"mode", mode}}, "/top", kBlock, "box",
                    kBadge);
        REQUIRE(plate.ok());
        const geo::SolidReport made = plate.report();
        CHECK(made.valid);
        CHECK(made.solids == 1);
        CHECK(made.volume == Approx(kPlate + sign * kBadgeInk).epsilon(1e-6));
        CHECK(
            plate.names().contains(sign > 0 ? "F2/emboss/glyph0p2Top" : "F2/emboss/glyph0p2Floor"));
        CHECK_FALSE(plate.state().hint);
        // The width is the size; the height follows, nothing is distorted.
        plate.set("size", "20");
        REQUIRE(plate.ok());
        CHECK(plate.report().volume == Approx(kPlate + sign * kBadgeInk / 4.0).epsilon(1e-6));
    }
}

TEST_CASE("emboss logo: round a cylinder", "[emboss][golden]") {
    for (const char* around : {"-90", "0"}) { // in front, and where the round face begins
        CAPTURE(around);
        Plate cup({{"height", "0,8"}, {"size", "40"}, {"around", around}}, {}, "/side", kCup,
                  "cylinder", kBadge);
        REQUIRE(cup.ok());
        CHECK(cup.report().valid);
        CHECK(cup.report().volume - kPi * 1600.0 * 90.0 ==
              Approx(kBadgeInk * roundInk(0.8, 40.0)).epsilon(1e-4));
    }
}

TEST_CASE("emboss logo: shapes that lie on each other, touch or cross", "[emboss]") {
    struct Case {
        const char* shapes;
        double width;
        double ink;
        int crossed;
    };
    for (const auto& [shapes, width, ink, crossed] :
         {Case{"<rect width='10' height='10'/><rect x='5' y='5' width='10' height='10'/>", 15.0,
               175.0, 2},
          Case{"<rect width='10' height='10'/><rect x='10' width='10' height='10'/>", 20.0, 200.0,
               0},
          // The same way round counts twice, so nothing is cut out; even-odd cuts.
          Case{"<path d='M0 0H20V20H0Z M5 5H15V15H5Z'/>", 20.0, 400.0, 0},
          Case{"<path fill-rule='evenodd' d='M0 0H20V20H0Z M5 5H15V15H5Z'/>", 20.0, 300.0, 0},
          Case{"<path d='M0 0L20 20L20 0L0 20Z'/>", 20.0, 200.0, 1}}) {
        CAPTURE(shapes);
        Plate plate({{"height", "1"}, {"size", std::to_string(width).c_str()}}, {}, "/top", kBlock,
                    "box", drawing(shapes));
        REQUIRE(plate.ok());
        CHECK(plate.report().valid);
        CHECK(plate.report().volume == Approx(kPlate + ink).epsilon(1e-6));
        const auto& hint = plate.state().hint;
        CHECK((hint ? hint->numbers.count("crossed") : 0U) == (crossed > 0 ? 1U : 0U));
        if (crossed > 0 && hint) {
            CHECK(hint->numbers.at("crossed") == crossed);
        }
    }
}

TEST_CASE("emboss logo: a curve that makes a loop of its own", "[emboss]") {
    Plate plate({{"height", "1"}, {"size", "10"}}, {}, "/top", kBlock, "box",
                drawing("<path d='M0 0 C60 40 -40 40 20 0 Z'/>"));
    REQUIRE(plate.ok());
    CHECK(plate.report().valid);
    CHECK(plate.report().volume > kPlate + 10.0);
    REQUIRE(plate.state().hint);
    CHECK(plate.state().hint->numbers.at("crossed") == 1.0);
}

TEST_CASE("emboss logo: what was changed or is missing is said", "[emboss]") {
    Plate plate({{"height", "1"}, {"size", "30"}}, {}, "/top", kBlock, "box",
                drawing("<path d='M0 0H40V20'/><path d='M0 25H40' fill='none' stroke='red'/>"
                        "<circle cx='60' cy='10' r='8' fill='none' stroke='red'/>"));
    REQUIRE(plate.ok());
    REQUIRE(plate.state().hint);
    const auto& numbers = plate.state().hint->numbers;
    CHECK(numbers.at("closed") == 1.0);
    CHECK(numbers.at("leftOut") == 1.0);
    CHECK(numbers.at("lines") == 1.0);
}

TEST_CASE("emboss logo: drawings that cannot be raised name the reason", "[emboss]") {
    for (const auto& [text, field] :
         {std::pair{std::string("hello"), "logoUnreadable"},
          {drawing("<path d='M0 0H40' stroke='red' fill='none'/>"), "logoEmpty"}}) {
        CAPTURE(field);
        Plate plate({{"height", "1"}}, {}, "/top", kBlock, "box", text);
        plate.checkRefused(field, false);
    }
    // Too wide for the plate, and too deep: a value that works is named.
    Plate wide({{"height", "1"}, {"size", "90"}}, {}, "/top", kBlock, "box", kBadge);
    wide.checkRefused("size", true);
    Plate deep({{"height", "9"}, {"size", "20"}}, {{"mode", "engrave"}}, "/top", kBlock, "box",
               kBadge);
    deep.checkRefused("height", true);
}

TEST_CASE("emboss logo: it stays when the body changes", "[emboss][naming]") {
    Plate cup({{"height", "0,8"}, {"size", "30"}}, {}, "/side", kCup, "cylinder", kBadge);
    REQUIRE(cup.ok());
    REQUIRE(cup.document.setFeatureValue(cup.base, "radius", "60"));
    cup.run();
    REQUIRE(cup.ok());
    CHECK(cup.report().volume - kPi * 3600.0 * 90.0 ==
          Approx(kBadgeInk * 9.0 / 16.0 * roundInk(0.8, 60.0)).epsilon(1e-4));
}

TEST_CASE("emboss round: a small round logo is not taken for a lost letter", "[emboss]") {
    const std::string logo = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 20'>"
                             "<circle cx='10' cy='10' r='10'/></svg>";
    for (const char* mode : {"emboss", "engrave"}) {
        for (const char* around : {"0", "10"}) { // the first one across the seam
            for (const char* size : {"3", "8", "20"}) {
                CAPTURE(mode, around, size);
                Plate cup({{"height", "0,8"}, {"size", size}, {"around", around}}, {{"mode", mode}},
                          "/side", kCup, "cylinder", logo);
                CHECK(cup.ok());
                CHECK(cup.report().valid);
            }
        }
    }
}
