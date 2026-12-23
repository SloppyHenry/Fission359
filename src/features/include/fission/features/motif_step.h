// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A motif of the library on a body or alone (AP-5.9b): what the step and the interface that makes
// it share.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/document.h"

namespace fission::features {

inline constexpr std::string_view kMotifType = "motif";
/// More layers a motif cannot have: each has a height of its own among the values of the step.
inline constexpr int kMostMotifLayers = 12;

/// How a motif is put on: the word "mode" of the step.
enum class MotifMode {
    raised,   ///< Stands on the face.
    engraved, ///< Lies in it.
    through,  ///< A hole right through the wall behind the face.
    body      ///< A body of its own, which stands on nothing.
};
std::optional<MotifMode> motifModeFrom(std::string_view word) noexcept;
const char* motifModeWord(MotifMode mode) noexcept;

/// The heights (mm, for `engraved` depths) of the layers when the person has set none. `levels` as
/// `geo::layerLevels` gives them. All 0 for `through`.
std::vector<double> motifHeights(MotifMode mode, const std::vector<int>& levels);

/// The value that holds the height of a layer (from 0): "layer1" ...
std::string motifLayerValue(std::size_t layer);
/// The name under which the faces of a layer (from 0) are painted together (`paintedFaces`).
std::string motifLayerFaces(const core::Feature& step, std::size_t layer);

} // namespace fission::features
