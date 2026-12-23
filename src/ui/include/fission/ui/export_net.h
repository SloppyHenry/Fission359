// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "fission/geo/mesh.h"

namespace fission::ui {

/// The triangles of one body in an export file, ready to be shown in the view (AP-3.8): every
/// triangle flat, as a slicer shows it, and the sides of the triangles as lines.
struct ExportNet {
    std::uint64_t shape = 0; ///< `DocumentModel::ExportBody::shapeKey` of the body it was made from
    /// The triangles of the file. Edges and corners are those of the mesh on the screen, so that
    /// choosing still works.
    std::shared_ptr<const geo::TriangleMesh> mesh;
    std::shared_ptr<const std::vector<geo::Point3f>> lines; ///< two points per line
};

/// `file`: what is written (`ExportBody::triangles`); `shown`: the mesh on the screen, or null.
ExportNet exportNetOf(std::uint64_t shape, const geo::TriangleMesh& file,
                      const geo::TriangleMesh* shown);

} // namespace fission::ui
