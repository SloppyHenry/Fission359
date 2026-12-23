// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The meshes of holes that are shown elsewhere than their step puts them (AP-3.6e).

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"
#include "fission/geo/pattern.h"
#include "fission/render/scene.h"

namespace fission::ui {

/// `mesh` where `move` (a move and a turn) takes it.
geo::TriangleMesh movedMesh(const geo::TriangleMesh& mesh, const geo::Transform3& move);

/// Puts bodies of the scene where they are shown. Keeps the moved meshes, so that a scene that is
/// put together again for another reason costs nothing.
class ShownMeshes {
public:
    void begin() { m_used.clear(); }
    /// Changes the mesh, the points to catch on and the versions of `body`.
    void put(render::RenderBody& body, const geo::Transform3& move);
    /// Forgets what was not used since `begin`.
    void end();

private:
    struct Kept {
        std::uint64_t source = 0;
        geo::Transform3 move;
        std::shared_ptr<const geo::TriangleMesh> mesh;
        std::shared_ptr<const std::vector<geo::SnapPointGal>> snapPoints;
    };
    std::map<std::string, Kept> m_kept; ///< by body
    std::set<std::string> m_used;
};

} // namespace fission::ui
