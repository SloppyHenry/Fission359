// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"

namespace fission::core {

/// What a value of a generator may be (mm, degrees or a plain number).
struct ValueLimits {
    std::string name;
    double min = 0.0;
    double max = 1.0;
    double step = 1.0;                ///< of the slider and of the dice
    bool whole = false;               ///< whole numbers only
    bool toggle = false;              ///< a switch: 0 or 1
    std::vector<double> choices = {}; ///< not empty: exactly these values
    /// Looked at only when it matters (the width of a hub that is not there does not): the value
    /// may then be anything, the limits still say what would work.
    bool active = true;
    /// The part of the range the dice of the interface use, so that a throw looks good; equal
    /// limits (0, 0): the whole range. `rolls` = false: the dice leave the value alone.
    double niceMin = 0.0;
    double niceMax = 0.0;
    bool rolls = true;
};

/// The names of values and the numbers they get.
using GeneratorValues = std::map<std::string, double>;

/// A step that makes something finished from a few values (AP-4.8: star, gear ...). It knows what
/// each value may be, so that everything inside these limits is a sound body that can be printed;
/// the property tests hold every generator to that.
class GeneratorType : public FeatureType {
public:
    /// The limits of all own values (not the place and the turn), in the order they are worked
    /// out: limits may depend on values that stand earlier in the list, never on later ones. Must
    /// give `min <= max` for any finite numbers.
    virtual std::vector<ValueLimits> limits(const ResolvedParams& params) const = 0;

    /// The tiles of the gallery: six sets of values, each one inside the limits.
    virtual std::vector<GeneratorValues> galleryVariants() const = 0;

    enum class RandomRange {
        nice, ///< what the dice of the interface do
        full  ///< every value anywhere in its limits (property tests)
    };

    /// Random values inside the limits; the same seed gives the same values on every computer.
    /// With `nice`, values the dice leave alone are not in the result and count as `current`.
    GeneratorValues randomize(std::uint64_t seed, RandomRange range,
                              const ResolvedParams& current) const;

    /// The values a new step starts with.
    ResolvedParams defaults() const;

    /// Checks the values against `limits`. Numbers of the issue: "lowest" and "highest", and
    /// "maxValue" for a length that is too large (then there is a one-click solution).
    std::optional<FeatureIssue> validate(const ResolvedParams& params) const final;
};

} // namespace fission::core
