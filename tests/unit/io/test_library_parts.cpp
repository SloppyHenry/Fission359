// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The parts the program brings along (resources/parts/, AP-5.3): each is valid over the whole
// range of its measures, with the volume it should have.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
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
    CHECK(count == 13);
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

namespace {

// The least distance between the surfaces of two bodies; `but` is a face of `one` left out.
double gapBetween(World& world, const geo::Solid& one, const geo::Solid& other,
                  std::uint32_t but = 0) {
    double least = 1e9;
    const auto count = [&](const geo::Solid& solid) {
        return static_cast<std::uint32_t>(world.kernel->measure(solid).faces);
    };
    for (std::uint32_t a = 1; a <= count(one); ++a) {
        if (a == but) {
            continue;
        }
        for (std::uint32_t b = 1; b <= count(other); ++b) {
            const auto apart = world.kernel->measureElements(
                {{one, geo::ElementKind::face, a}, {other, geo::ElementKind::face, b}});
            least = std::min(least, apart.distance.value_or(1e9));
        }
    }
    return least;
}

// How far apart the leaves of the hinge are, with the movable one turned by `degrees`.
double hingeGap(World& world, const Part& part, double leaf, double thickness, double degrees) {
    const auto result = recompute(part.document, world.registry, *world.kernel, world.cache);
    REQUIRE(result);
    const auto& leaves = part.document.features().back().inputs;
    REQUIRE(leaves.size() == 2);
    const geo::Solid& fixed = result->bodies.at(leaves[0]).solid;
    geo::NamedSolid moving{result->bodies.at(leaves[1]).solid, {}};
    for (const BodyFace& face : result->bodies.at(leaves[1]).faces) {
        moving.faces.push_back({face.faceId, face.name});
    }
    if (degrees != 0.0) {
        moving = world.kernel->rotate(moving, {0, thickness, leaf}, {degrees, 0, 0});
    }
    return gapBetween(world, fixed, moving.solid);
}

} // namespace

TEST_CASE("the hinge moves and is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("hinge");
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.solids == 2);
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(36));
    CHECK(plain.boxMin.y == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.y == Approx(6));
    CHECK(plain.boxMax.x == Approx(20));
    CHECK(hingeGap(world, part, 18, 3, 0) == Approx(0.3).epsilon(1e-3));
    // Open to one side, up to right angles and beyond: nothing gets in the way.
    for (const double degrees : {-45.0, -90.0, -135.0}) {
        INFO(degrees);
        CHECK(hingeGap(world, part, 18, 3, degrees) == Approx(0.3).epsilon(1e-3));
    }
    world.corners(part, {"Width", "Leaf", "Thickness", "Gap"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 2);
                      CHECK(hingeGap(world, part, s.at("Leaf"), s.at("Thickness"), 0) >=
                            s.at("Gap") - 1e-6);
                  });
    // The gap comes from the printer: its play and a little more, never less.
    const auto shown = std::find_if(part.info.measures.begin(), part.info.measures.end(),
                                    [](const PartMeasure& m) { return m.name == "Gap"; });
    REQUIRE(shown != part.info.measures.end());
    CHECK(shown->fit == "clearance");
    for (const double play : {0.1, 0.2, 0.35, 0.5}) {
        History history;
        PartPlace place;
        place.clearance = play;
        const auto made = insertPart(history, world.registry, part, place, "en");
        REQUIRE(made);
        const auto index = history.document().indexOfParameter("Hinge_gap");
        REQUIRE(index);
        const double gap = std::stod(history.document().parameters()[*index].expression);
        CHECK(gap >= play);
        CHECK(gap <= play + 0.1 + 1e-9);
    }
}

TEST_CASE("the magnet pocket is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("magnetPocket");
    const auto volume = [](double diameter, double height, double play) {
        const double r = diameter / 2 + play;
        return kPi * r * r * (height + play);
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(8, 3, 0.2)).epsilon(1e-6));
    CHECK(plain.boxMax.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMin.z == Approx(-3.2));
    world.corners(
        part, {"Diameter", "Height", "Play"}, [&](const Sizes& s, const geo::SolidReport& report) {
            CHECK(report.volume ==
                  Approx(volume(s.at("Diameter"), s.at("Height"), s.at("Play"))).epsilon(1e-6));
        });
}

