// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/analysis/vase_mode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace fission::analysis {

namespace {

constexpr int kHeights = 80;
/// Flatter than this (the upright part of the normal; 58 degrees from upright) a line of 0.4 mm
/// does not lie on the one below it any more.
constexpr double kFlat = 0.85;
constexpr double kLeastRoof = 1.0; ///< mm²: less is a corner of a triangle, not a roof
constexpr double kEnd = 0.01;      ///< mm at foot and top that belong to underside and top

struct Vec {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// The corners with the same place as one: every face brings its own.
std::vector<std::uint32_t> welded(const std::vector<geo::Point3f>& points) {
    std::map<std::tuple<float, float, float>, std::uint32_t> known;
    std::vector<std::uint32_t> numbers;
    numbers.reserve(points.size());
    for (const geo::Point3f& p : points) {
        numbers.push_back(
            known.emplace(std::tuple{p.x, p.y, p.z}, static_cast<std::uint32_t>(known.size()))
                .first->second);
    }
    return numbers;
}

/// The outlines on one height: pieces that share an edge of the mesh belong together.
class Slice {
public:
    using Edge = std::pair<std::uint32_t, std::uint32_t>;

    void add(const Edge& from, const Edge& to, double twiceArea) {
        const std::size_t a = root(numberOf(from));
        const std::size_t b = root(numberOf(to));
        if (a != b) {
            parent_[b] = a;
            area_[a] += area_[b];
        }
        area_[a] += twiceArea;
    }

    VaseModeProblem problem() {
        int outlines = 0;
        bool holes = false;
        for (std::size_t i = 0; i < parent_.size(); ++i) {
            if (root(i) == i) {
                ++outlines;
                holes = holes || area_[i] < 0.0;
            }
        }
        return outlines < 2 ? VaseModeProblem::none
               : holes      ? VaseModeProblem::inside
                            : VaseModeProblem::islands;
    }

private:
    std::size_t numberOf(const Edge& edge) {
        const auto [found, fresh] = numbers_.emplace(edge, parent_.size());
        if (fresh) {
            parent_.push_back(parent_.size());
            area_.push_back(0.0);
        }
        return found->second;
    }
    std::size_t root(std::size_t i) {
        while (parent_[i] != i) {
            parent_[i] = parent_[parent_[i]];
            i = parent_[i];
        }
        return i;
    }

    std::map<Edge, std::size_t> numbers_;
    std::vector<std::size_t> parent_;
    std::vector<double> area_; ///< Twice the area round which the outline goes; a hole: negative.
};

} // namespace

VaseModeReport checkVaseMode(const geo::TriangleMesh& mesh) {
    if (mesh.empty()) {
        return {};
    }
    double low = std::numeric_limits<double>::max();
    double high = std::numeric_limits<double>::lowest();
    for (const geo::Point3f& p : mesh.positions) {
        low = std::min(low, static_cast<double>(p.z));
        high = std::max(high, static_cast<double>(p.z));
    }
    const std::vector<std::uint32_t> numbers = welded(mesh.positions);
    const double step = (high - low) / kHeights;
    std::vector<Slice> slices(kHeights);
    double roof = 0.0;
    double roofAt = high;

    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        std::array<Vec, 3> p;
        std::array<std::uint32_t, 3> n{};
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t index = mesh.indices[3 * t + k];
            const geo::Point3f& at = mesh.positions[index];
            p[k] = {at.x, at.y, at.z};
            n[k] = numbers[index];
        }
        const Vec u{p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z};
        const Vec v{p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z};
        const Vec out{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const double size = std::sqrt(out.x * out.x + out.y * out.y + out.z * out.z);
        const double bottom = std::min({p[0].z, p[1].z, p[2].z});
        const double top = std::max({p[0].z, p[1].z, p[2].z});
        if (std::abs(out.z) > kFlat * size && top > low + kEnd && bottom < high - kEnd) {
            roof += size / 2.0;
            roofAt = std::min(roofAt, bottom);
        }
        // Height i is in the middle of step i. A corner on it counts as above: every outline
        // closes.
        const int first = std::max(0, static_cast<int>(std::floor((bottom - low) / step - 0.5)));
        const int last =
            std::min(kHeights - 1, static_cast<int>(std::ceil((top - low) / step - 0.5)));
        for (int i = first; i <= last; ++i) {
            const double z = low + (i + 0.5) * step;
            std::array<Vec, 2> ends;
            std::array<Slice::Edge, 2> edges;
            std::size_t met = 0;
            for (std::size_t k = 0; k < 3; ++k) {
                const std::size_t next = (k + 1) % 3;
                if ((p[k].z >= z) == (p[next].z >= z)) {
                    continue;
                }
                const double part = (z - p[k].z) / (p[next].z - p[k].z);
                ends[met] = {p[k].x + part * (p[next].x - p[k].x),
                             p[k].y + part * (p[next].y - p[k].y), z};
                edges[met] = std::minmax(n[k], n[next]);
                ++met;
            }
            if (met != 2) {
                continue;
            }
            // Round the body with the body at the left.
            const double along = -out.y * (ends[1].x - ends[0].x) + out.x * (ends[1].y - ends[0].y);
            const double area = ends[0].x * ends[1].y - ends[1].x * ends[0].y;
            slices[static_cast<std::size_t>(i)].add(edges[0], edges[1],
                                                    along >= 0.0 ? area : -area);
        }
    }

    for (int i = 0; i < kHeights; ++i) {
        const double height = (i + 0.5) * step;
        if (const auto problem = slices[static_cast<std::size_t>(i)].problem();
            problem != VaseModeProblem::none) {
            return {problem, height};
        }
    }
    if (roof > kLeastRoof) {
        return {VaseModeProblem::flatRoof, roofAt - low};
    }
    return {};
}

} // namespace fission::analysis
