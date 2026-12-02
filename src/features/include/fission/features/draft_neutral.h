// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "fission/core/feature_type.h"
#include "fission/core/sketch.h"
#include "fission/geo/kernel.h"

namespace fission::features {

/// A draft step may name a flat face as its neutral plane (AP-2.6b): one reference in the slot
/// `neutral`. A helper plane is named in the slot `datum` (`core::kDatumSlot`). With neither,
/// the values of the step give the plane (the bottom of the body, the mould pulled upwards).
inline constexpr std::string_view kNeutralSlot = "neutral";

/// The plane a draft turns the faces about, and the way the mould is pulled (unit length).
struct DraftNeutral {
    geo::Point3d point;
    geo::Point3d pull;
};

/// The neutral plane of a draft step on `body`. A helper plane (`datum`) or a face (`face`, a
/// number on `body`) gives it; the mould is then pulled square to it, from the plane into the
/// body. Throws `geo::GeometryError` (subject "neutral") for a face that is not flat.
DraftNeutral draftNeutral(const geo::GeometryKernel& kernel, const geo::Solid& body,
                          const core::ResolvedParams& params, const core::SketchPlane* datum,
                          std::optional<std::uint32_t> face);

} // namespace fission::features
