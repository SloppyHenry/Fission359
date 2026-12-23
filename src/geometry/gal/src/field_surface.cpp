// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The surface of a sampled field: marching tetrahedra (Doi and Koide 1991) on a body-centred cubic
// grid (Chan and Purisima 1998). Two neighbouring cells of the grid share a face; the middles of
// both cells and each side of that face make one tetrahedron, and these fill the space without
// gaps.
//
// The surface is closed by the way it is made. A point is inside when its value is below 0 and
// outside otherwise, 0 included, so there is no third case. Every edge of the grid between inside
// and outside carries exactly one corner of the mesh, kept a little away from both ends: no two
// corners fall together and no triangle loses its area. In a tetrahedron the inside and the outside
// corners can be parted in one way only, and two tetrahedra with a common face cut it along the
// same line.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/field.h"

#include "parallel.h"

namespace fission::geo {

namespace {

// Share of an edge a corner stays away from the points of the grid. It moves the surface by at most
// this part of a cell.
constexpr double kEnd = 1e-3;

// Edges that belong to one place of the grid: along x, y and z from the point itself, the same from
// the shifted point, and from the shifted point to the eight points around it.
constexpr std::size_t kEdges = 14;

struct Place {
    std::size_t x;
    std::size_t y;
    std::size_t z;
    bool shifted;
};

// The corners on the edges that start in one layer of the grid.
struct Layer {
    std::vector<std::uint32_t> edges; // see `place`, ascending
    std::vector<Point3d> points;
};

class Surface {
public:
    Surface(const FieldGrid& grid, const std::vector<float>& values)
        : g_(grid), v_(values), layers_(grid.nz), first_(grid.nz + 1) {}

    void findCorners(std::size_t z) {
        Layer& layer = layers_[z];
        for (std::size_t y = 0; y < g_.ny; ++y) {
            for (std::size_t x = 0; x < g_.nx; ++x) {
                const Place plain{x, y, z, false};
                const Place middle{x, y, z, true};
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    along(layer, plain, axis, axis);
                }
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    along(layer, middle, axis, 3 + axis);
                }
                for (std::size_t c = 0; c < 8; ++c) {
                    // The points around the shifted one: one before it or at the same place.
                    const std::size_t bx = c & 1U;
                    const std::size_t by = c >> 1U & 1U;
                    const std::size_t bz = c >> 2U;
                    if (x + bx > 0 && y + by > 0 && z + bz > 0) {
                        corner(layer, middle, {x + bx - 1, y + by - 1, z + bz - 1, false}, 6 + c);
                    }
                }
            }
        }
    }

    // Numbers the corners of all layers one after the other; how many there are.
    std::size_t number() {
        for (std::size_t z = 0; z < g_.nz; ++z) {
            first_[z + 1] = first_[z] + layers_[z].points.size();
        }
        return first_.back();
    }

    std::vector<Point3d> points() const {
        std::vector<Point3d> all;
        all.reserve(first_.back());
        for (const Layer& layer : layers_) {
            all.insert(all.end(), layer.points.begin(), layer.points.end());
        }
        return all;
    }

    // Makes the triangles of one layer of cells.
    class Cutter {
    public:
        explicit Cutter(const Surface& surface) : s_(surface) {}

        // The triangles in the cells between the layers z and z + 1 of the plain grid.
        std::vector<std::uint32_t> triangles(std::size_t z) {
            for (std::size_t y = 0; y + 1 < s_.g_.ny; ++y) {
                for (std::size_t x = 0; x + 1 < s_.g_.nx; ++x) {
                    cell({x, y, z});
                }
            }
            return std::move(out_);
        }

