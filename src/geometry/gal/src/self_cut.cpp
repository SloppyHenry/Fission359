// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Finds places where a mesh runs through itself: a tree of boxes over the triangles, then the exact
// question for the few pairs whose boxes meet.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <vector>

#include "fission/geo/deform.h"

namespace fission::geo {

namespace {

constexpr std::size_t kLeaf = 4;
constexpr double kDepth = 1e-6;  // mm; less than this through a surface is touching
constexpr double kMargin = 1e-6; // share of the triangle; closer to its rim is touching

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

struct Node {
    Box box;
    std::uint32_t first = 0;
    std::uint32_t last = 0;
    std::uint32_t right = 0; // the left child follows its parent; 0: a leaf
};

class Tree {
public:
    explicit Tree(const TriangleSoup& soup) : order_(soup.indices.size() / 3) {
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
            const Node& node = nodes_[at];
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
        if (last - first > kLeaf) {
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
    std::vector<Node> nodes_;
};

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
    const Tree tree(soup);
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
