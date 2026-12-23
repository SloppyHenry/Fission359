// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Throw-away measurement for docs/spikes/weich-verschmelzen.md: where the time goes between the
// values of a distance field and a finished Manifold body, with Manifold's LevelSet and with an
// extraction of our own that only visits the cells at the surface.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
#include <vector>

#include <manifold/manifold.h>

#include "fission/geo/field.h"

using namespace fission::geo;
using Clock = std::chrono::steady_clock;

namespace {

double since(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

struct Mesh {
    std::vector<Point3d> points;
    std::vector<std::uint32_t> corners;
};

// Marching tetrahedra on the body-centred grid, like LevelSet: points next to the surface are
// pulled onto it, so that no tiny triangles appear.
class Extraction {
public:
    Extraction(const FieldGrid& grid, const std::vector<float>& values) : g(grid), v(values) {}

    Mesh run() {
        for (std::size_t z = 0; z + 1 < g.nz; ++z) {
            for (std::size_t y = 0; y + 1 < g.ny; ++y) {
                for (std::size_t x = 0; x + 1 < g.nx; ++x) {
                    cell(x, y, z);
                }
            }
        }
        return std::move(out);
    }

private:
    using Id = std::uint64_t; // number of a point of the grid

    struct Place {
        std::size_t x, y, z;
        bool shifted;
    };
    Place place(Id id) const {
        const Id n = id / 2;
        return {n % g.nx, n / g.nx % g.ny, n / g.nx / g.ny, (id & 1) != 0};
    }
    Point3d at(Id id) const {
        const Place p = place(id);
        const double s = p.shifted ? 0.5 : 0.0;
        return {g.origin.x + (static_cast<double>(p.x) - s) * g.spacing.x,
                g.origin.y + (static_cast<double>(p.y) - s) * g.spacing.y,
                g.origin.z + (static_cast<double>(p.z) - s) * g.spacing.z};
    }
    bool in(Id id) const { return v[id] < 0.0F; }

    // The middle of a cell and its three neighbours after it; four tetrahedra at each shared face.
    void cell(std::size_t x, std::size_t y, std::size_t z) {
        const Id here = g.index(x + 1, y + 1, z + 1, true);
        const std::array<std::size_t, 3> i{x, y, z};
        const std::array<std::size_t, 3> n{g.nx, g.ny, g.nz};
        for (std::size_t a = 0; a < 3; ++a) {
            if (i[a] + 2 >= n[a]) {
                continue;
            }
            std::array<std::size_t, 3> c{x + 1, y + 1, z + 1};
            c[a] += 1;
            const Id next = g.index(c[0], c[1], c[2], true);
            std::array<Id, 4> ring{};
            const std::size_t b = (a + 1) % 3;
            const std::size_t d = (a + 2) % 3;
            for (std::size_t k = 0; k < 4; ++k) {
                std::array<std::size_t, 3> e{x, y, z};
                e[a] += 1;
                e[b] += k == 1 || k == 2 ? 1 : 0;
                e[d] += k >= 2 ? 1 : 0;
                ring[k] = g.index(e[0], e[1], e[2], false);
            }
            const bool s = in(here);
            if (in(next) == s && in(ring[0]) == s && in(ring[1]) == s && in(ring[2]) == s &&
                in(ring[3]) == s) {
                continue;
            }
            for (std::size_t k = 0; k < 4; ++k) {
                tetrahedron({here, next, ring[k], ring[(k + 1) % 4]});
            }
        }
    }

    // Corners 1, 2, 3 run counter-clockwise seen from the far side of corner 0.
    void tetrahedron(const std::array<Id, 4>& t) {
        std::array<Id, 4> inner{};
        std::array<Id, 4> outer{};
        int ins = 0;
        int outs = 0;
        int swaps = 0;
        for (const Id id : t) {
            if (in(id)) {
                inner[static_cast<std::size_t>(ins++)] = id;
                swaps += outs;
            } else {
                outer[static_cast<std::size_t>(outs++)] = id;
            }
        }
        const bool odd = swaps % 2 != 0;
        if (ins == 1) {
            triangle(cross(inner[0], outer[0]), cross(inner[0], outer[1]), cross(inner[0], outer[2]),
                     odd);
        } else if (ins == 3) {
            triangle(cross(inner[0], outer[0]), cross(inner[2], outer[0]), cross(inner[1], outer[0]),
                     !odd);
        } else if (ins == 2) {
            const std::uint32_t p = cross(inner[0], outer[0]);
            const std::uint32_t q = cross(inner[0], outer[1]);
            const std::uint32_t r = cross(inner[1], outer[1]);
            const std::uint32_t s = cross(inner[1], outer[0]);
            triangle(p, q, r, odd);
            triangle(p, r, s, odd);
        }
    }

    void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c, bool turned) {
        if (a == b || b == c || c == a) {
            return;
        }
        if (turned) {
            std::swap(b, c);
        }
        out.corners.insert(out.corners.end(), {a, b, c});
    }

    Point3d between(Id a, Id b) const {
        const double t = v[a] / (static_cast<double>(v[a]) - v[b]);
        const Point3d p = at(a);
        const Point3d q = at(b);
        return {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t};
    }

    std::uint32_t point(const Point3d& p) {
        out.points.push_back(p);
        return static_cast<std::uint32_t>(out.points.size() - 1);
    }

    // The point of the mesh a point of the grid is pulled onto; -1: it stays.
    std::int64_t pulled(Id id) {
        const auto [found, fresh] = moved.try_emplace(id, -1);
        if (!fresh) {
            return found->second;
        }
        const Place p = place(id);
        double best = 0.25;
        Id to = id;
        const auto look = [&](std::int64_t dx, std::int64_t dy, std::int64_t dz, bool shifted) {
            const auto x = static_cast<std::int64_t>(p.x) + dx;
            const auto y = static_cast<std::int64_t>(p.y) + dy;
            const auto z = static_cast<std::int64_t>(p.z) + dz;
            if (x < 0 || y < 0 || z < 0 || x >= static_cast<std::int64_t>(g.nx) ||
                y >= static_cast<std::int64_t>(g.ny) || z >= static_cast<std::int64_t>(g.nz)) {
                return;
            }
            const Id other = g.index(static_cast<std::size_t>(x), static_cast<std::size_t>(y),
                                     static_cast<std::size_t>(z), shifted);
            if (in(other) != in(id)) {
                const double t = v[id] / (static_cast<double>(v[id]) - v[other]);
                if (t < best) {
                    best = t;
                    to = other;
                }
            }
        };
        for (const std::int64_t s : {-1, 1}) {
            look(s, 0, 0, p.shifted);
            look(0, s, 0, p.shifted);
            look(0, 0, s, p.shifted);
        }
        const std::int64_t one = p.shifted ? -1 : 1;
        for (int c = 0; c < 8; ++c) {
            look((c & 1) * one, (c >> 1 & 1) * one, (c >> 2) * one, !p.shifted);
        }
        if (to != id) {
            found->second = point(between(id, to));
        }
        return moved[id];
    }

    std::uint32_t cross(Id a, Id b) {
        if (b < a) {
            std::swap(a, b);
        }
        for (const Id id : {a, b}) {
            if (const std::int64_t to = pulled(id); to >= 0) {
                return static_cast<std::uint32_t>(to);
            }
        }
        const auto [found, fresh] = cut.try_emplace(a * 0x100000000ULL + b, 0U);
        if (fresh) {
            found->second = point(between(a, b));
        }
        return found->second;
    }

    const FieldGrid& g;
    const std::vector<float>& v;
    std::unordered_map<Id, std::int64_t> moved;
    std::unordered_map<std::uint64_t, std::uint32_t> cut;
    Mesh out;
};

} // namespace

