// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "emboss" (AP-4.4b): raised and engraved lettering on a flat face, its volume and its
// names, and the values it refuses with one that works.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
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
                   const char* baseType = "box") {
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
    bool ok() const { return state().status == FeatureStatus::ok; }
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
    CHECK(plate.kernel->fittingTextSize(box.solid, top->faceId, spec, 2.0) ==
          Approx(26.0).epsilon(0.01)); // 30 mm less 2 mm at both ends
    spec.at = {100.0, 0.0};
    CHECK(plate.kernel->fittingTextSize(box.solid, top->faceId, spec, 2.0) == 0.0);
}
