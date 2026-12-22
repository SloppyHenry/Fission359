// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Presses a surface structure into one face of a mesh (AP-4.7d). The face is refined where the
// structure needs it (geo/refine.h) and its points go straight into the material. Every point goes
// at most half as far as the wall is thick behind it, so the new surface cannot meet another one;
// at the edge of the face nothing moves, so the neighbours fit as before.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "fission/geo/surface_texture.h"

#include "triangle_tree.h"

namespace fission::geo {

namespace {

constexpr double kOnEdge = 1e-9; // mm; closer to the edge of the face is on it

Point3d add(const Point3d& a, const Point3d& b, double t = 1.0) {
    return {a.x + t * b.x, a.y + t * b.y, a.z + t * b.z};
}
Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct Side {
    Point3d a;
    Point3d b;
};

// The edge of the face: the sides of its triangles that have a triangle of another face beside
// them.
std::vector<Side> rimOf(const TriangleSoup& soup, const std::vector<std::uint8_t>& onFace) {
    std::vector<std::uint64_t> sides; // both ways of a side get the same number
    const auto numberOf = [&](std::size_t t, std::size_t k) {
        const std::uint64_t a = soup.indices[3 * t + k];
        const std::uint64_t b = soup.indices[3 * t + (k + 1) % 3];
        return (std::min(a, b) << 32U) | std::max(a, b);
    };
    for (std::size_t t = 0; t < onFace.size(); ++t) {
        for (std::size_t k = 0; onFace[t] != 0 && k < 3; ++k) {
            sides.push_back(numberOf(t, k));
        }
    }
    std::sort(sides.begin(), sides.end());
    std::vector<Side> rim;
    for (std::size_t i = 0; i < sides.size();) {
        std::size_t next = i;
        while (next < sides.size() && sides[next] == sides[i]) {
            ++next;
        }
        if (next - i == 1) {
            rim.push_back(
                {soup.positions[sides[i] >> 32U], soup.positions[sides[i] & 0xFFFFFFFFU]});
        }
        i = next;
    }
    return rim;
}

// How far a place is from the edge of the face, up to `reach`: cubes of that size know the sides
// near them.
class RimDistance {
public:
    RimDistance(const std::vector<Side>& rim, double reach) : reach_(reach) {
        for (const Side& whole : rim) {
            const Point3d way = minus(whole.b, whole.a);
            const auto parts =
                static_cast<int>(std::ceil(std::sqrt(dot(way, way)) / (2.0 * reach))) + 1;
            const auto side = static_cast<std::uint32_t>(sides_.size());
            sides_.push_back(whole);
            for (int i = 0; i < parts; ++i) {
                const Point3d a = add(whole.a, way, static_cast<double>(i) / parts);
                const Point3d b = add(whole.a, way, static_cast<double>(i + 1) / parts);
                const Cube low = cubeOf({std::min(a.x, b.x) - reach, std::min(a.y, b.y) - reach,
                                         std::min(a.z, b.z) - reach});
                const Cube high = cubeOf({std::max(a.x, b.x) + reach, std::max(a.y, b.y) + reach,
                                          std::max(a.z, b.z) + reach});
                for (std::int64_t x = low[0]; x <= high[0]; ++x) {
                    for (std::int64_t y = low[1]; y <= high[1]; ++y) {
                        for (std::int64_t z = low[2]; z <= high[2]; ++z) {
                            auto& list = cubes_[{x, y, z}];
                            if (list.empty() || list.back() != side) {
                                list.push_back(side);
                            }
                        }
                    }
                }
            }
        }
    }

    double operator()(const Point3d& p) const {
        const auto found = cubes_.find(cubeOf(p));
        double least = reach_ * reach_;
        if (found != cubes_.end()) {
            for (const std::uint32_t side : found->second) {
                const Point3d way = minus(sides_[side].b, sides_[side].a);
                const Point3d from = minus(p, sides_[side].a);
                const double square = dot(way, way);
                const double t = square > 0.0 ? std::clamp(dot(from, way) / square, 0.0, 1.0) : 0.0;
                const Point3d off = add(from, way, -t);
                least = std::min(least, dot(off, off));
            }
        }
        return std::sqrt(least);
    }

private:
    using Cube = std::array<std::int64_t, 3>;
    struct CubeHash {
        std::size_t operator()(const Cube& c) const noexcept {
            std::uint64_t h = 0;
            for (const std::int64_t part : c) {
                h = (h ^ static_cast<std::uint64_t>(part)) * 0x9E3779B97F4A7C15ULL;
                h ^= h >> 32U;
            }
            return static_cast<std::size_t>(h);
        }
    };
    Cube cubeOf(const Point3d& p) const {
        return {static_cast<std::int64_t>(std::floor(p.x / reach_)),
                static_cast<std::int64_t>(std::floor(p.y / reach_)),
                static_cast<std::int64_t>(std::floor(p.z / reach_))};
    }

    double reach_;
    std::vector<Side> sides_;
    std::unordered_map<Cube, std::vector<std::uint32_t>, CubeHash> cubes_;
};

// How far it is from a point of the face through the material to the next surface.
class WallThickness {
public:
    WallThickness(const TriangleSoup& soup, const std::vector<std::uint8_t>& onFace)
        : soup_(soup), onFace_(onFace), tree_(soup) {}

