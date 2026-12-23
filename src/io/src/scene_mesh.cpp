// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scene_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <unordered_map>

namespace fission::io {

namespace {

using Vec = std::array<double, 3>;

constexpr double kSoftInFace = 0.7660444; // cosine of 40 degrees: one face, also a free-form body
constexpr double kSoftAcrossFaces = 0.9781476; // of 12 degrees: a rounding that runs into a face
constexpr double kFlatTriangle = 1e-4;         // mm: a lower one has no direction worth asking for
constexpr double kNormalSteps = 65536.0;       // so that the last digits of a machine do not show

Vec minus(const Vec& a, const Vec& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
double dot(const Vec& a, const Vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double lengthOf(const Vec& a) {
    return std::sqrt(dot(a, a));
}

struct Hash {
    template <std::size_t N>
    std::size_t operator()(const std::array<std::int64_t, N>& key) const noexcept {
        std::uint64_t hash = 14695981039346656037U;
        for (const std::int64_t value : key) {
            hash = (hash ^ static_cast<std::uint64_t>(value)) * 1099511628211U;
            hash ^= hash >> 29U;
        }
        return static_cast<std::size_t>(hash);
    }
};

std::int64_t bitsOf(float value) {
    std::uint32_t bits = 0;
    const float plain = value + 0.0F; // -0 is 0
    std::memcpy(&bits, &plain, sizeof bits);
    return bits;
}

// A body with its equal corners merged, still in mm and in our axes.
struct Welded {
    std::vector<Vec> points;
    std::vector<std::array<std::uint32_t, 3>> triangles;
    std::vector<std::uint32_t> faces;
    std::vector<Vec> facets; // unit normals; 0 for a triangle that is too flat
    std::vector<std::uint32_t> first;
    std::vector<std::uint32_t> around; // the triangles at point i: first[i] to first[i + 1]

    explicit Welded(const geo::TriangleMesh& mesh) {
        std::unordered_map<std::array<std::int64_t, 3>, std::uint32_t, Hash> known;
        known.reserve(mesh.positions.size());
        std::vector<std::uint32_t> remap;
        remap.reserve(mesh.positions.size());
        for (const geo::Point3f& p : mesh.positions) {
            const auto [at, fresh] = known.try_emplace({bitsOf(p.x), bitsOf(p.y), bitsOf(p.z)},
                                                       static_cast<std::uint32_t>(points.size()));
            if (fresh) {
                points.push_back({p.x, p.y, p.z});
            }
            remap.push_back(at->second);
        }
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            const std::array<std::uint32_t, 3> corners{
                remap[mesh.indices[t]], remap[mesh.indices[t + 1]], remap[mesh.indices[t + 2]]};
            if (corners[0] == corners[1] || corners[1] == corners[2] || corners[2] == corners[0]) {
                continue;
            }
            triangles.push_back(corners);
            faces.push_back(t / 3 < mesh.faceIds.size() ? mesh.faceIds[t / 3] : 0);
            const Vec& a = points[corners[0]];
            const Vec& b = points[corners[1]];
            const Vec& c = points[corners[2]];
            const Vec n = cross(minus(b, a), minus(c, a));
            const double twice = lengthOf(n);
            const double longest =
                std::max({lengthOf(minus(b, a)), lengthOf(minus(c, b)), lengthOf(minus(a, c))});
            facets.push_back(twice > kFlatTriangle * longest
                                 ? Vec{n[0] / twice, n[1] / twice, n[2] / twice}
                                 : Vec{});
        }
        first.assign(points.size() + 1, 0);
        for (const auto& corners : triangles) {
            for (const std::uint32_t corner : corners) {
                ++first[corner + 1];
            }
        }
        for (std::size_t i = 1; i < first.size(); ++i) {
            first[i] += first[i - 1];
        }
        around.resize(3 * triangles.size());
        std::vector<std::uint32_t> next(first.begin(), first.end() - 1);
        for (std::uint32_t t = 0; t < triangles.size(); ++t) {
            for (const std::uint32_t corner : triangles[t]) {
                around[next[corner]++] = t;
            }
        }
    }

    // The angle of a triangle at one of its points.
    double angleAt(std::uint32_t t, std::uint32_t point) const {
        const auto& corners = triangles[t];
        const std::size_t k = corners[0] == point ? 0 : corners[1] == point ? 1 : 2;
        const Vec u = minus(points[corners[(k + 1) % 3]], points[point]);
        const Vec v = minus(points[corners[(k + 2) % 3]], points[point]);
        return std::atan2(lengthOf(cross(u, v)), dot(u, v));
    }

    // The normal of a triangle at one of its points: the mean of those that go on softly there.
    Vec normalAt(std::uint32_t t, std::uint32_t point) const {
        const Vec& own = facets[t];
        const bool flat = dot(own, own) < 0.5;
        Vec sum{};
        Vec any{};
        for (std::uint32_t i = first[point]; i < first[point + 1]; ++i) {
            const std::uint32_t other = around[i];
            const Vec& facet = facets[other];
            if (dot(facet, facet) < 0.5) {
                continue;
            }
            any = facet;
            const bool sameFace = faces[other] == faces[t];
            const bool soft =
                flat ? sameFace : dot(own, facet) >= (sameFace ? kSoftInFace : kSoftAcrossFaces);
            if (soft) {
                const double weight = angleAt(other, point);
                sum = {sum[0] + weight * facet[0], sum[1] + weight * facet[1],
                       sum[2] + weight * facet[2]};
            }
        }
        for (const Vec& found : {sum, own, any}) {
            const double length = lengthOf(found);
            if (length > 1e-6) {
                return {found[0] / length, found[1] / length, found[2] / length};
            }
        }
        return {0.0, 0.0, 1.0};
    }
};

} // namespace

std::string validUtf8(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t more = lead < 0x80   ? 0
                                 : lead < 0xC2 ? 9
                                 : lead < 0xE0 ? 1
                                 : lead < 0xF0 ? 2
                                 : lead < 0xF5 ? 3
                                               : 9;
        bool good = more < 9 && i + more < text.size();
        std::uint32_t code = more == 0 ? lead : lead & (0x3FU >> more);
        for (std::size_t k = 1; good && k <= more; ++k) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            good = (next & 0xC0U) == 0x80U;
            code = (code << 6U) | (next & 0x3FU);
        }
        good = good && !(more == 2 && (code < 0x800 || (code >= 0xD800 && code < 0xE000))) &&
               !(more == 3 && (code < 0x10000 || code > 0x10FFFF));
        if (good) {
            out.append(text, i, more + 1);
            i += more + 1;
        } else {
            out += '?';
            ++i;
        }
    }
    return out;
}

