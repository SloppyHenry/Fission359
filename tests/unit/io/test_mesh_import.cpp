// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Reading mesh files (AP-4.1c): STL as bytes and as text, OBJ. The files come from anywhere, so
// damaged, cut off and lying ones are part of the tests: refused with a code, never a crash.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/io/mesh_import.h"

using Catch::Approx;
using namespace fission;
using io::MeshFormat;
using Code = io::MeshImportError::Code;
using Bytes = std::vector<std::uint8_t>;

namespace {

const std::shared_ptr<const geo::MeshKernel>& kernel() {
    static const std::shared_ptr<const geo::MeshKernel> made = geo::mesh::makeMeshKernel();
    return made;
}

using Triangle = std::array<geo::Point3d, 3>;

// The twelve triangles of a cube, seen from outside counter-clockwise.
std::vector<Triangle> cube(double size, double x = 0.0) {
    const auto corner = [&](int i) {
        return geo::Point3d{x + ((i & 1) != 0 ? size : 0.0), (i & 2) != 0 ? size : 0.0,
                            (i & 4) != 0 ? size : 0.0};
    };
    const int faces[12][3] = {{0, 2, 3}, {0, 3, 1}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4},
                              {2, 6, 7}, {2, 7, 3}, {0, 4, 6}, {0, 6, 2}, {1, 3, 7}, {1, 7, 5}};
    std::vector<Triangle> out;
    for (const auto& face : faces) {
        out.push_back({corner(face[0]), corner(face[1]), corner(face[2])});
    }
    return out;
}

void put32(Bytes& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

Bytes binaryStl(const std::vector<Triangle>& triangles,
                const std::string& header = "made by hand") {
    Bytes out(80, 0);
    std::copy(header.begin(), header.end(), out.begin());
    put32(out, static_cast<std::uint32_t>(triangles.size()));
    for (const Triangle& triangle : triangles) {
        out.insert(out.end(), 12, 0); // no normal: many programs leave it out
        for (const geo::Point3d& p : triangle) {
            for (const double value : {p.x, p.y, p.z}) {
                put32(out, std::bit_cast<std::uint32_t>(static_cast<float>(value)));
            }
        }
        out.insert(out.end(), 2, 0);
    }
    return out;
}

std::string textStl(const std::vector<Triangle>& triangles, const std::string& name) {
    std::string out = "solid " + name + "\n";
    for (const Triangle& triangle : triangles) {
        out += "  facet normal 0 0 0\n    outer loop\n";
        for (const geo::Point3d& p : triangle) {
            out += "      vertex " + std::to_string(p.x) + " " + std::to_string(p.y) + " " +
                   std::to_string(p.z) + "\n";
        }
        out += "    endloop\n  endfacet\n";
    }
    return out + "endsolid " + name + "\n";
}

Bytes bytesOf(const std::string& text) {
    return {text.begin(), text.end()};
}

io::MeshFile read(const Bytes& bytes, MeshFormat format) {
    return io::importMeshFile(bytes, format, *kernel());
}

std::optional<Code> refusal(const Bytes& bytes, MeshFormat format) {
    try {
        read(bytes, format);
    } catch (const io::MeshImportError& error) {
        return error.code();
    }
    return std::nullopt;
}

double volumeOf(const io::MeshPart& part) {
    return kernel()->report(kernel()->fromTriangles(part.soup)).volume;
}

const std::string kCubeObj = "# a cube with square faces\n"
                             "v 0 0 0\nv 10 0 0\nv 10 10 0\nv 0 10 0\n"
                             "v 0 0 10\nv 10 0 10\nv 10 10 10\nv 0 10 10\n"
                             "vn 0 0 1\nvt 0 0\n";

} // namespace

TEST_CASE("mesh import: a binary STL becomes one welded body", "[mesh-import]") {
    const io::MeshFile file = read(binaryStl(cube(10.0, 5.0)), MeshFormat::stl);
    REQUIRE(file.parts.size() == 1);
    CHECK(file.parts[0].soup.positions.size() == 8);
    CHECK(file.parts[0].soup.indices.size() == 36);
    CHECK(volumeOf(file.parts[0]) == Approx(1000.0));
    CHECK(file.box.min.x == Approx(5.0));
    CHECK(file.box.max.x == Approx(15.0));
    CHECK_FALSE(file.unitKnown);
}

TEST_CASE("mesh import: a binary STL whose header says solid is still binary", "[mesh-import]") {
    const Bytes bytes = binaryStl(cube(10.0), "solid exported by some program");
    CHECK(read(bytes, MeshFormat::stl).parts.size() == 1);
}

TEST_CASE("mesh import: bytes after the last triangle do no harm", "[mesh-import]") {
    Bytes bytes = binaryStl(cube(10.0));
    bytes.insert(bytes.end(), 7, 42);
    CHECK(volumeOf(read(bytes, MeshFormat::stl).parts.at(0)) == Approx(1000.0));
}

