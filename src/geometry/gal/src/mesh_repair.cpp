// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/mesh_repair.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <unordered_map>

namespace fission::geo {

namespace {

struct PointHash {
    std::size_t operator()(const Point3d& p) const noexcept {
        std::uint64_t hash = 0;
        for (const double value : {p.x, p.y, p.z}) {
            hash ^= std::bit_cast<std::uint64_t>(value);
            hash *= 0x9E3779B97F4A7C15ULL;
            hash ^= hash >> 32U;
        }
        return static_cast<std::size_t>(hash);
    }
};

struct SamePlace {
    bool operator()(const Point3d& a, const Point3d& b) const noexcept {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    }
};

} // namespace

TriangleSoup weldedMesh(const TriangleSoup& soup, std::vector<std::uint32_t>* kept) {
    if (kept != nullptr) {
        kept->clear();
    }
    std::unordered_map<Point3d, std::uint32_t, PointHash, SamePlace> known;
    known.reserve(soup.positions.size() / 2);
    std::vector<std::uint32_t> first(soup.positions.size());
    for (std::size_t i = 0; i < soup.positions.size(); ++i) {
        const Point3d& p = soup.positions[i];
        // -0 and 0 are the same place but not the same bits.
        const Point3d place{p.x + 0.0, p.y + 0.0, p.z + 0.0};
        first[i] = known.try_emplace(place, static_cast<std::uint32_t>(i)).first->second;
    }
    constexpr std::uint32_t kUnused = 0xFFFFFFFFU;
    std::vector<std::uint32_t> number(soup.positions.size(), kUnused);
    TriangleSoup out;
    out.indices.reserve(soup.indices.size());
    for (std::size_t t = 0; t + 2 < soup.indices.size(); t += 3) {
        const std::uint32_t a = first[soup.indices[t]];
        const std::uint32_t b = first[soup.indices[t + 1]];
        const std::uint32_t c = first[soup.indices[t + 2]];
        if (a == b || b == c || c == a) {
            continue;
        }
        if (kept != nullptr) {
            kept->push_back(static_cast<std::uint32_t>(t / 3));
        }
        for (const std::uint32_t point : {a, b, c}) {
            if (number[point] == kUnused) {
                number[point] = static_cast<std::uint32_t>(out.positions.size());
                out.positions.push_back(soup.positions[point]);
            }
            out.indices.push_back(number[point]);
        }
    }
    return out;
}

std::size_t openSides(const TriangleSoup& soup) {
    // Each side as (smaller point, larger point, direction); sides of one edge end up together.
    std::vector<std::uint64_t> sides;
    sides.reserve(soup.indices.size());
    for (std::size_t t = 0; t + 2 < soup.indices.size(); t += 3) {
        for (std::size_t i = 0; i < 3; ++i) {
            const std::uint64_t from = soup.indices[t + i];
            const std::uint64_t to = soup.indices[t + (i + 1) % 3];
            // 31 bits are enough for a point (a mesh has far fewer), the last bit is the direction.
            sides.push_back(from < to ? (from << 33U) | (to << 1U)
                                      : (to << 33U) | (from << 1U) | 1U);
        }
    }
    std::sort(sides.begin(), sides.end());
    std::size_t open = 0;
    for (std::size_t i = 0; i < sides.size();) {
        std::size_t ahead = 0;
        std::size_t back = 0;
        std::size_t j = i;
        for (; j < sides.size() && (sides[j] >> 1U) == (sides[i] >> 1U); ++j) {
            ((sides[j] & 1U) == 0 ? ahead : back) += 1;
        }
        open += ahead > back ? ahead - back : back - ahead;
        i = j;
    }
    return open;
}

} // namespace fission::geo
