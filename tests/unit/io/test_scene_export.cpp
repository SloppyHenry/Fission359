// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// GLB and USDZ (AP-3.9): both files are read back by a small reader of their own that also checks
// the rules of the official glTF validator which apply to what we write.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <numbers>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/scene_export.h"

#include <nlohmann/json.hpp>

using Catch::Approx;
using namespace fission::core;
using namespace fission::io;
namespace geo = fission::geo;
using Json = nlohmann::json;
using Bytes = std::vector<std::uint8_t>;
using Vec = std::array<double, 3>;

namespace {

// A box from `low` to `high`, as an export gives it: no normals, a face number per side.
MeshForExport box(const std::string& name, Color color, Vec low, Vec high) {
    MeshForExport body;
    body.name = name;
    body.color = color;
    for (int i = 0; i < 8; ++i) {
        body.mesh.positions.push_back({static_cast<float>((i & 1) != 0 ? high[0] : low[0]),
                                       static_cast<float>((i & 2) != 0 ? high[1] : low[1]),
                                       static_cast<float>((i & 4) != 0 ? high[2] : low[2])});
    }
    // bottom, top, front (-y), back, left, right
    body.mesh.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                         2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    for (std::uint32_t side = 1; side <= 6; ++side) {
        body.mesh.faceIds.insert(body.mesh.faceIds.end(), {side, side});
    }
    return body;
}

MeshForExport kernelBody(const char* type, const std::map<std::string, std::string>& values,
                         ExportQuality quality = ExportQuality::normal) {
    Document document{5};
    FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    const auto kernel = geo::occt::makeKernel();
    FeatureDraft draft = defaultDraft(*registry.find(type));
    for (const auto& [name, text] : values) {
        draft.params.at(name).expression = text;
    }
    const FeatureId id = *document.addFeature(std::move(draft));
    RecomputeCache cache;
    const auto result = recompute(document, registry, *kernel, cache);
    REQUIRE(result.has_value());
    MeshForExport body;
    body.name = type;
    body.color = {200, 100, 50};
    const geo::Solid& solid = result->bodies.at(document.findFeature(id)->outputs.at(0)).solid;
    const geo::TriangleSoup soup =
        kernel->faceTriangles(solid, exportTessellation(quality), body.mesh.faceIds);
    for (const geo::Point3d& p : soup.positions) {
        body.mesh.positions.push_back(
            {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
    }
    body.mesh.indices = soup.indices;
    return body;
}

struct Part {
    std::vector<Vec> points;
    std::vector<Vec> normals;
    std::vector<std::uint32_t> indices;
    Vec color{};
    double roughness = -1.0;
    std::string material;
};
struct ReadBody {
    std::string name;
    std::string identifier; // USD only
    std::vector<Part> parts;

    std::size_t triangles() const {
        std::size_t count = 0;
        for (const Part& part : parts) {
            count += part.indices.size() / 3;
        }
        return count;
    }
    double volume() const {
        double sum = 0.0;
        for (const Part& part : parts) {
            for (std::size_t t = 0; t < part.indices.size(); t += 3) {
                const Vec& a = part.points[part.indices[t]];
                const Vec& b = part.points[part.indices[t + 1]];
                const Vec& c = part.points[part.indices[t + 2]];
                sum += a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) +
                       a[2] * (b[0] * c[1] - b[1] * c[0]);
            }
        }
        return sum / 6.0;
    }
    std::pair<Vec, Vec> bounds() const {
        Vec low{1e30, 1e30, 1e30};
        Vec high{-1e30, -1e30, -1e30};
        for (const Part& part : parts) {
            for (const Vec& p : part.points) {
                for (std::size_t k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], p[k]);
                    high[k] = std::max(high[k], p[k]);
                }
            }
        }
        return {low, high};
    }
};

std::uint32_t u32(const Bytes& file, std::size_t at) {
    REQUIRE(at + 4 <= file.size());
    return file[at] | (std::uint32_t{file[at + 1]} << 8U) | (std::uint32_t{file[at + 2]} << 16U) |
           (std::uint32_t{file[at + 3]} << 24U);
}
std::uint32_t u16(const Bytes& file, std::size_t at) {
    REQUIRE(at + 2 <= file.size());
    return file[at] | (std::uint32_t{file[at + 1]} << 8U);
}

