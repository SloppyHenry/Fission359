// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shown_mesh.h"

#include <bit>

namespace fission::ui {

namespace {

geo::Point3f moved(const geo::Point3f& p, const geo::Transform3& move) {
    const geo::Point3d to = geo::apply(move, {p.x, p.y, p.z});
    return {static_cast<float>(to.x), static_cast<float>(to.y), static_cast<float>(to.z)};
}

bool same(const geo::Transform3& a, const geo::Transform3& b) {
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            if (a.r[row][column] != b.r[row][column]) {
                return false;
            }
        }
    }
    return a.t.x == b.t.x && a.t.y == b.t.y && a.t.z == b.t.z;
}

// A number for the mesh at this place: another place is another mesh.
std::uint64_t versionAt(std::uint64_t version, const geo::Transform3& move) {
    const auto mix = [&version](double value) {
        version ^= std::bit_cast<std::uint64_t>(value + 0.0) + 0x9e3779b97f4a7c15ULL +
                   (version << 6U) + (version >> 2U);
    };
    for (const auto& row : move.r) {
        for (const double value : row) {
            mix(value);
        }
    }
    mix(move.t.x);
    mix(move.t.y);
    mix(move.t.z);
    return version;
}

} // namespace

geo::TriangleMesh movedMesh(const geo::TriangleMesh& mesh, const geo::Transform3& move) {
    geo::TriangleMesh out = mesh;
    for (geo::Point3f& p : out.positions) {
        p = moved(p, move);
    }
    geo::Transform3 turn = move;
    turn.t = {};
    for (geo::Point3f& n : out.normals) {
        n = moved(n, turn);
    }
    for (geo::EdgePolyline& edge : out.edges) {
        for (geo::Point3f& p : edge.points) {
            p = moved(p, move);
        }
    }
    for (geo::CornerPoint& corner : out.corners) {
        corner.position = moved(corner.position, move);
    }
    return out;
}

void ShownMeshes::put(render::RenderBody& body, const geo::Transform3& move) {
    if (!body.mesh) {
        return;
    }
    m_used.insert(body.id);
    Kept& kept = m_kept[body.id];
    if (!kept.mesh || kept.source != body.meshVersion || !same(kept.move, move)) {
        kept.source = body.meshVersion;
        kept.move = move;
        kept.mesh = std::make_shared<const geo::TriangleMesh>(movedMesh(*body.mesh, move));
        kept.snapPoints = nullptr;
        if (body.snapPoints) {
            auto points = *body.snapPoints;
            for (geo::SnapPointGal& point : points) {
                point.position = geo::apply(move, point.position);
            }
            kept.snapPoints =
                std::make_shared<const std::vector<geo::SnapPointGal>>(std::move(points));
        }
    }
    body.mesh = kept.mesh;
    body.snapPoints = kept.snapPoints;
    body.meshVersion = versionAt(body.meshVersion, move);
    body.shapeVersion = versionAt(body.shapeVersion, move);
}

void ShownMeshes::end() {
    std::erase_if(m_kept, [this](const auto& kept) { return !m_used.contains(kept.first); });
}

} // namespace fission::ui
