// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What GLB and USDZ have in common: the bodies in the axes of a scene, one part per colour, with
// normals that are soft on round faces and hard at edges.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "fission/io/scene_export.h"

namespace fission::io {

struct ScenePart {
    std::size_t material = 0; ///< in `Scene::materials`
    std::vector<std::array<float, 3>> positions;
    std::vector<std::array<float, 3>> normals; ///< unit length, one per position
    std::vector<std::uint32_t> indices;        ///< three per triangle, counter-clockwise
};

struct SceneBody {
    std::string name; ///< valid UTF-8
    std::vector<ScenePart> parts;
};

struct Scene {
    std::vector<SceneFilament> materials; ///< every colour in use once, in order of appearance
    std::vector<SceneBody> bodies;        ///< those with triangles
};

/// `unit`: what a millimetre is in the scene. Empty when `stop` says so.
Scene sceneOf(const std::vector<MeshForExport>& bodies, const std::vector<SceneFilament>& known,
              double unit, const StopExport& stop);

/// The text with every byte that is not UTF-8 replaced by "?".
std::string validUtf8(const std::string& text);

} // namespace fission::io
