// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/export_net.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace fission::ui {

namespace {

geo::Point3f normalOf(const geo::Point3f& a, const geo::Point3f& b, const geo::Point3f& c) {
    const double ux = double{b.x} - a.x;
    const double uy = double{b.y} - a.y;
    const double uz = double{b.z} - a.z;
    const double vx = double{c.x} - a.x;
    const double vy = double{c.y} - a.y;
    const double vz = double{c.z} - a.z;
    const double x = uy * vz - uz * vy;
    const double y = uz * vx - ux * vz;
    const double z = ux * vy - uy * vx;
    const double length = std::sqrt(x * x + y * y + z * z);
    if (length <= 0.0) {
        return {0.0F, 0.0F, 1.0F}; // a triangle without an area is not seen
    }
    return {static_cast<float>(x / length), static_cast<float>(y / length),
            static_cast<float>(z / length)};
}

} // namespace

ExportNet exportNetOf(std::uint64_t shape, const geo::TriangleMesh& file,
                      const geo::TriangleMesh* shown) {
    auto flat = std::make_shared<geo::TriangleMesh>();
    const std::size_t count = file.indices.size();
    flat->positions.reserve(count);
    flat->normals.reserve(count);
    flat->indices.reserve(count);
    flat->faceIds = file.faceIds;
    if (shown != nullptr) {
        flat->edges = shown->edges;
        flat->corners = shown->corners;
    }
    std::vector<std::uint64_t> sides; // both ends in one number, the smaller one first
    sides.reserve(count);
    for (std::size_t t = 0; t + 2 < count; t += 3) {
        const std::array<std::uint32_t, 3> at = {file.indices[t], file.indices[t + 1],
                                                 file.indices[t + 2]};
        const geo::Point3f normal =
            normalOf(file.positions[at[0]], file.positions[at[1]], file.positions[at[2]]);
        for (std::size_t k = 0; k < 3; ++k) {
            flat->indices.push_back(static_cast<std::uint32_t>(flat->positions.size()));
            flat->positions.push_back(file.positions[at[k]]);
            flat->normals.push_back(normal);
            const std::uint32_t next = at[(k + 1) % 3];
            sides.push_back(std::uint64_t{std::min(at[k], next)} << 32U | std::max(at[k], next));
        }
    }
    // A side of two triangles is drawn once.
    std::sort(sides.begin(), sides.end());
    sides.erase(std::unique(sides.begin(), sides.end()), sides.end());
    auto lines = std::make_shared<std::vector<geo::Point3f>>();
    lines->reserve(2 * sides.size());
    for (const std::uint64_t side : sides) {
        lines->push_back(file.positions[side >> 32U]);
        lines->push_back(file.positions[side & 0xFFFFFFFFU]);
    }
    return {shape, std::move(flat), std::move(lines)};
}

} // namespace fission::ui
