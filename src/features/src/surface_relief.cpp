// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/surface_relief.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"

namespace fission::features {

namespace {

[[noreturn]] void refuse(const char* why, const char* subject) {
    throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, why, subject);
}

double dot(const geo::Point3d& a, const geo::Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
geo::Point3d cross(const geo::Point3d& a, const geo::Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// The body in the coordinates of a frame: x and y in its plane, z out of the body.
geo::TriangleSoup seenFrom(const geo::TriangleSoup& soup, const geo::SketchFrame& frame) {
    const geo::Point3d out = cross(frame.u, frame.v);
    geo::TriangleSoup made = soup;
    for (geo::Point3d& p : made.positions) {
        const geo::Point3d from{p.x - frame.origin.x, p.y - frame.origin.y, p.z - frame.origin.z};
        p = {dot(from, frame.u), dot(from, frame.v), dot(from, out)};
    }
    return made;
}

// The heights at which a line through `at`, square to the plane, passes the surface.
std::vector<double> hitsAt(const geo::TriangleSoup& soup, geo::Point2d at) {
    std::vector<double> hits;
    for (std::size_t i = 0; i + 2 < soup.indices.size(); i += 3) {
        const geo::Point3d& a = soup.positions[soup.indices[i]];
        const geo::Point3d& b = soup.positions[soup.indices[i + 1]];
        const geo::Point3d& c = soup.positions[soup.indices[i + 2]];
        if (at.x < std::min({a.x, b.x, c.x}) || at.x > std::max({a.x, b.x, c.x}) ||
            at.y < std::min({a.y, b.y, c.y}) || at.y > std::max({a.y, b.y, c.y})) {
            continue;
        }
        const double whole = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(whole) < 1e-12) {
            continue; // it stands upright
        }
        const double s = ((at.x - a.x) * (c.y - a.y) - (at.y - a.y) * (c.x - a.x)) / whole;
        const double t = ((b.x - a.x) * (at.y - a.y) - (b.y - a.y) * (at.x - a.x)) / whole;
        if (s >= 0.0 && t >= 0.0 && s + t <= 1.0) {
            hits.push_back(a.z + s * (b.z - a.z) + t * (c.z - a.z));
        }
    }
    std::ranges::sort(hits, std::greater<>());
    return hits;
}

} // namespace

geo::MeshBody reliefOnGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                             const InkGround& ground, const geo::ReliefSpec& spec) {
    const auto patch = ground.surface().patch(spec.frame);
    if (patch->area().empty()) {
        refuse("motif: no surface at this place", "outside");
    }
    geo::MeshBody body = meshes.fromTriangles(ground.surface().soup());
    // What is higher stands inside what is lower, so each step may begin at the surface.
    for (const geo::ReliefStep& step : kernel.reliefSteps(patch->area(), spec)) {
        const geo::MeshBody slab = meshes.extruded(step.areas, 1.0);
        const geo::InkResult made = geo::inkOnSurface(
            ground.surface(), *patch, meshes.triangles(slab), step.height, spec.stop);
        if (made.stopped) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure, "motif: asked to stop");
        }
        if (made.missed) {
            refuse("motif: a part has no surface below it", "outside");
        }
        if (made.largest) {
            const auto layer = std::ranges::find(spec.heights, step.height) - spec.heights.begin();
            geo::GeometryError error(geo::GeometryErrorCode::invalidInput,
                                     "motif: too high or too deep here",
                                     "layer" + std::to_string(layer + 1));
            if (*made.largest >= 0.05) {
                error.withNumber("maxValue", *made.largest);
            }
            throw error;
        }
        body = meshes.boolean(step.height > 0.0 ? geo::BooleanOp::merge : geo::BooleanOp::subtract,
                              body, meshes.fromTriangles(made.tool));
    }
    return body;
}

