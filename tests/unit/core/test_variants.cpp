// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Variants (AP-5.7b): several sets of values for the named measures in one document, switching as
// one step of the history, and the file format 10.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/document.h"
#include "fission/core/history.h"
#include "fission/core/serialize.h"

#include <nlohmann/json.hpp>

using namespace fission::core;
using Json = nlohmann::json;

namespace {

std::string valueOf(const Document& document, const std::string& name) {
    const Parameter* parameter = document.findParameter(name);
    return parameter != nullptr ? parameter->expression : "(none)";
}

std::string valueIn(const Document& document, std::size_t variant, std::size_t measure) {
    return document.measureDefinitions(variant).at(measure).expression;
}

// "Klein" (Breite 30, Halb Breite / 2) and the active "Gross" (Breite 80, Halb Breite / 4).
History twoSizes() {
    History history{Document(3)};
    history.execute(makeAddParameter({"Breite", "30", QuantityKind::length, ""}));
    history.execute(makeAddParameter({"Halb", "Breite / 2", QuantityKind::length, ""}));
    history.execute(makeAddVariant("Gross", "Klein"));
    history.execute(makeSetParameterExpression("Breite", "80"));
    history.execute(makeSetParameterExpression("Halb", "Breite / 4"));
    return history;
}

} // namespace

TEST_CASE("variants: the first one keeps the state so far as a variant too", "[variants]") {
    History history{Document(3)};
    history.execute(makeAddParameter({"Breite", "30", QuantityKind::length, ""}));
    const Document before = history.document();
    REQUIRE(history.execute(makeAddVariant("Gross", "Klein")));
    const Document& now = history.document();
    REQUIRE(now.variants().size() == 2);
    CHECK(now.variants()[0].name == "Klein");
    CHECK(now.variants()[1].name == "Gross");
    CHECK(now.activeVariant() == 1);
    CHECK(valueOf(now, "Breite") == "30");
    CHECK(valueIn(now, 0, 0) == "30");
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(before));
    CHECK_FALSE(history.document().activeVariant());
    REQUIRE(history.redo());
    CHECK(history.document().variants().size() == 2);
}

TEST_CASE("variants: a change only goes into the active one, switching is one step", "[variants]") {
    History history = twoSizes();
    const Document big = history.document();
    CHECK(valueIn(big, 0, 0) == "30");
    CHECK(valueIn(big, 1, 0) == "80");

    REQUIRE(history.execute(makeActivateVariant(0)));
    CHECK(valueOf(history.document(), "Breite") == "30");
    CHECK(valueOf(history.document(), "Halb") == "Breite / 2");
    CHECK(valueIn(history.document(), 1, 1) == "Breite / 4");
    CHECK(history.nextUndo()->key == "activateVariant");
    CHECK(history.nextUndo()->values.at("name") == "Klein");
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(big));

    // The active one again changes nothing and is no step.
    const auto steps = history.position();
    CHECK(history.execute(makeActivateVariant(1)));
    CHECK(history.position() == steps);
    CHECK_FALSE(history.execute(makeActivateVariant(2)));
}

TEST_CASE("variants: names are needed and differ", "[variants]") {
    History history = twoSizes();
    const Document before = history.document();
    CHECK_FALSE(history.execute(makeAddVariant("")));
    CHECK_FALSE(history.execute(makeAddVariant("  ")));
    CHECK_FALSE(history.execute(makeAddVariant("klein")));
    CHECK_FALSE(history.execute(makeRenameVariant(1, "KLEIN")));
    CHECK_FALSE(history.execute(makeRenameVariant(1, "")));
    CHECK_FALSE(history.execute(makeRenameVariant(7, "X")));
    CHECK_FALSE(history.execute(makeRemoveVariant(7)));
    CHECK(history.document().sameContentAs(before));
    REQUIRE(history.execute(makeRenameVariant(1, "gross"))); // another spelling of its own name
    CHECK(history.document().variants()[1].name == "gross");
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(before));
}

TEST_CASE("variants: removing switches to a neighbour, the last one leaves its values",
          "[variants]") {
    History history = twoSizes();
    REQUIRE(history.execute(makeAddVariant("Riesig")));
    REQUIRE(history.execute(makeSetParameterExpression("Breite", "200")));
    const Document three = history.document();

    REQUIRE(history.execute(makeRemoveVariant(0))); // not active: the model stays
    CHECK(valueOf(history.document(), "Breite") == "200");
    CHECK(history.document().activeVariant() == 1);
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(three));

    REQUIRE(history.execute(makeRemoveVariant(2))); // active and last: the one before
    CHECK(history.document().activeVariant() == 1);
    CHECK(valueOf(history.document(), "Breite") == "80");
    REQUIRE(history.execute(makeRemoveVariant(1)));
    CHECK(valueOf(history.document(), "Breite") == "30");
    REQUIRE(history.execute(makeRemoveVariant(0)));
    CHECK(history.document().variants().empty());
    CHECK_FALSE(history.document().activeVariant());
    CHECK(valueOf(history.document(), "Breite") == "30");
    REQUIRE(history.undo());
    REQUIRE(history.undo());
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(three));
}

