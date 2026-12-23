// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// USDZ: a ZIP without compression whose files start at multiples of 64 bytes, here with one scene
// as text (USDA).

#include <algorithm>
#include <charconv>
#include <limits>
#include <set>

#include "atomic_file.h"
#include "scene_mesh.h"

namespace fission::io {

namespace {

using Bytes = std::vector<std::uint8_t>;

// The shortest digits that give the same value, with a point whatever the language.
template <class Number> void put(std::string& out, Number value) {
    char buffer[48];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value);
    out.append(buffer, result.ptr);
}

void put(std::string& out, const std::array<float, 3>& v) {
    out += '(';
    put(out, v[0]);
    out += ", ";
    put(out, v[1]);
    out += ", ";
    put(out, v[2]);
    out += ')';
}

template <class Item> void putList(std::string& out, const std::vector<Item>& items) {
    out += '[';
    for (std::size_t i = 0; i < items.size(); ++i) {
        out += i == 0 ? "" : ", ";
        put(out, items[i]);
    }
    out += "]\n";
}

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) {
            out += ' '; // a name is one line
        } else {
            out += c;
        }
    }
    return out + '"';
}

// Names of USD are letters, digits and "_", no digit first, and every one only once.
class Identifiers {
public:
    std::string of(const std::string& name, const char* otherwise) {
        std::string plain;
        for (const char c : name) {
            const auto byte = static_cast<unsigned char>(c);
            const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            if (letter || (c >= '0' && c <= '9')) {
                plain += c;
            } else if ((byte & 0xC0U) != 0x80U) { // one "_" for a letter of several bytes
                plain += '_';
            }
        }
        if (std::ranges::all_of(plain, [](char c) { return c == '_'; })) {
            plain = otherwise;
        } else if (plain.front() >= '0' && plain.front() <= '9') {
            plain.insert(plain.begin(), '_');
        }
        std::string made = plain;
        for (int i = 2; !used_.insert(made).second; ++i) {
            made = plain + "_" + std::to_string(i);
        }
        return made;
    }

private:
    std::set<std::string> used_;
};

std::string usdaOf(const Scene& scene, const StopExport& stop) {
    std::string out = "#usda 1.0\n"
                      "(\n"
                      "    defaultPrim = \"Model\"\n"
                      "    metersPerUnit = 0.001\n"
                      "    upAxis = \"Y\"\n"
                      ")\n\n"
                      "def Xform \"Model\" (\n"
                      "    kind = \"component\"\n"
                      ")\n{\n"
                      "    def Scope \"Materials\"\n    {\n";
    Identifiers materialNames;
    std::vector<std::string> materials;
    for (const SceneFilament& filament : scene.materials) {
        const std::string id = materialNames.of(filament.name, "Material");
        materials.push_back("/Model/Materials/" + id);
        out += "        def Material \"" + id +
               "\" (\n            displayName = " + quoted(filament.name) +
               "\n        )\n        {\n            token outputs:surface.connect = <" +
               materials.back() +
               "/Surface.outputs:surface>\n\n"
               "            def Shader \"Surface\"\n            {\n"
               "                uniform token info:id = \"UsdPreviewSurface\"\n"
               "                color3f inputs:diffuseColor = (";
        put(out, linearOf(filament.color.red));
        out += ", ";
        put(out, linearOf(filament.color.green));
        out += ", ";
        put(out, linearOf(filament.color.blue));
        out += ")\n                float inputs:metallic = 0\n"
               "                float inputs:roughness = ";
        put(out, filament.roughness);
        out += "\n                token outputs:surface\n            }\n        }\n";
    }
    out += "    }\n";

    Identifiers bodyNames;
    bodyNames.of("Materials", "Materials"); // taken
    for (const SceneBody& body : scene.bodies) {
        out += "\n    def Xform \"" + bodyNames.of(body.name, "Body") +
               "\" (\n        displayName = " + quoted(body.name) + "\n    )\n    {\n";
        int number = 0;
        for (const ScenePart& part : body.parts) {
            if (stop && stop()) {
                return {};
            }
            std::array<float, 3> low = part.positions.front();
            std::array<float, 3> high = low;
            for (const auto& p : part.positions) {
                for (std::size_t k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], p[k]);
                    high[k] = std::max(high[k], p[k]);
                }
            }
            out += "        def Mesh \"Mesh_" + std::to_string(++number) +
                   "\" (\n            prepend apiSchemas = [\"MaterialBindingAPI\"]\n"
                   "        )\n        {\n            float3[] extent = [";
            put(out, low);
            out += ", ";
            put(out, high);
            out += "]\n            int[] faceVertexCounts = ";
            putList(out, std::vector<int>(part.indices.size() / 3, 3));
            out += "            int[] faceVertexIndices = ";
            putList(out, part.indices);
            out += "            rel material:binding = <" + materials[part.material] +
                   ">\n            normal3f[] normals = ";
            putList(out, part.normals);
            out.pop_back(); // the end of the line
            out += " (\n                interpolation = \"vertex\"\n            )\n"
                   "            point3f[] points = ";
            putList(out, part.positions);
            out += "            uniform token subdivisionScheme = \"none\"\n        }\n";
        }
        out += "    }\n";
    }
    return out + "}\n";
}

