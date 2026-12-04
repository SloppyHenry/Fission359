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
/// the id of its original with "@" and its number appended ("L1@1", "L1@2", ...): the number is
/// the position in that order (turn k gives k, or 2k and 2k + 1 with `mirror`, counting the
/// identity as 0). A mirrored arc keeps its direction (start and end swap). Construction and
/// `link` flags are kept; a copy has no `link` (it is not an edge of a body). Empty when the mode
/// is off, the sketch has no elements, or the setting is not usable.
std::vector<SketchElement> kaleidoscopeCopies(const SketchData& sketch);

/// All elements of the sketch and its copies, the elements first: what the areas of the sketch
/// are found in.
std::vector<SketchElement> kaleidoscopeElements(const SketchData& sketch);

/// A point turned back into the first segment (the angle of a point about the centre taken
/// modulo the width of a segment; with `mirror` also folded about the line at half a segment):
/// the point is never refused. A point at the centre stays there.
SketchPoint kaleidoscopeFold(const SketchKaleidoscope& mode, const SketchPoint& point);

} // namespace fission::core
