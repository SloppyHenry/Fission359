// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/render/scene.h"

#include <algorithm>

namespace fission::render {

const geo::TriangleMesh& RenderBody::geometry() const {
    static const geo::TriangleMesh empty;
    return mesh ? *mesh : empty;
}

std::vector<QVector3D> buildHeightFrame(const BedSpec& bed, float top) {
    std::vector<QVector3D> lines;
    if (bed.height <= 0.0F || top < kNearBuildHeight * bed.height) {
        return lines;
    }
    // Dashes of about 6 mm with gaps as long; every side begins and ends with a dash, so the
    // corners are closed.
    const auto dashed = [&lines](const QVector3D& from, const QVector3D& to) {
        constexpr float kDash = 6.0F;
        const int pairs = std::max(1, static_cast<int>((to - from).length() / (2.0F * kDash)));
        const QVector3D step = (to - from) / static_cast<float>(2 * pairs + 1);
        for (int i = 0; i <= pairs; ++i) {
            const QVector3D start = from + static_cast<float>(2 * i) * step;
            lines.push_back(start);
            lines.push_back(start + step);
        }
    };
    const float x = 0.5F * bed.sizeX;
    const float y = 0.5F * bed.sizeY;
    const QVector3D corners[4] = {
        {-x, -y, bed.height}, {x, -y, bed.height}, {x, y, bed.height}, {-x, y, bed.height}};
    for (int i = 0; i < 4; ++i) {
        dashed(corners[i], corners[(i + 1) % 4]);
        dashed({corners[i].x(), corners[i].y(), 0.0F}, corners[i]);
    }
    return lines;
}

bool heatFits(const HeatSet& heat, const RenderScene& scene) {
    return std::all_of(heat.begin(), heat.end(), [&scene](const HeatBody& checked) {
        return checked.shapeVersion != 0 &&
               std::any_of(scene.bodies.begin(), scene.bodies.end(), [&](const RenderBody& body) {
                   return body.id == checked.id && body.shapeVersion == checked.shapeVersion;
               });
    });
}

} // namespace fission::render