double roughnessOf(core::FilamentMaterial material) noexcept {
    switch (material) {
    case core::FilamentMaterial::silk:
        return 0.35;
    case core::FilamentMaterial::petg:
        return 0.3;
    case core::FilamentMaterial::clear:
        return 0.1;
    case core::FilamentMaterial::marble:
        return 0.7;
    case core::FilamentMaterial::wood:
        return 0.9;
    case core::FilamentMaterial::plaMatte:
        break;
    }
    return 0.8;
}

double linearOf(std::uint8_t value) noexcept {
    const double share = value / 255.0;
    const double linear = share <= 0.04045 ? share / 12.92 : std::pow((share + 0.055) / 1.055, 2.4);
    return std::round(linear * 1e6) / 1e6;
}

Scene sceneOf(const std::vector<MeshForExport>& bodies, const std::vector<SceneFilament>& known,
              double unit, const StopExport& stop) {
    const auto stopped = [&stop] { return stop && stop(); };
    // The middle of the lower side of everything that has triangles.
    constexpr double kFar = std::numeric_limits<double>::max();
    Vec low{kFar, kFar, kFar};
    Vec high{-kFar, -kFar, -kFar};
    for (const MeshForExport& body : bodies) {
        for (const std::uint32_t index : body.mesh.indices) {
            const geo::Point3f& p = body.mesh.positions[index];
            const Vec at{p.x, p.y, p.z};
            for (std::size_t k = 0; k < 3; ++k) {
                low[k] = std::min(low[k], at[k]);
                high[k] = std::max(high[k], at[k]);
            }
        }
    }
    const Vec origin{0.5 * (low[0] + high[0]), 0.5 * (low[1] + high[1]), low[2]};

    Scene scene;
    const auto materialOf = [&](const core::Color& color) {
        const auto same = [&color](const SceneFilament& entry) { return entry.color == color; };
        const auto used = std::ranges::find_if(scene.materials, same);
        if (used != scene.materials.end()) {
            return static_cast<std::size_t>(used - scene.materials.begin());
        }
        const auto found = std::ranges::find_if(known, same);
        SceneFilament made =
            found != known.end() ? *found : SceneFilament{std::string(), color, 0.8};
        made.name = made.name.empty() ? hexColor(color) : validUtf8(made.name);
        scene.materials.push_back(std::move(made));
        return scene.materials.size() - 1;
    };

    for (const MeshForExport& body : bodies) {
        if (stopped()) {
            return {};
        }
        const Welded welded(body.mesh);
        SceneBody made;
        made.name = validUtf8(body.name);
        std::map<std::size_t, std::size_t> partOf; // material -> place in `parts`
        // Per part: a point with this normal is there already.
        std::vector<std::unordered_map<std::array<std::int64_t, 4>, std::uint32_t, Hash>> corners;
        for (std::uint32_t t = 0; t < welded.triangles.size(); ++t) {
            if (t % 4096 == 0 && stopped()) {
                return {};
            }
            const auto painted = body.faceColors.find(welded.faces[t]);
            const std::size_t material =
                materialOf(painted == body.faceColors.end() ? body.color : painted->second);
            const auto [place, fresh] = partOf.try_emplace(material, made.parts.size());
            if (fresh) {
                made.parts.emplace_back().material = material;
                corners.emplace_back();
            }
            ScenePart& part = made.parts[place->second];
            for (const std::uint32_t point : welded.triangles[t]) {
                const Vec n = welded.normalAt(t, point);
                std::array<std::int64_t, 4> key{point, 0, 0, 0};
                for (std::size_t k = 0; k < 3; ++k) {
                    key[k + 1] = std::llround(n[k] * kNormalSteps);
                }
                const auto [at, isNew] = corners[place->second].try_emplace(
                    key, static_cast<std::uint32_t>(part.positions.size()));
                if (isNew) {
                    const Vec& p = welded.points[point];
                    // x stays, up is y, and the front looks along +z.
                    const auto turned = [](double x, double y, double z) {
                        return std::array<float, 3>{static_cast<float>(x + 0.0),
                                                    static_cast<float>(z + 0.0),
                                                    static_cast<float>(0.0 - y)};
                    };
                    part.positions.push_back(turned((p[0] - origin[0]) * unit,
                                                    (p[1] - origin[1]) * unit,
                                                    (p[2] - origin[2]) * unit));
                    part.normals.push_back(turned(static_cast<double>(key[1]) / kNormalSteps,
                                                  static_cast<double>(key[2]) / kNormalSteps,
                                                  static_cast<double>(key[3]) / kNormalSteps));
                }
                part.indices.push_back(at->second);
            }
        }
        if (!made.parts.empty()) {
            scene.bodies.push_back(std::move(made));
        }
    }
    return scene;
}

} // namespace fission::io
