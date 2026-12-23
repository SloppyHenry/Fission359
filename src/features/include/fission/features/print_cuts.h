// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "fission/geo/mesh.h"
#include "fission/geo/solid.h"

namespace fission::features {

/// One cut on the way to parts that fit the print bed (AP-3.7).
struct PrintCut {
    std::size_t part = 0;  ///< which part is cut (0: the body). The part above the cut comes behind
                           ///< it in the list and moves the later ones on by one.
    int axis = 0;          ///< across which axis (0 = x, 1 = y, 2 = z)
    double position = 0.0; ///< mm on that axis
    std::array<double, 2> anchor{}; ///< the middle of the cut on the other two axes
    double diameter = 6.0;          ///< of the pegs (mm)
    int pegs = 2;                   ///< how many, 1 to 4
};

/// The fewest cuts found so that every part fits the bed, the pegs of `pegLength` included, which
/// stand out of the part below a cut. A later cut never runs through a peg of an earlier one. A
/// body that fits as it is gets one cut in the middle of its longest side. `mesh` tells how far the
/// parts of a body that is no block really reach; `box` is its exact box. Nothing when it would
/// take more than `kMostPrintCuts` cuts.
inline constexpr std::size_t kMostPrintCuts = 40;
std::optional<std::vector<PrintCut>> planPrintCuts(const geo::TriangleMesh& mesh,
                                                   const geo::Bounds& box,
                                                   const std::array<double, 3>& bed,
                                                   double pegLength, double clearance);

} // namespace fission::features
