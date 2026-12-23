// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/mission.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <utility>

#include <nlohmann/json.hpp>

namespace fission::core {

namespace {

using Json = nlohmann::json;

struct Problem {
    std::string text;
};

[[noreturn]] void fail(std::string text) {
    throw Problem{std::move(text)};
}

void onlyKeys(const Json& object, const std::string& where,
              std::initializer_list<std::string_view> known) {
    if (!object.is_object()) {
        fail(where + " is not an object");
    }
    for (const auto& entry : object.items()) {
        if (std::find(known.begin(), known.end(), entry.key()) == known.end()) {
            fail(where + "." + entry.key() + " is unknown");
        }
    }
}

std::string word(const Json& object, const std::string& where, const char* key) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_string() ||
        found->get_ref<const std::string&>().empty()) {
        fail(where + "." + key + " is missing");
    }
    return found->get<std::string>();
}

double number(const Json& object, const std::string& where, const char* key, double fallback) {
    const auto found = object.find(key);
    if (found == object.end()) {
        return fallback;
    }
    if (!found->is_number() || found->get<double>() < 0.0 || found->get<double>() > 100000.0) {
        fail(where + "." + key + " is not a usable number");
    }
    return found->get<double>();
}

MissionText text(const Json& object, const std::string& where, const char* key,
                 bool needed = true) {
    const auto found = object.find(key);
    if (found == object.end() && !needed) {
        return {};
    }
    const std::string place = where + "." + key;
    if (found == object.end()) {
        fail(place + " is missing");
    }
    onlyKeys(*found, place, {"de", "en"});
    return {word(*found, place, "de"), word(*found, place, "en")};
}

Condition condition(const Json& object, const std::string& where, const char* key) {
    std::variant<Condition, ConditionError> parsed = Condition::parse(word(object, where, key));
    if (const ConditionError* error = std::get_if<ConditionError>(&parsed)) {
        fail(where + "." + key + ": " + error->message);
    }
    return std::get<Condition>(std::move(parsed));
}

MissionHighlight highlight(const Json& value, const std::string& where) {
    MissionHighlight result;
    if (value.is_string()) {
        result.item = value.get<std::string>();
        return result;
    }
    onlyKeys(value, where, {"step", "at"});
    result.step = word(value, where, "step");
    if (value.contains("at")) {
        result.at = word(value, where, "at");
        constexpr std::array<std::string_view, 7> places{"top",   "bottom", "left",  "right",
                                                         "front", "back",   "middle"};
        if (std::find(places.begin(), places.end(), result.at) == places.end()) {
            fail(where + ".at is not a place: " + result.at);
        }
    }
    return result;
}

MissionStep step(const Json& value, const std::string& where) {
    onlyKeys(value, where,
             {"title", "text", "highlight", "condition", "reward", "hint", "hintAfterSeconds",
              "wrongWay", "stays"});
    MissionStep result;
    result.title = text(value, where, "title");
    result.text = text(value, where, "text");
    result.condition = condition(value, where, "condition");
    result.reward = text(value, where, "reward", false);
    result.hint = text(value, where, "hint", false);
    result.hintAfterSeconds = number(value, where, "hintAfterSeconds", result.hintAfterSeconds);
    if (const auto found = value.find("stays"); found != value.end()) {
        if (!found->is_boolean()) {
            fail(where + ".stays is not true or false");
        }
        result.stays = found->get<bool>();
    }
    if (const auto found = value.find("highlight"); found != value.end()) {
        const Json list = found->is_array() ? *found : Json::array({*found});
        for (std::size_t i = 0; i < list.size(); ++i) {
            result.highlights.push_back(
                highlight(list[i], where + ".highlight[" + std::to_string(i) + "]"));
        }
    }
    if (const auto found = value.find("wrongWay"); found != value.end()) {
        if (!found->is_array()) {
            fail(where + ".wrongWay is not a list");
        }
        for (std::size_t i = 0; i < found->size(); ++i) {
            const std::string place = where + ".wrongWay[" + std::to_string(i) + "]";
            onlyKeys((*found)[i], place, {"when", "text"});
            result.detours.push_back(
                {condition((*found)[i], place, "when"), text((*found)[i], place, "text")});
        }
    }
    return result;
}

} // namespace

