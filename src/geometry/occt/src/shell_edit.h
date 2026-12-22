// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Changing the skin of a body face by face (AP-4.7), without a boolean operation: for changes whose
// outcome is known exactly beforehand (openings that touch nothing else, grooves round a
// cylinder). Many times faster, and the result is checked like every other.

#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/occt/solids.h"

#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>

namespace fission::geo::occt {

struct SkinEdit {
    /// Old face number -> what stands in its place. Orientation as seen from outside.
    std::map<int, TopoDS_Face> replaced;
    /// Old face number -> the pieces it became (named "role#1", "role#2" ...).
    std::map<int, std::vector<TopoDS_Face>> divided;
    /// New faces with their roles.
    std::vector<std::pair<std::string, TopoDS_Face>> added;
};

/// The body with the edit made. Nothing when the faces belong to different bodies of a compound.
/// Throws GeometryError when the result is not valid.
std::optional<NamedSolid> withSkinEdit(const NamedSolid& solid, const SkinEdit& edit,
                                       const char* what);

} // namespace fission::geo::occt