    double operator()(const Point3d& from, const Point3d& way) const {
        double nearest = std::numeric_limits<double>::infinity();
        tree_.along(
            from, way, [&nearest] { return nearest; },
            [&](std::uint32_t t) {
                const Point3d& a = soup_.positions[soup_.indices[3 * std::size_t{t}]];
                const Point3d& b = soup_.positions[soup_.indices[3 * std::size_t{t} + 1]];
                const Point3d& c = soup_.positions[soup_.indices[3 * std::size_t{t} + 2]];
                const Point3d n = cross(minus(b, a), minus(c, a));
                const double lean = dot(n, way);
                // Only surfaces the ray leaves the material through; the face itself is entered.
                if (!(lean > 1e-9 * std::sqrt(dot(n, n)))) {
                    return;
                }
                const double t1 = dot(n, minus(a, from)) / lean;
                if (t1 < (onFace_[t] != 0 ? 1e-3 : -1e-9) || t1 >= nearest) {
                    return;
                }
                const Point3d x = add(from, way, t1);
                const double least = -1e-9 * dot(n, n); // on a shared side both are hit
                if (dot(n, cross(minus(b, a), minus(x, a))) >= least &&
                    dot(n, cross(minus(c, b), minus(x, b))) >= least &&
                    dot(n, cross(minus(a, c), minus(x, c))) >= least) {
                    nearest = std::max(t1, 0.0);
                }
            });
        return nearest;
    }

private:
    const TriangleSoup& soup_;
    const std::vector<std::uint8_t>& onFace_;
    TriangleTree tree_;
};

} // namespace

Point2d TextureGround::unrolled(const Point3d& p) const {
    const Point3d from = minus(p, origin);
    const Point3d y = cross(out, x);
    if (radius <= 0.0) {
        return {dot(from, x), dot(from, y)};
    }
    return {dot(from, x), radius * std::atan2(dot(from, y), dot(from, out))};
}

Point3d TextureGround::inwards(const Point3d& p) const {
    if (radius <= 0.0) {
        return {-out.x, -out.y, -out.z};
    }
    const Point3d from = minus(p, origin);
    const Point3d off = add(from, x, -dot(from, x));
    const double length = std::sqrt(dot(off, off));
    if (!(length > 1e-12)) {
        return {0.0, 0.0, 0.0};
    }
    return add({0.0, 0.0, 0.0}, off, (outside ? -1.0 : 1.0) / length);
}

double textureFade(double scale) {
    return std::clamp(0.5 * scale, 1.0, 5.0);
}

TextureResult texturedMesh(TextureInput input, const StopAsked& stop) {
    TextureResult result;
    const auto givenUp = [&stop] { return stop && stop(); };
    const TextureGround& ground = input.ground;
    const RimDistance rim(rimOf(input.soup, input.onFace), input.fade);
    const auto beginning = [&](const Point3d& p) { // 0 at the edge of the face, 1 inside
        const double t = rim(p) / input.fade;
        return t * input.fade <= kOnEdge ? 0.0 : t * t * (3.0 - 2.0 * t);
    };

    RefineSpec spec;
    spec.map = [&](const Point3d& p) {
        const double part = beginning(p);
        return part <= 0.0 ? p
                           : add(p, ground.inwards(p),
                                 input.depth * part * textureAt(input.look, ground.unrolled(p)));
    };
    spec.length = input.spacing;
    spec.finest = input.spacing;
    spec.coarsest = std::max(0.25 * input.look.scale, input.spacing);
    spec.maxTriangles = input.maxTriangles;
    spec.only = input.onFace;
    spec.squareFirst = true;
    RefinedMesh fine = refineMesh(input.soup, spec, stop);
    if (fine.soup.indices.empty()) {
        return result;
    }
    if (fine.coarser) {
        result.smallestSpacing = fine.longest;
        return result;
    }

    std::vector<std::uint8_t> moves(fine.soup.positions.size(), 0);
    for (std::size_t i = 0; i < fine.soup.indices.size(); ++i) {
        if (fine.only[i / 3] != 0) {
            moves[fine.soup.indices[i]] = 1;
        }
    }
    const WallThickness wall(input.soup, input.onFace);
    double largest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < moves.size(); ++i) {
        if (i % 4096 == 0 && givenUp()) {
            return result;
        }
        if (moves[i] == 0) {
            continue;
        }
        Point3d& p = fine.soup.positions[i];
        const double part = beginning(p);
        if (part <= 0.0) {
            continue;
        }
        const Point3d way = ground.inwards(p);
        double thick = wall(p, way);
        if (ground.radius > 0.0 && ground.outside) {
            thick = std::min(thick, ground.radius); // the other side comes towards it
        }
        largest = std::min(largest, 0.5 * thick / part);
        p = add(p, way, input.depth * part * textureAt(input.look, ground.unrolled(p)));
    }
    if (input.depth > largest) {
        result.largestDepth = largest;
        return result;
    }
    result.soup = std::move(fine.soup);
    return result;
}

} // namespace fission::geo
