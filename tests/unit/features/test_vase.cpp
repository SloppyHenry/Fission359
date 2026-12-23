// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The vase generator (AP-4.8e): sizes, fit for the vase mode of a slicer, and the property test.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <tuple>
#include <vector>

#include "fission/analysis/printcheck.h"
#include "fission/core/generator.h"
#include "fission/features/builtin.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;
using namespace fission::tests;

namespace {

// The steepest lean of a side, as a part of its triangles' normals that points up or down. The
// underside and the top are left out.
double flattest(const geo::TriangleMesh& mesh, double height) {
    double found = 0.0;
    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        const auto& a = mesh.positions[mesh.indices[3 * t]];
        const auto& b = mesh.positions[mesh.indices[3 * t + 1]];
        const auto& c = mesh.positions[mesh.indices[3 * t + 2]];
        const double middle = (a.z + b.z + c.z) / 3.0;
        const geo::Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
        const geo::Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
        const geo::Point3d n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const double size = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (size > 1e-6 && middle > 0.001 && middle < height - 0.001) {
            found = std::max(found, std::abs(n.z) / size);
        }
    }
    return found;
}

// How far `at` is from a triangle.
double distanceTo(const geo::Point3d& at, const std::array<geo::Point3d, 3>& triangle) {
    const auto minus = [](const geo::Point3d& a, const geo::Point3d& b) {
        return geo::Point3d{a.x - b.x, a.y - b.y, a.z - b.z};
    };
    const auto dot = [](const geo::Point3d& a, const geo::Point3d& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    };
    const geo::Point3d u = minus(triangle[1], triangle[0]);
    const geo::Point3d v = minus(triangle[2], triangle[0]);
    const geo::Point3d w = minus(at, triangle[0]);
    const double uu = dot(u, u);
    const double uv = dot(u, v);
    const double vv = dot(v, v);
    const double full = uu * vv - uv * uv;
    double least = 1e9;
    if (full > 1e-12) {
        const double s = (vv * dot(w, u) - uv * dot(w, v)) / full;
        const double t = (uu * dot(w, v) - uv * dot(w, u)) / full;
        if (s >= 0.0 && t >= 0.0 && s + t <= 1.0) {
            const geo::Point3d off{w.x - s * u.x - t * v.x, w.y - s * u.y - t * v.y,
                                   w.z - s * u.z - t * v.z};
            least = std::sqrt(dot(off, off));
        }
    }
    for (std::size_t i = 0; i < 3; ++i) {
        const geo::Point3d side = minus(triangle[(i + 1) % 3], triangle[i]);
        const geo::Point3d to = minus(at, triangle[i]);
        const double part = std::clamp(dot(to, side) / std::max(dot(side, side), 1e-18), 0.0, 1.0);
        const geo::Point3d off{to.x - part * side.x, to.y - part * side.y, to.z - part * side.z};
        least = std::min(least, std::sqrt(dot(off, off)));
    }
    return least;
}

// The thinnest place of the wall: from the corners of the triangles outside to those inside. The
// rim is left out (there the two sides end).
double thinnestWall(const Generated& made, double height) {
    const geo::NamedSolid& body = made.bodies.at(0);
    const geo::TriangleMesh mesh = made.kernel->tessellate(body.solid, {0.02, 0.1});
    const auto nameOf = [&](std::size_t triangle) -> std::string {
        for (const geo::NamedFace& face : body.faces) {
            if (face.faceId == mesh.faceIds[triangle]) {
                return face.role.substr(face.role.rfind('/') + 1);
            }
        }
        return {};
    };
    const auto at = [&](std::size_t index) {
        const auto& p = mesh.positions[mesh.indices[index]];
        return geo::Point3d{p.x, p.y, p.z};
    };
    std::vector<geo::Point3d> outside;
    std::vector<std::array<geo::Point3d, 3>> inside;
    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        const std::string name = nameOf(t);
        if (name.starts_with("side")) {
            outside.push_back(at(3 * t));
        } else if (name.starts_with("inside")) {
            inside.push_back({at(3 * t), at(3 * t + 1), at(3 * t + 2)});
        }
    }
    REQUIRE_FALSE(outside.empty());
    REQUIRE_FALSE(inside.empty());
    double least = 1e9;
    for (std::size_t i = 0; i < outside.size(); i += 1 + outside.size() / 400) {
        if (outside[i].z > height - 6.0) {
            continue;
        }
        for (const auto& triangle : inside) {
            least = std::min(least, distanceTo(outside[i], triangle));
        }
    }
    return least;
}

core::GeneratorValues straight(double height, double width) {
    return {{"height", height},
            {"footDiameter", width},
            {"bellyDiameter", width},
            {"neckDiameter", width},
            {"rimDiameter", width}};
}

