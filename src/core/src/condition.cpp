// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/condition.h"

#include <array>
#include <cctype>
#include <cmath>
#include <utility>

#include "fission/core/expression.h"

namespace fission::core {

namespace {

constexpr int kMaxDepth = 60; ///< Nesting; deeper is an error, not a crash.
constexpr double kSame = 1e-6;

enum class Compare { equal, notEqual, less, lessEqual, greater, greaterEqual };

/// One side of a comparison: a word, one query, or a formula with queries in it.
struct Operand {
    std::string text; ///< As written, for messages.
    std::optional<std::string> word;
    std::optional<bool> truth;
    std::vector<ConditionQuery> queries;
    bool queryOnly = false;
    /// The formula with `q0`, `q1` ... in place of the queries.
    std::optional<Expression> formula;
};

struct Failure {
    ConditionError error;
};

[[noreturn]] void fail(std::string message) {
    throw Failure{ConditionError{std::move(message)}};
}

bool isWordStart(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}
bool isWordByte(char c) {
    return isWordStart(c) || std::isdigit(static_cast<unsigned char>(c)) != 0;
}
bool isSpace(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && isSpace(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

bool isFunction(std::string_view name) {
    constexpr std::array<std::string_view, 7> names{"min", "max",  "round", "sin",
                                                    "cos", "sqrt", "abs"};
    for (const std::string_view known : names) {
        if (name == known) {
            return true;
        }
    }
    return false;
}

std::string_view wordAt(std::string_view text, std::size_t at) {
    std::size_t end = at;
    while (end < text.size() && isWordByte(text[end])) {
        ++end;
    }
    return text.substr(at, end - at);
}

/// Past the closing quote of the word that starts at `at`.
std::size_t pastQuoted(std::string_view text, std::size_t at) {
    const std::size_t end = text.find(text[at], at + 1);
    if (end == std::string_view::npos) {
        fail("a quote is not closed: " + std::string(text));
    }
    return end + 1;
}

/// Reads `step(last).width` at `at` and moves `at` behind it.
ConditionQuery readQuery(std::string_view text, std::size_t& at) {
    ConditionQuery query;
    for (;;) {
        ConditionQuery::Part part;
        part.name = wordAt(text, at);
        if (part.name.empty()) {
            fail("a name is missing in: " + std::string(text));
        }
        at += part.name.size();
        if (at < text.size() && text[at] == '(') {
            const std::size_t end = text.find(')', at);
            const std::string_view inside = end == std::string_view::npos
                                                ? std::string_view{}
                                                : trimmed(text.substr(at + 1, end - at - 1));
            if (inside.empty() || wordAt(inside, 0).size() != inside.size()) {
                fail("one word is expected in the brackets of: " + std::string(text));
            }
            part.argument = std::string(inside);
            at = end + 1;
        }
        query.parts.push_back(std::move(part));
        if (at >= text.size() || text[at] != '.') {
            return query;
        }
        ++at;
    }
}

Operand readOperand(std::string_view whole) {
    const std::string_view text = trimmed(whole);
    if (text.empty()) {
        fail("something is missing before or after a comparison");
    }
    Operand operand;
    operand.text = std::string(text);
    if (text.front() == '\'' || text.front() == '"') {
        if (pastQuoted(text, 0) != text.size()) {
            fail("a word in quotes stands alone: " + operand.text);
        }
        operand.word = std::string(text.substr(1, text.size() - 2));
        return operand;
    }
    if (text == "true" || text == "false") {
        operand.truth = text == "true";
        return operand;
    }
    std::string formula;
    for (std::size_t at = 0; at < text.size();) {
        const char c = text[at];
        if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
            // A number, with what follows it ("2.5").
            while (at < text.size() &&
                   (std::isdigit(static_cast<unsigned char>(text[at])) != 0 || text[at] == '.')) {
                formula += text[at++];
            }
            continue;
        }
        if (!isWordStart(c)) {
            formula += c;
            ++at;
            continue;
        }
        const std::string_view name = wordAt(text, at);
        if (isFunction(name) && at + name.size() < text.size() && text[at + name.size()] == '(') {
            formula += name;
            at += name.size();
            continue;
        }
        const std::size_t begin = at;
        operand.queries.push_back(readQuery(text, at));
        operand.queryOnly = begin == 0 && at == text.size();
        formula += "q" + std::to_string(operand.queries.size() - 1);
    }
    if (operand.queryOnly) {
        return operand;
    }
    const Outcome<Expression> parsed = Expression::parse(formula);
    if (!parsed) {
        fail("not a formula: " + operand.text);
    }
    operand.formula = parsed.value();
    return operand;
}

/// The value of one side; std::monostate when something it needs does not exist yet.
ConditionValue valueOf(const Operand& operand, const ConditionLookup& lookup) {
    if (operand.word) {
        return *operand.word;
    }
    if (operand.truth) {
        return *operand.truth;
    }
    std::vector<ConditionValue> found;
    found.reserve(operand.queries.size());
    for (const ConditionQuery& query : operand.queries) {
        std::optional<ConditionValue> value = lookup ? lookup(query) : std::nullopt;
        if (!value) {
            fail("unknown query: " + query.text());
        }
        found.push_back(std::move(*value));
    }
    if (operand.queryOnly) {
        return found.front();
    }
    std::vector<double> numbers;
    numbers.reserve(found.size());
    for (std::size_t i = 0; i < found.size(); ++i) {
        if (std::holds_alternative<std::monostate>(found[i])) {
            return std::monostate{};
        }
        if (const double* number = std::get_if<double>(&found[i])) {
            numbers.push_back(*number);
        } else if (const bool* yes = std::get_if<bool>(&found[i])) {
            numbers.push_back(*yes ? 1.0 : 0.0);
        } else {
            fail("not a number: " + operand.queries[i].text());
        }
    }
    EvaluationContext context;
    context.kind = QuantityKind::plain;
    context.lookup = [&numbers](std::string_view name) -> std::optional<Quantity> {
        std::size_t index = 0;
        for (const char c : name.substr(1)) {
            index = index * 10 + static_cast<std::size_t>(c - '0');
        }
        return index < numbers.size() ? std::optional<Quantity>(Quantity{numbers[index], {}})
                                      : std::nullopt;
    };
    const Outcome<Quantity> result = operand.formula->evaluate(context);
    if (!result) {
        fail("cannot be worked out: " + operand.text);
    }
    return result.value().value;
}

std::optional<double> asNumber(const ConditionValue& value) {
    if (const double* number = std::get_if<double>(&value)) {
        return *number;
    }
    if (const bool* yes = std::get_if<bool>(&value)) {
        return *yes ? 1.0 : 0.0;
    }
    return std::nullopt;
}

bool compare(Compare way, double a, double b) {
    switch (way) {
    case Compare::equal:
        return std::abs(a - b) <= kSame;
    case Compare::notEqual:
        return std::abs(a - b) > kSame;
    case Compare::less:
        return a < b;
    case Compare::lessEqual:
        return a <= b + kSame;
    case Compare::greater:
        return a > b;
    case Compare::greaterEqual:
        return a >= b - kSame;
    }
    return false;
}

} // namespace

struct Condition::Node {
    enum class Type { either, both, negate, compare, truth };
    Type type = Type::truth;
    Compare way = Compare::equal;
    std::vector<Operand> operands;                     ///< compare: two, truth: one
    std::vector<std::shared_ptr<const Node>> children; ///< either, both: two; negate: one
};

namespace {

using Node = Condition::Node;
using NodePtr = std::shared_ptr<const Node>;

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    NodePtr run() {
        if (trimmed(text_).empty()) {
            fail("the condition is empty");
        }
        NodePtr root = either();
        skipSpace();
        if (at_ < text_.size()) {
            fail("unexpected: " + std::string(text_.substr(at_)));
        }
        return root;
    }

private:
    void skipSpace() {
        while (at_ < text_.size() && isSpace(text_[at_])) {
            ++at_;
        }
    }

