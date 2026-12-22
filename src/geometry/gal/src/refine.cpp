// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/refine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace fission::geo {

namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

double distance(const Point3d& a, const Point3d& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

Point3d between(const Point3d& a, const Point3d& b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

// Every edge once, with the half edges on it: two, or more where bodies touch along the edge. They
// all get the same new point. A half edge is 3 * triangle + side.
struct Edge {
    std::uint32_t a = 0;
    std::uint32_t b = 0;
    std::uint32_t first = 0; // in the list of half edges
    std::uint32_t last = 0;
};

using Halves = std::vector<std::pair<std::uint64_t, std::uint32_t>>;

std::vector<Edge> edgesOf(const TriangleSoup& soup, Halves& halves) {
    halves.clear();
    halves.reserve(soup.indices.size());
    for (std::uint32_t h = 0; h < soup.indices.size(); ++h) {
        const std::uint32_t from = soup.indices[h];
        const std::uint32_t to = soup.indices[h % 3 == 2 ? h - 2 : h + 1];
        halves.emplace_back(
            (static_cast<std::uint64_t>(std::min(from, to)) << 32U) | std::max(from, to), h);
    }
    std::sort(halves.begin(), halves.end());
    std::vector<Edge> edges;
    edges.reserve(halves.size() / 2);
    for (std::uint32_t i = 0; i < halves.size();) {
        Edge edge;
        edge.a = static_cast<std::uint32_t>(halves[i].first >> 32U);
        edge.b = static_cast<std::uint32_t>(halves[i].first & 0xFFFFFFFFU);
        edge.first = i;
        while (i < halves.size() && halves[i].first == halves[edge.first].first) {
            ++i;
        }
        edge.last = i;
        edges.push_back(edge);
    }
    return edges;
}

class Judge {
public:
    explicit Judge(const RefineSpec& spec) : spec_(spec) {}

    // The points of `soup` after the map, as far as not known yet.
    void learn(const TriangleSoup& soup) {
        if (!spec_.map) {
            return;
        }
        for (std::size_t i = moved_.size(); i < soup.positions.size(); ++i) {
            moved_.push_back(spec_.map(soup.positions[i]));
        }
    }

    bool tooLong(const TriangleSoup& soup, const Edge& edge, double length) const {
        if (spec_.coarsest > 0.0 && length > spec_.coarsest) {
            return true;
        }
        const double least = spec_.map ? std::min(spec_.finest, spec_.length) : spec_.length;
        if (!(length > least)) {
            return false;
        }
        if (!spec_.map) {
            return true;
        }
        const double allowed = length > spec_.length ? spec_.tolerance : spec_.rough;
        // Uneven places, so that no regular wave passes through all of them.
        for (const double t : {0.5, 0.291, 0.673, 0.137, 0.89}) {
            const Point3d truly =
                spec_.map(between(soup.positions[edge.a], soup.positions[edge.b], t));
            if (distance(truly, between(moved_[edge.a], moved_[edge.b], t)) > allowed) {
                return true;
            }
        }
        return false;
    }

private:
    const RefineSpec& spec_;
    std::vector<Point3d> moved_;
};

// Cuts the triangle (corner numbers `p`) at the new points `m` in the middle of its sides (kNone:
// that side stays whole). m[k] lies between p[k] and p[k + 1].
void cutTriangle(const TriangleSoup& soup, const std::array<std::uint32_t, 3>& p,
                 const std::array<std::uint32_t, 3>& m, std::vector<std::uint32_t>& out) {
    const auto add = [&out](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        out.insert(out.end(), {a, b, c});
    };
    const int cuts = (m[0] != kNone ? 1 : 0) + (m[1] != kNone ? 1 : 0) + (m[2] != kNone ? 1 : 0);
    if (cuts == 0) {
        add(p[0], p[1], p[2]);
        return;
    }
    if (cuts == 3) {
        add(p[0], m[0], m[2]);
        add(m[0], p[1], m[1]);
        add(m[2], m[1], p[2]);
        add(m[0], m[1], m[2]);
        return;
    }
    // Turned so that side 0 is cut, and with two cuts side 2 is the whole one.
    std::size_t k = 0;
    while (m[k] == kNone || (cuts == 2 && m[(k + 1) % 3] == kNone)) {
        ++k;
    }
    const std::uint32_t a = p[k];
    const std::uint32_t b = p[(k + 1) % 3];
    const std::uint32_t c = p[(k + 2) % 3];
    const std::uint32_t ab = m[k];
    if (cuts == 1) {
        add(a, ab, c);
        add(ab, b, c);
        return;
    }
    const std::uint32_t bc = m[(k + 1) % 3];
    add(ab, b, bc);
    if (distance(soup.positions[a], soup.positions[bc]) <
        distance(soup.positions[ab], soup.positions[c])) {
        add(a, ab, bc);
        add(a, bc, c);
    } else {
        add(a, ab, c);
        add(ab, bc, c);
    }
}

// Adds the longest side of every triangle that is cut (and of those beside it, and so on). Without
// it a long side that is good enough keeps its triangle, while a shorter one beside it is halved
// for ever: the triangle gets flatter and flatter and never done. So the corners stay wide, too.
void alsoLongest(const TriangleSoup& soup, const std::vector<Edge>& edges, const Halves& halves,
                 const std::vector<std::uint8_t>& only,
                 std::vector<std::pair<double, std::uint32_t>>& wanted) {
    std::vector<std::uint32_t> edgeOf(soup.indices.size()); // by half edge
    for (std::uint32_t e = 0; e < edges.size(); ++e) {
        for (std::uint32_t h = edges[e].first; h < edges[e].last; ++h) {
            edgeOf[halves[h].second] = e;
        }
    }
    const auto lengthOf = [&](std::uint32_t e) {
        return distance(soup.positions[edges[e].a], soup.positions[edges[e].b]);
    };
    std::vector<std::uint8_t> marked(edges.size(), 0);
    for (const auto& item : wanted) {
        marked[item.second] = 1;
    }
    for (std::size_t i = 0; i < wanted.size(); ++i) { // grows on the way
        const Edge& edge = edges[wanted[i].second];
        for (std::uint32_t h = edge.first; h < edge.last; ++h) {
            const std::uint32_t t = halves[h].second / 3;
            if (!only.empty() && only[t] == 0) {
                continue;
            }
            std::pair<double, std::uint32_t> longest = wanted[i];
            for (std::uint32_t k = 0; k < 3; ++k) {
                const std::uint32_t e = edgeOf[3 * t + k];
                // As good as equal is equal: always the same result.
                if (const double length = lengthOf(e); length > longest.first * (1.0 + 1e-9)) {
                    longest = {length, e};
                }
            }
            if (marked[longest.second] == 0) {
                marked[longest.second] = 1;
                wanted.push_back(longest);
            }
        }
    }
}

} // namespace

RefinedMesh refineMesh(TriangleSoup soup, const RefineSpec& spec, const StopAsked& stop) {
    RefinedMesh result;
    Judge judge(spec);
    Halves halves;
    std::vector<std::uint8_t> only = spec.only;
    // The verdict on every edge of the round before, sorted by its corners. An edge that was not
    // cut has the same one again; only the new ones are looked at.
    std::vector<std::pair<std::uint64_t, bool>> known;
    const auto givenUp = [&stop] { return stop && stop(); };
    for (;;) {
        if (givenUp()) {
            return {};
        }
        judge.learn(soup);
        const std::vector<Edge> edges = edgesOf(soup, halves);
        std::vector<std::pair<double, std::uint32_t>> wanted; // length, edge
        double longest = 0.0;
        std::vector<std::pair<std::uint64_t, bool>> verdicts;
        verdicts.reserve(edges.size());
        std::size_t before = 0;
        for (std::uint32_t e = 0; e < edges.size(); ++e) {
            if (e % 65536 == 0 && givenUp()) {
                return {};
            }
            if (!only.empty() &&
                std::none_of(halves.begin() + edges[e].first, halves.begin() + edges[e].last,
                             [&](const auto& half) { return only[half.second / 3] != 0; })) {
                continue;
            }
            const double length = distance(soup.positions[edges[e].a], soup.positions[edges[e].b]);
            const std::uint64_t key = halves[edges[e].first].first;
            while (before < known.size() && known[before].first < key) {
                ++before;
            }
            const bool tooLong = before < known.size() && known[before].first == key
                                     ? known[before].second
                                     : judge.tooLong(soup, edges[e], length);
            verdicts.emplace_back(key, tooLong);
            if (tooLong) {
                wanted.emplace_back(length, e);
                longest = std::max(longest, length);
            }
        }
        known = std::move(verdicts);
        if (wanted.empty()) {
            break;
        }
        // The longest first: only those that stay longer than half the longest one.
        std::erase_if(wanted, [&](const auto& item) { return item.first <= 0.5 * longest; });
        alsoLongest(soup, edges, halves, only, wanted);
        const std::size_t count = soup.indices.size() / 3;
        const std::size_t room = spec.maxTriangles > count ? (spec.maxTriangles - count) / 2 : 0;
        const bool full = wanted.size() > room;
        if (full) {
            result.coarser = true;
            result.longest = longest;
            if (room == 0) {
                break;
            }
            // The edge number decides between equally long ones: always the same result.
            std::nth_element(wanted.begin(), wanted.begin() + static_cast<std::ptrdiff_t>(room),
                             wanted.end(), [](const auto& a, const auto& b) {
                                 return a.first != b.first ? a.first > b.first
                                                           : a.second < b.second;
                             });
            result.longest = wanted[room].first;
            wanted.resize(room);
        }
        std::vector<std::uint32_t> middle(soup.indices.size(), kNone); // by half edge
        for (const auto& [length, e] : wanted) {
            const Edge& edge = edges[e];
            const auto point = static_cast<std::uint32_t>(soup.positions.size());
            soup.positions.push_back(between(soup.positions[edge.a], soup.positions[edge.b], 0.5));
            for (std::uint32_t h = edge.first; h < edge.last; ++h) {
                middle[halves[h].second] = point;
            }
        }
        std::vector<std::uint32_t> indices;
        indices.reserve(soup.indices.size() + wanted.size() * 6);
        std::vector<std::uint8_t> onlyNow;
        for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
            cutTriangle(soup, {soup.indices[t], soup.indices[t + 1], soup.indices[t + 2]},
                        {middle[t], middle[t + 1], middle[t + 2]}, indices);
            if (!only.empty()) {
                onlyNow.resize(indices.size() / 3, only[t / 3]);
            }
        }
        only = std::move(onlyNow);
        soup.indices = std::move(indices);
        if (full) {
            break;
        }
    }
    result.soup = std::move(soup);
    result.only = std::move(only);
    return result;
}

} // namespace fission::geo
