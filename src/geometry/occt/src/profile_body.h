// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: the bodies of the generators (AP-4.8).

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "fission/geo/named_solid.h"
#include "fission/geo/primitives.h"
#include "fission/geo/types.h"

#include <TopoDS_Shape.hxx>

namespace fission::geo::occt {

/// Faces with their roles.
using FaceRoles = std::vector<std::pair<std::string, TopoDS_Shape>>;

/// The body that these faces enclose. Throws `kernelFailure` when they do not close or when they
/// enclose several bodies.
NamedSolid closedBody(FaceRoles roles, const char* what);
/// The same for faces that may enclose several bodies beside each other.
std::vector<NamedSolid> closedBodies(FaceRoles roles, const char* what);

NamedSolid makeProfileBody(const ProfileSpec& spec, const Point3d& base);
NamedSolid makeVessel(const VesselSpec& spec, const Point3d& base);
NamedSolid makeTurnedBody(const TurnedSpec& spec, const Point3d& base);

} // namespace fission::geo::occt
