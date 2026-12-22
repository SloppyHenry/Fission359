// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// A tree of boxes over the triangles of a mesh, for the questions "where does it cut itself"
// (AP-4.3), "how far away is it" (AP-4.2) and "how thick is the wall here" (AP-4.7d). Private to
// this library.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <vector>

#include "fission/geo/mesh.h"

namespace fission::geo {

constexpr std::size_t kTreeLeaf = 4;

struct Box {
    double low[3] = {std::numeric_limits<double>::infinity(),
                     std::numeric_limits<double>::infinity(),
                     std::numeric_limits<double>::infinity()};
    double high[3] = {-std::numeric_limits<double>::infinity(),
                      -std::numeric_limits<double>::infinity(),
                      -std::numeric_limits<double>::infinity()};

    void take(const Point3d& p) {
        const double v[3] = {p.x, p.y, p.z};
        for (int i = 0; i < 3; ++i) {
            low[i] = std::min(low[i], v[i]);
            high[i] = std::max(high[i], v[i]);
        }
    }
    void take(const Box& other) {
        for (int i = 0; i < 3; ++i) {
            low[i] = std::min(low[i], other.low[i]);
            high[i] = std::max(high[i], other.high[i]);
        }
    }
    bool meets(const Box& other) const {
        return low[0] <= other.high[0] && other.low[0] <= high[0] && low[1] <= other.high[1] &&
               other.low[1] <= high[1] && low[2] <= other.high[2] && other.low[2] <= high[2];
    }
};

struct TreeNode {
    Box box;
    std::uint32_t first = 0;
    std::uint32_t last = 0;
    std::uint32_t right = 0; // the left child follows its parent; 0: a leaf
};

/// The triangles of a mesh, sorted into nested boxes.
class TriangleTree {
public:
    explicit TriangleTree(const TriangleSoup& soup) : order_(soup.indices.size() / 3) {
        std::iota(order_.begin(), order_.end(), 0U);
        boxes_.resize(order_.size());
        middles_.resize(order_.size());
        for (std::size_t t = 0; t < order_.size(); ++t) {
            for (std::size_t k = 0; k < 3; ++k) {
                boxes_[t].take(soup.positions[soup.indices[3 * t + k]]);
            }
            for (std::size_t i = 0; i < 3; ++i) {
                middles_[t][i] = 0.5 * (boxes_[t].low[i] + boxes_[t].high[i]);
            }
        }
        nodes_.reserve(order_.size());
        if (!order_.empty()) {
            build(0, static_cast<std::uint32_t>(order_.size()));
        }
    }

    std::size_t size() const { return order_.size(); }
    const std::vector<TreeNode>& nodes() const { return nodes_; }
    std::uint32_t triangle(std::size_t place) const { return order_[place]; }

    // Calls `see(other)` for every triangle after `place` whose box meets the one there, until it
    // says true.
    template <typename See> bool meeting(std::uint32_t place, const See& see) const {
        const Box& mine = boxes_[order_[place]];
        std::array<std::uint32_t, 64> waiting{};
        std::size_t count = 0;
        waiting[count++] = 0;
        while (count > 0) {
            const std::uint32_t at = waiting[--count];
            const TreeNode& node = nodes_[at];
            if (node.last <= place + 1 || !node.box.meets(mine)) {
                continue;
            }
            if (node.right != 0) {
                waiting[count++] = node.right;
                waiting[count++] = at + 1;
                continue;
            }
            for (std::uint32_t i = std::max(node.first, place + 1); i < node.last; ++i) {
                if (boxes_[order_[i]].meets(mine) && see(order_[i])) {
                    return true;
                }
            }
        }
        return false;
    }

    /// Calls `see(triangle)` for every triangle whose box the ray from `from` along `way` meets
    /// nearer than `nearest()`, which may shrink meanwhile.
    template <typename See, typename Nearest>
    void along(const Point3d& from, const Point3d& way, const Nearest& nearest,
               const See& see) const {
        if (nodes_.empty()) {
            return;
        }
        const double start[3] = {from.x, from.y, from.z};
        const double over[3] = {1.0 / way.x, 1.0 / way.y, 1.0 / way.z}; // infinite is right
        const auto hits = [&](const Box& box) {
            double enter = 0.0;
            double leave = nearest();
            for (int i = 0; i < 3; ++i) {
                if (std::isinf(over[i])) {
                    if (start[i] < box.low[i] || start[i] > box.high[i]) {
                        return false;
                    }
                    continue;
                }
                const double a = (box.low[i] - start[i]) * over[i];
                const double b = (box.high[i] - start[i]) * over[i];
                enter = std::max(enter, std::min(a, b));
                leave = std::min(leave, std::max(a, b));
            }
            return enter <= leave + 1e-9;
        };
        std::array<std::uint32_t, 64> waiting{};
        std::size_t count = 0;
        waiting[count++] = 0;
        while (count > 0) {
            const std::uint32_t at = waiting[--count];
            const TreeNode& node = nodes_[at];
            if (!hits(node.box)) {
                continue;
            }
            if (node.right != 0) {
                waiting[count++] = node.right;
                waiting[count++] = at + 1;
                continue;
            }
            for (std::uint32_t i = node.first; i < node.last; ++i) {
                see(order_[i]);
            }
        }
    }

private:
    // Halves always, so the depth stays below 32 and the list in `meeting` is long enough.
    std::uint32_t build(std::uint32_t first, std::uint32_t last) {
        const auto at = static_cast<std::uint32_t>(nodes_.size());
        nodes_.emplace_back();
        Box box;
        Box middles;
        for (std::uint32_t i = first; i < last; ++i) {
            box.take(boxes_[order_[i]]);
            const auto& m = middles_[order_[i]];
            middles.take(Point3d{m[0], m[1], m[2]});
        }
        std::uint32_t right = 0;
        if (last - first > kTreeLeaf) {
            std::size_t way = 0;
            for (std::size_t i = 1; i < 3; ++i) {
                if (middles.high[i] - middles.low[i] > middles.high[way] - middles.low[way]) {
                    way = i;
                }
            }
            const std::uint32_t half = first + (last - first) / 2;
            std::nth_element(order_.begin() + first, order_.begin() + half, order_.begin() + last,
                             [&](std::uint32_t a, std::uint32_t b) {
                                 return middles_[a][way] < middles_[b][way];
                             });
            build(first, half);
            right = build(half, last);
        }
        nodes_[at] = {box, first, last, right};
        return at;
    }

    std::vector<std::uint32_t> order_;
    std::vector<Box> boxes_;
    std::vector<std::array<double, 3>> middles_;
    std::vector<TreeNode> nodes_;
};

} // namespace fission::geo