// What holds for every part of both formats.
void checkPart(const Part& part) {
    REQUIRE(part.normals.size() == part.points.size());
    REQUIRE(part.indices.size() % 3 == 0);
    REQUIRE_FALSE(part.indices.empty());
    std::vector<bool> used(part.points.size(), false);
    bool unit = true;
    bool outwards = true;
    bool whole = true;
    for (const Vec& n : part.normals) { // ACCESSOR_VECTOR3_NON_UNIT
        unit = unit && std::abs(std::hypot(n[0], n[1], n[2]) - 1.0) < 5e-4;
    }
    for (std::size_t t = 0; t < part.indices.size(); t += 3) {
        std::array<Vec, 3> p{};
        for (std::size_t k = 0; k < 3; ++k) {
            REQUIRE(part.indices[t + k] < part.points.size()); // ACCESSOR_INDEX_OOB
            used[part.indices[t + k]] = true;
            p[k] = part.points[part.indices[t + k]];
        }
        whole = whole && p[0] != p[1] && p[1] != p[2] && p[2] != p[0];
        const Vec u{p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
        const Vec v{p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
        const Vec n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                    u[0] * v[1] - u[1] * v[0]};
        for (std::size_t k = 0; k < 3; ++k) {
            const Vec& soft = part.normals[part.indices[t + k]];
            outwards = outwards && n[0] * soft[0] + n[1] * soft[1] + n[2] * soft[2] >= 0.0;
        }
    }
    CHECK(unit);
    CHECK(outwards);
    CHECK(whole);
    CHECK(std::ranges::all_of(used, [](bool b) { return b; })); // no left-over points
}

std::vector<ReadBody> readGlb(const Bytes& file) {
    // The frame: GLB_INVALID_MAGIC, GLB_LENGTH_MISMATCH, GLB_CHUNK_..., order and alignment.
    REQUIRE(file.size() > 28);
    CHECK(std::string(file.begin(), file.begin() + 4) == "glTF");
    CHECK(u32(file, 4) == 2);
    REQUIRE(u32(file, 8) == file.size());
    const std::size_t jsonLength = u32(file, 12);
    CHECK(jsonLength % 4 == 0);
    CHECK(u32(file, 16) == 0x4E4F534A);
    REQUIRE(20 + jsonLength + 8 <= file.size());
    const std::size_t binStart = 20 + jsonLength + 8;
    const std::size_t binLength = u32(file, 20 + jsonLength);
    CHECK(binLength % 4 == 0);
    CHECK(u32(file, 24 + jsonLength) == 0x004E4942);
    REQUIRE(binStart + binLength == file.size());
    const auto at = [&file](std::size_t i) {
        return file.begin() + static_cast<std::ptrdiff_t>(i);
    };
    const Json root = Json::parse(at(20), at(20 + jsonLength));

    // Only what the format knows (UNEXPECTED_PROPERTY), and nothing empty (EMPTY_ENTITY).
    const std::set<std::string> known{"asset",     "scene",     "scenes",      "nodes",  "meshes",
                                      "materials", "accessors", "bufferViews", "buffers"};
    for (const auto& [key, value] : root.items()) {
        CHECK(known.contains(key));
        CHECK((!value.is_array() || !value.empty()));
    }
    CHECK(root["asset"]["version"] == "2.0");
    CHECK(root["scene"] == 0);
    REQUIRE(root["buffers"].size() == 1);
    CHECK_FALSE(root["buffers"][0].contains("uri"));
    CHECK(root["buffers"][0]["byteLength"] == binLength); // BUFFER_GLB_CHUNK_TOO_BIG

    std::size_t covered = 0;
    for (const Json& view : root["bufferViews"]) {
        const std::size_t start = view["byteOffset"];
        const std::size_t length = view["byteLength"];
        CHECK(view["buffer"] == 0);
        CHECK(length > 0);
        CHECK(start % 4 == 0);
        CHECK(start >= covered); // nothing twice
        CHECK(start + length <= binLength);
        covered = start + length;
    }
    std::vector<int> usedAccessor(root["accessors"].size(), 0);
    std::vector<int> usedView(root["bufferViews"].size(), 0);
    const auto accessor = [&](const Json& index, int target) -> const Json& {
        const std::size_t i = index;
        REQUIRE(i < root["accessors"].size());
        const Json& found = root["accessors"][i];
        ++usedAccessor[i];
        const std::size_t view = found["bufferView"];
        REQUIRE(view < root["bufferViews"].size());
        ++usedView[view];
        CHECK(root["bufferViews"][view]["target"] == target);
        const int type = found["componentType"];
        const std::size_t each = type == 5123 ? 2 : 4;
        const std::size_t wide = found["type"] == "VEC3" ? 3 : 1;
        CHECK(root["bufferViews"][view]["byteLength"] == std::size_t(found["count"]) * each * wide);
        return found;
    };
    const auto start = [&](const Json& found) {
        return binStart +
               std::size_t(root["bufferViews"][std::size_t(found["bufferView"])]["byteOffset"]);
    };
    const auto vectors = [&](const Json& found) {
        CHECK(found["componentType"] == 5126);
        CHECK(found["type"] == "VEC3");
        std::vector<Vec> out;
        const std::size_t count = found["count"];
        for (std::size_t i = 0; i < count; ++i) {
            Vec v{};
            for (std::size_t k = 0; k < 3; ++k) {
                const std::uint32_t bits = u32(file, start(found) + 12 * i + 4 * k);
                float value = 0.0F;
                std::memcpy(&value, &bits, sizeof value);
                REQUIRE(std::isfinite(value));
                v[k] = value;
            }
            out.push_back(v);
        }
        return out;
    };

    std::vector<ReadBody> bodies;
    REQUIRE(root["scenes"].size() == 1);
    CHECK(root["scenes"][0]["nodes"].size() == root["nodes"].size());
    CHECK(root["meshes"].size() == root["nodes"].size());
    std::set<std::size_t> usedMaterials;
    for (const Json& index : root["scenes"][0]["nodes"]) {
        const Json& node = root["nodes"][std::size_t(index)];
        for (const char* key : {"scale", "matrix", "rotation", "translation"}) {
            CHECK_FALSE(node.contains(key)); // the points are the size themselves
        }
        ReadBody body;
        body.name = node["name"];
        const Json& mesh = root["meshes"][std::size_t(node["mesh"])];
        for (const Json& primitive : mesh["primitives"]) {
            CHECK(primitive["mode"] == 4);
            Part part;
            const Json& positions = accessor(primitive["attributes"]["POSITION"], 34962);
            part.points = vectors(positions);
            part.normals = vectors(accessor(primitive["attributes"]["NORMAL"], 34962));
            const Json& indices = accessor(primitive["indices"], 34963);
            CHECK(indices["type"] == "SCALAR");
            const bool small = indices["componentType"] == 5123;
            CHECK((small || indices["componentType"] == 5125));
            for (std::size_t i = 0; i < std::size_t(indices["count"]); ++i) {
                part.indices.push_back(small ? u16(file, start(indices) + 2 * i)
                                             : u32(file, start(indices) + 4 * i));
                CHECK_FALSE(part.indices.back() == (small ? 0xFFFFU : 0xFFFFFFFFU));
            }
            Vec low = part.points.front(); // ACCESSOR_MIN_MISMATCH, ACCESSOR_MAX_MISMATCH: exactly
            Vec high = low;
            for (const Vec& p : part.points) {
                for (std::size_t k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], p[k]);
                    high[k] = std::max(high[k], p[k]);
                }
            }
            CHECK(positions["min"] == Json(low));
            CHECK(positions["max"] == Json(high));
            const std::size_t chosen = primitive["material"];
            REQUIRE(chosen < root["materials"].size());
            usedMaterials.insert(chosen);
            const Json& material = root["materials"][chosen];
            const Json& look = material["pbrMetallicRoughness"];
            CHECK(look["metallicFactor"] == 0.0);
            CHECK(look["baseColorFactor"].size() == 4);
            CHECK(look["baseColorFactor"][3] == 1.0);
            for (std::size_t k = 0; k < 3; ++k) {
                part.color[k] = look["baseColorFactor"][k];
                CHECK(part.color[k] >= 0.0);
                CHECK(part.color[k] <= 1.0);
            }
            part.roughness = look["roughnessFactor"];
            part.material = material["name"];
            checkPart(part);
            body.parts.push_back(std::move(part));
        }
        bodies.push_back(std::move(body));
    }
    CHECK(std::ranges::all_of(usedAccessor, [](int n) { return n == 1; })); // UNUSED_OBJECT
    CHECK(std::ranges::all_of(usedView, [](int n) { return n == 1; }));
    CHECK(usedMaterials.size() == root["materials"].size());
    return bodies;
}

