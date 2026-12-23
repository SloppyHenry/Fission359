// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Kit files (AP-5.8, ADR-0018): what is shipped can be used, and mistakes are named.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <functional>
#include <set>
#include <string>

#include "fission/core/kit.h"
#include "fission/features/builtin.h"

#include "../kit_world.h"
#include <nlohmann/json.hpp>

using namespace fission::core;
using fission::io::kitFromJson;
using fission::testing::kitOf;
using fission::testing::Library;
using fission::testing::textOfFile;
using Json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

FeatureRegistry allTypes() {
    FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    return registry;
}

Json schema() {
    return Json::parse(textOfFile(fs::path(FISSION_KITS_DIR) / "schema.json"));
}

/// Everything in `json` that the definition `def` of the schema describes, with its definition.
void visit(Json& json, const std::string& def, const Json& defs,
           const std::function<void(Json&, const std::string&)>& seen) {
    if (def == "operation") {
        std::string kind = json.at("op");
        if (json.contains("measure")) {
            kind = "setMeasure";
        }
        visit(json, kind, defs, seen);
        return;
    }
    seen(json, def);
    const Json properties = defs.at(def).value("properties", Json::object());
    for (const auto& [key, rule] : properties.items()) {
        if (!json.contains(key)) {
            continue;
        }
        const auto nameOf = [](const Json& ref) {
            const std::string path = ref.at("$ref");
            return path.substr(path.rfind('/') + 1);
        };
        if (rule.contains("$ref")) {
            visit(json[key], nameOf(rule), defs, seen);
        } else if (rule.contains("items") && rule["items"].contains("$ref")) {
            for (Json& entry : json[key]) {
                visit(entry, nameOf(rule["items"]), defs, seen);
            }
        }
    }
}

} // namespace

TEST_CASE("every kit that is shipped can be used", "[kits]") {
    const FeatureRegistry registry = allTypes();
    const Library library;
    const std::string icons =
        textOfFile(fs::path(FISSION_APP_FONTS_DIR) / ".." / ".." / "qml" / "icons.js");
    int count = 0;
    for (const auto& entry : fs::directory_iterator(fs::path(FISSION_KITS_DIR))) {
        if (entry.path().filename() == "schema.json") {
            continue;
        }
        INFO(entry.path().filename().string());
        const auto opened = kitFromJson(textOfFile(entry.path()));
        INFO(opened.problem);
        REQUIRE(opened.kit);
        CHECK(opened.kit->key + ".json" == entry.path().filename().string());
        CHECK(kitProblems(*opened.kit, registry, library.fn()) == std::vector<std::string>{});
        for (const KitStep& step : opened.kit->steps) {
            for (const KitChoice& choice : step.choices) {
                for (const KitOption& option : choice.options) {
                    INFO(option.picture);
                    if (option.picture.starts_with("icon:")) {
                        CHECK(icons.find(" " + option.picture.substr(5) + ": ") !=
                              std::string::npos);
                    } else if (option.picture.starts_with("shape:")) {
                        CHECK(registry.find(option.picture.substr(6)) != nullptr);
                    } else {
                        CHECK(option.picture.starts_with("colour:#"));
                    }
                }
            }
        }
        ++count;
    }
    CHECK(count >= 1);
}

TEST_CASE("the schema of the kits and the loader say the same", "[kits]") {
    const Json defs = schema().at("$defs");
    for (const std::string& text :
         {textOfFile(fs::path(FISSION_KITS_DIR) / "nameSign.json"),
          textOfFile(fs::path(FISSION_TEST_FIXTURES_DIR) / "kits" / "tag.json")}) {
        Json kit = Json::parse(text);
        std::set<std::string> met;
        visit(kit, "kit", defs, [&](Json& part, const std::string& def) {
            if (!met.insert(def).second || def == "picture" || def == "strings") {
                return; // one of each kind is enough
            }
            INFO(def);
            for (const Json& required : defs.at(def).at("required")) {
                const std::string key = required;
                INFO(key);
                const Json kept = part.at(key);
                part.erase(key);
                if (def == "texts") { // that both languages are there is for `kitProblems`
                    CHECK_FALSE(
                        kitProblems(*kitFromJson(kit.dump()).kit, allTypes(), Library().fn())
                            .empty());
                } else {
                    CHECK_FALSE(kitFromJson(kit.dump()).kit);
                }
                part[key] = kept;
            }
            if (def != "texts") {
                part["unknown"] = 1;
                CHECK_FALSE(kitFromJson(kit.dump()).kit);
                part.erase("unknown");
            }
            CHECK(kitFromJson(kit.dump()).kit);
        });
        CHECK(met.contains("operation") == false);
        CHECK(met.contains("option"));
    }
}

