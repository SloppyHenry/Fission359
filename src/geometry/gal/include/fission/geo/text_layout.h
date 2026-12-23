// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where the letters of a text stand (AP-4.4a): lines, alignment, spacing, along an arc or a path.
// Pure arithmetic without a font: the caller knows how wide each letter is.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "fission/geo/outline.h"

namespace fission::geo {

enum class TextAlign { left, centre, right };

/// The word for an alignment in documents ("left", "centre", "right"); nothing for another word.
std::optional<TextAlign> parseTextAlign(const std::string& word);

struct TextLayoutSpec {
    TextAlign align = TextAlign::centre;
    double letterSpacing = 0.0; ///< Added between two letters (mm); may be negative.
    double lineHeight = 0.0;    ///< From one baseline to the next (mm).
    /// How far the longest line bends (degrees): 0 straight, positive like an arch (the middle is
    /// highest), negative like a bowl. The letters keep their width and their distance.
    double bend = 0.0;
};

/// The largest bend either way: at a full circle the ends of the line would meet.
inline constexpr double kMostTextBend = 340.0;

/// One letter: its origin (on the baseline, at its left) and its turn (degrees, anticlockwise).
struct GlyphPlace {
    std::size_t line = 0;
    std::size_t column = 0; ///< Position in the line.
    Point2d at;
    double degrees = 0.0;
};

/// `advances`: for each line the way from each letter to the next (mm, with kerning). The first
/// baseline runs through (0, 0), the middle of the longest line stands at x = 0. Nothing for a
/// bend out of range or so tight that a further line has no room on the inside.
std::optional<std::vector<GlyphPlace>> layOutText(const std::vector<std::vector<double>>& advances,
                                                  const TextLayoutSpec& spec);

/// The letters along a curve, given as a chain of short lines (`SketchSplineCurve::polyline`; a
/// closed one ends where it starts). They stand on its left side; further lines run beside it on
/// the right. The alignment says where on the curve the text stands: at its start, middle or end.
/// `spec.bend` plays no part. Nothing when a line is longer than the curve.
std::optional<std::vector<GlyphPlace>>
layOutTextOnPath(const std::vector<std::vector<double>>& advances, const TextLayoutSpec& spec,
                 const std::vector<Point2d>& path);

} // namespace fission::geo
