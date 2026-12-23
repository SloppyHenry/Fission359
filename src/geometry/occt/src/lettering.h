// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A font opened for a text, shared by lettering that stands alone and lettering on a face.

#pragma once

#include <string>
#include <vector>

#include "fission/geo/occt/fonts.h"
#include "fission/geo/primitives.h"

#include <StdPrs_BRepFont.hxx>

namespace fission::geo::occt {

struct OpenedFont {
    std::vector<char32_t> letters;     ///< The text, with its new lines.
    occ::handle<StdPrs_BRepFont> font; ///< Sized so that a capital letter is `size` tall.
};

/// Throws `GeometryError`: a text that is empty or not UTF-8, a font or a style that is not there,
/// letters the font lacks (never a stand-in).
OpenedFont openFont(const std::string& text, const std::string& family, FontStyle style,
                    double size, const FontBook& fonts);

} // namespace fission::geo::occt
