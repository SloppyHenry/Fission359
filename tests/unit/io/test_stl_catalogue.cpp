// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The catalogue of 20 STL files (tests/fixtures/stl, AP-4.1c): every file is imported, repaired or
// refused as `expected.json` says, with exactly the repairs named there.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/io/mesh_import.h"

#include <nlohmann/json.hpp>

using namespace fission;
namespace fs = std::filesystem;

namespace {

std::vector<std::uint8_t> bytesOf(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string nameOf(io::MeshImportError::Code code) {
    using Code = io::MeshImportError::Code;
    switch (code) {
    case Code::unreadable:
        return "unreadable";
    case Code::empty:
        return "empty";
    case Code::tooLarge:
        return "tooLarge";
    case Code::open:
        return "open";
    case Code::tangled:
        return "tangled";
    case Code::cancelled:
        break;
    }
    return "cancelled";
}

} // namespace

TEST_CASE("STL catalogue: every file ends as expected", "[mesh-import][stl-catalogue]") {
    const fs::path folder = fs::path(FISSION_TEST_FIXTURES_DIR) / "stl";
    std::ifstream list(folder / "expected.json");
    const nlohmann::json expected = nlohmann::json::parse(list);
    REQUIRE(expected.size() == 20);
    const auto kernel = geo::mesh::makeMeshKernel();
    for (const auto& [name, want] : expected.items()) {
        INFO(name);
        const std::vector<std::uint8_t> bytes = bytesOf(folder / name);
        REQUIRE_FALSE(bytes.empty());
        CHECK(bytes.size() <= 1'000'000);
        const std::string result = want.at("result").get<std::string>();
        try {
            const io::MeshFile file = io::importMeshFile(bytes, io::MeshFormat::stl, *kernel);
            REQUIRE(result != "refused");
            CHECK(file.parts.size() == want.at("bodies").get<std::size_t>());
            double volume = 0.0;
            for (const io::MeshPart& part : file.parts) {
                const geo::MeshReport report = kernel->report(kernel->fromTriangles(part.soup));
                CHECK(report.manifold);
                volume += report.volume;
            }
            CHECK(volume == Catch::Approx(want.at("volume").get<double>()).epsilon(1e-5));
            const nlohmann::json repairs = want.value("repairs", nlohmann::json::object());
            CHECK((result == "repaired") == !repairs.empty());
            const auto count = [&repairs](const char* key) {
                return repairs.value(key, std::size_t{0});
            };
            CHECK(file.repairs.closedGaps == count("closedGaps"));
            CHECK(file.repairs.turned == count("turned"));
            CHECK(file.repairs.removed == count("removed"));
            CHECK(file.repairs.joinedPoints == count("joinedPoints"));
            CHECK(file.repairs.merged == count("merged"));
        } catch (const io::MeshImportError& error) {
            CHECK(result == "refused");
            CHECK(nameOf(error.code()) == want.value("code", std::string()));
            CHECK(error.count() == want.value("count", std::size_t{0}));
        }
    }
}
