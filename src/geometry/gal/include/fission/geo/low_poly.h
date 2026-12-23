// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>

#include "fission/geo/mesh.h"
#include "fission/geo/refine.h"

namespace fission::geo {

/// How many flat pieces the surface has: neighbouring triangles in the same plane are one.
std::size_t flatPieces(const TriangleSoup& soup);

struct LowPolyMesh {
    TriangleSoup soup;      ///< Empty when `stop` asked to give up.
    std::size_t pieces = 0; ///< Flat pieces it has; more than wanted when the shape needs more
                            ///< (every hole through the body and every separate part does).
};

/// A closed mesh made simpler until it has at most `facets` flat pieces (quadric error, Garland and
/// Heckbert): the look "low poly". It stays closed, with as many holes and parts as before.
LowPolyMesh lowPolyMesh(const TriangleSoup& soup, std::size_t facets, const StopAsked& stop = {});

} // namespace fission::geo