TEST_CASE("mesh import: a text STL, in capitals, with exponents and Windows line ends",
          "[mesh-import]") {
    std::string text = textStl(cube(10.0), "part");
    std::string windows;
    for (const char c : text) {
        windows +=
            c == '\n' ? std::string("\r\n") : std::string(1, static_cast<char>(std::toupper(c)));
    }
    const std::string ten = "10.000000";
    for (std::size_t at = windows.find(ten); at != std::string::npos; at = windows.find(ten)) {
        windows.replace(at, ten.size(), "+1.0E+01");
    }
    const io::MeshFile file = read(bytesOf(windows), MeshFormat::stl);
    REQUIRE(file.parts.size() == 1);
    CHECK(volumeOf(file.parts[0]) == Approx(1000.0));
}

TEST_CASE("mesh import: two solids in a text STL are two named bodies", "[mesh-import]") {
    const io::MeshFile file = read(
        bytesOf(textStl(cube(10.0), "lid") + textStl(cube(5.0, 20.0), "pot")), MeshFormat::stl);
    REQUIRE(file.parts.size() == 2);
    CHECK(file.parts[0].name == "lid");
    CHECK(file.parts[1].name == "pot");
    CHECK(volumeOf(file.parts[1]) == Approx(125.0));
    CHECK(file.parts[1].box.min.x == Approx(20.0));
    CHECK(file.box.max.x == Approx(25.0));
}

TEST_CASE("mesh import: damaged STL files are refused", "[mesh-import]") {
    const Bytes good = binaryStl(cube(10.0));
    SECTION("nothing at all, and a few bytes") {
        CHECK(refusal({}, MeshFormat::stl) == Code::unreadable);
        CHECK(refusal({'s', 'o'}, MeshFormat::stl) == Code::unreadable);
        CHECK(refusal(Bytes(84, 0), MeshFormat::stl) == Code::empty);
    }
    SECTION("cut off anywhere") {
        for (std::size_t size = 0; size < good.size(); size += 13) {
            const Bytes cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size));
            CHECK(refusal(cut, MeshFormat::stl) == Code::unreadable);
        }
    }
    SECTION("says it has four thousand million triangles") {
        Bytes lying = good;
        std::fill_n(lying.begin() + 80, 4, std::uint8_t{0xFF});
        CHECK(refusal(lying, MeshFormat::stl) == Code::unreadable);
    }
    SECTION("a corner that is no number, or absurdly far away") {
        for (const float bad : {std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::infinity(), 1e30F}) {
            Bytes broken = good;
            const auto bits = std::bit_cast<std::uint32_t>(bad);
            for (std::size_t i = 0; i < 4; ++i) {
                broken[84 + 12 + i] = static_cast<std::uint8_t>(bits >> (8 * i));
            }
            CHECK(refusal(broken, MeshFormat::stl) == Code::unreadable);
        }
    }
    SECTION("text that is cut off, or is something else") {
        const std::string text = textStl(cube(10.0), "part");
        for (std::size_t size = 6; size + 10 < text.size(); size += 37) {
            CHECK(refusal(bytesOf(text.substr(0, size)), MeshFormat::stl) == Code::unreadable);
        }
        CHECK(refusal(bytesOf("solid as a rock, this poem"), MeshFormat::stl) == Code::unreadable);
        CHECK(refusal(bytesOf("<html>404</html>"), MeshFormat::stl) == Code::unreadable);
        CHECK(refusal(bytesOf("solid x\nfacet normal 0 0 0\nvertex 1 2\nendsolid"),
                      MeshFormat::stl) == Code::unreadable);
        CHECK(refusal(bytesOf("solid x\nendsolid x\n"), MeshFormat::stl) == Code::empty);
    }
    SECTION("a flat sheet of no thickness is no body") {
        CHECK(refusal(binaryStl({cube(10.0)[0]}), MeshFormat::stl).has_value());
    }
}

TEST_CASE("mesh import: an OBJ with square faces, normals and texture places", "[mesh-import]") {
    const io::MeshFile file = read(
        bytesOf(kCubeObj + "f 1//1 4//1 3//1 2//1\nf 5/1 6/1 7/1 8/1\nf 1/1/1 2/1/1 6/1/1 5/1/1\n"
                           "f 2 3 7 6\nf 3 4 8 7\nf -4 -1 -5 -8\n"),
        MeshFormat::obj);
    REQUIRE(file.parts.size() == 1);
    CHECK(file.parts[0].soup.indices.size() == 36);
    CHECK(volumeOf(file.parts[0]) == Approx(1000.0));
}

