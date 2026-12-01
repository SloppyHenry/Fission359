// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/loft_profiles.h"

#include <algorithm>
#include <cmath>

#include "fission/features/sketch_regions.h"
#include "fission/geo/error.h"

namespace fission::features {

std::optional<LoftProfileOption> loftProfileOption(const geo::GeometryKernel& kernel,
                                                   const core::FeatureId& id,
                                                   const core::SketchResult& sketch,
                                                   const std::string& regionId) {
    if (!sketch.plane) {
        return std::nullopt;
    }
    try {
        const SketchRegionSet regions = computeSketchRegions(kernel, sketch.data.elements);
        for (std::size_t i = 0; i < regions.regions.size(); ++i) {
            const SketchRegionInfo& info = regions.regions[i];
            if (regionId.empty() ? !info.shape.holes.empty() : info.id != regionId) {
                continue;
            }
            return LoftProfileOption{
                {id, info.id, {info.shape.inside.x, info.shape.inside.y}}, i + 1, *sketch.plane};
        }
    } catch (const geo::GeometryError&) {
        return std::nullopt; // a sketch the kernel cannot read offers nothing
    }
    return std::nullopt;
}

bool samePlane(const core::SketchPlane& a, const core::SketchPlane& b) {
    const geo::Point3d n = a.normal();
    const geo::Point3d m = b.normal();
    const geo::Point3d cross{n.y * m.z - n.z * m.y, n.z * m.x - n.x * m.z, n.x * m.y - n.y * m.x};
    const double apart = (b.origin().x - a.origin().x) * n.x + (b.origin().y - a.origin().y) * n.y +
                         (b.origin().z - a.origin().z) * n.z;
    return std::hypot(cross.x, cross.y, cross.z) < 1e-9 && std::abs(apart) < 1e-6;
}

std::vector<LoftProfileOption> firstLoftProfiles(const LoftProfileOption& chosen,
                                                 const std::vector<LoftProfileOption>& others,
                                                 std::size_t chosenAt) {
    std::vector<LoftProfileOption> taken;
    const auto fits = [&](const LoftProfileOption& option) {
        return !samePlane(chosen.plane, option.plane) &&
               std::ranges::none_of(taken, [&](const LoftProfileOption& before) {
                   return samePlane(before.plane, option.plane);
               });
    };
    std::size_t before = 0;
    for (std::size_t i = 0; i < others.size(); ++i) {
        if (fits(others[i])) {
            taken.push_back(others[i]);
            before += i < chosenAt ? 1 : 0;
        }
    }
    taken.insert(taken.begin() + static_cast<std::ptrdiff_t>(before), chosen);
    return taken;
}

} // namespace fission::features
