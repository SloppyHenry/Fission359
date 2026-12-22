// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Finds places where a mesh runs through itself: a tree of boxes over the triangles, then the exact
// question for the few pairs whose boxes meet.

#include <cmath>
#include <cstdint>

#include "fission/geo/deform.h"

#include "triangle_tree.h"

namespace fission::geo {

namespace {

constexpr double kDepth = 1e-6;  // mm; less than this through a surface is touching
constexpr double kMargin = 1e-6; // share of the triangle; closer to its rim is touching

Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// Whether the straight line from p to q goes through the inside of the triangle a, b, c.
bool goesThrough(const Point3d& p, const Point3d& q, const Point3d& a, const Point3d& b,
                 const Point3d& c) {
    const Point3d n = cross(minus(b, a), minus(c, a));
    const double twice = std::hypot(n.x, n.y, n.z);
    if (!(twice > 1e-12)) {
        return false;
    }
    const double dp = dot(n, minus(p, a)) / twice;
    const double dq = dot(n, minus(q, a)) / twice;
    if (dp * dq >= 0.0 || std::abs(dp) < kDepth || std::abs(dq) < kDepth) {
        return false;
    }
    const double t = dp / (dp - dq);
    const Point3d x{p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t};
    const double square = twice * twice;
    return dot(n, cross(minus(b, a), minus(x, a))) > kMargin * square &&
           dot(n, cross(minus(c, b), minus(x, b))) > kMargin * square &&
           dot(n, cross(minus(a, c), minus(x, c))) > kMargin * square;
}

// Whether the triangles s and t of the mesh cut each other. Neighbours share corners: a side that
// begins at a shared corner cannot go through the other triangle, only the one across from it.
bool cut(const TriangleSoup& soup, std::uint32_t s, std::uint32_t t) {
    const std::uint32_t* a = &soup.indices[3 * static_cast<std::size_t>(s)];
    const std::uint32_t* b = &soup.indices[3 * static_cast<std::size_t>(t)];
    const auto has = [](const std::uint32_t* corners, std::uint32_t corner) {
        return corners[0] == corner || corners[1] == corner || corners[2] == corner;
    };
    const auto sidesThrough = [&](const std::uint32_t* from, const std::uint32_t* to) {
        for (int k = 0; k < 3; ++k) {
            const std::uint32_t p = from[k];
            const std::uint32_t q = from[(k + 1) % 3];
            if (!has(to, p) && !has(to, q) &&
                goesThrough(soup.positions[p], soup.positions[q], soup.positions[to[0]],
                            soup.positions[to[1]], soup.positions[to[2]])) {
                return true;
            }
        }
        return false;
    };
    return sidesThrough(a, b) || sidesThrough(b, a);
}

} // namespace

bool cutsItself(const TriangleSoup& soup, const TriangleSoup* before, const StopAsked& stop) {
    const detail::TriangleTree tree(soup);
    for (std::uint32_t place = 0; place < tree.size(); ++place) {
        if (place % 4096 == 0 && stop && stop()) {
            return false;
        }
        const std::uint32_t one = tree.triangle(place);
        if (tree.meeting(place, [&](std::uint32_t other) {
                return cut(soup, one, other) && (before == nullptr || !cut(*before, one, other));
            })) {
            return true;
        }
    }
    return false;
}

} // namespace fission::geo
