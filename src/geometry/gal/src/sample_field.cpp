// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/field.h"

#include "parallel.h"

namespace fission::geo {

namespace {

constexpr std::size_t kBlock = 32; // cells; one piece of work for a thread

class Sampler {
public:
    Sampler(const Field& field, const FieldGrid& grid, std::vector<float>& out)
        : grid_(grid), probe_(field.probe()), steady_(field.steady()), out_(out),
          // The longest way between neighbours: along an axis, or to the middle of a cell.
          reach_(std::max({grid.spacing.x, grid.spacing.y, grid.spacing.z,
                           std::hypot(grid.spacing.x, grid.spacing.y, grid.spacing.z) / 2.0})) {}

    void block(std::size_t number) {
        const std::size_t bx = (grid_.nx + kBlock - 1) / kBlock;
        const std::size_t by = (grid_.ny + kBlock - 1) / kBlock;
        const std::size_t x = number % bx * kBlock;
        const std::size_t y = number / bx % by * kBlock;
        const std::size_t z = number / bx / by * kBlock;
        probe_->forget(); // the values must not depend on which thread did which block before
        part({x, y, z}, {std::min(x + kBlock, grid_.nx), std::min(y + kBlock, grid_.ny),
                         std::min(z + kBlock, grid_.nz)});
    }

private:
    struct Place {
        std::size_t x, y, z;
    };

    Point3d point(double x, double y, double z) const {
        return {grid_.origin.x + x * grid_.spacing.x, grid_.origin.y + y * grid_.spacing.y,
                grid_.origin.z + z * grid_.spacing.z};
    }

    // The points from `a` up to, not including, `b`, of both grids.
    void part(const Place& a, const Place& b) {
        const std::size_t size = std::max({b.x - a.x, b.y - a.y, b.z - a.z});
        if (steady_ && size > 1) {
            // They fill the box from a - 1/2 to b - 1.
            const auto middle = [](std::size_t from, std::size_t to) {
                return (static_cast<double>(from + to) - 1.5) / 2.0;
            };
            const auto half = [](std::size_t from, std::size_t to, double spacing) {
                return (static_cast<double>(to - from) - 0.5) / 2.0 * spacing;
            };
            const double value =
                probe_->at(point(middle(a.x, b.x), middle(a.y, b.y), middle(a.z, b.z)));
            const double radius =
                std::hypot(half(a.x, b.x, grid_.spacing.x), half(a.y, b.y, grid_.spacing.y),
                           half(a.z, b.z, grid_.spacing.z));
            if (std::abs(value) > 1.0001 * (radius + reach_)) {
                fill(a, b, static_cast<float>(value));
                return;
            }
        }
        if (size <= 2 || !steady_) {
            for (std::size_t z = a.z; z < b.z; ++z) {
                for (std::size_t y = a.y; y < b.y; ++y) {
                    for (std::size_t x = a.x; x < b.x; ++x) {
                        const auto at = [&](double shift) {
                            return static_cast<float>(probe_->at(point(
                                static_cast<double>(x) - shift, static_cast<double>(y) - shift,
                                static_cast<double>(z) - shift)));
                        };
                        out_[grid_.index(x, y, z, true)] = at(0.5);
                        out_[grid_.index(x, y, z, false)] = at(0.0);
                    }
                }
            }
            return;
        }
        const auto halves = [](std::size_t from, std::size_t to) {
            return std::array<std::size_t, 3>{from, from + (to - from + 1) / 2, to};
        };
        const auto xs = halves(a.x, b.x);
        const auto ys = halves(a.y, b.y);
        const auto zs = halves(a.z, b.z);
        for (std::size_t c = 0; c < 8; ++c) {
            const std::size_t i = c & 1U;
            const std::size_t j = c >> 1U & 1U;
            const std::size_t k = c >> 2U;
            const Place from{xs[i], ys[j], zs[k]};
            const Place to{xs[i + 1], ys[j + 1], zs[k + 1]};
            if (from.x < to.x && from.y < to.y && from.z < to.z) {
                part(from, to);
            }
        }
    }

    void fill(const Place& a, const Place& b, float value) {
        for (std::size_t z = a.z; z < b.z; ++z) {
            for (std::size_t y = a.y; y < b.y; ++y) {
                const auto from =
                    out_.begin() + static_cast<std::ptrdiff_t>(grid_.index(a.x, y, z, false));
                std::fill(from, from + static_cast<std::ptrdiff_t>(2 * (b.x - a.x)), value);
            }
        }
    }

    const FieldGrid& grid_;
    std::unique_ptr<FieldProbe> probe_;
    bool steady_;
    std::vector<float>& out_;
    double reach_;
};

} // namespace

double fieldCell(const Bounds& box, const FieldDetail& detail) {
    const double size =
        std::max({box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z});
    if (!(size > 0.0) || !std::isfinite(size) || !(detail.nozzle > 0.0) ||
        !(detail.softness >= 0.0) || !(detail.fineness > 0.0)) {
        throw GeometryError(GeometryErrorCode::invalidInput, "field: no cell size for this");
    }
    double wanted = detail.nozzle / 2.0;
    if (detail.softness > 0.0) {
        wanted = std::min(wanted, detail.softness / 3.0);
    }
    return std::max(size / 256.0, wanted) * detail.fineness * (detail.draft ? 4.0 : 1.0);
}

std::vector<float> sampleField(const Field& field, const FieldGrid& grid, unsigned threads,
                               const StopAsked& stop) {
    std::vector<float> out(static_cast<std::size_t>(grid.points()));
    const auto blocks = [](std::size_t n) { return (n + kBlock - 1) / kBlock; };
    const std::size_t count = blocks(grid.nx) * blocks(grid.ny) * blocks(grid.nz);
    threads = threadsFor(threads);
    std::vector<std::unique_ptr<Sampler>> samplers;
    for (unsigned i = 0; i < threads; ++i) {
        samplers.push_back(std::make_unique<Sampler>(field, grid, out));
    }
    if (!inParallel(count, threads, stop,
                    [&](unsigned who, std::size_t i) { samplers[who]->block(i); })) {
        return {};
    }
    return out;
}

} // namespace fission::geo
