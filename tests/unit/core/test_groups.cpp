// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Groups of steps (AP-5.3, ADR-0017): they only put the recipe in order.

#include <catch2/catch_test_macros.hpp>

#include "fission/core/commands.h"
#include "fission/core/history.h"
#include "fission/core/serialize.h"

#include "random_editor.h"
#include <nlohmann/json.hpp>

using namespace fission::core;
using fission::core::testing::boxDraft;
using Json = nlohmann::json;

TEST_CASE("a group holds steps, and a step is in one group at most", "[groups]") {
    History history{Document(1)};
    const FeatureId a = *history.addFeature(boxDraft());
    const FeatureId b = *history.addFeature(boxDraft());
    const FeatureId c = *history.addFeature(boxDraft());
    REQUIRE(history.execute(makeAddGroup("Löcher", {a, b}, "screwHoles", 3)));
    const StepGroup group = history.document().groups().front();
    CHECK(group.name == "Löcher");
    CHECK(group.part == "screwHoles");
    CHECK(group.partVersion == 3);
    CHECK(history.document().groupOf(b)->id == group.id);
    CHECK(history.document().groupOf(c) == nullptr);

    CHECK_FALSE(history.execute(makeAddGroup("again", {b, c})));
    CHECK_FALSE(history.execute(makeAddGroup("empty", {})));
    CHECK_FALSE(history.execute(makeAddGroup("nobody", {FeatureId{"not-there"}})));
    CHECK_FALSE(history.execute(makeAddGroup("twice", {c, c})));

    REQUIRE(history.execute(makeSetGroupName(group.id, "Bohrungen")));
    CHECK(history.document().findGroup(group.id)->name == "Bohrungen");
    CHECK(history.nextUndo()->key == "nameGroup");
    history.undo();
    CHECK(history.document().groups().front() == group);
    // Undone and done again it is the same group, not a new one with the same name.
    history.undo();
    CHECK(history.document().groups().empty());
    history.redo();
    CHECK(history.document().groups().front() == group);

    REQUIRE(history.execute(makeRemoveGroup(group.id)));
    CHECK(history.document().groups().empty());
    CHECK(history.document().features().size() == 3);
}

TEST_CASE("a step that goes leaves its group, and comes back into it", "[groups]") {
    History history{Document(1)};
    const FeatureId a = *history.addFeature(boxDraft());
    const FeatureId b = *history.addFeature(boxDraft());
    REQUIRE(history.execute(makeAddGroup("Two", {a, b})));
    const Document whole = history.document();

    REQUIRE(history.execute(makeRemoveFeature(a)));
    CHECK(history.document().groups().front().steps == std::vector{b});
    REQUIRE(history.execute(makeRemoveFeature(b)));
    CHECK(history.document().groups().empty()); // no empty groups
    history.undo();
    history.undo();
    CHECK(history.document().sameContentAs(whole));

    Document plain = whole;
    REQUIRE(plain.removeFeature(a));
    CHECK(plain.groups().front().steps == std::vector{b});
}

TEST_CASE("groups are saved, and files without them open", "[groups][serialize]") {
    Document document(1);
    const FeatureId a = *document.addFeature(boxDraft());
    const FeatureId b = *document.addFeature(boxDraft());
    REQUIRE(document.addGroup("Füße", {b}, "feet", 2));
    REQUIRE(document.addGroup("", {a}));
    const std::string text = toJson(document);
    const LoadResult loaded = fromJson(text);
    REQUIRE(loaded.document);
    CHECK(loaded.problems.empty());
    CHECK(loaded.document->sameContentAs(document));

    // Version 11 had no groups.
    Json old = Json::parse(text);
    old["formatVersion"] = 11;
    old.erase("groups");
    const LoadResult migrated = fromJson(old.dump());
    REQUIRE(migrated.document);
    CHECK(migrated.problems.empty());
    CHECK(migrated.document->groups().empty());
    CHECK(migrated.document->features() == document.features());

    // A group that does not fit the recipe makes the file unusable, like any other contradiction.
    for (const char* wrong : {"not-there", "again"}) {
        Json json = Json::parse(text);
        json["groups"][0]["steps"][0] = std::string(wrong) == "again" ? a.value : wrong;
        const LoadResult bad = fromJson(json.dump());
        CHECK_FALSE(bad.document);
        CHECK(bad.problems.front().code == LoadProblemCode::inconsistent);
    }
}