// The text of the one scene in a USDZ, after checking the ZIP round it.
std::string usdaIn(const Bytes& file) {
    REQUIRE(file.size() > 22 + 46 + 64);
    const std::size_t end = file.size() - 22;
    REQUIRE(u32(file, end) == 0x06054B50);
    CHECK(u16(file, end + 8) == 1);
    CHECK(u16(file, end + 10) == 1);
    const std::size_t directory = u32(file, end + 16);
    CHECK(directory + u32(file, end + 12) == end);
    REQUIRE(u32(file, directory) == 0x02014B50);
    REQUIRE(u32(file, directory + 42) == 0);
    REQUIRE(u32(file, 0) == 0x04034B50);
    for (std::size_t i = 0; i < 24; i += 2) { // version to the length of the name, in both places
        CHECK(u16(file, 4 + i) == u16(file, directory + 6 + i));
    }
    CHECK(u16(file, 8) == 0);     // stored
    CHECK(u16(file, 10) == 0);    // the same time
    CHECK(u16(file, 12) == 0x21); // and day for every file
    const std::size_t size = u32(file, 18);
    CHECK(size == u32(file, 22));
    const std::size_t name = u16(file, 26);
    CHECK(std::string(file.begin() + 30, file.begin() + 30 + static_cast<std::ptrdiff_t>(name)) ==
          "model.usda");
    const std::size_t extra = u16(file, 28);
    CHECK(u16(file, 30 + name + 2) == extra - 4);
    const std::size_t start = 30 + name + extra;
    CHECK(start % 64 == 0);
    REQUIRE(start + size == directory);
    std::string text(file.begin() + static_cast<std::ptrdiff_t>(start),
                     file.begin() + static_cast<std::ptrdiff_t>(directory));
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const char c : text) {
        crc ^= static_cast<unsigned char>(c);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) != 0 ? 0xEDB88320U ^ (crc >> 1U) : crc >> 1U;
        }
    }
    CHECK(~crc == u32(file, 14));
    return text;
}

