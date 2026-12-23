// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "fission/geo/mesh.h"

namespace fission::analysis {

/// Why a body cannot be printed in the vase mode of a slicer (also "spiral mode"): one line that
/// goes round and round, without a seam and without an inside.
enum class VaseModeProblem {
    none,
    inside,   ///< a height with an outline inside another: a wall of its own, or a hole
    islands,  ///< a height with outlines beside each other
    flatRoof, ///< a surface so flat between foot and top that the line would hang in the air
};

struct VaseModeReport {
    VaseModeProblem problem = VaseModeProblem::none;
    double height = 0.0; ///< mm above the foot: the lowest place with the problem

    bool fits() const noexcept { return problem == VaseModeProblem::none; }
};

/// Looks at the closed mesh of one body on many heights. Pure computation, a few milliseconds.
VaseModeReport checkVaseMode(const geo::TriangleMesh& mesh);

} // namespace fission::analysis
