// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Bodies as a scene for game engines, web pages and AR (AP-3.9, ADR-0019): GLB (binary glTF 2.0)
// and USDZ. Both have Y up and the front of the body (what one sees from "Front") towards +Z. The
// middle of the lower side of all bodies together is the origin, so they stand on the ground.

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/io/export.h"

namespace fission::io {

/// How a filament looks in a scene. A colour without one is matte and named by its number.
struct SceneFilament {
    std::string name;
    core::Color color;
    double roughness = 0.8;
};

/// 0 (a mirror) to 1 (chalk), fitting to the plastic.
double roughnessOf(core::FilamentMaterial material) noexcept;

/// A colour value (0 to 255, sRGB) as the share of light both formats want, to 6 digits.
double linearOf(std::uint8_t value) noexcept;

using StopExport = std::function<bool()>;

/// The bytes of the file. Empty when no body has a triangle, when it would be larger than 4 GB
/// (neither format can be) or when `stop` says so. The same bodies always give the same bytes.
std::vector<std::uint8_t> glbOf(const std::vector<MeshForExport>& bodies,
                                const std::vector<SceneFilament>& known = {},
                                const StopExport& stop = {});
std::vector<std::uint8_t> usdzOf(const std::vector<MeshForExport>& bodies,
                                 const std::vector<SceneFilament>& known = {},
                                 const StopExport& stop = {});

/// Writes them atomically. False when it could not be written or was stopped.
bool exportGlb(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path,
               const std::vector<SceneFilament>& known = {}, const StopExport& stop = {});
bool exportUsdz(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path,
                const std::vector<SceneFilament>& known = {}, const StopExport& stop = {});

/// Rough sizes in bytes for this many triangles, shown with "about".
std::uint64_t estimateGlbSize(std::uint64_t triangles) noexcept;
std::uint64_t estimateUsdzSize(std::uint64_t triangles) noexcept;

} // namespace fission::io
