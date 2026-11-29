// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Which sketches a loft can blend between (AP-2.3, "Übergang"): the area each one offers as a
// profile, and which profiles make a blend to begin with. No window, no document.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/loft_sections.h"
#include "fission/geo/kernel.h"

namespace fission::features {

/// The area a sketch offers as a profile.
struct LoftProfileOption {
    core::LoftSection section;
    std::size_t regionNumber = 1; ///< which area of the sketch it is (1 for the first one)
    core::SketchPlane plane;
};

/// The area `regionId` of the sketch step `id`, or, with an empty `regionId`, its first area
/// without a hole. Nothing when the sketch has no plane or no such area. The point inside is the
/// one the kernel names for the area.
std::optional<LoftProfileOption> loftProfileOption(const geo::GeometryKernel& kernel,
                                                   const core::FeatureId& id,
                                                   const core::SketchResult& sketch,
                                                   const std::string& regionId = {});

/// True when the two planes are the same one (seen from either side).
bool samePlane(const core::SketchPlane& a, const core::SketchPlane& b);

/// The profiles a new loft starts with: `chosen` and every one of `others` (in the order of the
/// recipe) whose plane is neither the one of `chosen` nor of a profile taken before it. The result
/// keeps the order of the recipe; `chosen` stands before the first of `others` from index
/// `chosenAt` on. Fewer than two profiles when there is no partner.
std::vector<LoftProfileOption> firstLoftProfiles(const LoftProfileOption& chosen,
                                                 const std::vector<LoftProfileOption>& others,
                                                 std::size_t chosenAt);

} // namespace fission::features
