// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

#include "fission/core/mission.h"

using namespace fission::core;

namespace {

const char* const kMission = R"({
  "id": "box-first", "number": 1, "minutes": 3,
  "title": {"de": "Kiste", "en": "Box"},
  "description": {"de": "Eine Kiste.", "en": "A box."},
  "finished": {"de": "Fertig.", "en": "Done."},
  "steps": [
    {"title": {"de": "A", "en": "A"}, "text": {"de": "a", "en": "a"},
     "highlight": ["group_shapes", {"step": "box", "at": "top"}],
     "condition": "box", "stays": true, "reward": {"de": "Super!", "en": "Great!"}},
    {"title": {"de": "B", "en": "B"}, "text": {"de": "b", "en": "b"},
     "condition": "width == 50", "hint": {"de": "Tipp", "en": "Tip"}, "hintAfterSeconds": 10,
     "wrongWay": [{"when": "width == 40", "text": {"de": "40 statt 50", "en": "40, not 50"}}]},
    {"title": {"de": "C", "en": "C"}, "text": {"de": "c", "en": "c"}, "condition": "hole"}
  ]})";

struct Model {
    std::map<std::string, ConditionValue> values{
        {"box", false}, {"width", std::monostate{}}, {"hole", false}};

    ConditionLookup lookup() {
        return [this](const ConditionQuery& query) -> std::optional<ConditionValue> {
            const auto found = values.find(query.text());
            return found == values.end() ? std::nullopt : std::optional(found->second);
        };
    }
};

Mission mission(std::string text = kMission) {
    auto parsed = parseMission(text);
    if (const auto* error = std::get_if<std::string>(&parsed)) {
        FAIL(*error);
    }
    return std::get<Mission>(std::move(parsed));
}

std::string replaced(const std::string& from, const std::string& to) {
    std::string text = kMission;
    text.replace(text.find(from), from.size(), to);
    return text;
}

std::string problem(const std::string& text) {
    const auto parsed = parseMission(text);
    const auto* error = std::get_if<std::string>(&parsed);
    return error == nullptr ? std::string() : *error;
}

} // namespace

TEST_CASE("a mission file is read with both languages", "[mission]") {
    const Mission box = mission();
    CHECK(box.id == "box-first");
    CHECK(box.title.de == "Kiste");
    CHECK(box.title.en == "Box");
    REQUIRE(box.steps.size() == 3);
    CHECK(box.steps[0].highlights.size() == 2);
    CHECK(box.steps[0].highlights[0].item == "group_shapes");
    CHECK(box.steps[0].highlights[1].step == "box");
    CHECK(box.steps[0].highlights[1].at == "top");
    CHECK(box.steps[1].detours.size() == 1);
}

TEST_CASE("a broken mission file names the place", "[mission]") {
    CHECK(problem("{") == "not a JSON file");
    CHECK(problem("[]") == "mission is not an object");
    CHECK(problem(replaced(R"("en": "A box.")", R"("en": "")")) ==
          "mission.description.en is missing");
    CHECK(problem(replaced("\"stays\"", "\"stay\"")) == "steps[0].stay is unknown");
    CHECK(problem(replaced("width == 50", "width = 50")).starts_with("steps[1].condition"));
    CHECK(problem(replaced("\"at\": \"top\"", "\"at\": \"up\""))
              .starts_with("steps[0].highlight[1].at"));
    CHECK(problem(replaced("box-first", "../box")).starts_with("mission.id"));
    CHECK(problem(replaced("\"minutes\": 3", "\"minutes\": \"x\"")).starts_with("mission.minutes"));
}

