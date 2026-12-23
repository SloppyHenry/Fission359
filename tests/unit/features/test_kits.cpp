// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Kits (AP-5.8, ADR-0018): options become steps, the person's changes stay, one option is one
// undo, and every option of the shipped kits makes one sound body.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/core/kit.h"
#include "fission/core/recompute.h"
#include "fission/core/serialize.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

#include "../kit_world.h"

using Catch::Approx;
using namespace fission::core;
using fission::testing::kitOf;
using fission::testing::Library;
namespace geo = fission::geo;
using State = KitOutcome::State;

namespace {

std::unique_ptr<geo::GeometryKernel> kernelWithFonts() {
    geo::occt::KernelOptions options;
    for (const char* file :
         {"IBMPlexSans-Regular", "IBMPlexSans-Bold", "IBMPlexSans-Italic", "IBMPlexMono-Bold"}) {
        options.fontFiles.push_back(std::string(FISSION_APP_FONTS_DIR) + "/" + file + ".ttf");
    }
    return geo::occt::makeKernel(options);
}

struct World {
    explicit World(const std::string& key, bool own) : kit(kitOf(key, own)) {
        fission::features::registerBuiltinFeatures(registry);
        tools.parts = library.fn();
        tools.lettering = [this](const std::string& text, const std::string& font,
                                 const std::string& style) {
            return letteringOf(*kernel, text, font, style);
        };
    }

    KitOutcome apply(const KitChoices& choices, bool overwrite = false,
                     const std::map<std::string, std::string>& texts = {}) {
        KitRequest request;
        request.group = group;
        request.choices = choices;
        request.overwrite = overwrite;
        request.texts = texts;
        const KitOutcome outcome = applyKit(history, kit, tools, request, {"kitOption", {}});
        if (outcome.state == State::done) {
            group = outcome.group;
        }
        return outcome;
    }
    const Document& document() const { return history.document(); }
    const StepGroup& steps() const { return *document().findGroup(*group); }
    const KitRole& role(const std::string& name) const {
        for (const KitRole& role : steps().kit->roles) {
            if (role.role == name) {
                return role;
            }
        }
        FAIL("no role " << name);
        throw 0;
    }
    const Feature& step(const std::string& name) const {
        return *document().findFeature(role(name).steps.back());
    }
    std::set<std::string> changed() const { return changedRoles(document(), registry, steps()); }

    /// The volume of the one body that is left; everything has to be calculated and sound.
    double volume() {
        const auto result = recompute(document(), registry, *kernel, cache);
        REQUIRE(result);
        for (const FeatureState& state : result->features) {
            const Feature* feature = document().findFeature(state.id);
            INFO(feature->type << " F" << feature->number << " "
                               << (state.issue ? state.issue->subject + " " + state.issue->detail
                                               : ""));
            CHECK(state.status == FeatureStatus::ok);
        }
        const auto body = bodyOf(document());
        REQUIRE(body);
        const geo::SolidReport report = kernel->measure(result->bodies.at(*body).solid);
        CHECK(report.valid);
        CHECK(report.solids == 1);
        return report.volume;
    }

    Library library;
    Kit kit;
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = kernelWithFonts();
    KitTools tools{registry, {}, {}, "en"};
    RecomputeCache cache;
    History history{Document(1)};
    std::optional<GroupId> group;
};

constexpr double kPi = std::numbers::pi;

} // namespace

