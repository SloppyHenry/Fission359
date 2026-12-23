// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>

#include "fission/geo/outline.h"
#include "fission/geo/primitives.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/text_layout.h"

namespace fission::geo {

/// A text as it is laid out on a face (AP-4.4).
struct LetteringSpec {
    std::string text = "Text"; ///< UTF-8, new lines allowed.
    std::string font = "IBM Plex Sans";
    FontStyle style = FontStyle::regular;
    double size = 10.0; ///< Height of a capital letter (mm).
    TextAlign align = TextAlign::centre;
    double letterSpacing = 0.0; ///< Added between two letters (mm).
    double lineSpacing = 1.0;   ///< Times the line distance of the font.
    double bend = 0.0;          ///< See `TextLayoutSpec::bend` (degrees).
};

/// Raised or engraved lettering on a flat face (AP-4.4b).
struct EmbossSpec {
    LetteringSpec lettering;
    SketchFrame frame;          ///< In the plane of the face; u x v looks out of the body.
    Point2d at;                 ///< Where the middle of the ink lies, in the frame.
    double degrees = 0.0;       ///< Turn of the text, anticlockwise.
    double height = 0.8;        ///< Above the face (mm); negative: that deep into the body.
    std::string prefix;         ///< Put before the names of the new faces.
    std::function<bool()> stop; ///< Asked now and then: true gives up (`kernelFailure`).
};

} // namespace fission::geo
