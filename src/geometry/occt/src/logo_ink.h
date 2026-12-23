// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: the ink of a drawing (AP-4.4e) as flat faces.

#pragma once

#include <functional>
#include <vector>

#include "fission/geo/logo.h"

#include <TopoDS_Face.hxx>

namespace fission::geo::occt {

/// The connected areas of what is seen as ink, in the XY plane, their middle at the origin and
/// together `width` mm wide; the largest first. Throws invalidInput (subject "logoEmpty") when
/// nothing is left to see.
std::vector<TopoDS_Face> logoInk(const LogoDrawing& drawing, double width,
                                 const std::function<bool()>& stop);

/// A drawing whose shapes are layers.
struct LayeredInk {
    /// Per layer the areas where it is on top, the largest first. Areas side by side share their
    /// edges and corners.
    std::vector<std::vector<TopoDS_Face>> cells;
    /// All layers together, as `logoInk` gives them.
    std::vector<TopoDS_Face> silhouette;
};
LayeredInk layeredInk(const LogoDrawing& drawing, double width, const std::function<bool()>& stop);

} // namespace fission::geo::occt