TEST_CASE("kits: a kit from a file alone makes a group of ordinary steps", "[kits]") {
    World w("tag", true);
    REQUIRE(w.apply({}).state == State::done);
    CHECK(w.document().groups().size() == 1);
    CHECK(w.steps().name == "Tag");
    CHECK(w.steps().steps.size() == 4);
    CHECK(w.document().parameters().size() == 2);
    CHECK(w.document().parameters()[0].name == "Size");
    CHECK(w.document().parameters()[0].slider);
    CHECK(w.volume() == Approx(20 * 20 * 4 - kPi * 4 * 4));
    CHECK(w.document().findBody(*bodyOf(w.document()))->color == Color{255, 0, 0});
    CHECK(w.changed().empty());
    CHECK(w.document().groups().front().kit->choices.at("base") == "square");

    // One option is one step of the history, there and back.
    const Document first = w.document();
    REQUIRE(w.apply({{"base", "disc"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4 - kPi * 4 * 4));
    const Document second = w.document();
    REQUIRE(w.apply({{"hole", "none"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4));
    CHECK(w.steps().steps.size() == 2);
    REQUIRE(w.apply({{"hole", "big"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4 - kPi * 16 * 4));
    w.history.undo();
    w.history.undo();
    CHECK(w.document().sameContentAs(second));
    w.history.undo();
    CHECK(w.document().sameContentAs(first));
    w.history.redo();
    CHECK(w.document().sameContentAs(second));
    w.history.undo();
    w.history.undo();
    CHECK(w.document().features().empty());
    CHECK(w.document().parameters().empty());
}

TEST_CASE("kits: the way to an option does not matter", "[kits]") {
    World straight("tag", true);
    REQUIRE(straight.apply({{"base", "disc"}, {"hole", "big"}}).state == State::done);
    World round("tag", true);
    REQUIRE(round.apply({}).state == State::done);
    for (const KitChoices& way : std::vector<KitChoices>{
             {{"hole", "none"}}, {{"base", "thick"}}, {{"hole", "big"}}, {{"base", "disc"}}}) {
        REQUIRE(round.apply(way).state == State::done);
        CHECK(round.changed().empty());
    }
    CHECK(round.volume() == Approx(straight.volume()));
}

TEST_CASE("kits: what the person changed stays, or the kit asks", "[kits]") {
    World w("tag", true);
    REQUIRE(w.apply({}).state == State::done);
    const auto set = [&](const std::string& role, const std::string& name, const std::string& v) {
        REQUIRE(w.history.execute(makeSetFeatureValue(w.step(role).id, name, v)));
    };
    const auto value = [&](const std::string& role, const std::string& name) {
        return w.step(role).params.at(name).expression;
    };

    // Another value of the same step: both live on.
    set("base", "cornerRadius", "3");
    CHECK(w.changed() == std::set<std::string>{"base"});
    REQUIRE(w.apply({{"base", "thick"}}).state == State::done);
    CHECK(value("base", "cornerRadius") == "3");
    CHECK(value("base", "height") == "5");
    CHECK(w.changed() == std::set<std::string>{"base"});
    REQUIRE(w.apply({{"hole", "big"}}).state == State::done);
    CHECK(value("base", "cornerRadius") == "3");

    // A step that would go, with the change in it: the kit asks and does nothing.
    const Document before = w.document();
    const KitOutcome asked = w.apply({{"base", "disc"}});
    CHECK(asked.state == State::asks);
    CHECK(asked.roles == std::vector<std::string>{"base"});
    CHECK(w.document().sameContentAs(before));
    REQUIRE(w.apply({{"base", "disc"}}, true).state == State::done);
    CHECK(w.step("base").type == "cylinder");
    CHECK(w.changed().empty());
    w.history.undo();
    CHECK(w.document().sameContentAs(before));

    // The very value an option sets.
    set("base", "height", "7");
    CHECK(w.apply({{"base", "square"}}).state == State::asks);
    REQUIRE(w.apply({{"base", "square"}}, true).state == State::done);
    CHECK(value("base", "height") == "4");
    CHECK(value("base", "cornerRadius") == "3"); // not what the option is about
    w.volume();

    // A measure an option sets.
    REQUIRE(w.history.execute(makeSetParameterExpression("Drill", "6")));
    CHECK(w.changed().contains("measure:Drill"));
    CHECK(w.apply({{"hole", "small"}}).state == State::asks);
    CHECK(w.document().findParameter("Drill")->expression == "6");
    REQUIRE(w.apply({{"hole", "small"}}, true).state == State::done);
    CHECK(w.document().findParameter("Drill")->expression == "4");

    // Where the finished thing stands is the person's business.
    set("whole", "x", "50");
    set("whole", "rotZ", "30");
    CHECK_FALSE(w.changed().contains("whole"));
    REQUIRE(w.apply({{"base", "thick"}, {"hole", "none"}}).state == State::done);
    CHECK(value("whole", "x") == "50");
    CHECK(value("whole", "rotZ") == "30");
}

TEST_CASE("kits: renamed measures, own steps and own colours", "[kits]") {
    World w("tag", true);
    REQUIRE(w.apply({}).state == State::done);
    // A new name is no change: the kit goes on with it, whatever other measure takes the old one.
    REQUIRE(w.history.execute(makeRenameMeasureEverywhere("Size", "Edge")));
    Parameter other;
    other.name = "Size";
    other.expression = "3";
    REQUIRE(w.history.execute(makeAddParameter(other)));
    CHECK(w.changed().empty());
    REQUIRE(w.apply({{"base", "disc"}}).state == State::done);
    CHECK(w.step("base").params.at("radius").expression == "Edge / 2");
    CHECK(w.volume() == Approx(kPi * 100 * 4 - kPi * 4 * 4));

    // A step of the person behind the kit goes on with whatever comes.
    const BodyId whole = *bodyOf(w.document());
    FeatureDraft box = defaultDraft(*w.registry.find("box"));
    box.params.at("x").expression = "12";
    const FeatureId tool = *w.history.addFeature(box);
    FeatureDraft join = defaultDraft(*w.registry.find("combine"));
    join.inputs = {whole, w.document().findFeature(tool)->outputs.front()};
    REQUIRE(w.history.addFeature(join));
    w.volume();
    REQUIRE(w.apply({{"base", "square"}, {"hole", "none"}}).state == State::done);
    w.volume();
    CHECK(w.document().findBody(whole) != nullptr); // still the same body
    CHECK(w.steps().steps.size() == 2);

    // The person's colour stays until a colour is chosen.
    REQUIRE(w.history.execute(makeSetBodyColor(whole, {1, 2, 3})));
    CHECK(w.changed().contains("body"));
    REQUIRE(w.apply({{"hole", "big"}}).state == State::done);
    CHECK(w.document().findBody(whole)->color == Color{1, 2, 3});
    CHECK(w.apply({{"colour", "blue"}}).state == State::asks);
    REQUIRE(w.apply({{"colour", "blue"}}, true).state == State::done);
    CHECK(w.document().findBody(whole)->color == Color{0, 0, 255});
}

TEST_CASE("kits: a step the person put in between, or deleted", "[kits]") {
    World w("tag", true);
    REQUIRE(w.apply({}).state == State::done);
    // In between: the finished thing gets the rounded body instead of the kit's own.
    const Feature place = w.step("whole");
    FeatureDraft move = defaultDraft(*w.registry.find("place"));
    move.inputs = {place.inputs.front()};
    const auto between = w.history.addFeature(move, w.document().indexOf(place.id));
    REQUIRE(between);
    REQUIRE(w.history.execute(
        makeSetFeatureInputs(place.id, {w.document().findFeature(*between)->outputs.front()})));
    w.volume();
    REQUIRE(w.apply({{"base", "disc"}, {"hole", "none"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4));
    CHECK(w.step("whole").inputs.front() == w.document().findFeature(*between)->outputs.front());
    REQUIRE(w.apply({{"hole", "small"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4 - kPi * 4 * 4));

    // Deleted: it stays away until an option brings it.
    const FeatureId cut = w.step("cut").id;
    REQUIRE(w.history.execute(
        makeSetFeatureInputs(*between, {w.document().findFeature(cut)->inputs.front()})));
    REQUIRE(w.history.execute(makeRemoveFeature(cut)));
    REQUIRE(w.history.execute(makeRemoveFeature(w.step("drill").id)));
    CHECK(w.changed() == std::set<std::string>{"cut", "drill"});
    REQUIRE(w.apply({{"colour", "blue"}}).state == State::done);
    CHECK(w.volume() == Approx(kPi * 100 * 4));
}

TEST_CASE("kits: the state is saved with the group", "[kits][serialize]") {
    World w("tag", true);
    REQUIRE(w.apply({{"base", "disc"}}, false, {{"word", "Hä \"{word}\"?"}}).state == State::done);
    REQUIRE(w.history.execute(makeSetFeatureValue(w.step("drill").id, "x", "2")));
    const LoadResult loaded = fromJson(toJson(w.document()));
    REQUIRE(loaded.document);
    CHECK(loaded.problems.empty());
    CHECK(loaded.document->sameContentAs(w.document()));
    CHECK(loaded.document->groups() == w.document().groups());

    // Building on in the opened file.
    w.history = History(*loaded.document);
    CHECK(w.changed() == std::set<std::string>{"drill"});
    REQUIRE(w.apply({{"base", "square"}}).state == State::done);
    CHECK(w.volume() == Approx(20 * 20 * 4 - kPi * 4 * 4));
}

TEST_CASE("kits: every option of the sign makes one sound body", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}).state == State::done);
    CHECK(w.volume() > 90 * 40 * 2.5);
    for (const KitStep& step : w.kit.steps) {
        for (const KitChoice& choice : step.choices) {
            for (const KitOption& option : choice.options) {
                INFO(choice.key << "." << option.key);
                REQUIRE(w.apply({{choice.key, option.key}}).state == State::done);
                CHECK(w.volume() > 0.0);
                CHECK(w.changed().empty());
            }
            REQUIRE(w.apply({{choice.key, choice.standard}}).state == State::done);
        }
    }
}

TEST_CASE("kits: shapes, rims, letters and mountings of the sign go together", "[kits]") {
    World w("nameSign", false);
    // The smallest and the largest measures, words short and long.
    const auto all = [&](const char* choice) {
        std::vector<std::string> keys;
        for (const KitOption& option : findChoice(w.kit, choice)->options) {
            keys.push_back(option.key);
        }
        return keys;
    };
    REQUIRE(w.apply({}).state == State::done);
    int turn = 0;
    for (const std::string& shape : all("shape")) {
        for (const std::string& rim : all("rim")) {
            for (const std::string& mount : all("mount")) {
                const std::string letters = all("lettering")[turn % 2];
                const bool small = turn++ % 3 == 0;
                INFO(shape << " " << rim << " " << mount << " " << letters << " " << small);
                REQUIRE(
                    w.apply(
                         {{"shape", shape}, {"rim", rim}, {"mount", mount}, {"lettering", letters}},
                         true, {{"name", small ? "Jörg & Änne Müller" : "Mo"}})
                        .state == State::done);
                const auto measure = [&](const char* key, const char* value) {
                    const auto name = w.steps().kit->measures.find(key);
                    if (name != w.steps().kit->measures.end()) {
                        REQUIRE(w.history.execute(makeSetParameterExpression(name->second, value)));
                    }
                };
                measure("Width", small ? "60" : "90");
                measure("Height", small ? "30" : "40");
                measure("Thickness", small ? "3" : "4");
                measure("Relief", small ? "3" : "1.2");
                measure("Letters", small ? "80" : "14");
                w.volume();
            }
        }
    }
}

TEST_CASE("kits: the letters of the sign have their own colour", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}, false, {{"name", "Mo"}}).state == State::done);
    const auto colours = [&] {
        const auto& faces = w.document().findBody(*bodyOf(w.document()))->faceColors;
        std::set<std::string> all;
        for (const FaceColor& face : faces) {
            CHECK(face.face.find("/text/") != std::string::npos);
            all.insert(face.face);
        }
        return all;
    };
    const auto two = colours();
    CHECK(two.size() > 2);
    REQUIRE(w.apply({}, false, {{"name", "Moritz"}}).state == State::done);
    CHECK(colours().size() > two.size());
    CHECK(w.changed().empty());
    REQUIRE(w.apply({{"lettering", "none"}}).state == State::done);
    CHECK(colours().empty());
}

TEST_CASE("kits: new words leave everything else the person changed alone", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}, false, {{"name", "Mo"}}).state == State::done);
    const auto set = [&](const char* name, const char* text) {
        REQUIRE(w.history.execute(makeSetFeatureValue(w.step("text").id, name, text)));
    };
    const auto size = [&] { return w.step("text").params.at("size").expression; };
    set("size", "8");
    REQUIRE(w.apply({}, false, {{"name", "Moritz"}}).state == State::done);
    CHECK(w.step("text").texts.at("text") == "Moritz");
    CHECK(size() == "8");
    CHECK(w.changed() == std::set<std::string>{"text"});
    w.volume();
    // Options that say nothing new about the size go on without a question, others ask (other
    // letters are wider or narrower, so the kit would want another size).
    REQUIRE(w.apply({{"colours", "mint"}}).state == State::done);
    CHECK(size() == "8");
    CHECK(w.apply({{"font", "plain"}}).state == State::asks);
    CHECK(w.apply({{"mount", "hang"}}).state == State::asks);
    REQUIRE(w.apply({{"mount", "hang"}}, true).state == State::done);
    CHECK(size() != "8");
    CHECK(w.changed().empty());

    // The words themselves, changed in the recipe: typing in the bar is the newer wish, also when
    // it is what the kit had before.
    for (const char* typed : {"Moritz", "Ida"}) {
        REQUIRE(w.history.execute(makeSetFeatureText(w.step("text").id, "text", "By hand")));
        CHECK(w.changed() == std::set<std::string>{"text"});
        REQUIRE(w.apply({}, false, {{"name", typed}}).state == State::done);
        CHECK(w.step("text").texts.at("text") == typed);
        CHECK(w.changed().empty());
    }
}

TEST_CASE("kits: new words do not bring back lettering the person deleted", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}).state == State::done);
    // The whole goes on with what the lettering was put on.
    const Feature lettering = w.step("lettering");
    REQUIRE(
        w.history.execute(makeSetFeatureInputs(w.step("whole").id, {lettering.inputs.front()})));
    REQUIRE(w.history.execute(makeRemoveFeature(lettering.id)));
    REQUIRE(w.history.execute(makeRemoveFeature(w.step("text").id)));
    const auto count = w.document().features().size();
    REQUIRE(w.apply({}, false, {{"name", "Ida"}}).state == State::done);
    CHECK(w.document().features().size() == count);
    CHECK(w.changed() == std::set<std::string>{"lettering", "text"});
    REQUIRE(w.apply({{"colours", "mint"}}).state == State::done); // not about the words
    CHECK(w.document().features().size() == count);
    w.volume();
    REQUIRE(w.apply({{"font", "plain"}}).state == State::done); // asked for: they come back
    CHECK(w.step("text").texts.at("text") == "Ida");
    CHECK(w.document().features().size() == count + 2);
    w.volume();
}

