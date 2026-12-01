// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: one sketch curve as an OCCT edge in the XY plane (z = 0).

#pragma once

#include "fission/geo/sketch_curve.h"

#include <TopoDS_Edge.hxx>

namespace fission::geo::occt {

/// Throws GeometryError (invalidInput for a curve that cannot be made, subject "region").
TopoDS_Edge sketchCurveEdge(const SketchCurve& curve, const char* op);

} // namespace fission::geo::occt
