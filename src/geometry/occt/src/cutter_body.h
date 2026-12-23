// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: the cookie cutter (AP-4.5d, `CutterSpec`).

#pragma once

#include "fission/geo/cutter.h"
#include "fission/geo/named_solid.h"
#include "fission/geo/sketch_edge.h"

namespace fission::geo::occt {

NamedSolid makeCutterBody(const CutterSpec& spec, const SketchFrame& frame);

} // namespace fission::geo::occt
