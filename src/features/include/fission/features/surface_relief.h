// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A relief of several layers on any surface (AP-5.9b), next to surface_lettering.h.

#pragma once

#include "fission/features/surface_lettering.h"
#include "fission/geo/relief.h"

namespace fission::features {

/// `GeometryKernel::relief` on the ground, with its errors; the result is a free-form body.
geo::MeshBody reliefOnGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                             const InkGround& ground, const geo::ReliefSpec& spec);

/// `GeometryKernel::cutThrough` there.
geo::MeshBody cutThroughGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                               const InkGround& ground, const geo::ReliefSpec& spec);

} // namespace fission::features
