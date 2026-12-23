// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <limits>
#include <vector>

#include "fission/geo/outline.h"
#include "fission/geo/primitives.h"

namespace fission::geo {

/// A closed line of lines and arcs in the plane; every edge starts where the one before ends.
using FlatLoop = std::vector<ProfileEdge>;

/// A cookie cutter (AP-4.5d): a thin upright wall round the outline of the cookie with a wide flat
/// rim at its foot. All loops run with the material they enclose on their left: outsides
/// counter-clockwise, holes clockwise.
///
/// Between the cookie and `blade` stands the wall, `height` mm tall; between the cookie and `rim`
/// lies the rim, `rimHeight` mm tall. With `tips` the last `tipHeight` mm of the wall lean in from
/// the outside.
/// Faces: "bottom", "top", "shelf" (the upper side of the rim); for every edge of a loop
/// "in[<name>]" (cookie), "blade[<name>]", "rim[<name>]", "tip[<name>]"; "bar<n>..." for the bars.
/// The second and later of a name get ":2", ":3", ...
struct CutterSpec {
    std::vector<FlatLoop> cookie;
    std::vector<FlatLoop> blade;
    std::vector<FlatLoop> rim;

    /// An edge of the upper end of a leaning wall and what lies below it: edge `below` of the same
    /// loop of `blade`, or (`collapsed`) only the point where that edge begins.
    struct TipEdge {
        ProfileEdge edge;
        std::size_t below = 0;
        bool collapsed = false;
    };
    /// One loop for every loop of `blade`, or empty: the wall is upright all the way.
    std::vector<std::vector<TipEdge>> tips;

    double height = 12.0;
    double rimHeight = 2.0;
    double tipHeight = 2.0;

    /// A flat bar as high as the rim that holds an inner wall; its ends lie inside the rim.
    struct Bar {
        Point2d from;
        Point2d to;
        double width = 3.0;
    };
    std::vector<Bar> bars;

    /// What the outlines say about the material (mm³). A body with less or more is a fragment and
    /// an error, even when it closes.
    double leastVolume = 0.0;
    double mostVolume = std::numeric_limits<double>::infinity();
};

} // namespace fission::geo
