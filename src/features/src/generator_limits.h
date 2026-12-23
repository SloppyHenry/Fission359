// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/features: a short way to write down the limits of a generator (AP-4.8).

#pragma once

#include <algorithm>
#include <utility>
#include <vector>

#include "fission/core/generator.h"

namespace fission::features {

/// Collects limits in the order they are worked out; a `max` below `min` becomes `min`.
class LimitList {
public:
    /// `niceMin`, `niceMax`: the part of the range the dice use (0, 0: all of it).
    core::ValueLimits& add(const char* name, double min, double max, double step,
                           double niceMin = 0.0, double niceMax = 0.0) {
        core::ValueLimits limit;
        limit.name = name;
        limit.min = min;
        limit.max = std::max(min, max);
        limit.step = step;
        limit.niceMin = niceMin;
        limit.niceMax = niceMax;
        all_.push_back(std::move(limit));
        return all_.back();
    }

    void addSwitch(const char* name) { add(name, 0, 1, 1).toggle = true; }

    std::vector<core::ValueLimits> take() { return std::move(all_); }

private:
    std::vector<core::ValueLimits> all_;
};

} // namespace fission::features
