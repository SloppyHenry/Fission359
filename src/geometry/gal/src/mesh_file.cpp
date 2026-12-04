// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/mesh_file.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <string>

#include "fission/geo/error.h"

namespace fission::geo {

namespace {

constexpr char kMagic[4] = {'F', 'M', 'S', 'H'};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeader = 16;

void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

std::uint32_t get32(const std::uint8_t* at) {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(at[i]) << (8 * i);
    }
    return value;
}

std::uint64_t get64(const std::uint8_t* at) {
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
        value |= static_cast<std::uint64_t>(at[i]) << (8 * i);
    }
    return value;
}

[[noreturn]] void unreadable(const std::string& why) {
    throw GeometryError(GeometryErrorCode::importUnreadable, "mesh file: " + why);
}

} // namespace

std::vector<std::uint8_t> encodeMeshFile(const TriangleSoup& soup) {
    std::vector<std::uint8_t> out;
    out.reserve(kHeader + soup.positions.size() * 24 + soup.indices.size() * 4);
    out.insert(out.end(), std::begin(kMagic), std::end(kMagic));
    put32(out, kVersion);
    put32(out, static_cast<std::uint32_t>(soup.positions.size()));
    put32(out, static_cast<std::uint32_t>(soup.indices.size()));
    for (const Point3d& point : soup.positions) {
        put64(out, std::bit_cast<std::uint64_t>(point.x));
        put64(out, std::bit_cast<std::uint64_t>(point.y));
        put64(out, std::bit_cast<std::uint64_t>(point.z));
    }
    for (const std::uint32_t index : soup.indices) {
        put32(out, index);
    }
    return out;
}

TriangleSoup decodeMeshFile(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < kHeader || std::memcmp(bytes.data(), kMagic, sizeof kMagic) != 0) {
        unreadable("not a mesh file");
    }
    if (get32(bytes.data() + 4) != kVersion) {
        unreadable("unknown version");
    }
    const std::uint64_t points = get32(bytes.data() + 8);
    const std::uint64_t corners = get32(bytes.data() + 12);
    if (corners % 3 != 0 || bytes.size() != kHeader + points * 24 + corners * 4) {
        unreadable("wrong size");
    }
    TriangleSoup soup;
    soup.positions.reserve(points);
    const std::uint8_t* at = bytes.data() + kHeader;
    for (std::uint64_t i = 0; i < points; ++i, at += 24) {
        const Point3d point{std::bit_cast<double>(get64(at)), std::bit_cast<double>(get64(at + 8)),
                            std::bit_cast<double>(get64(at + 16))};
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
            unreadable("a point is not a number");
        }
        soup.positions.push_back(point);
    }
    soup.indices.reserve(corners);
    for (std::uint64_t i = 0; i < corners; ++i, at += 4) {
        const std::uint32_t index = get32(at);
        if (index >= points) {
            unreadable("a corner points to a missing point");
        }
        soup.indices.push_back(index);
    }
    return soup;
}

} // namespace fission::geo
