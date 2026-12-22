// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <bit>
#include <cmath>

#include "mesh_readers.h"

namespace fission::io::detail {

namespace {

using Code = MeshImportError::Code;

constexpr std::size_t kHeader = 84;        // 80 bytes of anything, then the number of triangles
constexpr std::size_t kTriangleBytes = 50; // normal, three corners, two spare bytes

std::uint32_t get32(const std::uint8_t* at) {
    return static_cast<std::uint32_t>(at[0]) | static_cast<std::uint32_t>(at[1]) << 8U |
           static_cast<std::uint32_t>(at[2]) << 16U | static_cast<std::uint32_t>(at[3]) << 24U;
}

MeshFile readBinary(const std::vector<std::uint8_t>& bytes, std::size_t count,
                    const core::CancelToken& cancel) {
    if (count > kMaxMeshTriangles) {
        throw MeshImportError(Code::tooLarge);
    }
    Progress progress(cancel);
    MeshPart part;
    part.soup.positions.reserve(count * 3);
    part.soup.indices.reserve(count * 3);
    const std::uint8_t* at = bytes.data() + kHeader;
    for (std::size_t t = 0; t < count; ++t, at += kTriangleBytes) {
        progress.count(1);
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const std::uint8_t* place = at + 12 + corner * 12;
            geo::Point3d point{std::bit_cast<float>(get32(place)),
                               std::bit_cast<float>(get32(place + 4)),
                               std::bit_cast<float>(get32(place + 8))};
            for (const double value : {point.x, point.y, point.z}) {
                if (!std::isfinite(value) || std::abs(value) > kLargestCoordinate) {
                    throw MeshImportError(Code::unreadable);
                }
            }
            part.soup.indices.push_back(static_cast<std::uint32_t>(part.soup.positions.size()));
            part.soup.positions.push_back(point);
        }
    }
    MeshFile file;
    file.parts.push_back(std::move(part));
    return file;
}

// solid <name> / facet normal … / outer loop / vertex x y z (three times) / endloop / endfacet /
// endsolid <name>. The normals are not used: the order of the corners says where outside is.
MeshFile readText(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel) {
    Progress progress(cancel);
    TextReader text(bytes);
    MeshFile file;
    bool inside = false;
    int corners = 0;
    const auto refuse = [] { throw MeshImportError(Code::unreadable); };
    while (text.nextLine()) {
        for (std::string_view word = text.nextWord(); !word.empty(); word = text.nextWord()) {
            if (sameWord(word, "vertex")) {
                if (!inside || corners == 3) {
                    refuse();
                }
                std::optional<double> values[3];
                for (std::optional<double>& value : values) {
                    value = parseCoordinate(text.nextWord());
                    if (!value) {
                        refuse();
                    }
                }
                geo::TriangleSoup& soup = file.parts.back().soup;
                soup.indices.push_back(static_cast<std::uint32_t>(soup.positions.size()));
                soup.positions.push_back({*values[0], *values[1], *values[2]});
                ++corners;
            } else if (sameWord(word, "facet")) {
                if (!inside || corners != 0) {
                    refuse();
                }
                progress.count(1);
                text.restOfLine(); // the normal
            } else if (sameWord(word, "endfacet")) {
                if (corners != 3) {
                    refuse();
                }
                corners = 0;
            } else if (sameWord(word, "solid")) {
                if (inside) {
                    refuse();
                }
                inside = true;
                file.parts.push_back({std::string(text.restOfLine()), std::nullopt, {}, {}});
            } else if (sameWord(word, "endsolid")) {
                if (!inside || corners != 0) {
                    refuse();
                }
                inside = false;
                text.restOfLine();
            } else if (!sameWord(word, "outer") && !sameWord(word, "loop") &&
                       !sameWord(word, "endloop")) {
                refuse();
            }
        }
    }
    if (inside || file.parts.empty()) {
        refuse(); // the end is missing: the file was cut off
    }
    return file;
}

} // namespace

MeshFile readStl(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel) {
    // Many binary files also start with "solid": the length tells them apart. (Bytes after the last
    // triangle do no harm, some programs add a few.)
    TextReader start(bytes);
    start.nextLine();
    const bool saysSolid = sameWord(start.nextWord(), "solid");
    const std::uint64_t count = bytes.size() >= kHeader ? get32(bytes.data() + 80) : 0;
    const std::uint64_t needed = kHeader + count * kTriangleBytes;
    if (bytes.size() >= kHeader &&
        (bytes.size() == needed || (!saysSolid && bytes.size() > needed))) {
        return readBinary(bytes, static_cast<std::size_t>(count), cancel);
    }
    if (!saysSolid) {
        throw MeshImportError(Code::unreadable);
    }
    return readText(bytes, cancel);
}

} // namespace fission::io::detail