// Every point of the mesh at this height, as its distance from the middle and its direction.
std::vector<geo::Point3d> pointsAt(const Generated& made, double z) {
    const geo::TriangleMesh mesh = made.kernel->tessellate(made.bodies.at(0).solid, {0.01, 0.1});
    std::vector<geo::Point3d> found;
    for (const auto& p : mesh.positions) {
        if (std::abs(p.z - z) < 1e-4) {
            found.push_back({p.x, p.y, p.z});
        }
    }
    REQUIRE(found.size() > 3);
    return found;
}

} // namespace

TEST_CASE("vase: a straight one is a tube with a floor", "[generator]") {
    const Generated made = generate("vase", {{"height", 100},
                                             {"footDiameter", 60},
                                             {"bellyDiameter", 60},
                                             {"neckDiameter", 60},
                                             {"rimDiameter", 60},
                                             {"wall", 2}});
    REQUIRE(made.bodies.size() == 1);
    const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
    constexpr double kPi = std::numbers::pi;
    CHECK(report.volume == Approx(kPi * (30.0 * 30.0 * 100.0 - 28.0 * 28.0 * 98.0)));
    CHECK(report.faces == 5); // underside, side, rim, inside, floor
}

TEST_CASE("vase: an angular one keeps its corners and its wall", "[generator]") {
    // Four corners, straight and turned: the area of the outline stays the same.
    for (const double twist : {0.0, 45.0}) {
        CAPTURE(twist);
        const Generated made = generate("vase", {{"height", 100},
                                                 {"footDiameter", 60},
                                                 {"bellyDiameter", 60},
                                                 {"neckDiameter", 60},
                                                 {"rimDiameter", 60},
                                                 {"corners", 4},
                                                 {"twist", twist},
                                                 {"hollow", 0}});
        REQUIRE(made.bodies.size() == 1);
        const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
        CHECK(report.volume == Approx(60.0 * 60.0 / 2.0 * 100.0).epsilon(1e-5));
        CHECK(report.faces == 6);
    }
}

TEST_CASE("vase: fit for the vase mode, one wall without roofs", "[generator]") {
    // Whole vases: at every height there is one outline (they are one piece with every point seen
    // from the middle), and nothing lies flat but the underside and the top.
    core::GeneratorValues values;
    for (int i = 0; i < 12; ++i) {
        values = randomValues("vase", kGeneratorSeed + static_cast<std::uint64_t>(i));
        values["hollow"] = 0;
        const Generated made = generate("vase", values);
        CAPTURE(i);
        REQUIRE(made.bodies.size() == 1);
        const geo::TriangleMesh mesh = made.kernel->tessellate(made.bodies[0].solid, {0.02, 0.1});
        // 0.85: 58 degrees from upright; a line of 0.4 mm still lies on the one below it.
        CHECK(flattest(mesh, values.at("height")) < 0.85);
    }
}

TEST_CASE("vase: round at the foot and square at the top", "[generator]") {
    core::GeneratorValues values = straight(100, 60);
    values["topOwn"] = 1;
    values["topCorners"] = 4;
    values["hollow"] = 0;
    const Generated made = generate("vase", values);
    REQUIRE(made.bodies.size() == 1);
    CHECK(made.kernel->measure(made.bodies[0].solid).faces == 6); // four sides, as many as the top
    // The foot is a true circle, the top a true square with a side in front.
    for (const geo::Point3d& p : pointsAt(made, 0.0)) {
        CHECK(std::hypot(p.x, p.y) == Approx(30.0).margin(1e-4));
    }
    for (const geo::Point3d& p : pointsAt(made, 100.0)) {
        CHECK(std::max(std::abs(p.x), std::abs(p.y)) == Approx(30.0 * std::sqrt(0.5)).margin(1e-4));
    }
}

TEST_CASE("vase: another number of corners at the top never runs through itself", "[generator]") {
    // Seen from the middle there is one outline at every height, so all sides look outwards.
    for (const auto& [below, above, fluting] :
         {std::tuple{5, 12, 100}, std::tuple{16, 20, 0}, std::tuple{6, 0, 0}}) {
        CAPTURE(below, above);
        core::GeneratorValues values = straight(150, 60);
        values["corners"] = below;
        values["topOwn"] = 1;
        values["topCorners"] = above;
        values["topFluting"] = fluting;
        values["twist"] = 60;
        values["hollow"] = 0;
        const Generated made = generate("vase", values);
        REQUIRE(made.bodies.size() == 1);
        const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
        CHECK(report.valid);
        CHECK(report.solids == 1);
        const geo::TriangleMesh mesh = made.kernel->tessellate(made.bodies[0].solid, {0.02, 0.1});
        double least = 1.0;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const auto& p = mesh.positions[i];
            const auto& n = mesh.normals[i];
            if (std::abs(n.z) < 0.99) {
                least = std::min(
                    least, static_cast<double>(p.x * n.x + p.y * n.y) /
                               std::hypot(static_cast<double>(p.x), static_cast<double>(p.y)));
            }
        }
        CHECK(least > 0.3);
    }
}

