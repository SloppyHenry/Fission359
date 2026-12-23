// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Every motif of the library (AP-5.9b), with a height for each layer, at its recommended width:
// raised on a plate and as a body of its own.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/motif.h"

using Catch::Approx;
using fission::io::Motif;
namespace geo = fission::geo;

namespace {

std::vector<Motif> library() {
    std::vector<std::filesystem::path> paths;
    for (const auto& file : std::filesystem::recursive_directory_iterator(FISSION_MOTIFS_DIR)) {
        if (file.path().extension() == ".svg") {
            paths.push_back(file.path());
        }
    }
    std::ranges::sort(paths);
    std::vector<Motif> motifs;
    for (const auto& path : paths) {
        std::ifstream file(path, std::ios::binary);
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
        REQUIRE(readMotif(bytes, motifs.emplace_back()).error == fission::io::MotifError::none);
    }
    return motifs;
}

geo::ReliefSpec specOf(const Motif& motif, double first, double step) {
    geo::ReliefSpec spec;
    for (const auto& layer : motif.layers) {
        spec.layers.push_back(layer.shape);
    }
    for (const int level : geo::layerLevels(spec.layers)) {
        spec.heights.push_back(first + step * level);
    }
    spec.width = motif.width;
    spec.prefix = "motif/";
    return spec;
}

struct Plate {
    geo::NamedSolid solid;
    std::uint32_t top = 0;
    double volume = 0.0;

    Plate(const geo::GeometryKernel& kernel, const Motif& motif, geo::ReliefSpec& spec) {
        const double x = motif.width + 4.0;
        const double y = motif.height + 4.0;
        solid = kernel.makeBox(x, y, 3.0, {}, 0.0);
        top = std::ranges::find(solid.faces, "top", &geo::NamedFace::role)->faceId;
        volume = x * y * 3.0;
        spec.frame.origin = {x / 2.0, y / 2.0, 3.0};
    }
};

// What is seen of each layer by the area of its faces, and that nothing is without a name.
std::map<std::string, double> areasOf(const geo::GeometryKernel& kernel,
                                      const geo::NamedSolid& made, std::size_t layers) {
    std::map<std::string, double> areas;
    const auto looks = kernel.signatures(made.solid);
    for (const geo::NamedFace& face : made.faces) {
        const auto at = std::ranges::find(looks.faces, face.faceId, &geo::ElementSignature::id);
        REQUIRE(at != looks.faces.end());
        for (std::size_t i = 1; i <= layers; ++i) {
            const std::string front = "motif/layer" + std::to_string(i) + "/top";
            if (face.role.starts_with(front)) {
                areas[front] += at->size;
            }
        }
    }
    return areas;
}

void checkMotif(const Motif& motif, const geo::GeometryKernel& kernel) {
    INFO(motif.id);
    try {
        geo::ReliefSpec spec = specOf(motif, 0.6, 0.4);
        const Plate plate(kernel, motif, spec);
        const geo::NamedSolid raised = kernel.relief(plate.solid, plate.top, spec);
        const geo::SolidReport report = kernel.measure(raised.solid);
        CHECK(report.valid);
        CHECK(report.solids == 1);
        const auto areas = areasOf(kernel, raised, spec.layers.size());
        CHECK(areas.size() == spec.layers.size()); // each can be seen
        double expected = plate.volume;
        for (std::size_t i = 0; i < spec.layers.size(); ++i) {
            const auto at = areas.find("motif/layer" + std::to_string(i + 1) + "/top");
            expected += at == areas.end() ? 0.0 : at->second * spec.heights[i];
        }
        CHECK(report.volume == Approx(expected).epsilon(1e-4));

        spec = specOf(motif, 2.0, 0.6);
        const geo::NamedSolid body = kernel.reliefBody(spec);
        const geo::SolidReport own = kernel.measure(body.solid);
        CHECK(own.valid);
        double volume = 0.0;
        for (const auto& [name, area] : areasOf(kernel, body, spec.layers.size())) {
            const std::size_t digit = std::string("motif/layer").size();
            volume += area * spec.heights[std::stoul(name.substr(digit)) - 1];
        }
        CHECK(own.volume == Approx(volume).epsilon(1e-4));
        CHECK(own.boxMax.x - own.boxMin.x == Approx(motif.width).margin(0.01));
        CHECK(own.boxMin.z == Approx(0.0).margin(1e-6));
    } catch (const geo::GeometryError& error) {
        FAIL_CHECK(motif.id << ": " << error.what());
    }
}

} // namespace

// In parts, so that no single test runs for minutes under the sanitizers.
TEMPLATE_TEST_CASE_SIG("library motifs: each stands in layers on a plate and alone", "[motifs]",
                       ((int part), part), 0, 1, 2, 3, 4, 5, 6, 7) {
    const auto kernel = geo::occt::makeKernel();
    const std::vector<Motif> all = library();
    CHECK(all.size() >= 150);
    for (std::size_t i = part; i < all.size(); i += 8) {
        checkMotif(all[i], *kernel);
    }
}

// Not part of a normal run: prints how long each motif takes on a flat face.
TEST_CASE("library motifs: how long each takes", "[.speed]") {
    const auto kernel = geo::occt::makeKernel();
    std::vector<std::pair<double, std::string>> times;
    for (const Motif& motif : library()) {
        geo::ReliefSpec spec = specOf(motif, 0.6, 0.4);
        const Plate plate(*kernel, motif, spec);
        const auto from = std::chrono::steady_clock::now();
        try {
            kernel->relief(plate.solid, plate.top, spec);
        } catch (const geo::GeometryError& error) {
            std::cout << motif.id << ": " << error.what() << "\n";
        }
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - from;
        times.emplace_back(took.count(), motif.id);
    }
    std::ranges::sort(times);
    std::cout << "median " << times[times.size() / 2].first << " s, 90 % below "
              << times[times.size() * 9 / 10].first << " s\n";
    for (std::size_t i = times.size() - std::min<std::size_t>(times.size(), 15); i < times.size();
         ++i) {
        std::cout << times[i].second << " " << times[i].first << " s\n";
    }
}
