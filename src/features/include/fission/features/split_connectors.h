// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/geo/kernel.h"

namespace fission::features {

/// How the two parts of a split are joined for printing (AP-3.7).
struct ConnectorSpec {
    bool dovetail =
        false;           ///< pegs with a trapezoid section (wide at the top) instead of round ones
    bool pegs = true;    ///< true: pegs on part A and holes in B; false: holes in both (pins)
    int axis = 2;        ///< the axis across which the body was cut (0 = x, 1 = y, 2 = z)
    double at = 0.0;     ///< where the plane lies on that axis (mm)
    double diameter = 6; ///< of the peg, pin or magnet (mm)
    double length = 8;   ///< peg: how far it reaches into B; pin: both holes together (mm)
    int count = 2;       ///< 1 to 4, in a row along the longer side of the cut
    std::string name;    ///< begins the names of the connectors' faces where they need one
    std::vector<int> without; ///< the numbers (from 1) of the connectors left out
    double clearance = 0;     ///< air per side around a peg or pin in its hole (mm)
};

/// The middle of a connector on the cut: its place on the other two axes, in the order x, y, z.
struct ConnectorSpot {
    double c1 = 0.0;
    double c2 = 0.0;
};

/// Where `count` connectors sit on a cut across `axis` of a body with this box: in a row along the
/// longer side, in the middle of the other. The first one has the number 1.
std::vector<ConnectorSpot> connectorSpots(const geo::Bounds& box, int axis, int count);

/// The connectors left out as whole numbers from 1 ("1, 3"; blanks are fine, an empty text leaves
/// none out). Nothing when the text is something else.
std::optional<std::vector<int>> parseWithout(const std::string& text);

/// Adds the connectors to the two parts of a split: `lower` lies below the plane, `upper` above.
/// With pegs, the pegs grow out of `lower` into `upper`, and `upper` gets a hole of peg diameter
/// plus the air on each side. With pins both parts get a hole of that size, each half as deep.
/// The pegs sit along the longer side of the box of the body, in the middle of the other. Throws
/// `GeometryError` (`invalidInput`, subject "pegDiameter") when they do not fit into the cut.
void addConnectors(const geo::GeometryKernel& kernel, const geo::Bounds& box,
                   const ConnectorSpec& spec, core::FeatureOutput& lower,
                   core::FeatureOutput& upper);

} // namespace fission::features
