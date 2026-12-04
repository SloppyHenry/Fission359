// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

#include "fission/geo/mesh_body.h"

namespace fission::geo {

/// The file name ending of an embedded mesh (the file in `assets/` of a `.fission` project).
inline constexpr const char* kMeshFileExtension = ".fmesh";

/// Writes a triangle soup as the project's own mesh file (stored in `assets/`): the magic "FMSH",
/// the version (1), the numbers of points and of corners, the points as little-endian doubles
/// (mm) and the corners as little-endian 32-bit indices. The same soup always gives the same
/// bytes. The format is lossless; the importers (STL, OBJ, 3MF) convert to it first.
std::vector<std::uint8_t> encodeMeshFile(const TriangleSoup& soup);

/// Reads such a file. Throws `GeometryError` (`importUnreadable`) when the bytes are not a mesh
/// file of a known version, are cut off, or point to points that do not exist.
TriangleSoup decodeMeshFile(const std::vector<std::uint8_t>& bytes);

} // namespace fission::geo
