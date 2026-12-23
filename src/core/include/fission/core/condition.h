// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace fission::core {

/// What a query of a condition finds: nothing (there is no such step yet), a number (mm,
/// degrees, a count), a word, or yes/no.
using ConditionValue = std::variant<std::monostate, double, std::string, bool>;

/// One question to the read model, like `bodies.count` or `step(last).width`.
struct ConditionQuery {
    struct Part {
        std::string name;
        std::optional<std::string> argument; ///< The word in brackets, if there are brackets.

        bool operator==(const Part&) const = default;
    };
    std::vector<Part> parts;

    /// As it is written: "step(last).width".
    std::string text() const;
    bool operator==(const ConditionQuery&) const = default;
};

/// Answers queries. No value at all: the read model does not know this query (a mistake in the
/// condition), which is different from "there is no such step yet" (std::monostate).
using ConditionLookup = std::function<std::optional<ConditionValue>(const ConditionQuery&)>;

/// What is wrong with a condition, for the log of the program and the checks of the missions;
/// never shown to a person.
struct ConditionError {
    std::string message;
};

/// A yes/no question about the model, written as text in a mission file (AP-5.1):
///
///     step(box).exists and abs(step(box).width - 50) < 0.5
///
/// Only reads: it cannot change anything and runs no code. Grammar: `or`, `and`, `not`, brackets,
/// the comparisons `== != < <= > >=`, words in quotes ('box'), `true` and `false`; everything
/// between them is a formula of the number fields (`Expression`) in which queries may stand.
/// Numbers are in millimetres and degrees, whatever unit the interface shows; `==` allows for
/// rounding (1e-6). A comparison with something that does not exist yet is false.
class Condition {
public:
    struct Node;

    static std::variant<Condition, ConditionError> parse(std::string_view text);

    /// Whether it holds now, or what is wrong with it (an unknown query, a word compared with a
    /// number). Both sides of `and` and `or` are always looked at, so that a mistake shows up at
    /// once and not only when the other side changes.
    std::variant<bool, ConditionError> evaluate(const ConditionLookup& lookup) const;

    const std::string& source() const noexcept { return source_; }

private:
    std::string source_;
    std::shared_ptr<const Node> root_;
};

} // namespace fission::core