    bool acceptWord(std::string_view word) {
        skipSpace();
        if (at_ < text_.size() && wordAt(text_, at_) == word) {
            at_ += word.size();
            return true;
        }
        return false;
    }

    static NodePtr make(Node::Type type, std::vector<NodePtr> children) {
        auto node = std::make_shared<Node>();
        node->type = type;
        node->children = std::move(children);
        return node;
    }

    NodePtr either() {
        NodePtr left = both();
        while (acceptWord("or")) {
            left = make(Node::Type::either, {left, both()});
        }
        return left;
    }

    NodePtr both() {
        NodePtr left = one();
        while (acceptWord("and")) {
            left = make(Node::Type::both, {left, one()});
        }
        return left;
    }

    NodePtr one() {
        if (++depth_ > kMaxDepth) {
            fail("nested too deeply");
        }
        NodePtr node;
        if (acceptWord("not")) {
            node = make(Node::Type::negate, {one()});
        } else if (groupStarts()) {
            ++at_;
            node = either();
            skipSpace();
            if (at_ >= text_.size() || text_[at_] != ')') {
                fail("unexpected inside brackets: " + std::string(text_.substr(at_)));
            }
            ++at_;
        } else {
            node = comparison();
        }
        --depth_;
        return node;
    }

    /// Whether the bracket here holds a condition of its own, not a part of a formula.
    bool groupStarts() {
        skipSpace();
        if (at_ >= text_.size() || text_[at_] != '(') {
            return false;
        }
        int depth = 0;
        bool logical = false;
        for (std::size_t i = at_; i < text_.size();) {
            const char c = text_[i];
            if (c == '\'' || c == '"') {
                i = pastQuoted(text_, i);
                continue;
            }
            if (isWordStart(c)) {
                const std::string_view word = wordAt(text_, i);
                logical = logical || word == "and" || word == "or" || word == "not";
                i += word.size();
                continue;
            }
            logical = logical || c == '=' || c == '<' || c == '>' || c == '!';
            depth += c == '(' ? 1 : c == ')' ? -1 : 0;
            if (depth == 0) {
                return logical;
            }
            ++i;
        }
        fail("a bracket is not closed");
    }

