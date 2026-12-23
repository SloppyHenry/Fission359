// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/kit.h"

namespace fission::core {

/// "Surprise me" (AP-5.8d): options by chance, the same ones for the same seed on every platform.

/// A random generator of our own: those of the standard library may differ between platforms as
/// soon as a range is asked for. Every choice of a kit has its own row of numbers, so a lock on
/// one never changes what the others get.
class KitRandom {
public:
    KitRandom(std::uint32_t seed, std::string_view choice);
    /// Evenly spread over 0 .. count - 1; `count` must not be 0.
    std::size_t below(std::size_t count);

private:
    std::uint64_t next();
    std::uint64_t state_;
};

/// A seed as the person sees, copies and types it: "7K3QX2". Never 0.
std::string seedText(std::uint32_t seed);
/// Reads one: capitals or not, spaces and dashes do not matter, and O and I count as 0 and 1.
std::optional<std::uint32_t> seedFrom(std::string_view text);

/// The steps of the kit that hold something the person changed. The dice leave them alone.
std::set<std::string> adaptedSteps(const Kit& kit, const std::set<std::string>& changedRoles);

struct KitThrow {
    const KitPrinter* printer = nullptr; ///< Only options that suit it; none: all.
    std::set<std::string> locked;        ///< Keys of steps.
    std::uint32_t seed = 1;
};

/// What the dice choose for the group: one option for every choice that is not locked and not
/// adapted by the person. A choice without a suitable option, or whose new option would replace
/// something the person changed, stays as it is, so applying the result never asks.
KitChoices throwDice(const Document& document, const Kit& kit, const KitTools& tools,
                     const GroupId& group, const KitThrow& dice);

} // namespace fission::core
