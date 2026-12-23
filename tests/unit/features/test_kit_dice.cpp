// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// "Surprise me" (AP-5.8d): the same seed gives the same on every platform, and the dice never
// touch what is locked, adapted or not made for the printer.

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/kit_dice.h"
#include "fission/features/builtin.h"

#include "../kit_world.h"

using namespace fission::core;

namespace {

struct Table {
    Table() : kit(fission::testing::kitOf("tag", true)) {
        fission::features::registerBuiltinFeatures(registry);
        const KitOutcome made = applyKit(history, kit, tools, {}, {"startKit", {}});
        REQUIRE(made.state == KitOutcome::State::done);
        group = made.group;
    }
    const StepGroup& steps() const { return *history.document().findGroup(group); }
    KitChoices dice(const KitThrow& how) const {
        return throwDice(history.document(), kit, tools, group, how);
    }

    Kit kit;
    FeatureRegistry registry;
    KitTools tools{registry, [](const std::string&) -> const Part* { return nullptr; },
                   [](const auto&, const auto&, const auto&) { return Lettering{1.0, 1.0, {}}; }};
    History history;
    GroupId group;
};

} // namespace

TEST_CASE("dice: the numbers are the same everywhere", "[kits][dice]") {
    KitRandom shape(12345, "shape"); // worked out by hand with another program
    std::vector<std::size_t> numbers;
    for (int i = 0; i < 12; ++i) {
        numbers.push_back(shape.below(5));
    }
    CHECK(numbers == std::vector<std::size_t>{4, 2, 3, 0, 4, 0, 3, 0, 4, 4, 0, 0});
    KitRandom colours(1, "colours");
    CHECK(colours.below(1000000) == 157021);
    CHECK(colours.below(1000000) == 888466);
    CHECK(colours.below(1) == 0);
}

TEST_CASE("dice: a seed can be read out, copied and typed", "[kits][dice]") {
    CHECK(seedText(12345) == "000C1S");
    CHECK(seedText(4294967295U) == "3ZZZZZZ");
    for (const std::uint32_t seed : {1U, 31U, 32U, 999999999U, 4294967295U}) {
        CHECK(seedFrom(seedText(seed)) == seed);
    }
    CHECK(seedFrom(" oo0-c1s ") == 12345U);
    CHECK(seedFrom("LI") == 33U);
    CHECK_FALSE(seedFrom(""));
    CHECK_FALSE(seedFrom("000000"));
    CHECK_FALSE(seedFrom("ZZZZZZZ"));
    CHECK_FALSE(seedFrom("Hello!"));
}

TEST_CASE("dice: only what suits the printer, and every option comes up", "[kits][dice]") {
    Table t;
    const KitPrinter small{180.0, 180.0, 180.0, 0.4, 1};
    std::map<std::string, std::set<std::string>> seen;
    std::map<std::string, std::set<std::string>> all;
    for (std::uint32_t seed = 1; seed <= 200; ++seed) {
        const KitChoices here = t.dice({&small, {}, seed});
        CHECK(here == t.dice({&small, {}, seed}));
        CHECK(here.size() == 3);
        for (const auto& [choice, option] : here) {
            seen[choice].insert(option);
        }
        for (const auto& [choice, option] : t.dice({nullptr, {}, seed})) {
            all[choice].insert(option);
        }
        // A lock takes one step out and changes nothing for the others.
        KitChoices locked = t.dice({&small, {"form"}, seed});
        CHECK_FALSE(locked.contains("base"));
        locked["base"] = here.at("base");
        CHECK(locked == here);
    }
    CHECK(seen.at("base") == std::set<std::string>{"square", "disc"});
    CHECK(seen.at("hole") == std::set<std::string>{"small", "big"});
    CHECK(seen.at("colour") == std::set<std::string>{"red"});
    CHECK(all.at("base").size() == 3);
    CHECK(all.at("colour").size() == 2);
}

TEST_CASE("dice: an option that is not for the dice is left behind, never taken", "[kits][dice]") {
    Table t;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        KitRequest request;
        request.group = t.group;
        request.choices = {{"hole", "none"}}; // chosen by hand, that goes as ever
        REQUIRE(applyKit(t.history, t.kit, t.tools, request, {"kitOption", {}}).state ==
                KitOutcome::State::done);
        request.choices = t.dice({nullptr, {}, seed});
        REQUIRE(request.choices.contains("hole"));
        CHECK(request.choices.at("hole") != "none");
        REQUIRE(applyKit(t.history, t.kit, t.tools, request, {"kitThrow", {}}).state ==
                KitOutcome::State::done);
        CHECK(t.steps().kit->choices.at("hole") != "none");
    }
}

TEST_CASE("dice: what the person changed is never asked about", "[kits][dice]") {
    Table t;
    const FeatureId base = t.steps().kit->roles.front().steps.back();
    for (const KitRole& role : t.steps().kit->roles) {
        if (role.role == "base") {
            REQUIRE(t.history.execute(makeSetFeatureValue(role.steps.back(), "cornerRadius", "2")));
        }
    }
    CHECK(adaptedSteps(t.kit, changedRoles(t.history.document(), t.registry, t.steps())) ==
          std::set<std::string>{"form"});
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        KitRequest request;
        request.group = t.group;
        request.choices = t.dice({nullptr, {}, seed});
        request.seed = seed;
        CHECK_FALSE(request.choices.contains("base"));
        CHECK(kitConflicts(t.history.document(), t.kit, t.tools, request).empty());
        REQUIRE(applyKit(t.history, t.kit, t.tools, request, {"kitThrow", {}}).state ==
                KitOutcome::State::done);
        CHECK(t.steps().kit->seed == seed);
        CHECK(t.history.document().findFeature(base) != nullptr);
    }
    REQUIRE(t.history.undo()); // one throw is one step
    CHECK(t.steps().kit->seed == 39);
}

TEST_CASE("kits: what a printer has to have", "[kits]") {
    KitNeeds needs;
    needs.bedX = 200.0;
    needs.bedY = 100.0;
    CHECK(missing(needs, {100.0, 210.0, 1.0, 0.4, 1}).empty()); // turned
    CHECK(missing(needs, {180.0, 180.0, 1.0, 0.4, 1}) == std::vector<std::string>{"bed"});
    needs = {};
    needs.bedZ = 100.0;
    needs.nozzle = 0.4;
    needs.colours = 2;
    CHECK(missing(needs, {1.0, 1.0, 100.0, 0.2, 2}).empty());
    CHECK(missing(needs, {1.0, 1.0, 99.0, 0.6, 1}) ==
          std::vector<std::string>{"height", "nozzle", "colours"});
}
