// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <vector>

#include "fission/geo/mesh.h"

namespace fission::geo {

/// The same surface with every place named once: points with exactly the same coordinates become
/// one, triangles that have two corners in one place (no area) go away, and points nobody uses
/// too. The order of the triangles stays. For files that write every triangle on its own (STL).
/// `kept`, when asked for, gets the number in `soup` of every triangle that is left.
TriangleSoup weldedMesh(const TriangleSoup& soup, std::vector<std::uint32_t>* kept = nullptr);

/// How many sides of triangles have no partner (a neighbour that runs along the same two points
/// the other way round). 0 for a closed surface. Counts by point number: weld first.
std::size_t openSides(const TriangleSoup& soup);

} // namespace fission::geo
