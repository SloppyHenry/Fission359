// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/kit_dice.h"

#include <algorithm>
#include <limits>

namespace fission::core {

namespace {

// Without I, L, O and U: nothing to mix up when it is read out or copied by hand.
constexpr std::string_view kDigits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::size_t kShownDigits = 6;

} // namespace

KitRandom::KitRandom(std::uint32_t seed, std::string_view choice) {
    std::uint64_t hash = 14695981039346656037ULL; // FNV-1a
    for (const char c : choice) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    }
    state_ = hash ^ (std::uint64_t{seed} * 0x9E3779B97F4A7C15ULL);
}

std::uint64_t KitRandom::next() { // SplitMix64
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

std::size_t KitRandom::below(std::size_t count) {
    const auto range = static_cast<std::uint64_t>(count);
    const std::uint64_t most = std::numeric_limits<std::uint64_t>::max();
    const std::uint64_t limit =
        most - most % range; // above it, small numbers would come more often
    std::uint64_t number = next();
    while (number >= limit) {
        number = next();
    }
    return static_cast<std::size_t>(number % range);
}

std::string seedText(std::uint32_t seed) {
    std::string text;
    while (seed != 0 || text.size() < kShownDigits) {
        text.insert(text.begin(), kDigits[seed % 32]);
        seed /= 32;
    }
    return text;
}

std::optional<std::uint32_t> seedFrom(std::string_view text) {
    std::uint64_t seed = 0;
    for (char c : text) {
        if (c == ' ' || c == '-' || c == '\t') {
            continue;
        }
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
        if (c == 'O') {
            c = '0';
        } else if (c == 'I' || c == 'L') {
            c = '1';
        }
        const auto digit = kDigits.find(c);
        if (digit == std::string_view::npos) {
            return std::nullopt;
        }
        seed = seed * 32 + digit;
        if (seed > std::numeric_limits<std::uint32_t>::max()) {
            return std::nullopt;
        }
    }
    if (seed == 0) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(seed);
}

std::set<std::string> adaptedSteps(const Kit& kit, const std::set<std::string>& changedRoles) {
    std::set<std::string> steps;
    for (const KitStep& step : kit.steps) {
        for (const KitChoice& choice : step.choices) {
            if (std::ranges::any_of(changedRoles, [&](const std::string& role) {
                    return ownsRole(choice, role);
                })) {
                steps.insert(step.key);
            }
        }
    }
    return steps;
}

KitChoices throwDice(const Document& document, const Kit& kit, const KitTools& tools,
                     const GroupId& group, const KitThrow& dice) {
    KitChoices thrown;
    const StepGroup* found = document.findGroup(group);
    if (found == nullptr || !found->kit) {
        return thrown;
    }
    const auto adapted = adaptedSteps(kit, changedRoles(document, tools.registry, *found));
    KitRequest request;
    request.group = group;
    for (const KitStep& step : kit.steps) {
        if (dice.locked.contains(step.key) || adapted.contains(step.key)) {
            continue;
        }
        for (const KitChoice& choice : step.choices) {
            std::vector<const KitOption*> suitable;
            for (const KitOption& option : choice.options) {
                if (option.dice &&
                    (dice.printer == nullptr || missing(option.needs, *dice.printer).empty())) {
                    suitable.push_back(&option);
                }
            }
            if (suitable.empty()) {
                continue;
            }
            KitRandom random(dice.seed, choice.key);
            request.choices = thrown;
            request.choices[choice.key] = suitable[random.below(suitable.size())]->key;
            if (kitConflicts(document, kit, tools, request).empty()) {
                thrown = request.choices;
            }
        }
    }
    return thrown;
}

} // namespace fission::core