TEST_CASE("the cable clip is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("cableClip");
    const auto volume = [](double cable, double wall, double length) {
        const double inner = cable / 2;
        const double outer = inner + wall;
        const double middle = inner + 1.5 * wall;
        constexpr int kStrips = 200000;
        double area = kPi * (outer * outer - inner * inner);
        for (int i = 0; i < kStrips; ++i) {
            const double foot = outer / 2 * (i + 0.5) / kStrips;
            area += outer / kStrips * (middle - std::sqrt(outer * outer - foot * foot));
            const double gap = 0.35 * cable * (i + 0.5) / kStrips;
            area -= 0.7 * cable / kStrips *
                    (std::sqrt(outer * outer - gap * gap) - std::sqrt(inner * inner - gap * gap));
        }
        return area * length;
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(6, 2, 8)).epsilon(1e-5));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.x == Approx(4));
    CHECK(plain.boxMax.y == Approx(5));
    world.corners(
        part, {"Cable", "Wall", "Length"}, [&](const Sizes& s, const geo::SolidReport& report) {
            CHECK(report.solids == 1);
            CHECK(report.volume ==
                  Approx(volume(s.at("Cable"), s.at("Wall"), s.at("Length"))).epsilon(1e-5));
        });
}

TEST_CASE("the wall hook is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("wallHook");
    const auto volume = [](double width, double depth, double thickness, double lip) {
        // The arm, the lip above it and what the support shows below it.
        return width * ((depth + thickness) * thickness + thickness * lip + depth * thickness / 3);
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(12, 20, 5, 8)).epsilon(1e-6));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(25));
    CHECK(plain.boxMin.y == Approx(-5));
    CHECK(plain.boxMax.y == Approx(13));
    world.corners(part, {"Width", "Depth", "Thickness", "Lip"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 1);
                      CHECK(report.volume == Approx(volume(s.at("Width"), s.at("Depth"),
                                                           s.at("Thickness"), s.at("Lip")))
                                                 .epsilon(1e-6));
                  });
}

TEST_CASE("the screw boss is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("screwBoss");
    const auto volume = [](double hole, double wall, double height) {
        const double r = hole / 2;
        const double top = r + 0.5;
        return kPi * ((r + wall) * (r + wall) * height - r * r * (height - 1.5) -
                      0.5 / 3 * (r * r + r * top + top * top));
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(4, 2, 8)).epsilon(1e-6));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(8));
    CHECK(plain.boxMax.x == Approx(4));
    world.corners(
        part, {"Hole", "Wall", "Height"}, [&](const Sizes& s, const geo::SolidReport& report) {
            CHECK(report.solids == 1);
            CHECK(report.volume ==
                  Approx(volume(s.at("Hole"), s.at("Wall"), s.at("Height"))).epsilon(1e-6));
        });
}

namespace {

// How far the nose of a snap hook catches: as wished, or what bends PLA by 2 %.
double snapReach(const Sizes& s) {
    return std::min(s.at("Overhang"), s.at("Length") * s.at("Length") / (75 * s.at("Thickness")));
}

const Sizes kSnap{{"Width", 8}, {"Length", 10}, {"Thickness", 1.2}, {"Overhang", 0.8}};

geo::NamedSolid bodyAs(World& world, const Part& part) {
    const auto result = recompute(part.document, world.registry, *world.kernel, world.cache);
    REQUIRE(result);
    const BodyResult& body = result->bodies.at(*bodyOf(part.document));
    geo::NamedSolid out{body.solid, {}};
    for (const BodyFace& face : body.faces) {
        out.faces.push_back({face.faceId, face.name});
    }
    return out;
}

} // namespace

