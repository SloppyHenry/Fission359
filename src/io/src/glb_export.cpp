// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// GLB, the binary form of glTF 2.0: a JSON text that describes the scene and one block of numbers.

#include <algorithm>
#include <cstring>
#include <limits>

#include "atomic_file.h"
#include "scene_mesh.h"
#include <nlohmann/json.hpp>

namespace fission::io {

namespace {

using Bytes = std::vector<std::uint8_t>;
using Json = nlohmann::ordered_json;

constexpr int kFloat = 5126;
constexpr int kUnsignedShort = 5123;
constexpr int kUnsignedInt = 5125;
constexpr int kArrayBuffer = 34962;
constexpr int kElementArrayBuffer = 34963;
constexpr int kTriangles = 4;

void putU16(Bytes& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
}

void putU32(Bytes& out, std::uint32_t value) {
    putU16(out, value);
    putU16(out, value >> 16U);
}

// The numbers and what the text says about them.
class Numbers {
public:
    Json views = Json::array();
    Json accessors = Json::array();
    Bytes bytes;

    std::size_t vectors(const std::vector<std::array<float, 3>>& values, bool withBox) {
        const std::size_t start = bytes.size();
        std::array<float, 3> low = values.front();
        std::array<float, 3> high = low;
        for (const auto& value : values) {
            for (std::size_t k = 0; k < 3; ++k) {
                std::uint32_t bits = 0;
                std::memcpy(&bits, &value[k], sizeof bits);
                putU32(bytes, bits);
                low[k] = std::min(low[k], value[k]);
                high[k] = std::max(high[k], value[k]);
            }
        }
        Json accessor{{"bufferView", view(start, kArrayBuffer)},
                      {"componentType", kFloat},
                      {"count", values.size()},
                      {"type", "VEC3"}};
        if (withBox) { // as double, so that every digit of the float is there
            accessor["min"] = std::array<double, 3>{low[0], low[1], low[2]};
            accessor["max"] = std::array<double, 3>{high[0], high[1], high[2]};
        }
        return add(std::move(accessor));
    }

    std::size_t indices(const std::vector<std::uint32_t>& values, std::size_t points) {
        const std::size_t start = bytes.size();
        const bool small = points <= std::numeric_limits<std::uint16_t>::max(); // 65535 is reserved
        for (const std::uint32_t value : values) {
            if (small) {
                putU16(bytes, value);
            } else {
                putU32(bytes, value);
            }
        }
        const std::size_t made = view(start, kElementArrayBuffer);
        bytes.resize((bytes.size() + 3) / 4 * 4, 0); // the next numbers start at a multiple of 4
        return add({{"bufferView", made},
                    {"componentType", small ? kUnsignedShort : kUnsignedInt},
                    {"count", values.size()},
                    {"type", "SCALAR"}});
    }

private:
    std::size_t view(std::size_t start, int target) {
        views.push_back({{"buffer", 0},
                         {"byteOffset", start},
                         {"byteLength", bytes.size() - start},
                         {"target", target}});
        return views.size() - 1;
    }
    std::size_t add(Json accessor) {
        accessors.push_back(std::move(accessor));
        return accessors.size() - 1;
    }
};

} // namespace

Bytes glbOf(const std::vector<MeshForExport>& bodies, const std::vector<SceneFilament>& known,
            const StopExport& stop) {
    const Scene scene = sceneOf(bodies, known, 0.001, stop);
    if (scene.bodies.empty()) {
        return {};
    }
    Numbers numbers;
    Json nodes = Json::array();
    Json meshes = Json::array();
    Json inScene = Json::array();
    for (const SceneBody& body : scene.bodies) {
        if (stop && stop()) {
            return {};
        }
        Json primitives = Json::array();
        for (const ScenePart& part : body.parts) {
            const std::size_t positions = numbers.vectors(part.positions, true);
            const std::size_t normals = numbers.vectors(part.normals, false);
            const std::size_t indices = numbers.indices(part.indices, part.positions.size());
            primitives.push_back({{"attributes", {{"POSITION", positions}, {"NORMAL", normals}}},
                                  {"indices", indices},
                                  {"material", part.material},
                                  {"mode", kTriangles}});
        }
        inScene.push_back(nodes.size());
        nodes.push_back({{"name", body.name}, {"mesh", meshes.size()}});
        meshes.push_back({{"name", body.name}, {"primitives", std::move(primitives)}});
    }
    Json materials = Json::array();
    for (const SceneFilament& filament : scene.materials) {
        const core::Color& color = filament.color;
        const Json factor =
            Json::array({linearOf(color.red), linearOf(color.green), linearOf(color.blue), 1.0});
        materials.push_back({{"name", filament.name},
                             {"pbrMetallicRoughness",
                              {{"baseColorFactor", factor},
                               {"metallicFactor", 0.0},
                               {"roughnessFactor", filament.roughness}}}});
    }
    Json root;
    root["asset"] = {{"version", "2.0"}, {"generator", "Fission359"}};
    root["scene"] = 0;
    root["scenes"] = Json::array({Json{{"nodes", std::move(inScene)}}});
    root["nodes"] = std::move(nodes);
    root["meshes"] = std::move(meshes);
    root["materials"] = std::move(materials);
    root["accessors"] = std::move(numbers.accessors);
    root["bufferViews"] = std::move(numbers.views);
    root["buffers"] = Json::array({Json{{"byteLength", numbers.bytes.size()}}});

    std::string text = root.dump();
    text.resize((text.size() + 3) / 4 * 4, ' ');
    const std::uint64_t whole = 12 + 8 + text.size() + 8 + std::uint64_t{numbers.bytes.size()};
    if (whole > std::numeric_limits<std::uint32_t>::max()) {
        return {};
    }
    Bytes out;
    out.reserve(static_cast<std::size_t>(whole));
    putU32(out, 0x46546C67); // "glTF"
    putU32(out, 2);
    putU32(out, static_cast<std::uint32_t>(whole));
    putU32(out, static_cast<std::uint32_t>(text.size()));
    putU32(out, 0x4E4F534A); // "JSON"
    out.insert(out.end(), text.begin(), text.end());
    putU32(out, static_cast<std::uint32_t>(numbers.bytes.size()));
    putU32(out, 0x004E4942); // "BIN"
    out.insert(out.end(), numbers.bytes.begin(), numbers.bytes.end());
    return out;
}

bool exportGlb(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path,
               const std::vector<SceneFilament>& known, const StopExport& stop) {
    const Bytes file = glbOf(bodies, known, stop);
    return !file.empty() && !(stop && stop()) && writeFileAtomically(path, file);
}

std::uint64_t estimateGlbSize(std::uint64_t triangles) noexcept {
    // Three indices of 2 or 4 bytes, and a little more than half a corner of 24 bytes.
    return 1200 + 24 * triangles;
}

} // namespace fission::io
