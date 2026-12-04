// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// DXF as a sketch (AP-4.5b): LINE, ARC, CIRCLE, LWPOLYLINE (with rounded corners) and SPLINE
// become sketch elements. Plain data in, plain data out: no Qt, no kernel. The result has the
// same shape as the one of the SVG reader, so both share the import card.

#pragma once

#include <cstdint>
#include <vector>

#include "fission/io/svg_import.h"

namespace fission::io {

/// Reads an ASCII DXF file. `widthMm` is the wanted width of the whole drawing, 0 (or less) keeps
/// the size the file asks for (its unit comes from `$INSUNITS`; without one, millimetres). The
/// drawing is centred on the origin and never stretched. Returns false when the file is not a DXF
/// or holds no usable entity. Other entities (text, hatches, blocks) are counted as skipped.
bool importDxf(const std::vector<std::uint8_t>& bytes, double widthMm, SvgSketch& out);

} // namespace fission::io
