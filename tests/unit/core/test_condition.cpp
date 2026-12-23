// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>

#include "fission/core/condition.h"
#include "fission/core/expression.h"

using namespace fission::core;

namespace {

const std::map<std::string, ConditionValue> kModel{
    {"bodies.count", 2.0},         {"step(last).type", std::string("box")},
    {"step(last).width", 50.0},    {"step(last).hole", false},
    {"step(box).exists", true},    {"step(star).width", std::monostate{}},
    {"tool", std::string("move")},
};

std::optional<ConditionValue> look(const ConditionQuery& query) {
    const auto found = kModel.find(query.text());
    return found == kModel.end() ? std::nullopt : std::optional(found->second);
}

bool holds(const std::string& text) {
    INFO(text);
    const auto parsed = Condition::parse(text);
    if (const auto* error = std::get_if<ConditionError>(&parsed)) {
        FAIL(error->message);
    }
    const auto result = std::get<Condition>(parsed).evaluate(look);
    if (const auto* error = std::get_if<ConditionError>(&result)) {
        FAIL(error->message);
    }
    return std::get<bool>(result);
}

/// The message of the mistake; empty when there is none.
std::string mistake(const std::string& text) {
    const auto parsed = Condition::parse(text);
    if (const auto* error = std::get_if<ConditionError>(&parsed)) {
        return error->message;
    }
    const auto result = std::get<Condition>(parsed).evaluate(look);
    const auto* error = std::get_if<ConditionError>(&result);
    return error == nullptr ? std::string() : error->message;
}

} // namespace

TEST_CASE("a condition compares numbers, words and yes or no", "[condition]") {
    CHECK(holds("bodies.count == 2"));
    CHECK_FALSE(holds("bodies.count == 1"));
    CHECK(holds("step(last).type == 'box'"));
    CHECK(holds("step(last).type == \"box\""));
    CHECK(holds("tool != 'rotate'"));
    CHECK(holds("step(box).exists"));
    CHECK(holds("step(last).hole == false"));
    CHECK(holds("not step(last).hole"));
    CHECK(holds("bodies.count >= 2 and bodies.count <= 2"));
    CHECK_FALSE(holds("bodies.count < 2 or bodies.count > 2"));
}

TEST_CASE("a condition calculates like a number field", "[condition]") {
    CHECK(holds("abs(step(last).width - 50.4) < 0.5"));
    CHECK_FALSE(holds("abs(step(last).width - 51) < 0.5"));
    CHECK(holds("(step(last).width + 10) / 2 == 30"));
    CHECK(holds("max(step(last).width; 60) == 60"));
    CHECK(holds("step( last ).width == 50"));
}

TEST_CASE("and binds tighter than or, brackets group", "[condition]") {
    CHECK(holds("true or false and false"));
    CHECK_FALSE(holds("(true or false) and false"));
    CHECK(holds("not (tool == 'rotate' or tool == 'size')"));
    CHECK(holds("((bodies.count == 2))"));
    CHECK(holds("not false and true"));
}

TEST_CASE("what does not exist yet makes a comparison false, not wrong", "[condition]") {
    CHECK_FALSE(holds("step(star).width == 70"));
    CHECK_FALSE(holds("step(star).width != 70"));
    CHECK_FALSE(holds("abs(step(star).width - 70) < 1"));
    CHECK_FALSE(holds("step(star).width"));
}

TEST_CASE("a broken condition says what is wrong and never throws", "[condition]") {
    for (const char* text : {"",
                             "   ",
                             "and",
                             "bodies.count ==",
                             "== 2",
                             "bodies.count = 2",
                             "bodies.count == 2 and",
                             "(bodies.count == 2",
                             "bodies.count == 2)",
                             "1 < 2 < 3",
                             "step(last.width == 5",
                             "step().width == 5",
                             "bodies..count == 1",
                             "tool == 'move",
                             "bodies.count == 2 2",
                             "'move'x == tool",
                             "not",
                             "bodies.count # 2",
                             "(true not false)",
                             "bodies.county == 2",
                             "step(last).colour == 'red'",
                             "tool == 5",
                             "tool < 'move'",
                             "tool",
                             "tool + 1 == 2",
                             "1 / 0 == 1",
                             "sqrt(0 - 1) == 1"}) {
        INFO(text);
        CHECK_FALSE(mistake(text).empty());
    }
    // Also behind an `or` that is true already: a mistake must not wait for its turn.
    CHECK_FALSE(mistake("true or bodies.county == 2").empty());
    CHECK_FALSE(mistake(std::string(5000, '(')).empty());
    std::string nested;
    for (int i = 0; i < 5000; ++i) {
        nested += "not ";
    }
    CHECK_FALSE(mistake(nested + "true").empty());
}

TEST_CASE("abs works in the number fields too", "[expression]") {
    CHECK(evaluateExpression("abs(2 - 5)") == 3.0);
    CHECK(evaluateExpression("abs(-2 cm)") == 20.0);
    CHECK_FALSE(evaluateExpression("abs(1; 2)").has_value());
}
