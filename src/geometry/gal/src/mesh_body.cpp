// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/mesh_body.h"

#include "fission/geo/error.h"

namespace fission::geo {

MeshBody meshOfSolid(const GeometryKernel& kernel, const MeshKernel& meshKernel,
                     const Solid& solid) {
    const TriangleSoup soup = kernel.triangles(solid, TessellationParams{});
    try {
        return meshKernel.fromTriangles(soup);
    } catch (const GeometryError& error) {
        // Not the person's input: the triangles come from a valid body.
        throw GeometryError(GeometryErrorCode::invalidResult,
                            std::string("an exact body gave no closed mesh: ") + error.what());
    }
}

} // namespace fission::geo