    private:
        void cell(const std::array<std::size_t, 3>& i) {
            const std::array<std::size_t, 3> n{s_.g_.nx, s_.g_.ny, s_.g_.nz};
            const Place here{i[0] + 1, i[1] + 1, i[2] + 1, true};
            for (std::size_t a = 0; a < 3; ++a) {
                if (i[a] + 2 >= n[a]) {
                    continue;
                }
                std::array<std::size_t, 3> to{here.x, here.y, here.z};
                ++to[a];
                const Place next{to[0], to[1], to[2], true};
                // The corners of the face between the two cells, one after the other around it.
                std::array<Place, 4> ring{};
                for (std::size_t k = 0; k < 4; ++k) {
                    std::array<std::size_t, 3> c = i;
                    ++c[a];
                    c[(a + 1) % 3] += k == 1 || k == 2 ? 1 : 0;
                    c[(a + 2) % 3] += k >= 2 ? 1 : 0;
                    ring[k] = {c[0], c[1], c[2], false};
                }
                const bool side = s_.inside(here);
                if (s_.inside(next) == side && std::ranges::all_of(ring, [&](const Place& p) {
                        return s_.inside(p) == side;
                    })) {
                    continue;
                }
                for (std::size_t k = 0; k < 4; ++k) {
                    tetrahedron({here, next, ring[k], ring[(k + 1) % 4]});
                }
            }
        }

        void tetrahedron(const std::array<Place, 4>& corners) {
            std::array<Place, 4> in{};
            std::array<Place, 4> out{};
            std::size_t ins = 0;
            std::size_t outs = 0;
            std::size_t swaps = 0; // it takes to bring the inside ones to the front
            for (const Place& p : corners) {
                if (s_.inside(p)) {
                    in[ins++] = p;
                    swaps += outs;
                } else {
                    out[outs++] = p;
                }
            }
            const bool odd = swaps % 2 != 0;
            if (ins == 1) {
                triangle(on(in[0], out[0]), on(in[0], out[1]), on(in[0], out[2]), odd);
            } else if (ins == 3) {
                triangle(on(in[0], out[0]), on(in[1], out[0]), on(in[2], out[0]), odd);
            } else if (ins == 2) {
                const std::uint32_t a = on(in[0], out[0]);
                const std::uint32_t b = on(in[0], out[1]);
                const std::uint32_t c = on(in[1], out[1]);
                const std::uint32_t d = on(in[1], out[0]);
                triangle(a, b, c, odd);
                triangle(a, c, d, odd);
            }
        }

        void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c, bool turned) {
            out_.insert(out_.end(), {a, turned ? c : b, turned ? b : c});
        }

        // The number of the corner on the edge between two points of the grid.
        std::uint32_t on(const Place& p, const Place& q) const {
            const Place* from = &p;
            const Place* to = &q;
            std::size_t edge = 0;
            if (p.shifted == q.shifted) {
                if (q.x < p.x || q.y < p.y || q.z < p.z) {
                    std::swap(from, to);
                }
                edge = (to->x > from->x ? 0U : to->y > from->y ? 1U : 2U) + (p.shifted ? 3U : 0U);
            } else {
                if (q.shifted) {
                    std::swap(from, to);
                }
                edge = 6 + (to->x + 1 - from->x) + 2 * (to->y + 1 - from->y) +
                       4 * (to->z + 1 - from->z);
            }
            const std::vector<std::uint32_t>& edges = s_.layers_[from->z].edges;
            const auto found = std::ranges::lower_bound(
                edges, static_cast<std::uint32_t>(s_.place(from->x, from->y, edge)));
            return static_cast<std::uint32_t>(s_.first_[from->z] +
                                              static_cast<std::size_t>(found - edges.begin()));
        }

        const Surface& s_;
        std::vector<std::uint32_t> out_;
    };

