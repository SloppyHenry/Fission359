// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>

#include "mesh_readers.h"

namespace fission::io::detail {

namespace {

using Code = MeshImportError::Code;

struct Flat {
    double u = 0.0;
    double v = 0.0;
};

double cross(const Flat& a, const Flat& b, const Flat& c) {
    return (b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u);
}

// Cuts a face with more than three corners into triangles: ear by ear, seen along the direction it
// faces, so that one with a dent is right too. Very large ones simply as a fan.
void addPolygon(const std::vector<geo::Point3d>& points, const std::vector<std::uint32_t>& corners,
                std::vector<std::uint32_t>& out) {
    constexpr std::size_t kMostForEars = 256;
    std::vector<std::uint32_t> left(corners);
    if (left.size() > 3 && left.size() <= kMostForEars) {
        geo::Point3d normal{};
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const geo::Point3d& a = points[corners[i]];
            const geo::Point3d& b = points[corners[(i + 1) % corners.size()]];
            normal.x += (a.y - b.y) * (a.z + b.z);
            normal.y += (a.z - b.z) * (a.x + b.x);
            normal.z += (a.x - b.x) * (a.y + b.y);
        }
        const double ax = std::abs(normal.x);
        const double ay = std::abs(normal.y);
        const double az = std::abs(normal.z);
        const auto flat = [&](std::uint32_t corner) -> Flat {
            const geo::Point3d& p = points[corner];
            if (az >= ax && az >= ay) {
                return normal.z >= 0.0 ? Flat{p.x, p.y} : Flat{p.y, p.x};
            }
            if (ax >= ay) {
                return normal.x >= 0.0 ? Flat{p.y, p.z} : Flat{p.z, p.y};
            }
            return normal.y >= 0.0 ? Flat{p.z, p.x} : Flat{p.x, p.z};
        };
        bool found = true;
        while (left.size() > 3 && found) {
            found = false;
            for (std::size_t i = 0; i < left.size() && !found; ++i) {
                const std::uint32_t before = left[(i + left.size() - 1) % left.size()];
                const std::uint32_t after = left[(i + 1) % left.size()];
                const Flat a = flat(before);
                const Flat b = flat(left[i]);
                const Flat c = flat(after);
                if (cross(a, b, c) <= 0.0) {
                    continue;
                }
                const bool blocked =
                    std::any_of(left.begin(), left.end(), [&](std::uint32_t other) {
                        if (other == before || other == left[i] || other == after) {
                            return false;
                        }
                        const Flat p = flat(other);
                        return cross(a, b, p) >= 0.0 && cross(b, c, p) >= 0.0 &&
                               cross(c, a, p) >= 0.0;
                    });
                if (!blocked) {
                    out.insert(out.end(), {before, left[i], after});
                    left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
                    found = true;
                }
            }
        }
    }
    for (std::size_t i = 1; i + 1 < left.size(); ++i) {
        out.insert(out.end(), {left[0], left[i], left[i + 1]});
    }
}

// "7", "7/1", "7/1/3" and "7//3": only the point counts. Counted from 1, or backwards from the
// last point so far with a minus.
std::uint32_t pointOf(std::string_view word, std::size_t points) {
    const std::string_view number = word.substr(0, word.find('/'));
    std::int64_t index = 0;
    const auto [end, problem] =
        std::from_chars(number.data(), number.data() + number.size(), index);
    if (problem != std::errc() || end != number.data() + number.size()) {
        throw MeshImportError(Code::unreadable);
    }
    const auto known = static_cast<std::int64_t>(points);
    index = index < 0 ? known + index : index - 1;
    if (index < 0 || index >= known) {
        throw MeshImportError(Code::unreadable);
    }
    return static_cast<std::uint32_t>(index);
}

} // namespace

MeshFile readObj(const std::vector<std::uint8_t>& bytes, const core::CancelToken& cancel) {
    Progress progress(cancel);
    TextReader text(bytes);
    std::vector<geo::Point3d> points;
    struct Group {
        std::string name;
        std::vector<std::uint32_t> corners;
    };
    std::vector<Group> groups;
    std::map<std::string, std::size_t, std::less<>> byName;
    bool objects = false; // "o" names bodies; without any, the groups "g" do
    std::size_t current = 0;
    const auto choose = [&](std::string_view name) {
        const auto known = byName.find(name);
        if (known != byName.end()) {
            current = known->second;
            return;
        }
        // Beyond the limit everything goes into the last one; the bodies are joined later anyway.
        if (groups.size() <= kMaxMeshBodies) {
            current = groups.size();
            byName.emplace(std::string(name), current);
            groups.push_back({std::string(name), {}});
        }
    };
    choose("");
    std::vector<std::uint32_t> corners;
    while (text.nextLine()) {
        const std::string_view word = text.nextWord();
        if (word == "v") {
            std::optional<double> values[3];
            for (std::optional<double>& value : values) {
                value = parseCoordinate(text.nextWord());
                if (!value) {
                    throw MeshImportError(Code::unreadable);
                }
            }
            if (points.size() >= kMaxMeshTriangles * 3) {
                throw MeshImportError(Code::tooLarge);
            }
            points.push_back({*values[0], *values[1], *values[2]});
            if (points.size() % 10'000 == 0) {
                progress.look();
            }
        } else if (word == "f") {
            corners.clear();
            for (std::string_view corner = text.nextWord(); !corner.empty();
                 corner = text.nextWord()) {
                corners.push_back(pointOf(corner, points.size()));
            }
            if (corners.size() < 3) {
                throw MeshImportError(Code::unreadable);
            }
            progress.count(corners.size() - 2);
            addPolygon(points, corners, groups[current].corners);
        } else if (word == "o") {
            objects = true;
            choose(text.restOfLine());
        } else if (word == "g" && !objects) {
            choose(text.restOfLine());
        }
        // Everything else (texture places, normals, materials, comments) says nothing about the
        // shape.
    }
    if (points.empty()) {
        throw MeshImportError(Code::unreadable);
    }
    MeshFile file;
    constexpr std::uint32_t kUnused = 0xFFFFFFFFU;
    std::vector<std::uint32_t> number(points.size(), kUnused);
    for (Group& group : groups) {
        if (group.corners.empty()) {
            continue;
        }
        MeshPart part;
        part.name = std::move(group.name);
        for (const std::uint32_t corner : group.corners) {
            if (number[corner] == kUnused) {
                number[corner] = static_cast<std::uint32_t>(part.soup.positions.size());
                part.soup.positions.push_back(points[corner]);
            }
        }
        part.soup.indices.reserve(group.corners.size());
        for (const std::uint32_t corner : group.corners) {
            part.soup.indices.push_back(number[corner]);
        }
        for (const std::uint32_t corner : group.corners) {
            number[corner] = kUnused;
        }
        file.parts.push_back(std::move(part));
    }
    return file;
}

} // namespace fission::io::detail
