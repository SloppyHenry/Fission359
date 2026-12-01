// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The paths a sweep can follow (AP-2.3f): chains of the lines, arcs and curves of the other
// sketches. No window, no document: pure helpers, so that the choice can be tested.

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/sketch.h"
#include "fission/geo/kernel.h"

namespace fission::features {

/// A run of elements of one sketch that meet end to end without a fork, in the order they follow
/// each other. A closed chain comes back to where it began (a lone circle is one).
struct SketchChain {
    std::vector<std::string> elements;
    bool closed = false;
};

/// All the chains of the elements. Points and helper lines (construction elements) are left out.
/// Elements whose ends lie within 1e-5 mm are joined. A point where three or more elements meet
/// is a fork: it ends the chains that run into it, and nothing is guessed across it.
std::vector<SketchChain> sketchChains(const std::vector<core::SketchElement>& elements);

/// A chain of a sketch that a sweep can follow.
struct SweepPathOption {
    core::FeatureId sketch;
    std::vector<std::string> elements;
    bool closed = false;
};

/// Which chains of the `candidates` (sketch steps, in the order of the recipe) the kernel takes as
/// the path of a sweep of the profile (`profileCurves`, the point `inside` it, on the plane
/// `profileFrame`): it must start or end in the plane of the profile and not run along it there.
/// The kernel itself decides (the same tolerances, a closed chain only when it takes it); a chain
/// that would fail for another reason (the body would cut itself ...) is still offered, the step
/// then says why. Chains come sketch by sketch, in the order of `sketchChains`.
std::vector<SweepPathOption>
sweepPathOptions(const geo::GeometryKernel& kernel,
                 const std::vector<geo::SketchCurve>& profileCurves, geo::Point2d inside,
                 const geo::SketchFrame& profileFrame,
                 const std::vector<std::pair<core::FeatureId, core::SketchResult>>& candidates);

} // namespace fission::features
