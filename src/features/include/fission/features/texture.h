// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "fission/geo/kernel.h"
#include "fission/geo/surface_texture.h"

namespace fission::features {

/// The word `textureStyle` of a step "texture" (AP-4.7d); nothing for a word that is not known.
std::optional<geo::TextureStyle> parseTextureStyle(const std::string& word);

/// Where a structure lies on a face: flat, or round like a pin or the wall of a hole. Nothing for
/// every other face: it could not be unrolled without distorting the structure.
std::optional<geo::TextureGround> textureGroundOf(const geo::GeometryKernel& kernel,
                                                  const geo::Solid& solid, std::uint32_t faceId);

} // namespace fission::features