TEST_CASE("kits: the person's colours of the letters stay", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}, false, {{"name", "Mo"}}).state == State::done);
    const BodyId body = *bodyOf(w.document());
    const auto colourOf = [&](const std::string& glyph) -> std::optional<Color> {
        for (const FaceColor& face : w.document().findBody(body)->faceColors) {
            if (face.face == elementName(w.step("text"), glyph + "Top")) {
                return face.color;
            }
        }
        return std::nullopt;
    };
    const auto paint = [&](const std::string& glyph, std::optional<Color> colour) {
        REQUIRE(w.history.execute(
            makeSetFaceColor(body, elementName(w.step("text"), glyph + "Top"), colour)));
    };
    const auto kits = colourOf("glyph0");
    REQUIRE(kits);
    const Color own{1, 2, 3};
    paint("glyph0", own);
    paint("glyph1", std::nullopt);
    REQUIRE(w.apply({}, false, {{"name", "Moritz"}}).state == State::done);
    CHECK(colourOf("glyph0") == own);
    CHECK_FALSE(colourOf("glyph1"));
    CHECK(colourOf("glyph2") == kits);
    CHECK(w.changed().contains("text"));
    REQUIRE(w.apply({{"shape", "round"}}).state == State::done);
    CHECK(colourOf("glyph0") == own);
    CHECK_FALSE(colourOf("glyph1"));
    CHECK(w.apply({{"colours", "mint"}}).state == State::asks);
    REQUIRE(w.apply({{"colours", "mint"}}, true).state == State::done);
    CHECK(colourOf("glyph0") == colourOf("glyph1"));
    CHECK(w.changed().empty());
}

TEST_CASE("kits: a measure two options set to the same value stays the person's", "[kits]") {
    World w("nameSign", false);
    REQUIRE(w.apply({}).state == State::done);
    const auto margin = [&] {
        return w.document().findParameter(w.steps().kit->measures.at("Margin"))->expression;
    };
    const auto type = [&](const char* value) {
        REQUIRE(w.history.execute(
            makeSetParameterExpression(w.steps().kit->measures.at("Margin"), value)));
    };
    type("5"); // glue made it 3, and so does the hole to hang it up
    REQUIRE(w.apply({{"mount", "hang"}}).state == State::done);
    CHECK(margin() == "5");
    CHECK(w.changed() == std::set<std::string>{"measure:Margin"});
    CHECK(w.apply({{"mount", "screws"}}).state == State::asks);
    CHECK(margin() == "5");
    REQUIRE(w.apply({{"mount", "screws"}}, true).state == State::done);
    CHECK(margin() == "12");
    CHECK(w.changed().empty());
}
