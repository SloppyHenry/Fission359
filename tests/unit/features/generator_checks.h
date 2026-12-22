// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The property test every generator has to pass (AP-4.8, decision 3): a hundred random sets of
// values anywhere in its limits give a sound, watertight body in which the print check finds
// nothing red. A failure names the seed and the values. There is no list of exceptions.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/generator.h"
#include "fission/geo/kernel.h"

namespace fission::tests {

inline constexpr std::uint64_t kGeneratorSeed = 20261222;
#if defined(__SANITIZE_ADDRESS__)
inline constexpr int kGeneratorThrows = 10; // ten times slower, and here it is about the memory
#else
inline constexpr int kGeneratorThrows = 100;
#endif

/// The bodies one step of a generator makes, in their order, with the kernel that made them.
struct Generated {
    std::shared_ptr<const geo::GeometryKernel> kernel;
    std::vector<geo::NamedSolid> bodies;
};

/// A step of `type` with its default values, except for `values`. Fails the test when the step
/// has a problem.
Generated generate(const std::string& type, const core::GeneratorValues& values);

/// Random values anywhere inside the limits.
core::GeneratorValues randomValues(const std::string& type, std::uint64_t seed);

/// Also checks the gallery (six sound variants inside the limits) and the dice of the interface.
/// `part` of `parts`: slow generators share the hundred out among several test cases.
void checkGenerator(const std::string& type, int part = 0, int parts = 1);

} // namespace fission::tests
