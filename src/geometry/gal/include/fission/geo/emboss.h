// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <string>

#include "fission/geo/logo.h"
#include "fission/geo/outline.h"
#include "fission/geo/primitives.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/text_layout.h"

namespace fission::geo {

/// A text, or a drawing instead of it, as it is laid out on a face (AP-4.4).
struct LetteringSpec {
    std::string text = "Text"; ///< UTF-8, new lines allowed.
    std::string font = "IBM Plex Sans";
    FontStyle style = FontStyle::regular;
    double size = 10.0; ///< Height of a capital letter (mm).
    TextAlign align = TextAlign::centre;
    double letterSpacing = 0.0; ///< Added between two letters (mm).
    double lineSpacing = 1.0;   ///< Times the line distance of the font.
    double bend = 0.0;          ///< See `TextLayoutSpec::bend` (degrees).
    /// Instead of the text (AP-4.4e): `size` is the width of the drawing then, its proportions
    /// stay, and what only concerns letters is not used.
    std::shared_ptr<const LogoDrawing> logo;
};

/// Raised or engraved lettering on a flat (AP-4.4b) or an evenly round face (AP-4.4c).
struct EmbossSpec {
    LetteringSpec lettering;
    /// In the plane of the face; u x v looks out of the body. On a round face it touches the face
    /// at its origin, with v along the axis: x is measured round the axis, along the face.
    SketchFrame frame;
    /// 0: a flat face. Otherwise the radius of the round face, negative for the wall of a hole.
    double round = 0.0;
    Point2d at;                 ///< Where the middle of the ink lies, in the frame.
    double degrees = 0.0;       ///< Turn of the text, anticlockwise.
    double height = 0.8;        ///< Above the face (mm); negative: that deep into the body.
    std::string prefix;         ///< Put before the names of the new faces.
    std::function<bool()> stop; ///< Asked now and then: true gives up (`kernelFailure`).
};

/// Where a text has room on a face, and up to what letter size (mm; 0: nowhere).
struct TextRoom {
    Point2d at;
    double size = 0.0;
};

} // namespace fission::geo