std::string between(const std::string& line, const std::string& before, const std::string& after) {
    const std::size_t from = line.find(before);
    REQUIRE(from != std::string::npos);
    const std::size_t to = line.rfind(after);
    REQUIRE(to >= from + before.size());
    return line.substr(from + before.size(), to - from - before.size());
}

std::vector<double> numbersOf(std::string text) {
    std::ranges::replace_if(
        text, [](char c) { return c == '(' || c == ')' || c == ',' || c == '[' || c == ']'; }, ' ');
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    std::vector<double> out;
    for (double value = 0.0; stream >> value;) {
        out.push_back(value);
    }
    CHECK(stream.eof());
    return out;
}

std::vector<Vec> vectorsOf(const std::string& text) {
    const std::vector<double> plain = numbersOf(text);
    REQUIRE(plain.size() % 3 == 0);
    std::vector<Vec> out;
    for (std::size_t i = 0; i < plain.size(); i += 3) {
        out.push_back({plain[i], plain[i + 1], plain[i + 2]});
    }
    return out;
}

std::string unquoted(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\') {
            ++i;
            REQUIRE(i < text.size());
        } else {
            REQUIRE(text[i] != '"'); // would end the text too early
        }
        out += text[i];
    }
    return out;
}

// Reads the scene line by line: blocks in { }, with the names of the prims as a path.
std::vector<ReadBody> readUsdz(const Bytes& file) {
    const std::string text = usdaIn(file);
    CHECK(text.starts_with("#usda 1.0\n"));
    CHECK(text.find("    metersPerUnit = 0.001\n") != std::string::npos);
    CHECK(text.find("    upAxis = \"Y\"\n") != std::string::npos);
    CHECK(text.find("    defaultPrim = \"Model\"\n") != std::string::npos);
    std::vector<ReadBody> bodies;
    std::map<std::string, Part> materials;
    std::vector<std::string> path;
    std::set<std::string> paths;
    std::string pending;
    std::string kind;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);) {
        const std::size_t indent = line.find_first_not_of(' ');
        if (indent == std::string::npos) {
            continue;
        }
        const std::string words = line.substr(indent);
        const std::string here = [&] {
            std::string all;
            for (const std::string& part : path) {
                all += "/" + part;
            }
            return all;
        }();
        if (words.starts_with("def ")) {
            kind = words.substr(4, words.find(' ', 4) - 4);
            pending = between(words, "\"", "\"");
            CHECK(pending.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                            "0123456789_") == std::string::npos);
            CHECK_FALSE((pending[0] >= '0' && pending[0] <= '9'));
            CHECK(paths.insert(here + "/" + pending).second); // every name once
            if (kind == "Xform" && path.size() == 1) {
                bodies.push_back({{}, pending, {}});
            } else if (kind == "Mesh") {
                REQUIRE_FALSE(bodies.empty());
                bodies.back().parts.emplace_back();
            }
        } else if (words == "{") {
            path.push_back(pending);
        } else if (words == "}") {
            REQUIRE_FALSE(path.empty());
            path.pop_back();
        } else if (words.starts_with("displayName = ")) {
            const std::string name = unquoted(between(words, "displayName = \"", "\""));
            if (kind == "Material") {
                materials[here + "/" + pending].material = name;
            } else {
                bodies.back().name = name;
            }
        } else if (words.starts_with("color3f inputs:diffuseColor")) {
            materials[here.substr(0, here.rfind('/'))].color =
                vectorsOf(between(words, "= ", ")")).front();
        } else if (words.starts_with("float inputs:roughness")) {
            materials[here.substr(0, here.rfind('/'))].roughness =
                numbersOf(words.substr(words.find('=') + 1)).front();
        } else if (words.starts_with("rel material:binding")) {
            const auto found = materials.find(between(words, "<", ">"));
            REQUIRE(found != materials.end());
            Part& part = bodies.back().parts.back();
            part.color = found->second.color;
            part.roughness = found->second.roughness;
            part.material = found->second.material;
        } else if (words.starts_with("int[] faceVertexIndices")) {
            for (const double value : numbersOf(between(words, "[] faceVertexIndices = ", "]"))) {
                bodies.back().parts.back().indices.push_back(static_cast<std::uint32_t>(value));
            }
        } else if (words.starts_with("int[] faceVertexCounts")) {
            const auto counts = numbersOf(between(words, "[] faceVertexCounts = ", "]"));
            CHECK(std::ranges::all_of(counts, [](double n) { return n == 3.0; }));
        } else if (words.starts_with("normal3f[] normals")) {
            bodies.back().parts.back().normals = vectorsOf(between(words, "normals = ", "]"));
        } else if (words.starts_with("point3f[] points")) {
            bodies.back().parts.back().points = vectorsOf(between(words, "points = ", "]"));
        }
    }
    CHECK(path.empty());
    for (const ReadBody& body : bodies) {
        for (const Part& part : body.parts) {
            checkPart(part);
        }
    }
    return bodies;
}

