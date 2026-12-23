// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The parts the program brings along (resources/parts/, AP-5.3): each is valid over the whole
// range of its measures, with the volume it should have.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/part_file.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;
namespace fs = std::filesystem;

namespace {

using Sizes = std::map<std::string, double>;
constexpr double kPi = std::numbers::pi;

Part partOf(const std::string& key) {
    auto opened = fission::io::openPart(fs::path(FISSION_PARTS_DIR) / (key + ".fissionpart"));
    REQUIRE(opened.part);
    return std::move(*opened.part);
}

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    RecomputeCache cache;

    World() { fission::features::registerBuiltinFeatures(registry); }

    geo::SolidReport report(Part& part, const Sizes& sizes) {
        for (const auto& [name, value] : sizes) {
            INFO(name << " = " << value);
            const auto index = part.document.indexOfParameter(name);
            REQUIRE(index);
            part.document.setParameterExpression(name, std::to_string(value));
        }
        const auto result = recompute(part.document, registry, *kernel, cache);
        REQUIRE(result);
        for (const FeatureState& state : result->features) {
            REQUIRE(state.status == FeatureStatus::ok);
        }
        return kernel->measure(result->bodies.at(*bodyOf(part.document)).solid);
    }

    // Every corner of the ranges of the measures `varied`, and its middle.
    template <typename Check>
    void corners(Part& part, const std::vector<std::string>& varied, const Check& check) {
        std::vector<Sizes> all{{}};
        for (const PartMeasure& measure : part.info.measures) {
            if (std::find(varied.begin(), varied.end(), measure.name) == varied.end()) {
                continue;
            }
            std::vector<Sizes> next;
            for (const Sizes& sizes : all) {
                for (const double value : {measure.range.min, measure.range.max}) {
                    Sizes more = sizes;
                    more[measure.name] = value;
                    next.push_back(std::move(more));
                }
            }
            all = std::move(next);
        }
        for (const Sizes& sizes : all) {
            std::string text;
            for (const auto& [name, value] : sizes) {
                text += name + "=" + std::to_string(value) + " ";
            }
            INFO(text);
            const geo::SolidReport report = this->report(part, sizes);
            CHECK(report.valid);
            CHECK(report.volume > 0.0);
            check(sizes, report);
        }
    }
};

// The area the foot adds to the ring of the eyelet, by summing thin strips.
double eyeletVolume(double hole, double rim, double thickness) {
    const double outer = hole / 2 + rim;
    const double inner = hole / 2;
    const double middle = hole / 2 + 2 * rim;
    double area = kPi * (outer * outer - inner * inner);
    constexpr int kStrips = 200000;
    for (int i = 0; i < kStrips; ++i) {
        const double y = outer / 2 * (i + 0.5) / kStrips; // one half of the foot
        area += 2 * outer / 2 / kStrips * (middle - std::sqrt(outer * outer - y * y));
    }
    return area * thickness;
}

double holeVolume(double diameter, double sink, double depth) {
    const double r = diameter / 2;
    const double top = r + sink;
    return kPi * r * r * (depth - sink) + kPi * sink / 3 * (r * r + r * top + top * top);
}

} // namespace

TEST_CASE("the parts of the library are complete", "[parts]") {
    int count = 0;
    for (const auto& entry : fs::directory_iterator(fs::path(FISSION_PARTS_DIR))) {
        INFO(entry.path().filename().string());
        const auto opened = fission::io::openPart(entry.path());
        REQUIRE(opened.part);
        const PartInfo& info = opened.part->info;
        CHECK(info.key + ".fissionpart" == entry.path().filename().string());
        CHECK_FALSE(opened.part->previewPng.empty());
        CHECK(info.license == "CC0-1.0");
        CHECK_FALSE(info.docks.empty());
        for (const LocalText* text : {&info.name, &info.description, &info.keywords}) {
            CHECK(text->contains("de"));
            CHECK(text->contains("en"));
        }
        for (const PartMeasure& measure : info.measures) {
            INFO(measure.name);
            for (const char* language : {"de", "en"}) {
                CHECK(isValidMeasureName(measure.label.at(language)));
                CHECK_FALSE(measure.comment.at(language).empty());
            }
        }
        ++count;
    }
    CHECK(count == 3);
}

TEST_CASE("the hanging loop is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("eyelet");
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(eyeletVolume(5, 2.5, 3)).epsilon(1e-5));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(12.5));
    CHECK(plain.boxMax.x == Approx(1.5));
    CHECK(plain.boxMax.y == Approx(5));
    world.corners(
        part, {"Hole", "Rim", "Thickness"}, [](const Sizes& s, const geo::SolidReport& report) {
            CHECK(report.solids == 1);
            CHECK(report.volume ==
                  Approx(eyeletVolume(s.at("Hole"), s.at("Rim"), s.at("Thickness"))).epsilon(1e-5));
        });
}

TEST_CASE("the screw holes are valid over their whole range", "[parts][golden]") {
    World world;
    Part part = partOf("screwHoles");
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.solids == 4);
    CHECK(plain.volume == Approx(4 * holeVolume(4.5, 2.2, 20)).epsilon(1e-6));
    CHECK(plain.boxMax.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMin.z == Approx(-20));
    CHECK(plain.boxMax.x == Approx(15 + 2.25 + 2.2));
    CHECK(plain.boxMin.x == Approx(-15 - 2.25 - 2.2));
    world.corners(part, {"Diameter", "Sink", "Depth"},
                  [](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 4);
                      CHECK(report.volume ==
                            Approx(4 * holeVolume(s.at("Diameter"), s.at("Sink"), s.at("Depth")))
                                .epsilon(1e-6));
                  });
    // The widest heads as close together as they go: they do not touch.
    world.report(part, {{"Diameter", 8}, {"Sink", 4}, {"Depth", 10}});
    world.corners(part, {"Columns", "Rows", "SpacingX", "SpacingY"},
                  [](const Sizes& s, const geo::SolidReport& report) {
                      const double count = s.at("Columns") * s.at("Rows");
                      CHECK(report.solids == static_cast<int>(count));
                      CHECK(report.volume == Approx(count * holeVolume(8, 4, 10)).epsilon(1e-6));
                  });
}

TEST_CASE("the feet are valid over their whole range", "[parts][golden]") {
    World world;
    Part part = partOf("feet");
    const auto foot = [](double diameter, double height) {
        const double r = diameter / 2;
        return kPi * height / 3 * r * r * (1 + 0.8 + 0.64);
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.solids == 4);
    CHECK(plain.volume == Approx(4 * foot(12, 5)).epsilon(1e-6));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(5));
    CHECK(plain.boxMax.x == Approx(26));
    CHECK(plain.boxMax.y == Approx(21));
    world.corners(part, {"Diameter", "Height"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.volume ==
                            Approx(4 * foot(s.at("Diameter"), s.at("Height"))).epsilon(1e-6));
                  });
    // Close together they grow into one another, exactly touching ones included.
    world.corners(part, {"Columns", "Rows", "SpacingX", "SpacingY"},
                  [](const Sizes&, const geo::SolidReport&) {});
    const geo::SolidReport touching = world.report(part, {{"Diameter", 20},
                                                          {"Height", 5},
                                                          {"SpacingX", 20},
                                                          {"SpacingY", 20},
                                                          {"Columns", 2},
                                                          {"Rows", 2}});
    CHECK(touching.valid);
    CHECK(touching.volume == Approx(4 * foot(20, 5)).epsilon(1e-6));
}