TEST_CASE("variants: a new measure is in all of them, a removed one comes back with its values",
          "[variants]") {
    History history = twoSizes();
    REQUIRE(history.execute(makeAddParameter({"Tiefe", "12", QuantityKind::length, ""})));
    CHECK(valueIn(history.document(), 0, 2) == "12");

    const Document before = history.document();
    REQUIRE(history.execute(makeRemoveParameter("Breite")));
    CHECK(history.document().variants()[0].expressions ==
          std::vector<std::string>{"Breite / 2", "12"});
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(before));
    CHECK(valueIn(history.document(), 0, 0) == "30"); // not the 80 of the active one
}

TEST_CASE("variants: a measure used only in another variant is known as used", "[variants]") {
    History history = twoSizes();
    REQUIRE(history.execute(makeSetParameterExpression("Halb", "20")));
    const auto use = history.document().usesOfParameter("Breite");
    CHECK(use.measures.empty()); // the active variant does not need it any more
    CHECK(use.variants == std::vector<std::size_t>{0});
    // Removed all the same: the other variant has a mistake, it does not get another value.
    REQUIRE(history.execute(makeRemoveParameter("Breite")));
    const auto klein = resolveMeasures(history.document().measureDefinitions(0));
    REQUIRE(klein.results.size() == 1);
    CHECK_FALSE(klein.results[0].value);
    REQUIRE(klein.results[0].error);
    CHECK(klein.results[0].error->subject == "Breite");
    CHECK(resolveMeasures(history.document().measureDefinitions(1)).results[0].value);
}

TEST_CASE("variants: renaming a measure follows in the formulas of all of them", "[variants]") {
    History history = twoSizes();
    const Document before = history.document();
    REQUIRE(history.execute(makeRenameMeasureEverywhere("Breite", "B")));
    CHECK(valueOf(history.document(), "Halb") == "B / 4");
    CHECK(valueIn(history.document(), 0, 1) == "B / 2");
    CHECK(resolveMeasures(history.document().measureDefinitions(0)).find("Halb")->value->value ==
          15.0);
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(before));
}

TEST_CASE("variants: an earlier version with other variants comes back whole", "[variants]") {
    History history = twoSizes();
    Document version(9);
    version.addParameter({"Laenge", "5", QuantityKind::length, ""});
    REQUIRE(version.addVariant("B", "A"));
    REQUIRE(version.addVariant("C"));
    const Document kept = version;
    const Document before = history.document();
    REQUIRE(history.execute(makeRestoreVersion(version, before.settings(), "2026-12-01")));
    CHECK(history.document().sameContentAs(kept));
    REQUIRE(history.execute(makeActivateVariant(0)));
    REQUIRE(history.undo());
    REQUIRE(history.undo());
    CHECK(history.document().sameContentAs(before));
    REQUIRE(history.redo());
    CHECK(history.document().variants().size() == 3);
}

TEST_CASE("variants: round trip through the file", "[variants][serialize]") {
    const History history = twoSizes();
    const std::string text = toJson(history.document());
    const LoadResult loaded = fromJson(text);
    REQUIRE(loaded.document);
    CHECK(loaded.problems.empty());
    CHECK(loaded.document->sameContentAs(history.document()));
    CHECK(toJson(*loaded.document) == text);
    const Json json = Json::parse(text);
    CHECK(json.at("activeVariant") == "Gross");
    CHECK(json.at("variants")[1].at("measures").empty()); // its values are in `parameters`
}

TEST_CASE("variants: a file of format 9 has none", "[variants][serialize]") {
    CHECK(currentFormatVersion >= 10);
    Document document(4);
    document.addParameter({"Breite", "30", QuantityKind::length, ""});
    Json json = Json::parse(toJson(document));
    json["formatVersion"] = 9;
    json.erase("variants");
    json.erase("activeVariant");
    const LoadResult loaded = fromJson(json.dump());
    REQUIRE(loaded.document);
    CHECK(loaded.problems.empty());
    CHECK(loaded.document->sameContentAs(document));
}

TEST_CASE("variants: damaged ones are refused, no value lands on another measure",
          "[variants][serialize]") {
    const std::string text = toJson(twoSizes().document());
    const auto opens = [&](auto change) {
        Json json = Json::parse(text);
        change(json);
        return fromJson(json.dump()).document.has_value();
    };
    CHECK(opens([](Json&) {}));
    CHECK_FALSE(opens([](Json& j) { j["activeVariant"] = "Mittel"; }));
    CHECK_FALSE(opens([](Json& j) { j["activeVariant"] = nullptr; }));
    CHECK_FALSE(opens([](Json& j) { j["activeVariant"] = 1; }));
    CHECK_FALSE(opens([](Json& j) { j["activeVariant"] = "Klein"; })); // has formulas of its own
    CHECK_FALSE(opens([](Json& j) { j["variants"] = Json::array(); }));
    CHECK_FALSE(opens([](Json& j) { j["variants"] = "all"; }));
    CHECK_FALSE(opens([](Json& j) { j["variants"][0]["name"] = "gross"; }));
    CHECK_FALSE(opens([](Json& j) { j["variants"][0]["measures"].erase(1); }));
    CHECK_FALSE(opens([](Json& j) {
        Json& measures = j["variants"][0]["measures"];
        std::swap(measures[0], measures[1]);
    }));
    CHECK_FALSE(opens([](Json& j) { j["variants"][0]["measures"][0]["expression"] = 30; }));
    CHECK_FALSE(opens([](Json& j) { j.erase("variants"); }));
}