TEST_CASE("the snap hook is valid and never bent too far", "[parts][golden]") {
    World world;
    Part part = partOf("snapHook");
    const auto volume = [](const Sizes& s) {
        const double reach = snapReach(s);
        return s.at("Width") *
               (2 * s.at("Thickness") * (s.at("Length") + 3 * reach) + 3 * reach * reach);
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.solids == 2); // the two arms; the body they stand on joins them
    CHECK(plain.volume == Approx(volume(kSnap)).epsilon(1e-6));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(12.4));
    CHECK(plain.boxMax.x == Approx(4));
    CHECK(plain.boxMax.y == Approx(3.1));
    int held = 0;
    world.corners(part, {"Width", "Length", "Thickness", "Overhang"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      const double reach = snapReach(s);
                      held += reach < s.at("Overhang") ? 1 : 0;
                      const double strain =
                          1.5 * s.at("Thickness") * reach / (s.at("Length") * s.at("Length"));
                      CHECK(strain <= 0.02 + 1e-12);
                      CHECK(report.volume == Approx(volume(s)).epsilon(1e-6));
                      // The arms meet the rest of the hook before they touch each other.
                      CHECK(report.boxMax.y ==
                            Approx(2 * reach + 0.3 + s.at("Thickness")).epsilon(1e-6));
                  });
    CHECK(held > 0);
}

TEST_CASE("the snap catch is valid and holds the hook", "[parts][golden]") {
    World world;
    Part part = partOf("snapCatch");
    const auto volume = [](const Sizes& s) {
        const double reach = snapReach(s);
        const double play = s.at("Play");
        const double wall = reach + 0.3 + s.at("Thickness") + play;
        return (s.at("Width") + 2 * play) * (2 * wall * (s.at("Length") + 3 * reach + play) +
                                             2 * reach * (2 * reach + play) + reach * reach);
    };
    Sizes usual = kSnap;
    usual["Play"] = 0.2;
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.solids == 1);
    CHECK(plain.volume == Approx(volume(usual)).epsilon(1e-6));
    CHECK(plain.boxMax.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMin.z == Approx(-12.6));
    CHECK(plain.boxMax.y == Approx(3.3));
    world.corners(part, {"Width", "Length", "Thickness", "Overhang", "Play"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 1);
                      CHECK(report.volume == Approx(volume(s)).epsilon(1e-6));
                      // The nose still catches when the hook lies against one side.
                      CHECK(snapReach(s) > s.at("Play"));
                  });
    const auto shown = std::ranges::find(part.info.measures, "Play", &PartMeasure::name);
    REQUIRE(shown != part.info.measures.end());
    CHECK(shown->fit == "clearance");

    // The hook in the catch: free all round by the play, on the slopes measured across them.
    const Part hook = partOf("snapHook");
    const Part fresh = partOf("snapCatch");
    const geo::NamedSolid inside =
        world.kernel->rotate(bodyAs(world, hook), {0, 0, 0}, {180, 0, 0});
    // Its mouth is open: there the hook stands in the plane of the face.
    const geo::Solid around = bodyAs(world, fresh).solid;
    std::uint32_t mouth = 0;
    for (const geo::ElementSignature& face : world.kernel->signatures(around).faces) {
        mouth = std::abs(face.centroid.z) < 1e-6 ? face.id : mouth;
    }
    REQUIRE(mouth > 0);
    CHECK(gapBetween(world, around, inside.solid, mouth) ==
          Approx(0.2 / std::numbers::sqrt2).epsilon(1e-3));
}

TEST_CASE("a measure that is worked out comes without a slider", "[parts]") {
    const World world;
    History history;
    const auto made = insertPart(history, world.registry, partOf("snapHook"), {}, "de");
    REQUIRE(made);
    const Parameter* asked = history.document().findParameter("Einhaken");
    const Parameter* real = history.document().findParameter("Einhaken_echt");
    REQUIRE(asked);
    REQUIRE(real);
    CHECK(asked->slider);
    CHECK_FALSE(real->slider);
    CHECK_FALSE(real->comment.empty());
}

