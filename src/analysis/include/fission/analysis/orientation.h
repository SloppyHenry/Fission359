// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/geo/mesh.h"

namespace fission::analysis {

/// Why a way of lying on the bed is better than the present one (AP-3.6). The interface turns
/// each code into a sentence with the numbers.
enum class OrientationReason {
    lessOverhang, ///< less surface hangs in the air
    bigBase,      ///< a bigger area on the bed
    stronger,     ///< the layers lie along the load, not across it
    lower,        ///< lower, so quicker and more stable to print
};

struct OrientationOptions {
    double overhangDegrees = 45.0; ///< angle from vertical above which a surface needs support
    /// The direction the part is loaded in (model space, any length, e.g. along an arm that
    /// carries a weight). Nothing: the strength does not count.
    std::optional<std::array<double, 3>> load;
    /// Where it pulls (mm). Aside from the middle of the part it bends it as well: then the layers
    /// should also lie along the way from the middle to this point (an arm that stands upright
    /// breaks off between two layers).
    std::optional<std::array<double, 3>> loadAt;
    std::size_t largestFaces = 10; ///< how many of the biggest flat faces are tried as the base
};

/// One way to lie on the bed. All numbers describe the model as it would be turned.
struct OrientationCandidate {
    /// The model-space direction that points down (-Z) after turning: a base face's outward
    /// normal. The present position is (0, 0, -1).
    std::array<double, 3> down{0.0, 0.0, -1.0};
    /// Row-major 3x3 turn (model -> print position) that brings `down` to -Z. The turn leaves
    /// the part floating or sunk: lift by `lift` to put its lowest point on the bed.
    std::array<double, 9> rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};
    double lift = 0.0; ///< mm to add to z after turning
    bool isCurrent = false;

    double overhangArea = 0.0;  ///< mm² that need support
    double overhangShare = 0.0; ///< of the whole surface, 0..1
    double baseArea = 0.0;      ///< mm² touching the bed
    double height = 0.0;        ///< mm
    /// 0 (the load, and the arm it pulls on, lie along the layers: strong) .. 1 (across them:
    /// weak); negative when no load was given.
    double loadAcross = -1.0;

    double score = 0.0;                     ///< higher is better
    std::vector<OrientationReason> reasons; ///< against the present position, best first
};

/// Ways to lie on the bed, best first (the present one is among them and marked). The base
/// faces tried are the 6 main directions and the biggest flat faces. Pure computation; call it
/// from a worker. Nothing when `cancel` asked to stop.
std::optional<std::vector<OrientationCandidate>>
suggestOrientations(const geo::TriangleMesh& mesh, const OrientationOptions& options = {},
                    const core::CancelToken& cancel = {});

} // namespace fission::analysis