struct Folder {
    std::filesystem::path path;
    Folder()
        : path(std::filesystem::temp_directory_path() /
               ("fission-scene-test-" + std::to_string(::getpid()) + "-" +
                std::to_string(std::random_device{}()))) {
        std::filesystem::create_directories(path);
    }
    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
};

Bytes contentOf(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

} // namespace

TEST_CASE("scene export: size, axes and place of a box in both files", "[export][scene]") {
    // 20 wide, 30 deep, 40 high, away from the middle and above the bed; the front is red.
    MeshForExport body = box("Box", {255, 255, 255}, {110, 200, 5}, {130, 230, 45});
    body.faceColors[3] = {255, 0, 0};
    const auto check = [](const std::vector<ReadBody>& bodies, double unit) {
        REQUIRE(bodies.size() == 1);
        CHECK(bodies[0].triangles() == 12);
        const auto [low, high] = bodies[0].bounds();
        CHECK(low[0] == Approx(-10 * unit));
        CHECK(high[0] == Approx(10 * unit));
        CHECK(low[1] == 0.0); // on the ground
        CHECK(high[1] == Approx(40 * unit));
        CHECK(low[2] == Approx(-15 * unit));
        CHECK(high[2] == Approx(15 * unit));
        CHECK(bodies[0].volume() == Approx(24000 * unit * unit * unit));
        REQUIRE(bodies[0].parts.size() == 2);
        const Part& red = bodies[0].parts[1];
        CHECK(red.color == Vec{1, 0, 0});
        CHECK(red.points.size() == 4);
        for (std::size_t i = 0; i < red.points.size(); ++i) {
            CHECK(red.points[i][2] == Approx(15 * unit)); // the front looks along +z
            CHECK(red.normals[i] == Vec{0, 0, 1});
        }
        CHECK(bodies[0].parts[0].points.size() == 20); // five sides, their edges sharp
    };
    check(readGlb(glbOf({body})), 0.001);
    check(readUsdz(usdzOf({body})), 1.0);
}

