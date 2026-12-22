// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/geometry/occt: the body of a `ProfileSpec`.

#pragma once

#include "fission/geo/named_solid.h"
#include "fission/geo/primitives.h"
#include "fission/geo/types.h"

namespace fission::geo::occt {

NamedSolid makeProfileBody(const ProfileSpec& spec, const Point3d& base);

} // namespace fission::geo::occt