    /// The text up to the next comparison, `and`, `or` or closing bracket.
    Operand side() {
        const std::size_t begin = at_;
        int depth = 0;
        while (at_ < text_.size()) {
            const char c = text_[at_];
            if (c == '\'' || c == '"') {
                at_ = pastQuoted(text_, at_);
                continue;
            }
            if (isWordStart(c)) {
                const std::string_view word = wordAt(text_, at_);
                if (word == "and" || word == "or" || word == "not") {
                    break;
                }
                at_ += word.size();
                continue;
            }
            if (c == '=' || c == '<' || c == '>' || c == '!' || (c == ')' && depth == 0)) {
                break;
            }
            depth += c == '(' ? 1 : c == ')' ? -1 : 0;
            ++at_;
        }
        return readOperand(text_.substr(begin, at_ - begin));
    }

    std::optional<Compare> sign() {
        struct Sign {
            std::string_view text;
            Compare way;
        };
        constexpr std::array<Sign, 6> signs{{{"==", Compare::equal},
                                             {"!=", Compare::notEqual},
                                             {"<=", Compare::lessEqual},
                                             {">=", Compare::greaterEqual},
                                             {"<", Compare::less},
                                             {">", Compare::greater}}};
        for (const Sign& candidate : signs) {
            if (text_.substr(at_, candidate.text.size()) == candidate.text) {
                at_ += candidate.text.size();
                return candidate.way;
            }
        }
        if (at_ < text_.size() && (text_[at_] == '=' || text_[at_] == '!')) {
            fail("two characters are needed to compare (== or !=)");
        }
        return std::nullopt;
    }

    NodePtr comparison() {
        auto node = std::make_shared<Node>();
        node->operands.push_back(side());
        if (const auto way = sign()) {
            node->type = Node::Type::compare;
            node->way = *way;
            node->operands.push_back(side());
            if (sign()) {
                fail("only two things can be compared at once");
            }
        }
        return node;
    }

    std::string_view text_;
    std::size_t at_ = 0;
    int depth_ = 0;
};

bool holds(const Node& node, const ConditionLookup& lookup) {
    switch (node.type) {
    case Node::Type::either: {
        const bool left = holds(*node.children[0], lookup);
        const bool right = holds(*node.children[1], lookup);
        return left || right;
    }
    case Node::Type::both: {
        const bool left = holds(*node.children[0], lookup);
        const bool right = holds(*node.children[1], lookup);
        return left && right;
    }
    case Node::Type::negate:
        return !holds(*node.children[0], lookup);
    case Node::Type::truth: {
        const ConditionValue value = valueOf(node.operands[0], lookup);
        if (std::holds_alternative<std::monostate>(value)) {
            return false;
        }
        const auto number = asNumber(value);
        if (!number) {
            fail("neither yes nor no: " + node.operands[0].text);
        }
        return std::abs(*number) > kSame;
    }
    case Node::Type::compare:
        break;
    }
    const ConditionValue left = valueOf(node.operands[0], lookup);
    const ConditionValue right = valueOf(node.operands[1], lookup);
    if (std::holds_alternative<std::monostate>(left) ||
        std::holds_alternative<std::monostate>(right)) {
        return false;
    }
    const std::string* leftWord = std::get_if<std::string>(&left);
    const std::string* rightWord = std::get_if<std::string>(&right);
    if (leftWord != nullptr && rightWord != nullptr) {
        if (node.way == Compare::equal) {
            return *leftWord == *rightWord;
        }
        if (node.way == Compare::notEqual) {
            return *leftWord != *rightWord;
        }
        fail("words can only be compared with == and !=: " + node.operands[0].text);
    }
    const auto leftNumber = asNumber(left);
    const auto rightNumber = asNumber(right);
    if (!leftNumber || !rightNumber) {
        fail("a word is compared with a number: " + node.operands[0].text + ", " +
             node.operands[1].text);
    }
    return compare(node.way, *leftNumber, *rightNumber);
}

} // namespace

std::string ConditionQuery::text() const {
    std::string result;
    for (const Part& part : parts) {
        if (!result.empty()) {
            result += '.';
        }
        result += part.name;
        if (part.argument) {
            result += "(" + *part.argument + ")";
        }
    }
    return result;
}

std::variant<Condition, ConditionError> Condition::parse(std::string_view text) {
    Condition condition;
    condition.source_ = std::string(text);
    try {
        condition.root_ = Parser(text).run();
    } catch (const Failure& failure) {
        return failure.error;
    }
    return condition;
}

std::variant<bool, ConditionError> Condition::evaluate(const ConditionLookup& lookup) const {
    if (root_ == nullptr) {
        return ConditionError{"the condition is empty"};
    }
    try {
        return holds(*root_, lookup);
    } catch (const Failure& failure) {
        return failure.error;
    }
}

} // namespace fission::core
