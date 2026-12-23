// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/generator.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace fission::core {

namespace {

constexpr double kSlack = 1e-9; // a limit that was calculated may be hit exactly

bool isOneOf(double value, const std::vector<double>& choices) {
    return std::any_of(choices.begin(), choices.end(),
                       [value](double choice) { return std::abs(choice - value) < kSlack; });
}

} // namespace

ResolvedParams GeneratorType::defaults() const {
    ResolvedParams params;
    for (const ParamSpec& spec : parameters()) {
        params[spec.name] =
            Quantity{evaluateExpression(spec.defaultExpression, spec.kind).value_or(0.0),
                     dimensionOf(spec.kind)};
    }
    return params;
}

GeneratorValues GeneratorType::randomize(std::uint64_t seed, RandomRange range,
                                         const ResolvedParams& current) const {
    // The distributions of the standard library differ between compilers, the engine does not.
    std::mt19937_64 engine(seed);
    const auto draw = [&engine] { return static_cast<double>(engine() >> 11U) * 0x1.0p-53; };
    ResolvedParams params = current;
    GeneratorValues drawn;
    const std::size_t count = limits(params).size();
    for (std::size_t i = 0; i < count; ++i) {
        // Asked again for every value: the limits follow from the ones drawn before.
        const ValueLimits limit = limits(params).at(i);
        const bool nice = range == RandomRange::nice;
        double& value = params[limit.name].value;
        if (nice && !limit.rolls) {
            // Left alone, but it has to fit to the new ones.
            const double fitting = std::clamp(value, limit.min, std::max(limit.min, limit.max));
            if (limit.active && limit.choices.empty() && fitting != value) {
                value = fitting;
                drawn[limit.name] = value;
            }
            continue;
        }
        if (!limit.choices.empty()) {
            const auto size = static_cast<double>(limit.choices.size());
            value = limit.choices.at(static_cast<std::size_t>(draw() * size));
        } else if (limit.toggle) {
            value = draw() < 0.5 ? 0.0 : 1.0;
        } else {
            double low = limit.min;
            double high = limit.max;
            if (nice && limit.niceMax > limit.niceMin) {
                low = std::clamp(limit.niceMin, limit.min, limit.max);
                high = std::clamp(limit.niceMax, limit.min, limit.max);
            }
            value = low + draw() * (high - low);
            const double step = limit.whole ? 1.0 : limit.step;
            if ((nice || limit.whole) && step > 0.0) { // friendly numbers
                value = std::round(value / step) * step;
                if (value < low) {
                    value += step;
                }
                if (value > high) {
                    value -= step;
                }
            }
            value = std::clamp(value, limit.min, limit.max);
        }
        drawn[limit.name] = value;
    }
    return drawn;
}

std::optional<FeatureIssue> GeneratorType::validate(const ResolvedParams& params) const {
    const auto refuse = [](const std::string& name) {
        FeatureIssue issue;
        issue.code = FeatureIssueCode::parameterOutOfRange;
        issue.subject = name;
        return issue;
    };
    for (const auto& [name, value] : params) {
        if (!std::isfinite(value.value)) {
            return refuse(name);
        }
    }
    for (const ValueLimits& limit : limits(params)) {
        const double value = params.at(limit.name).value;
        if (!limit.active) {
            continue;
        }
        const bool inside = value >= limit.min - kSlack && value <= limit.max + kSlack;
        const bool counts = !limit.whole || std::abs(value - std::round(value)) < kSlack;
        const bool chosen = limit.choices.empty() || isOneOf(value, limit.choices);
        if (inside && counts && chosen) {
            continue;
        }
        FeatureIssue issue = refuse(limit.name);
        issue.numbers["lowest"] = limit.min;
        issue.numbers["highest"] = limit.max;
        const bool length = params.at(limit.name).dimension == Dimension{1, 0};
        if (length) {
            issue.numbers["length"] = 1.0;
        }
        if (limit.whole) {
            issue.numbers["whole"] = 1.0;
        }
        if (length && value > limit.max && limit.max > 0.0) {
            issue.numbers["maxValue"] = limit.max;
            issue.numbers["given"] = value;
        }
        return issue;
    }
    return std::nullopt;
}

} // namespace fission::core