TEST_CASE("a mission goes on when the model has what the step asks for", "[mission]") {
    Model model;
    MissionRun run(mission());
    run.update(model.lookup(), 0.0, false);
    CHECK(run.current() == 0);
    CHECK_FALSE(run.rewarded());

    model.values["box"] = true;
    model.values["width"] = 20.0;
    CHECK(run.update(model.lookup(), 1.0, false));
    CHECK(run.current() == 1);
    CHECK(run.rewarded() == 0);
    CHECK_FALSE(run.update(model.lookup(), 1.1, false));

    model.values["width"] = 50.0;
    run.update(model.lookup(), 2.0, false);
    model.values["hole"] = true;
    run.update(model.lookup(), 3.0, false);
    CHECK(run.finished());
    CHECK(run.doneCount() == 3);
    CHECK_FALSE(run.update(model.lookup(), 4.0, false));
}

TEST_CASE("working ahead counts", "[mission]") {
    Model model;
    model.values["hole"] = true;
    MissionRun run(mission());
    run.update(model.lookup(), 0.0, false);
    CHECK(run.current() == 0);
    CHECK(run.doneCount() == 1);
    model.values["hole"] = false; // it was there: that is enough
    model.values["box"] = true;
    model.values["width"] = 50.0;
    run.update(model.lookup(), 1.0, false);
    CHECK(run.finished());
}

TEST_CASE("a detour is mentioned gently and does not block", "[mission]") {
    Model model;
    model.values["box"] = true;
    model.values["width"] = 40.0;
    MissionRun run(mission());
    run.update(model.lookup(), 0.0, false);
    CHECK(run.advice() == MissionRun::Advice::none); // not at once
    run.update(model.lookup(), 2.0, true);
    CHECK(run.advice() == MissionRun::Advice::none); // and not while a number is typed
    CHECK(run.update(model.lookup(), 2.1, false));
    CHECK(run.advice() == MissionRun::Advice::detour);
    CHECK(run.adviceText().en == "40, not 50");

    model.values["width"] = 50.0;
    CHECK(run.update(model.lookup(), 3.0, false));
    CHECK(run.current() == 2);
    CHECK(run.advice() == MissionRun::Advice::none);
}

TEST_CASE("a hint comes after a while on the same step", "[mission]") {
    Model model;
    model.values["box"] = true;
    MissionRun run(mission());
    run.update(model.lookup(), 100.0, false);
    run.update(model.lookup(), 109.0, false);
    CHECK(run.advice() == MissionRun::Advice::none);
    run.update(model.lookup(), 111.0, false);
    CHECK(run.advice() == MissionRun::Advice::hint);
    CHECK(run.adviceText().de == "Tipp");
}

TEST_CASE("after an undo the mission does not go back but says what is missing", "[mission]") {
    Model model;
    model.values["box"] = true;
    MissionRun run(mission());
    run.update(model.lookup(), 0.0, false);
    model.values["box"] = false;
    run.update(model.lookup(), 1.0, false);
    run.update(model.lookup(), 3.0, false);
    CHECK(run.current() == 1);
    CHECK(run.advice() == MissionRun::Advice::missing);
    CHECK(run.adviceText().de == "A");
    model.values["box"] = true;
    run.update(model.lookup(), 3.5, false);
    CHECK(run.advice() == MissionRun::Advice::none);
}

TEST_CASE("a condition that cannot be used ends the mission politely", "[mission]") {
    Model model;
    MissionRun run(mission(replaced("\"hole\"}", "\"holes.count > 0\"}")));
    CHECK(run.update(model.lookup(), 0.0, false)); // found at once, two steps ahead
    CHECK(run.defect().find("holes.count") != std::string::npos);
    CHECK_FALSE(run.update(model.lookup(), 1.0, false));
}

TEST_CASE("a mission goes on where it was left", "[mission]") {
    Model model;
    model.values["box"] = true;
    MissionRun run(mission(), 2);
    run.update(model.lookup(), 0.0, false);
    CHECK(run.current() == 2);
    model.values["hole"] = true;
    run.update(model.lookup(), 1.0, false);
    CHECK(run.finished());
    CHECK(MissionRun(mission(), 99).finished());
}
