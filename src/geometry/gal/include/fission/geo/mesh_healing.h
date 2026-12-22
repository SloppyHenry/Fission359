// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "fission/geo/mesh.h"

namespace fission::geo {

/// Gaps with more sides than this are not closed: nobody can say what belongs there.
inline constexpr std::size_t kLargestGapToClose = 64;

/// What was wrong with a mesh from a file, what was done about it, and what is left.
struct MeshHealing {
    /// The healed surface. Closed when `closed()`.
    TriangleSoup soup;
    /// For every triangle the piece it belongs to: an outer skin with the hollows in it.
    std::vector<std::uint32_t> pieceOf;
    std::size_t pieces = 0;
    /// The boxes of some pieces overlap, so the pieces may run through each other.
    bool mayOverlap = false;

    std::size_t closedGaps = 0;   ///< Gaps that were filled.
    std::size_t turned = 0;       ///< Triangles that had inside and outside mixed up.
    std::size_t removed = 0;      ///< Doubled triangles and ones without thickness.
    std::size_t joinedPoints = 0; ///< Points at a gap that were meant to be the same.
    std::size_t openGaps = 0;     ///< Gaps that are too large to be filled.
    std::size_t badEdges = 0;     ///< Edges where more than two faces meet without a clear inside.

    bool closed() const noexcept { return openGaps == 0 && badEdges == 0 && !soup.indices.empty(); }
    bool changed() const noexcept { return closedGaps + turned + removed + joinedPoints > 0; }
};

/// Puts right what is commonly wrong with meshes from files: joins points at open sides that lie
/// practically in one place, removes doubled triangles, turns all triangles outwards (hollows
/// inwards) and fills gaps of up to `kLargestGapToClose` sides with the smallest possible area.
/// The same mesh always gives the same result. `soup` must have valid point numbers and finite
/// coordinates. `cancelled` is asked now and then; when it says true, the result is of no use.
MeshHealing healMesh(const TriangleSoup& soup, const std::function<bool()>& cancelled = {});

} // namespace fission::geo