TEST_CASE("a mistake in a kit is named with its place", "[kits]") {
    const FeatureRegistry registry = allTypes();
    const Library library;
    const Json good =
        Json::parse(textOfFile(fs::path(FISSION_TEST_FIXTURES_DIR) / "kits" / "tag.json"));
    CHECK(kitFromJson("{").problem == "not JSON");
    Json motif = good;
    motif["start"][0]["op"] = "placeMotif"; // reserved, see ADR-0018
    CHECK(kitFromJson(motif.dump()).problem == "start[0].op: \"placeMotif\" is no operation");
    Json newer = good;
    newer["kitFormat"] = 2;
    CHECK_FALSE(kitFromJson(newer.dump()).kit);

    const auto says = [&](const std::function<void(Json&)>& change, const std::string& word) {
        Json json = good;
        change(json);
        const auto opened = kitFromJson(json.dump());
        INFO(opened.problem);
        REQUIRE(opened.kit);
        std::string all;
        for (const std::string& line : kitProblems(*opened.kit, registry, library.fn())) {
            all += line + "\n";
        }
        INFO(all);
        CHECK(all.find(word) != std::string::npos);
    };
    CHECK(kitProblems(*kitFromJson(good.dump()).kit, registry, library.fn()).empty());
    says([](Json& kit) { kit["start"][0]["type"] = "bocks"; }, "no step \"bocks\"");
    says([](Json& kit) { kit["start"][0]["values"]["widht"] = "1"; }, "no value \"widht\"");
    says([](Json& kit) { kit["start"][0]["values"]["width"] = "Sise"; }, "\"Sise\"");
    says([](Json& kit) { kit["name"].erase("de"); }, "name: no text in the language de");
    says([](Json& kit) { kit["steps"][0]["choices"][0]["default"] = "x"; }, "standard");
    says([](Json& kit) { kit["steps"][0]["measures"][0] = "x"; }, "no measure \"x\"");
    says([](Json& kit) { kit["steps"][1]["choices"][0]["options"][0]["do"][0]["value"] = "99"; },
         "cannot have the value");
    says([](Json& kit) { kit["start"][2]["inputs"][1] = "whole"; }, "not there yet");
    // A measure is a number: a formula with another measure would be written under its key.
    says(
        [](Json& kit) {
            kit["steps"][1]["choices"][0]["options"][0]["do"][0]["value"] = "Size / 5";
        },
        "cannot have the value");
    says([](Json& kit) { kit["measures"][1]["value"] = "Size / 5"; }, "cannot be used");
}

TEST_CASE("what an option needs from the printer is read and checked", "[kits]") {
    const Json good =
        Json::parse(textOfFile(fs::path(FISSION_TEST_FIXTURES_DIR) / "kits" / "tag.json"));
    const auto opened = kitFromJson(good.dump());
    REQUIRE(opened.kit);
    const auto& options = opened.kit->steps[0].choices[0].options;
    CHECK_FALSE(options[0].needs.any());
    CHECK(options[1].needs.bedX == 300.0);
    CHECK(options[1].needs.bedY == 150.0);
    CHECK(opened.kit->steps[1].choices[1].options[1].needs.colours == 4);

    const auto refused = [&](const std::function<void(Json&)>& change) {
        Json json = good;
        change(json["steps"][0]["choices"][0]["options"][1]["requires"]);
        const auto read = kitFromJson(json.dump());
        INFO(read.problem);
        return !read.kit && read.problem.find("requires") != std::string::npos;
    };
    CHECK(refused([](Json& needs) { needs["bedX"] = 0; }));
    CHECK(refused([](Json& needs) { needs["bedX"] = "wide"; }));
    CHECK(refused([](Json& needs) { needs["colours"] = 1; }));
    CHECK(refused([](Json& needs) { needs["weight"] = 1; }));
    CHECK(refused([](Json& needs) { needs.erase("tip"); }));
    CHECK(refused([](Json& needs) { // a tip alone says nothing
        needs.erase("bedX");
        needs.erase("bedY");
    }));
}

TEST_CASE("an option of a kit can be kept from the dice", "[kits]") {
    Json kit = Json::parse(textOfFile(fs::path(FISSION_KITS_DIR) / "nameSign.json"));
    const auto opened = kitFromJson(kit.dump());
    REQUIRE(opened.kit);
    std::set<std::string> kept;
    for (const KitStep& step : opened.kit->steps) {
        for (const KitChoice& choice : step.choices) {
            for (const KitOption& option : choice.options) {
                if (!option.dice) {
                    kept.insert(choice.key + "." + option.key);
                }
            }
        }
    }
    CHECK(kept == std::set<std::string>{"lettering.none"}); // a sign without words
    kit["steps"][0]["choices"][0]["options"][0]["dice"] = "no";
    CHECK(kitFromJson(kit.dump()).problem.find("dice: has to be true or false") !=
          std::string::npos);
}
