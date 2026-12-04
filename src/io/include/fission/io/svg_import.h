// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// SVG as a sketch (AP-4.5a): the paths of an SVG file become the elements of a sketch. Curves stay
// curves: a Bézier that is straight becomes a line, one that is a piece of a circle an arc (four
// quarters of a circle make a circle), everything else a spline through points on the curve.
// Plain data in, plain data out: no Qt, no kernel.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fission/core/sketch.h"

namespace fission::io {

struct SvgSketch {
    /// The elements, in plane coordinates (mm), centred on the origin, y up.
    core::SketchData sketch;
    /// The size of the drawing as it came out, after scaling (mm).
    double widthMm = 0.0;
    double heightMm = 0.0;
    /// The size the file itself asks for (mm; 96 pixels per inch, as browsers do).
    double naturalWidthMm = 0.0;
    double naturalHeightMm = 0.0;
    /// How many paths were left out because they are empty or the file has more than
    /// `kMaxElements`.
    int skippedPaths = 0;
};

inline constexpr std::size_t kSvgMaxElements = 5000;

/// Reads an SVG file. `widthMm` is the wanted width of the whole drawing; 0 (or less) keeps the
/// size the file asks for. The height follows the aspect ratio (never a distortion, rule 11).
/// Returns false when the file is not an SVG or has no usable path.
bool importSvg(const std::vector<std::uint8_t>& bytes, double widthMm, SvgSketch& out);

} // namespace fission::io
