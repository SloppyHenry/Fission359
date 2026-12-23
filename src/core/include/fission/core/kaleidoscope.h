// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include "fission/core/sketch.h"

namespace fission::core {

/// The derived copies of a sketch with the kaleidoscope mode on (AP-4.9): a pure function of the
/// sketch, nothing is stored. The elements of the first segment stay as they are; `n` segments
/// (twice as many with `mirror`) are filled by turning them by multiples of 360°/n about the
/// centre, and, with `mirror`, also mirroring them at the line through the centre along the u
/// axis first. Order: for each turn k = 0 .. n-1 the turned copy, then (mirror) the mirrored and
/// turned one; the identity (k = 0, not mirrored) is the original and is left out. Each copy has
/// the id of its original with "@" and its turn appended ("L1@1", "L1@2", ...), a mirrored one
/// also an "m" ("L1@0m", "L1@1m", ...). So a copy keeps its id when `mirror` is switched: steps
/// that name an area by its curves never end up on another one (rule 6). A mirrored arc keeps its
/// direction (start and end swap). Construction and `link` flags are kept; a copy has no `link` (it
/// is not an edge of a body). Empty when the mode is off, the sketch has no elements, or the
/// setting is not usable.
std::vector<SketchElement> kaleidoscopeCopies(const SketchData& sketch);

/// All elements of the sketch and its copies, the elements first: what the areas of the sketch
/// are found in. A copy that lies exactly on its original or on another copy of it (a circle
/// about the centre, a mirrored line along a border) is left out; of a turned and a mirrored copy
/// in the same place the turned one stays.
std::vector<SketchElement> kaleidoscopeElements(const SketchData& sketch);

inline constexpr double kaleidoscopeBorderReach = 1e-6; // mm

/// The width of one segment (radians): 360°/n, half of it with `mirror`.
double kaleidoscopeSegmentWidth(const SketchKaleidoscope& mode) noexcept;

/// A point turned back into the first segment (the angle of a point about the centre taken
/// modulo the width of a segment; with `mirror` also folded about the line at half a segment):
/// the point is never refused. A point at the centre stays there, and so does a point on either
/// border of the first segment (within `kaleidoscopeBorderReach`): curves that end on a border meet
/// their copies there.
SketchPoint kaleidoscopeFold(const SketchKaleidoscope& mode, const SketchPoint& point);

} // namespace fission::core
