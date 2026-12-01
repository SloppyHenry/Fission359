// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "fission/geo/extrude.h"
#include "fission/geo/kernel.h"
#include "fission/geo/named_solid.h"
#include "fission/geo/revolve.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/sketch_regions.h"

namespace fission::geo::occt {

/// See `GeometryKernel::sketchRegions`. Throws GeometryError.
SketchRegionResult sketchRegions(const std::vector<SketchCurve>& curves);

/// See `GeometryKernel::extrudeRegion`. Throws GeometryError.
NamedSolid extrudeRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                         const SketchFrame& frame, const ExtrudeSpec& spec);

/// See `GeometryKernel::revolveRegion`. Throws GeometryError.
NamedSolid revolveRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                         const SketchFrame& frame, const RevolveSpec& spec);

/// See `GeometryKernel::sweepRegion`. Throws GeometryError.
NamedSolid sweepRegion(const std::vector<SketchCurve>& curves, Point2d inside,
                       const SketchFrame& frame, const std::vector<SketchCurve>& path,
                       const SketchFrame& pathFrame);

/// See `GeometryKernel::loftRegions`. Throws GeometryError.
NamedSolid loftRegions(const std::vector<LoftProfile>& profiles, bool ruled);

} // namespace fission::geo::occt
