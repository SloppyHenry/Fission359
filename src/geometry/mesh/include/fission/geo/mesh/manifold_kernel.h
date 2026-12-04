// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include "fission/geo/mesh_body.h"

namespace fission::geo::mesh {

/// The mesh kernel built on Manifold (Apache-2.0). Manifold types stay inside this library.
std::shared_ptr<const MeshKernel> makeMeshKernel();

} // namespace fission::geo::mesh