void putU16(Bytes& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
}

void putU32(Bytes& out, std::uint32_t value) {
    putU16(out, value);
    putU16(out, value >> 16U);
}

std::uint32_t crcOf(const std::string& data) {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value & 1U) != 0 ? 0xEDB88320U ^ (value >> 1U) : value >> 1U;
        }
        table[i] = value;
    }
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const char c : data) {
        crc = table[(crc ^ static_cast<unsigned char>(c)) & 0xFFU] ^ (crc >> 8U);
    }
    return ~crc;
}

// A ZIP with one file in it, not compressed.
Bytes zipOf(const std::string& name, const std::string& data) {
    constexpr std::uint32_t kDay = (0U << 9U) | (1U << 5U) | 1U; // 1 January 1980, always
    const std::uint32_t crc = crcOf(data);
    const auto size = static_cast<std::uint32_t>(data.size());
    const auto common = [&](Bytes& out, std::size_t extra) {
        putU16(out, 10); // needs version 1.0
        putU16(out, 0);  // no flags
        putU16(out, 0);  // stored
        putU16(out, 0);  // midnight
        putU16(out, kDay);
        putU32(out, crc);
        putU32(out, size);
        putU32(out, size);
        putU16(out, static_cast<std::uint32_t>(name.size()));
        putU16(out, static_cast<std::uint32_t>(extra));
    };
    // An extra field (its own head takes 4 bytes) moves the data to a multiple of 64.
    const std::size_t head = 30 + name.size() + 4;
    const std::size_t padding = (64 - head % 64) % 64;
    Bytes out;
    out.reserve(data.size() + 256);
    putU32(out, 0x04034B50);
    common(out, 4 + padding);
    out.insert(out.end(), name.begin(), name.end());
    putU16(out, 0x1986); // the number USD uses for it
    putU16(out, static_cast<std::uint32_t>(padding));
    out.resize(out.size() + padding, 0);
    out.insert(out.end(), data.begin(), data.end());

    const auto directory = static_cast<std::uint32_t>(out.size());
    putU32(out, 0x02014B50);
    putU16(out, 10); // made by version 1.0
    common(out, 0);
    putU16(out, 0); // no comment
    putU16(out, 0); // the first disk
    putU16(out, 0);
    putU32(out, 0);
    putU32(out, 0); // the file starts at 0
    out.insert(out.end(), name.begin(), name.end());
    const auto end = static_cast<std::uint32_t>(out.size());

    putU32(out, 0x06054B50);
    putU16(out, 0);
    putU16(out, 0);
    putU16(out, 1);
    putU16(out, 1);
    putU32(out, end - directory);
    putU32(out, directory);
    putU16(out, 0);
    return out;
}

} // namespace

Bytes usdzOf(const std::vector<MeshForExport>& bodies, const std::vector<SceneFilament>& known,
             const StopExport& stop) {
    const Scene scene = sceneOf(bodies, known, 1.0, stop);
    if (scene.bodies.empty()) {
        return {};
    }
    const std::string text = usdaOf(scene, stop);
    if (text.empty() || text.size() > std::numeric_limits<std::uint32_t>::max() - 1024U) {
        return {};
    }
    return zipOf("model.usda", text);
}

bool exportUsdz(const std::vector<MeshForExport>& bodies, const std::filesystem::path& path,
                const std::vector<SceneFilament>& known, const StopExport& stop) {
    const Bytes file = usdzOf(bodies, known, stop);
    return !file.empty() && !(stop && stop()) && writeFileAtomically(path, file);
}

std::uint64_t estimateUsdzSize(std::uint64_t triangles) noexcept {
    // As text: three indices, and a little more than half a corner with its normal.
    return 1500 + 65 * triangles;
}

} // namespace fission::io