TEST_CASE("scene export: round is soft, edges are sharp, the volume stays", "[export][scene]") {
    const MeshForExport pin = kernelBody("cylinder", {{"radius", "10"}, {"height", "20"}});
    const double volume = std::numbers::pi * 100.0 * 20.0;
    for (const auto& [bodies, unit] :
         {std::pair{readGlb(glbOf({pin})), 0.001}, std::pair{readUsdz(usdzOf({pin})), 1.0}}) {
        REQUIRE(bodies.size() == 1);
        CHECK(bodies[0].triangles() == pin.mesh.triangleCount());
        CHECK(bodies[0].volume() / (unit * unit * unit) == Approx(volume).epsilon(0.003));
        const Part& part = bodies[0].parts.at(0);
        double worst = 0.0;
        for (std::size_t i = 0; i < part.points.size(); ++i) {
            const Vec& p = part.points[i];
            const Vec& n = part.normals[i];
            if (std::abs(n[1]) > 0.5) {
                CHECK(std::abs(n[1]) == 1.0); // the lids stay flat up to the edge
                continue;
            }
            const double radius = std::hypot(p[0], p[2]);
            worst = std::max(worst, std::hypot(n[0] - p[0] / radius, n[1], n[2] - p[2] / radius));
        }
        CHECK(worst < 0.01);
    }
    const ReadBody ball = readGlb(glbOf({kernelBody("sphere", {{"radius", "15"}})})).at(0);
    double worst = 0.0;
    for (std::size_t i = 0; i < ball.parts[0].points.size(); ++i) {
        const Vec& p = ball.parts[0].points[i];
        const Vec& n = ball.parts[0].normals[i];
        worst = std::max(worst, std::hypot(n[0] - p[0] / 0.015, n[1] - (p[1] - 0.015) / 0.015,
                                           n[2] - p[2] / 0.015));
    }
    CHECK(worst < 0.05);
}

TEST_CASE("scene export: names survive, and USD gets one of its own for each", "[export][scene]") {
    const std::vector<std::string> names{"Größe \"M\"",    "Körper 1", "Körper 1", "Körper_1",
                                         "3 Räder\\Achse", "",         "日本",     "Materials",
                                         "a\nb",           "</script>"};
    std::vector<MeshForExport> bodies;
    double x = 0.0;
    for (const std::string& name : names) {
        bodies.push_back(box(name, {10, 20, 30}, {x, 0, 0}, {x + 5, 5, 5}));
        x += 10.0;
    }
    const std::vector<ReadBody> glb = readGlb(glbOf(bodies));
    const std::vector<ReadBody> usd = readUsdz(usdzOf(bodies)); // checks the identifiers
    REQUIRE(glb.size() == names.size());
    REQUIRE(usd.size() == names.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
        CHECK(glb[i].name == names[i]);
        CHECK(usd[i].name == (names[i] == "a\nb" ? "a b" : names[i]));
    }
    CHECK(usd[1].identifier == "K_rper_1");
    CHECK(usd[2].identifier == "K_rper_1_2");
    CHECK(usd[4].identifier == "_3_R_der_Achse");
    CHECK(usd[5].identifier == "Body");
    // Half a letter is no reason for a file nobody can read.
    CHECK(readGlb(glbOf({box("a\xC3", {1, 2, 3}, {0, 0, 0}, {1, 1, 1})})).at(0).name == "a?");
}

