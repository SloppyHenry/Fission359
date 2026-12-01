// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: hollowing a straight prism (an extrusion without taper) by
// building the inner body anew (AP-2.6b).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "fission/geo/kernel.h"

namespace fission::geo::occt {

/// Hollows `solid` inwards if it is a straight prism whose end faces include all of `openFaces`:
/// the outline of one end is moved inwards by `wall`, drawn as long as the cavity has to be (past
/// an open end) and taken from the body; the result is checked against a formula. Empty when the
/// body is no such prism or the outline cannot be moved (the caller tries another way). Throws
/// `GeometryError` when the wall is too thick (subject "thickness", with the largest that works)
/// or the result does not pass the check (subject "unsure").
std::optional<NamedSolid> hollowStraightPrism(const NamedSolid& solid, const BodySignatures& looks,
                                              const std::vector<std::uint32_t>& openFaces,
                                              double wall, const std::string& rolePrefix,
                                              const SolidReport& before);

} // namespace fission::geo::occt