TEST_CASE("the finger recess is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("gripRecess");
    const auto volume = [](double width, double opening, double depth) {
        const double behind = depth - 1.5;
        return width * ((opening - depth) * depth + depth * depth / 2 + behind * behind / 2);
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(50, 22, 10)).epsilon(1e-6));
    CHECK(plain.boxMax.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMin.z == Approx(-10));
    CHECK(plain.boxMax.y == Approx(11));
    CHECK(plain.boxMin.y == Approx(-19.5));
    world.corners(
        part, {"Width", "Opening", "Depth"}, [&](const Sizes& s, const geo::SolidReport& report) {
            CHECK(report.solids == 1);
            CHECK(report.volume ==
                  Approx(volume(s.at("Width"), s.at("Opening"), s.at("Depth"))).epsilon(1e-6));
        });
    // Printed upright (+Y up) or lying (+Z up): no slope of the pocket is flatter than 45
    // degrees where material hangs over it.
    const geo::NamedSolid pocket = bodyAs(world, part);
    for (const geo::ElementSignature& face : world.kernel->signatures(pocket.solid).faces) {
        CHECK(face.direction.y <= std::numbers::sqrt2 / 2 + 1e-6);
        const bool mouth = std::abs(face.centroid.z) < 1e-6;
        CHECK((mouth || face.direction.z <= std::numbers::sqrt2 / 2 + 1e-6));
    }
}

TEST_CASE("the corner bracket is valid over its whole range", "[parts][golden]") {
    World world;
    Part part = partOf("cornerBracket");
    const auto volume = [](const Sizes& s) {
        const double leg = s.at("Leg");
        const double thick = s.at("Thickness");
        const double web = 0.8 * (leg - thick);
        const double r = s.at("Hole") / 2;
        return s.at("Width") * thick * (2 * leg - thick) + thick * web * web / 2 -
               4 * kPi * r * r * thick;
    };
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume ==
          Approx(volume({{"Width", 40}, {"Leg", 30}, {"Thickness", 4}, {"Hole", 4.5}}))
              .epsilon(1e-6));
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(30));
    CHECK(plain.boxMax.y == Approx(0).margin(1e-6));
    CHECK(plain.boxMin.y == Approx(-30));
    CHECK(part.info.use == PartUse::separate);
    world.corners(part, {"Width", "Leg", "Thickness", "Hole"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 1);
                      CHECK(report.volume == Approx(volume(s)).epsilon(1e-6));
                  });
}

TEST_CASE("the logo plate is valid with and without its screw holes", "[parts][golden]") {
    World world;
    Part part = partOf("logoPlate");
    const auto volume = [](const Sizes& s) {
        const double r = s.at("Hole") / 2;
        const double corner = s.at("Corner");
        return s.at("Thickness") * (s.at("Width") * s.at("Depth") - (4 - kPi) * corner * corner -
                                    (s.at("Screws") > 0 ? 2 * kPi * r * r : 0));
    };
    const Sizes usual{{"Width", 80}, {"Depth", 40}, {"Thickness", 3},
                      {"Corner", 5}, {"Screws", 0}, {"Hole", 4.5}};
    const geo::SolidReport plain = world.report(part, {});
    CHECK(plain.volume == Approx(volume(usual)).epsilon(1e-6));
    CHECK(plain.faces == 10);
    CHECK(plain.boxMin.z == Approx(0).margin(1e-6));
    CHECK(plain.boxMax.z == Approx(3));
    CHECK(plain.boxMax.x == Approx(40));
    CHECK(plain.boxMax.y == Approx(20));
    CHECK(world.report(part, {{"Screws", 2}}).faces == 12);
    world.corners(part, {"Width", "Depth", "Thickness", "Corner", "Screws", "Hole"},
                  [&](const Sizes& s, const geo::SolidReport& report) {
                      CHECK(report.solids == 1);
                      CHECK(report.volume == Approx(volume(s)).epsilon(1e-6));
                  });
}