geo::MeshBody cutThroughGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                               const InkGround& ground, const geo::ReliefSpec& spec) {
    const auto patch = ground.surface().patch(spec.frame);
    if (patch->area().empty()) {
        refuse("motif: no surface at this place", "outside");
    }
    geo::ReliefSpec even = spec;
    std::ranges::fill(even.heights, 1.0);
    const std::vector<geo::ReliefStep> steps = kernel.reliefSteps(patch->area(), even);
    const std::vector<geo::AreaLoops>& areas = steps.front().areas;

    // Through the wall behind the face, as `GeometryKernel::cutThrough` does it.
    const geo::TriangleSoup body = seenFrom(ground.surface().soup(), spec.frame);
    double above = 0.0;
    double wallEnd = std::numeric_limits<double>::max(); // heights: the deeper the lower
    double next = std::numeric_limits<double>::lowest();
    double last = 0.0;
    const auto look = [&](geo::Point2d p) {
        // Off the lines between triangles, where a hit may count twice or not at all.
        p = {p.x + 1.7e-6, p.y + 1.1e-6};
        const auto start = patch->at(p);
        if (!start) {
            return;
        }
        const geo::Point3d out = cross(spec.frame.u, spec.frame.v);
        const double height =
            dot({start->at.x - spec.frame.origin.x, start->at.y - spec.frame.origin.y,
                 start->at.z - spec.frame.origin.z},
                out);
        above = std::max(above, height);
        int count = 0;
        for (const double hit : hitsAt(body, p)) {
            if (hit > height - 1e-3) {
                continue;
            }
            last = std::min(last, hit);
            if (++count == 1) {
                wallEnd = std::min(wallEnd, hit);
            } else if (count == 2) {
                next = std::max(next, hit);
            }
        }
    };
    for (const geo::AreaLoops& area : areas) {
        if (spec.stop && spec.stop()) {
            throw geo::GeometryError(geo::GeometryErrorCode::kernelFailure, "motif: asked to stop");
        }
        geo::Point2d low = area.front().front();
        geo::Point2d high = low;
        for (const std::vector<geo::Point2d>& loop : area) {
            const std::size_t step = std::max<std::size_t>(1, loop.size() / 60);
            for (std::size_t i = 0; i < loop.size(); ++i) {
                low = {std::min(low.x, loop[i].x), std::min(low.y, loop[i].y)};
                high = {std::max(high.x, loop[i].x), std::max(high.y, loop[i].y)};
                if (i % step == 0) {
                    look(loop[i]);
                }
            }
        }
        constexpr int kGrid = 10;
        for (int i = 1; i < kGrid; ++i) {
            for (int k = 1; k < kGrid; ++k) {
                const geo::Point2d p{low.x + (high.x - low.x) * i / kGrid,
                                     low.y + (high.y - low.y) * k / kGrid};
                if (geo::insideArea(area, p)) {
                    look(p);
                }
            }
        }
    }
    if (wallEnd == std::numeric_limits<double>::max()) {
        refuse("motif: nothing to cut", "outside");
    }
    const double end =
        next < wallEnd - 2e-3 ? std::max(wallEnd - 1.0, 0.5 * (wallEnd + next)) : last - 1.0;

    above += 0.05;
    geo::TriangleSoup tool = meshes.triangles(meshes.extruded(areas, above - end));
    const geo::Point3d out = cross(spec.frame.u, spec.frame.v);
    for (geo::Point3d& p : tool.positions) {
        const double z = p.z + end;
        const geo::Point3d& o = spec.frame.origin;
        p = {o.x + p.x * spec.frame.u.x + p.y * spec.frame.v.x + z * out.x,
             o.y + p.x * spec.frame.u.y + p.y * spec.frame.v.y + z * out.y,
             o.z + p.x * spec.frame.u.z + p.y * spec.frame.v.z + z * out.z};
    }
    return meshes.boolean(geo::BooleanOp::subtract, meshes.fromTriangles(ground.surface().soup()),
                          meshes.fromTriangles(tool));
}

} // namespace fission::features