TEST_CASE("scene export: a material for every colour, as light and with its filament",
          "[export][scene]") {
    MeshForExport one = box("One", {128, 64, 255}, {0, 0, 0}, {10, 10, 10});
    one.faceColors[2] = {0, 0, 0};
    const MeshForExport two = box("Two", {128, 64, 255}, {20, 0, 0}, {30, 10, 10});
    const std::vector<SceneFilament> known{
        {"Seide \"Lila\"", {128, 64, 255}, roughnessOf(FilamentMaterial::silk)}};
    for (const auto& bodies :
         {readGlb(glbOf({one, two}, known)), readUsdz(usdzOf({one, two}, known))}) {
        REQUIRE(bodies.size() == 2);
        REQUIRE(bodies[0].parts.size() == 2);
        REQUIRE(bodies[1].parts.size() == 1);
        const Part& lilac = bodies[0].parts[0];
        CHECK(lilac.material == "Seide \"Lila\"");
        CHECK(lilac.roughness == Approx(0.35));
        CHECK(lilac.color[0] == Approx(0.215861).margin(1e-6)); // sRGB 128, not 0.5
        CHECK(lilac.color[1] == Approx(0.051269).margin(1e-6));
        CHECK(lilac.color[2] == 1.0);
        CHECK(bodies[1].parts[0].material == lilac.material); // the same one, not a second
        CHECK(bodies[0].parts[1].material == "#000000");
        CHECK(bodies[0].parts[1].roughness == Approx(0.8));
        CHECK(bodies[0].parts[1].color == Vec{0, 0, 0});
    }
}

TEST_CASE("scene export: the same bodies give the same bytes, large ones too", "[export][scene]") {
    const MeshForExport ball = kernelBody("sphere", {{"radius", "15"}});
    CHECK(glbOf({ball}) == glbOf({ball}));
    CHECK(usdzOf({ball}) == usdzOf({ball}));

    // More points than two bytes can count: a sheet of tents, closed below by nothing.
    MeshForExport field;
    field.name = "Field";
    constexpr std::uint32_t kSide = 300;
    for (std::uint32_t y = 0; y < kSide; ++y) {
        for (std::uint32_t x = 0; x < kSide; ++x) {
            field.mesh.positions.push_back({static_cast<float>(x), static_cast<float>(y),
                                            0.1F * static_cast<float>((x * 7 + y * 3) % 5)});
        }
    }
    for (std::uint32_t y = 0; y + 1 < kSide; ++y) {
        for (std::uint32_t x = 0; x + 1 < kSide; ++x) {
            const std::uint32_t at = y * kSide + x;
            field.mesh.indices.insert(field.mesh.indices.end(),
                                      {at, at + 1, at + kSide + 1, at, at + kSide + 1, at + kSide});
        }
    }
    const ReadBody large = readGlb(glbOf({field})).at(0);
    CHECK(large.parts[0].points.size() > 65535);
    CHECK(large.triangles() == field.mesh.triangleCount());
}

TEST_CASE("scene export: the size on the card is about right", "[export][scene]") {
    for (const char* type : {"cylinder", "sphere", "box", "torus"}) {
        CAPTURE(type);
        const MeshForExport body = kernelBody(type, {});
        const std::uint64_t triangles = body.mesh.triangleCount();
        const auto ratio = [](std::uint64_t guess, std::size_t real) {
            return static_cast<double>(guess) / static_cast<double>(real);
        };
        const double glb = ratio(estimateGlbSize(triangles), glbOf({body}).size());
        const double usdz = ratio(estimateUsdzSize(triangles), usdzOf({body}).size());
        CAPTURE(triangles, glb, usdz);
        CHECK(glb > 0.6);
        CHECK(glb < 1.7);
        CHECK(usdz > 0.6);
        CHECK(usdz < 1.7);
    }
}

TEST_CASE("scene export: nothing to write, stopped, or no folder leaves no file",
          "[export][scene]") {
    const Folder folder;
    const MeshForExport body = box("Box", {1, 2, 3}, {0, 0, 0}, {1, 1, 1});
    MeshForExport none;
    none.name = "None";
    CHECK(glbOf({}).empty());
    CHECK(usdzOf({none}).empty());
    CHECK(readGlb(glbOf({none, body})).size() == 1);
    CHECK_FALSE(exportGlb({}, folder.path / "a.glb"));
    CHECK_FALSE(exportUsdz({body}, folder.path / "b.usdz", {}, [] { return true; }));
    CHECK_FALSE(exportGlb({body}, folder.path / "missing" / "c.glb"));
    CHECK(std::filesystem::is_empty(folder.path));
    REQUIRE(exportGlb({body}, folder.path / "d.glb"));
    REQUIRE(exportUsdz({body}, folder.path / "e.usdz"));
    CHECK(contentOf(folder.path / "d.glb") == glbOf({body}));
    CHECK(contentOf(folder.path / "e.usdz") == usdzOf({body}));
}