TEST_CASE("mesh import: a face with a dent is cut into the right triangles", "[mesh-import]") {
    // An L, 2 thick: 10 x 10 without the corner of 5 x 5. A plain fan from corner 1 would fail.
    const std::string text =
        "v 0 5 0\nv 0 0 0\nv 10 0 0\nv 10 10 0\nv 5 10 0\nv 5 5 0\n"
        "v 0 5 2\nv 0 0 2\nv 10 0 2\nv 10 10 2\nv 5 10 2\nv 5 5 2\n"
        "f 6 5 4 3 2 1\nf 7 8 9 10 11 12\n"
        "f 1 2 8 7\nf 2 3 9 8\nf 3 4 10 9\nf 4 5 11 10\nf 5 6 12 11\nf 6 1 7 12\n";
    const io::MeshFile file = read(bytesOf(text), MeshFormat::obj);
    const auto report = kernel()->report(kernel()->fromTriangles(file.parts.at(0).soup));
    CHECK(report.volume == Approx(150.0));
    CHECK(report.area == Approx(2 * 75.0 + 40.0 * 2)); // a wrong cut would overlap: more area
}

TEST_CASE("mesh import: the objects of an OBJ are bodies, the groups of one body are not",
          "[mesh-import]") {
    const std::string faces = "f 1 4 3 2\nf 5 6 7 8\n";
    const std::string sides = "f 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";
    SECTION("groups that only close up together") {
        const io::MeshFile file =
            read(bytesOf(kCubeObj + "g caps\n" + faces + "g sides\n" + sides), MeshFormat::obj);
        REQUIRE(file.parts.size() == 1);
        CHECK(volumeOf(file.parts[0]) == Approx(1000.0));
    }
    SECTION("two objects") {
        const std::string second = "v 20 0 0\nv 25 0 0\nv 20 5 0\nv 20 0 5\n"
                                   "f 9 11 10\nf 9 10 12\nf 10 11 12\nf 11 9 12\n";
        const io::MeshFile file = read(
            bytesOf(kCubeObj + "o block\ng a\n" + faces + "g b\n" + sides + "o tip\n" + second),
            MeshFormat::obj);
        REQUIRE(file.parts.size() == 2);
        CHECK(file.parts[0].name == "block");
        CHECK(file.parts[1].name == "tip");
        CHECK(volumeOf(file.parts[1]) == Approx(125.0 / 6.0));
    }
}

TEST_CASE("mesh import: damaged OBJ files are refused", "[mesh-import]") {
    CHECK(refusal({}, MeshFormat::obj) == Code::unreadable);
    CHECK(refusal(bytesOf("hello\n"), MeshFormat::obj) == Code::unreadable);
    CHECK(refusal(bytesOf(kCubeObj), MeshFormat::obj) == Code::empty);
    for (const char* face : {"f 1 2 9\n", "f 0 1 2\n", "f 1 2 -9\n", "f 1 2\n", "f a b c\n",
                             "f 1 2 99999999999999999999\n", "f 1 2 3x\n"}) {
        INFO(face);
        CHECK(refusal(bytesOf(kCubeObj + face), MeshFormat::obj) == Code::unreadable);
    }
    for (const char* point :
         {"v 1 2\n", "v 1 2 nan\n", "v 1 2 1e999\n", "v 1 2 1,5\n", "v 1 2 e\n"}) {
        INFO(point);
        CHECK(refusal(bytesOf(point), MeshFormat::obj) == Code::unreadable);
    }
}

TEST_CASE("mesh import: random bytes and flipped bytes never crash", "[mesh-import]") {
    std::uint32_t state = 12345;
    const auto next = [&state] {
        state = state * 1664525U + 1013904223U;
        return state >> 8U;
    };
    const std::vector<std::pair<Bytes, MeshFormat>> files{
        {binaryStl(cube(10.0)), MeshFormat::stl},
        {bytesOf(textStl(cube(10.0), "part")), MeshFormat::stl},
        {bytesOf(kCubeObj + "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n"),
         MeshFormat::obj}};
    int refused = 0;
    for (const auto& [good, format] : files) {
        for (int round = 0; round < 400; ++round) {
            Bytes bytes = good;
            for (int i = 0; i < 1 + round % 6; ++i) {
                bytes[next() % bytes.size()] = static_cast<std::uint8_t>(next());
            }
            refused += refusal(bytes, format).has_value() ? 1 : 0;
        }
    }
    CHECK(refused > 0);
}

TEST_CASE("mesh import: reading stops when the person cancels", "[mesh-import]") {
    core::CancelSource source;
    source.request_stop();
    try {
        io::importMeshFile(binaryStl(cube(10.0)), MeshFormat::stl, *kernel(), source.token());
        FAIL("it went on");
    } catch (const io::MeshImportError& error) {
        CHECK(error.code() == Code::cancelled);
    }
}