TEST_CASE("vase: the floor has its own thickness", "[generator]") {
    core::GeneratorValues values = straight(100, 60);
    values["wall"] = 2;
    values["floorOwn"] = 1;
    values["floor"] = 5;
    const Generated made = generate("vase", values);
    REQUIRE(made.bodies.size() == 1);
    CHECK(made.kernel->measure(made.bodies[0].solid).volume ==
          Approx(std::numbers::pi * (30.0 * 30.0 * 100.0 - 28.0 * 28.0 * 95.0)));
}

TEST_CASE("vase: waves and a lip at the rim", "[generator]") {
    core::GeneratorValues values = straight(100, 60);
    values["waves"] = 8;
    Generated made = generate("vase", values);
    REQUIRE(made.bodies.size() == 1);
    double least = 100.0;
    double most = 0.0;
    for (const geo::Point3d& p : pointsAt(made, 100.0)) {
        most = std::max(most, std::hypot(p.x, p.y));
    }
    for (const geo::Point3d& p : pointsAt(made, 100.0)) {
        if (std::hypot(p.x, p.y) > most - 4.0) { // not the inside
            least = std::min(least, std::hypot(p.x, p.y));
        }
    }
    CHECK(most == Approx(30.0).margin(0.01)); // the rim is as wide as it says
    CHECK(least < 28.5);
    for (const geo::Point3d& p : pointsAt(made, 0.0)) {
        CHECK(std::hypot(p.x, p.y) == Approx(30.0).margin(1e-4));
    }

    values = straight(100, 60);
    values["rimDiameter"] = 70;
    values["lip"] = 4;
    made = generate("vase", values);
    REQUIRE(made.bodies.size() == 1);
    const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
    CHECK(report.boxMax.x - report.boxMin.x == Approx(70.0).margin(0.01)); // with its lip
    CHECK(report.boxMax.z == Approx(100.0));
}

TEST_CASE("vase: the widest rim with the largest lip hangs nowhere", "[generator]") {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    const auto* vase = dynamic_cast<const core::GeneratorType*>(registry.find("vase"));
    REQUIRE(vase != nullptr);
    int looked = 0;
    for (const double height : {60.0, 120.0, 250.0}) {
        for (const auto& [neck, corners] : {std::pair{30.0, 0.0}, std::pair{65.0, 0.0},
                                            std::pair{85.0, 0.0}, std::pair{65.0, 4.0}}) {
            core::ResolvedParams params = vase->defaults();
            const auto set = [&](const char* name, double value) { params[name].value = value; };
            const auto most = [&](const char* name) {
                for (const core::ValueLimits& limit : vase->limits(params)) {
                    if (limit.name == name) {
                        return limit.max;
                    }
                }
                FAIL("no such value");
                return 0.0;
            };
            set("height", height);
            for (const char* width : {"footDiameter", "bellyDiameter", "neckDiameter"}) {
                set(width, 40);
            }
            set("bellyHeight", 15);
            set("neckHeight", neck);
            if (corners > 0.0) { // a corner that goes outwards as well: from square to round
                set("corners", corners);
                set("topOwn", 1);
            }
            set("rimDiameter", most("rimDiameter"));
            for (const double part : {1.0, 0.3}) { // small lips are the steepest for their size
                set("lip", 0);
                set("lip", part * most("lip"));
                REQUIRE_FALSE(vase->validate(params));
                core::GeneratorValues values;
                for (const auto& [name, value] : params) {
                    values[name] = value.value;
                }
                CAPTURE(height, neck, corners, values["rimDiameter"], values["lip"]);
                const Generated made = generate("vase", values);
                REQUIRE(made.bodies.size() == 1);
                const auto report = analysis::checkPrintability(
                    made.kernel->tessellate(made.bodies[0].solid, {0.02, 0.1}),
                    analysis::PrintLimits{});
                REQUIRE(report);
                for (const analysis::Finding& finding : report->findings) {
                    CAPTURE(finding.value, finding.where.z);
                    CHECK(finding.code != analysis::FindingCode::overhang);
                    CHECK(finding.code != analysis::FindingCode::bridge);
                }
                ++looked;
            }
        }
    }
    CHECK(looked == 24);
}