std::variant<Mission, std::string> parseMission(std::string_view json) {
    try {
        const Json root = Json::parse(json, nullptr, false);
        if (root.is_discarded()) {
            return std::string("not a JSON file");
        }
        onlyKeys(root, "mission",
                 {"id", "number", "icon", "minutes", "title", "description", "finished", "steps"});
        Mission mission;
        mission.id = word(root, "mission", "id");
        for (const char c : mission.id) {
            const auto byte = static_cast<unsigned char>(c);
            if (std::islower(byte) == 0 && std::isdigit(byte) == 0 && c != '-') {
                fail("mission.id may only have small letters, digits and hyphens");
            }
        }
        mission.number = static_cast<int>(number(root, "mission", "number", 1000.0));
        mission.minutes = static_cast<int>(number(root, "mission", "minutes", 5.0));
        mission.icon = root.contains("icon") ? word(root, "mission", "icon") : "learn";
        mission.title = text(root, "mission", "title");
        mission.description = text(root, "mission", "description");
        mission.finished = text(root, "mission", "finished");
        const auto steps = root.find("steps");
        if (steps == root.end() || !steps->is_array() || steps->empty()) {
            fail("mission.steps is missing");
        }
        for (std::size_t i = 0; i < steps->size(); ++i) {
            mission.steps.push_back(step((*steps)[i], "steps[" + std::to_string(i) + "]"));
        }
        return mission;
    } catch (const Problem& problem) {
        return problem.text;
    } catch (const Json::exception& error) {
        return std::string(error.what());
    }
}

MissionRun::MissionRun(Mission mission, std::size_t firstStep)
    : mission_(std::move(mission)), done_(mission_.steps.size(), false),
      current_(std::min(firstStep, mission_.steps.size())) {
    std::fill_n(done_.begin(), current_, true);
}

std::size_t MissionRun::doneCount() const noexcept {
    return static_cast<std::size_t>(std::count(done_.begin(), done_.end(), true));
}

bool MissionRun::holds(const Condition& condition, const ConditionLookup& lookup) {
    const std::variant<bool, ConditionError> result = condition.evaluate(lookup);
    if (const ConditionError* error = std::get_if<ConditionError>(&result)) {
        if (defect_.empty()) {
            defect_ = "\"" + condition.source() + "\": " + error->message;
        }
        return false;
    }
    return std::get<bool>(result);
}

bool MissionRun::update(const ConditionLookup& lookup, double seconds, bool busy) {
    if (!defect_.empty() || finished()) {
        return false;
    }
    bool changed = false;
    if (!stepSince_) {
        stepSince_ = seconds;
    }
    // Every step is looked at, not only the current one: whoever works ahead gets it counted, and
    // a mistake in a later step shows up at once.
    std::vector<bool> now(done_.size(), false);
    for (std::size_t i = 0; i < done_.size(); ++i) {
        now[i] = holds(mission_.steps[i].condition, lookup);
        if (now[i] && !done_[i]) {
            done_[i] = true;
            changed = true;
        }
    }
    Advice wanted = Advice::none;
    MissionText wantedText;
    const std::size_t before = current_;
    while (current_ < done_.size() && done_[current_]) {
        rewarded_ = current_;
        ++current_;
    }
    if (current_ != before) {
        stepSince_ = seconds;
    }
    if (!finished()) {
        const MissionStep& step = mission_.steps[current_];
        for (const MissionDetour& detour : step.detours) {
            if (holds(detour.when, lookup) && wanted == Advice::none) {
                wanted = Advice::detour;
                wantedText = detour.text;
            }
        }
        for (std::size_t i = 0; i < current_ && wanted == Advice::none; ++i) {
            if (mission_.steps[i].stays && !now[i]) {
                wanted = Advice::missing;
                wantedText = mission_.steps[i].title;
            }
        }
        if (wanted == Advice::none && !step.hint.empty() &&
            seconds - *stepSince_ >= step.hintAfterSeconds) {
            wanted = Advice::hint;
            wantedText = step.hint;
        }
    }
    if (!defect_.empty()) {
        return true;
    }
    if (wanted != pending_ || wantedText != pendingText_ || current_ != before) {
        pending_ = wanted;
        pendingText_ = wantedText;
        pendingSince_ = seconds;
    }
    const bool ripe = wanted == Advice::none || wanted == Advice::hint ||
                      (!busy && seconds - pendingSince_ >= kPatienceSeconds);
    const Advice advice = ripe ? wanted : current_ != before ? Advice::none : advice_;
    if (ripe ? (advice_ != wanted || adviceText_ != wantedText) : advice != advice_) {
        advice_ = advice;
        adviceText_ = ripe ? wantedText : MissionText{};
        changed = true;
    }
    return changed || current_ != before;
}

} // namespace fission::core