private:
    bool inside(const Place& p) const { return value(p) < 0.0F; }
    float value(const Place& p) const { return v_[g_.index(p.x, p.y, p.z, p.shifted)]; }
    std::size_t place(std::size_t x, std::size_t y, std::size_t edge) const {
        return (y * g_.nx + x) * kEdges + edge;
    }
    Point3d position(const Place& p) const {
        const double half = p.shifted ? 0.5 : 0.0;
        return {g_.origin.x + (static_cast<double>(p.x) - half) * g_.spacing.x,
                g_.origin.y + (static_cast<double>(p.y) - half) * g_.spacing.y,
                g_.origin.z + (static_cast<double>(p.z) - half) * g_.spacing.z};
    }

    void along(Layer& layer, const Place& from, std::size_t axis, std::size_t edge) const {
        const Place to{from.x + (axis == 0 ? 1 : 0), from.y + (axis == 1 ? 1 : 0),
                       from.z + (axis == 2 ? 1 : 0), from.shifted};
        if (to.x < g_.nx && to.y < g_.ny && to.z < g_.nz) {
            corner(layer, from, to, edge);
        }
    }

    void corner(Layer& layer, const Place& from, const Place& to, std::size_t edge) const {
        const double a = value(from);
        const double b = value(to);
        if ((a < 0.0) == (b < 0.0)) {
            return;
        }
        const double t = std::clamp(a / (a - b), kEnd, 1.0 - kEnd);
        const Point3d p = position(from);
        const Point3d q = position(to);
        layer.edges.push_back(static_cast<std::uint32_t>(place(from.x, from.y, edge)));
        layer.points.push_back(
            {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t});
    }

    const FieldGrid& g_;
    const std::vector<float>& v_;
    std::vector<Layer> layers_;
    std::vector<std::size_t> first_; // number of the first corner of each layer
};

// Whether a point at the rim of the grid is inside: the surface would be cut open there. The first
// shifted points lie outside the cells, the second ones in the first cells.
bool reachesRim(const FieldGrid& g, const std::vector<float>& values) {
    const auto rim = [](std::size_t i, std::size_t n) { return i < 2 || i + 1 >= n; };
    for (std::size_t z = 0; z < g.nz; ++z) {
        for (std::size_t y = 0; y < g.ny; ++y) {
            const bool all = rim(z, g.nz) || rim(y, g.ny);
            for (std::size_t x = 0; x < g.nx; ++x) {
                if (!all && x == 2) {
                    x = g.nx - 1; // nothing but the two ends of this row
                }
                const bool plain =
                    x == 0 || y == 0 || z == 0 || x + 1 == g.nx || y + 1 == g.ny || z + 1 == g.nz;
                if ((plain && values[g.index(x, y, z, false)] < 0.0F) ||
                    values[g.index(x, y, z, true)] < 0.0F) {
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace

FieldSurface fieldSurface(const FieldGrid& grid, const std::vector<float>& values,
                          std::size_t maxTriangles, unsigned threads, const StopAsked& stop) {
    if (grid.nx < 3 || grid.ny < 3 || grid.nz < 3 || values.size() != grid.points() ||
        std::ranges::any_of(values, [](float value) { return std::isnan(value); })) {
        throw GeometryError(GeometryErrorCode::invalidInput, "field: the grid is not usable");
    }
    if (reachesRim(grid, values)) {
        throw GeometryError(GeometryErrorCode::kernelFailure, "field: the grid cuts the body off");
    }
    threads = threadsFor(threads);
    FieldSurface out;
    Surface surface(grid, values);
    if (!inParallel(grid.nz, threads, stop,
                    [&](unsigned, std::size_t z) { surface.findCorners(z); })) {
        out.stopped = true;
        return out;
    }
    // A closed surface has about two triangles for each corner.
    out.triangles = 2 * surface.number();
    if (out.triangles > maxTriangles) {
        return out;
    }
    std::vector<std::vector<std::uint32_t>> found(grid.nz - 1);
    if (!inParallel(found.size(), threads, stop, [&](unsigned, std::size_t z) {
            found[z] = Surface::Cutter(surface).triangles(z);
        })) {
        out.stopped = true;
        return out;
    }
    out.soup.positions = surface.points();
    out.soup.indices.reserve(std::accumulate(
        found.begin(), found.end(), std::size_t{0},
        [](std::size_t sum, const std::vector<std::uint32_t>& part) { return sum + part.size(); }));
    for (const std::vector<std::uint32_t>& part : found) {
        out.soup.indices.insert(out.soup.indices.end(), part.begin(), part.end());
    }
    out.triangles = out.soup.indices.size() / 3;
    return out;
}

} // namespace fission::geo