int main() {
    const FieldPtr star = primitiveField(StarSpec{8, 35.0, 17.5, 6.0}, {});
    const FieldPtr ball = primitiveField(SphereSpec{10}, {0, 0, -4});
    const FieldPtr field = smoothUnion({star, ball}, 4);
    const Bounds box = field->bounds();
    for (const double cells : {64.0, 128.0, 256.0}) {
        const double h = (box.max.x - box.min.x) / cells;
        const auto n = [h](double from, double to) {
            return static_cast<std::size_t>(std::ceil((to - from) / h)) + 4;
        };
        const FieldGrid grid{{box.min.x - 1.5 * h, box.min.y - 1.5 * h, box.min.z - 1.5 * h},
                             {h, h, h},
                             n(box.min.x, box.max.x),
                             n(box.min.y, box.max.y),
                             n(box.min.z, box.max.z)};
        auto start = Clock::now();
        const auto values = sampleField(*field, grid);
        const double sampled = since(start);

        // LevelSet: the time until the last value is asked for, and the rest.
        std::size_t asked = 0;
        Clock::time_point last;
        const auto end = [&](double o, std::size_t c) { return o + h * static_cast<double>(c - 1); };
        start = Clock::now();
        const auto body = manifold::Manifold::LevelSet(
            [&](manifold::vec3 p) {
                if (++asked % 1024 == 0) {
                    last = Clock::now();
                }
                const auto half = [h](double a, double o) {
                    return static_cast<std::int64_t>(std::lround((a - o) / h * 2.0));
                };
                const auto i = half(p.x, grid.origin.x);
                const auto j = half(p.y, grid.origin.y);
                const auto k = half(p.z, grid.origin.z);
                const auto at = [](std::int64_t c) { return static_cast<std::size_t>((c + 1) / 2); };
                if (i < -1 || j < -1 || k < -1 || at(i) >= grid.nx || at(j) >= grid.ny ||
                    at(k) >= grid.nz) {
                    return -1.0; // LevelSet also asks beside its grid
                }
                return -static_cast<double>(values[grid.index(at(i), at(j), at(k), (i & 1) != 0)]);
            },
            {{grid.origin.x, grid.origin.y, grid.origin.z},
             {end(grid.origin.x, grid.nx), end(grid.origin.y, grid.ny), end(grid.origin.z, grid.nz)}},
            h * (1.0 - 1e-7), 0, -1, false);
        const std::size_t count = body.NumTri();
        const double whole = since(start);
        const double asking = std::chrono::duration<double, std::milli>(last - start).count();
        std::printf("%3.0f cells: field %4.0f ms | LevelSet %5.0f ms, of it asking %zu values %4.0f "
                    "ms; %zu triangles, volume %.2f\n",
                    cells, sampled, whole, asked, asking, count, body.Volume());

        start = Clock::now();
        const Mesh mesh = Extraction(grid, values).run();
        const double extracted = since(start);
        start = Clock::now();
        manifold::MeshGL64 gl;
        gl.numProp = 3;
        for (const Point3d& p : mesh.points) {
            gl.vertProperties.insert(gl.vertProperties.end(), {p.x, p.y, p.z});
        }
        gl.triVerts.assign(mesh.corners.begin(), mesh.corners.end());
        const manifold::Manifold own(gl);
        const std::size_t ownCount = own.NumTri();
        const double built = since(start);
        start = Clock::now();
        const auto simpler = own.Simplify(0.002);
        const std::size_t few = simpler.NumTri();
        const double simplified = since(start);
        std::printf("           own extraction %4.0f ms + Manifold %4.0f ms; %zu triangles, volume "
                    "%.2f, status %d | simplified to 0.002 mm %4.0f ms, %zu triangles\n",
                    extracted, built, ownCount, own.Volume(), static_cast<int>(own.Status()),
                    simplified, few);
    }
    return 0;
}