TEST_CASE("vase: the wall is nowhere thinner than asked for", "[generator]") {
    int looked = 0;
    for (std::uint64_t i = 0; looked < 8; ++i) {
        core::GeneratorValues values = randomValues("vase", kGeneratorSeed + i);
        const bool shifting = values.at("topOwn") > 0.5 || values.at("waves") > 0.5;
        if (values.at("hollow") < 0.5 || !shifting) {
            continue;
        }
        ++looked;
        CAPTURE(i, values.at("wall"));
        const Generated made = generate("vase", values);
        REQUIRE(made.bodies.size() == 1);
        // 5 %: the triangles, and what lies between the levels.
        CHECK(thinnestWall(made, values.at("height")) > 0.95 * values.at("wall"));
    }
}

TEST_CASE("vase: belly and neck keep their distance, and steep changes are refused",
          "[generator]") {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    const auto& type = dynamic_cast<const core::GeneratorType&>(*registry.find("vase"));
    const auto refused = [&](const core::GeneratorValues& values) -> std::string {
        core::ResolvedParams params = type.defaults();
        for (const auto& [name, value] : values) {
            params.at(name).value = value;
        }
        const auto issue = type.validate(params);
        return issue ? issue->subject : std::string{};
    };
    CHECK(refused({}).empty());
    CHECK(refused({{"bellyHeight", 50}, {"neckHeight", 66}, {"neckDiameter", 70}}).empty());
    CHECK(refused({{"bellyHeight", 65}}) == "neckHeight");
    // With the neck nearer to the belly the way in between gets steeper.
    CHECK(refused({{"bellyHeight", 60}}) == "neckDiameter");
    // A flat bowl: from round to a square the corners would hang in the air.
    core::GeneratorValues bowl = straight(40, 120);
    bowl["topOwn"] = 1;
    bowl["topCorners"] = 4;
    CHECK(refused(bowl) == "topCorners");
    bowl["topCorners"] = 12;
    CHECK(refused(bowl).empty());
}

TEST_CASE("vase: belly and neck are pulled up and down on the side", "[generator]") {
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    const auto& type = dynamic_cast<const core::GeneratorType&>(*registry.find("vase"));
    int found = 0;
    for (const core::HandleSpec& handle : type.handles(type.defaults())) {
        if (handle.parameter != "bellyHeight") {
            continue;
        }
        ++found;
        CHECK(handle.direction.z == 1.0);
        CHECK(handle.travel == Approx(1.2)); // 1 % of 120 mm
        CHECK(handle.origin.z == Approx(48.0));
        CHECK(std::hypot(handle.origin.x, handle.origin.y) == Approx(40.0));
    }
    CHECK(found == 8);
}

TEST_CASE("vase: the ones of older versions stay exactly as they were", "[generator]") {
    // Measured before AP-5.11, with the values a vase had then.
    struct Old {
        core::GeneratorValues values;
        double volume;
        double area;
    };
    const auto vase = [](std::array<double, 5> sizes, double corners, double fluting, double twist,
                         double hollow, double wall) {
        return core::GeneratorValues{{"height", sizes[0]},        {"footDiameter", sizes[1]},
                                     {"bellyDiameter", sizes[2]}, {"neckDiameter", sizes[3]},
                                     {"rimDiameter", sizes[4]},   {"corners", corners},
                                     {"fluting", fluting},        {"twist", twist},
                                     {"hollow", hollow},          {"wall", wall}};
    };
    const std::vector<Old> all = {
        {vase({120, 50, 80, 45, 60}, 0, 0, 0, 1, 1.6), 41410.408628625017, 52137.432484311365},
        {vase({140, 60, 80, 50, 65}, 6, 0, 60, 1, 1.6), 48527.305082264917, 59449.601545478305},
        {vase({130, 50, 85, 55, 70}, 12, 100, 45, 1, 2.4), 78815.757038935961, 65342.995185148771},
        {vase({100, 45, 65, 70, 80}, 8, 60, 0, 1, 1.2), 25469.654510228214, 42755.856406548621},
        {vase({120, 60, 75, 60, 70}, 20, 100, -60, 0, 1.6), 373243.87494717568, 37774.544774061818},
    };
    for (const Old& old : all) {
        const Generated made = generate("vase", old.values);
        REQUIRE(made.bodies.size() == 1);
        const geo::SolidReport report = made.kernel->measure(made.bodies[0].solid);
        CAPTURE(old.values.at("corners"));
        CHECK(report.volume == Approx(old.volume).epsilon(1e-9));
        CHECK(report.area == Approx(old.area).epsilon(1e-9));
    }
}

TEST_CASE("vase: every vase inside the limits can be printed (1 of 2)", "[generator]") {
    checkGenerator("vase", 0, 2);
}

TEST_CASE("vase: every vase inside the limits can be printed (2 of 2)", "[generator]") {
    checkGenerator("vase", 1, 2);
}
