// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// SVG as a logo (AP-4.4e): the filled areas of an SVG file, to be raised or engraved. Unlike the
// import as a sketch (svg_import.h) it knows what is filled, and it tells what it had to change or
// leave out. Plain data in, plain data out: no Qt, no kernel.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "fission/geo/logo.h"

namespace fission::io {

struct SvgLogo {
    geo::LogoDrawing drawing; ///< About 100 wide, y up.
    geo::Point2d middle;      ///< What became 0, 0: its place in the file (px at 96 dpi, y up).
    double perPixel = 1.0;    ///< How long a px of the file is in the drawing.
    double ratio = 1.0;       ///< Height of what is ink, for a width of 1.
    int closed = 0;           ///< Open outlines that were closed with a straight line.
    int lines = 0;            ///< Outlines drawn as a line only: the area inside them is taken.
    int crossed = 0;          ///< Outlines that cross themselves or others: joined where they do.
    int leftOut = 0;          ///< Lines without an area, texts, pictures and copies.
};

enum class SvgLogoError { none, unreadable, nothingFilled, tooDetailed };

inline constexpr std::size_t kLogoMaxSegments = 3000;

SvgLogoError readSvgLogo(const std::vector<std::uint8_t>& bytes, SvgLogo& out);

} // namespace fission::io
