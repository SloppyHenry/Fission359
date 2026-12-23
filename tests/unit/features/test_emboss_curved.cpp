// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Lettering on surfaces that are neither flat nor evenly round, and on free-form bodies (AP-4.4d):
// closed, everywhere as deep as typed, and never at a place that is not the one that was meant.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/features/surface_lettering.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace features = fission::features;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

std::unique_ptr<geo::GeometryKernel> kernelWithFonts() {
    geo::occt::KernelOptions options;
    options.fontFiles = {std::string(FISSION_APP_FONTS_DIR) + "/IBMPlexSans-Regular.ttf"};
    return geo::occt::makeKernel(options);
}

std::string digits(double value) {
    std::array<char, 40> text{};
    std::snprintf(text.data(), text.size(), "%.12f", value);
    return text.data();
}

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = kernelWithFonts();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    Document document{17};
    RecomputeResult result;

    World() { features::registerBuiltinFeatures(registry); }

    void run() {
        auto made = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get());
        REQUIRE(made.has_value());
        result = std::move(*made);
    }

    FeatureId add(const char* type, const Values& values = {}, const Values& words = {},
                  const std::vector<BodyId>& inputs = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts[name] = text;
        }
        draft.inputs = inputs;
        const FeatureId id = *document.addFeature(std::move(draft));
        run();
        return id;
    }
    BodyId bodyOf(const FeatureId& step) const {
        return document.findFeature(step)->outputs.front();
    }

    // "2026" at the place nearest to `point`, on the face whose name ends so ("": free-form).
    FeatureId letter(const FeatureId& on, const std::string& faceName, const geo::Point3d& point,
                     const Values& values, const Values& words = {}) {
        const BodyId id = bodyOf(on);
        const BodyResult& made = result.bodies.at(id);
        FeatureDraft draft = defaultDraft(*registry.find("emboss"));
        draft.inputs = {id};
        std::optional<features::InkGround> ground;
        if (made.isFree()) {
            ground = features::InkGround::onBody(
                *meshes, made.mesh, turnOfBody(document, registry, result.features, id));
        } else {
            const BodyLooks looks = describeBody(made.faces, kernel->signatures(made.solid));
            const auto face = std::ranges::find_if(
                looks.faces, [&](const NamedLook& look) { return look.name.ends_with(faceName); });
            REQUIRE(face != looks.faces.end());
            CHECK_FALSE(features::takesExactLettering(*kernel, made.solid, face->id));
            draft.refs["face"] = {
                *makeRef(looks, ElementKind::face, face->id,
                         placementOf(document, registry, result.features, face->name))};
            ground = features::InkGround::onFace(
                *kernel, made.solid, face->id,
                turnOfBody(document, registry, result.features, id, face->name));
        }
        const auto frame = ground->uprightAt(point);
        REQUIRE(frame);
        for (const auto& [name, value] : features::valuesOf(ground->placeOf(*frame))) {
            draft.params.at(name).expression = digits(value);
        }
        draft.texts["text"] = "2026";
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts[name] = text;
        }
        const FeatureId step = *document.addFeature(std::move(draft));
        run();
        return step;
    }
    void set(const FeatureId& step, const char* name, const std::string& text) {
        REQUIRE(document.setFeatureValue(step, name, text));
        run();
    }

    const FeatureState& state(const FeatureId& step) const { return *result.state(step); }
    const geo::MeshBody& mesh(const FeatureId& step) const {
        const FeatureState& made = state(step);
        INFO((made.issue ? made.issue->subject + " " + made.issue->detail : std::string()));
        REQUIRE(made.status == FeatureStatus::ok);
        const BodyResult& body = result.bodies.at(bodyOf(step));
        REQUIRE(body.isFree());
        return body.mesh;
    }
    double volumeOf(const FeatureId& step) const {
        const BodyResult& body = result.bodies.at(bodyOf(step));
        return body.isFree()
                   ? meshes->report(body.mesh).volume
                   : meshes->report(geo::meshOfSolid(*kernel, *meshes, body.solid)).volume;
    }
    // Every edge has exactly one neighbour the other way round.
    void checkClosed(const FeatureId& step) const {
        CHECK_NOTHROW(meshes->fromTriangles(meshes->triangles(mesh(step))));
        CHECK(meshes->report(mesh(step)).volume > 0.0);
    }
};

double lengthOf(const geo::Point3d& p) {
    return std::hypot(p.x, p.y, p.z);
}

// What lies at the depth that was typed: the triangles whose corners are all nearer than 0.03 mm to
// it, their area and how far the middle of the worst one is off.
struct Level {
    std::size_t triangles = 0;
    double area = 0.0;
    double worst = 0.0;
    geo::Point3d centre;
};
template <class Away> Level levelAt(const geo::TriangleSoup& soup, double level, const Away& away) {
    Level found;
    for (std::size_t t = 0; t + 2 < soup.indices.size(); t += 3) {
        const geo::Point3d& a = soup.positions[soup.indices[t]];
        const geo::Point3d& b = soup.positions[soup.indices[t + 1]];
        const geo::Point3d& c = soup.positions[soup.indices[t + 2]];
        if (std::abs(away(a) - level) > 0.03 || std::abs(away(b) - level) > 0.03 ||
            std::abs(away(c) - level) > 0.03) {
            continue;
        }
        const geo::Point3d ab{b.x - a.x, b.y - a.y, b.z - a.z};
        const geo::Point3d ac{c.x - a.x, c.y - a.y, c.z - a.z};
        ++found.triangles;
        const double area = 0.5 * lengthOf({ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z,
                                            ab.x * ac.y - ab.y * ac.x});
        const geo::Point3d middle{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3,
                                  (a.z + b.z + c.z) / 3};
        found.area += area;
        found.centre = {found.centre.x + area * middle.x, found.centre.y + area * middle.y,
                        found.centre.z + area * middle.z};
        found.worst = std::max(found.worst, std::abs(away(middle) - level));
    }
    if (found.area > 0.0) {
        found.centre = {found.centre.x / found.area, found.centre.y / found.area,
                        found.centre.z / found.area};
    }
    return found;
}

} // namespace

TEST_CASE("emboss on a ball: 2026 is closed and everywhere as deep as typed",
          "[features][emboss][curved]") {
    World world;
    const FeatureId ball = world.add("sphere", {{"radius", "20"}});
    const geo::Bounds box = world.kernel->bounds(world.result.bodies.at(world.bodyOf(ball)).solid);
    const geo::Point3d middle{(box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2,
                              (box.min.z + box.max.z) / 2};
    const auto radius = [&](const geo::Point3d& p) {
        return lengthOf({p.x - middle.x, p.y - middle.y, p.z - middle.z});
    };
    const double plain = world.volumeOf(ball);
    const bool raised = GENERATE(true, false);
    CAPTURE(raised);
    const FeatureId step =
        world.letter(ball, "/sphere/surface", {middle.x + 6, middle.y - 18, middle.z + 5},
                     {{"size", "9"}, {"height", "0.8"}}, {{"mode", raised ? "emboss" : "engrave"}});
    world.checkClosed(step);
    const double level = raised ? 20.8 : 19.2;
    const Level found = levelAt(world.meshes->triangles(world.mesh(step)), level, radius);
    CHECK(found.triangles > 100);
    CHECK(found.worst <= 0.05);
    // The sides stand square to the surface: a piece of a cone about the middle of the ball.
    const double expected =
        found.area / (level * level) * std::abs(std::pow(level, 3) - std::pow(20.0, 3)) / 3.0;
    CHECK(expected > 20.0);
    CHECK(std::abs(world.volumeOf(step) - plain) == Approx(expected).epsilon(0.02));
    // Nothing deeper or higher than that.
    for (const geo::Point3d& p : world.meshes->triangles(world.mesh(step)).positions) {
        REQUIRE(radius(p) > (raised ? 19.95 : level - 0.05));
        REQUIRE(radius(p) < (raised ? level + 0.05 : 20.05));
    }
}

TEST_CASE("emboss on a ball: too large for it names the size that works",
          "[features][emboss][curved]") {
    World world;
    const FeatureId ball = world.add("sphere", {{"radius", "20"}});
    const FeatureId step = world.letter(ball, "/sphere/surface", {0, -20, 20}, {{"size", "25"}});
    REQUIRE(world.state(step).status == FeatureStatus::error);
    REQUIRE(world.state(step).issue->subject == "size");
    const double most = world.state(step).issue->numbers.at("maxValue");
    CHECK(most > 8.0);
    CHECK(most < 25.0);
    world.set(step, "size", digits(std::floor(most * 100.0) / 100.0));
    world.checkClosed(step);
    world.set(step, "u", "19"); // where the ball leans away
    REQUIRE(world.state(step).status == FeatureStatus::error);
    CHECK(world.state(step).issue->subject == "outside");
}

TEST_CASE("emboss on a cone: square to the wall, and it goes along when the cone is turned",
          "[features][emboss][curved]") {
    World world;
    const FeatureId cone =
        world.add("cone", {{"radius", "25"}, {"topRadius", "15"}, {"height", "40"}});
    const FeatureId step = world.letter(cone, "/cone/side", {0, -20, 20},
                                        {{"size", "10"}, {"height", "1"}}, {{"mode", "engrave"}});
    world.checkClosed(step);
    const auto away = [](const geo::Point3d& p) { // from the wall, outwards
        const double lean = std::hypot(10.0, 40.0);
        return ((std::hypot(p.x, p.y) - 25.0) * 40.0 + p.z * 10.0) / lean;
    };
    const Level found = levelAt(world.meshes->triangles(world.mesh(step)), -1.0, away);
    CHECK(found.triangles > 20);
    CHECK(found.worst <= 0.05);
    const double cut = world.volumeOf(cone) - world.volumeOf(step);
    CHECK(cut == Approx(found.area).epsilon(0.05));

    const geo::Point3d before = found.centre;
    CHECK(before.y < -15.0);
    world.set(cone, "rotZ", "90");
    CHECK(world.volumeOf(cone) - world.volumeOf(step) == Approx(cut).epsilon(0.01));
    const geo::Point3d after =
        levelAt(world.meshes->triangles(world.mesh(step)), -1.0, away).centre;
    CHECK(after.x == Approx(-before.y).margin(0.02));
    CHECK(after.y == Approx(before.x).margin(0.02));
    world.set(cone, "height", "50"); // another slope: the face is still known by its name
    world.checkClosed(step);
}

TEST_CASE("emboss on a ring and a twisted body", "[features][emboss][curved]") {
    World world;
    const FeatureId ring = world.add("torus", {});
    const geo::Bounds box = world.kernel->bounds(world.result.bodies.at(world.bodyOf(ring)).solid);
    const FeatureId onRing = world.letter(ring, "", {0, box.min.y, (box.min.z + box.max.z) / 2},
                                          {{"size", "2"}, {"height", "0.4"}});
    world.checkClosed(onRing);
    CHECK(world.volumeOf(onRing) > world.volumeOf(ring) + 0.5);

    const FeatureId prism =
        world.add("prism", {{"sides", "6"}, {"radius", "20"}, {"height", "60"}});
    const FeatureId twisted = world.add("deform", {}, {{"kind", "twist"}}, {world.bodyOf(prism)});
    const FeatureId step =
        world.letter(twisted, "", {-4.4, -16.4, 30}, {{"size", "4"}, {"height", "0.6"}});
    world.checkClosed(step);
    CHECK(world.volumeOf(step) > world.volumeOf(twisted) + 3.0);

    SECTION("it does not run over the sharp edge between two sides") {
        world.set(step, "size", "8");
        CHECK(world.state(step).status == FeatureStatus::error);
        CHECK(world.state(step).issue->subject == "size");
    }
    SECTION("it stays where it is when the body is moved and turned") {
        const double added = world.volumeOf(step) - world.volumeOf(twisted);
        world.set(prism, "rotZ", "35");
        CHECK(world.volumeOf(step) - world.volumeOf(twisted) == Approx(added).epsilon(0.02));
        world.set(prism, "x", "80");
        CHECK(world.volumeOf(step) - world.volumeOf(twisted) == Approx(added).epsilon(0.02));
    }
    SECTION("where the surface changed it asks for help") {
        world.set(twisted, "twist", "30");
        const FeatureState& state = world.state(step);
        CHECK(state.status == FeatureStatus::warning);
        REQUIRE(state.issue);
        CHECK(state.issue->code == FeatureIssueCode::referenceNeedsHelp);
        CHECK(state.issue->subject == "place");
        world.set(twisted, "twist", "90");
        CHECK(world.state(step).status == FeatureStatus::ok);
    }
}

TEST_CASE("emboss on a free-form body with 200 000 triangles: how long it takes", "[.benchmark]") {
    const auto kernel = kernelWithFonts();
    const auto meshes = geo::mesh::makeMeshKernel();
    constexpr std::uint32_t kAround = 450;
    constexpr std::uint32_t kUp = 223;
    geo::TriangleSoup soup;
    soup.positions.push_back({0, 0, -40});
    for (std::uint32_t i = 1; i <= kUp; ++i) {
        const double up = std::numbers::pi * (double(i) / (kUp + 1) - 0.5);
        for (std::uint32_t k = 0; k < kAround; ++k) {
            const double turn = 2.0 * std::numbers::pi * k / kAround;
            const double r = 40.0 + std::sin(3 * turn) * std::cos(up);
            soup.positions.push_back({r * std::cos(up) * std::cos(turn),
                                      r * std::cos(up) * std::sin(turn), 40.0 * std::sin(up)});
        }
    }
    const auto top = static_cast<std::uint32_t>(soup.positions.size());
    soup.positions.push_back({0, 0, 40});
    const auto at = [](std::uint32_t row, std::uint32_t k) {
        return 1 + (row - 1) * kAround + k % kAround;
    };
    for (std::uint32_t k = 0; k < kAround; ++k) {
        soup.indices.insert(soup.indices.end(), {0, at(1, k + 1), at(1, k)});
        for (std::uint32_t row = 1; row < kUp; ++row) {
            soup.indices.insert(soup.indices.end(),
                                {at(row, k), at(row, k + 1), at(row + 1, k + 1), at(row, k),
                                 at(row + 1, k + 1), at(row + 1, k)});
        }
        soup.indices.insert(soup.indices.end(), {at(kUp, k), at(kUp, k + 1), top});
    }
    const geo::MeshBody body = meshes->fromTriangles(soup);
    for (const double height : {0.8, -0.8}) {
        const auto start = std::chrono::steady_clock::now();
        const auto ground = features::InkGround::onBody(*meshes, body, {});
        geo::EmbossSpec spec;
        spec.lettering.text = "2026";
        spec.lettering.font = "IBM Plex Sans";
        spec.lettering.size = 15.0;
        spec.height = height;
        spec.frame = *ground.uprightAt(geo::Point3d{0, -40, 0});
        const geo::MeshBody made = features::embossOnGround(*kernel, *meshes, ground, spec);
        const auto middle = std::chrono::steady_clock::now();
        const geo::TextRoom room =
            features::textRoomOnGround(*kernel, ground, spec, 2.0, /*anywhere=*/false);
        const auto end = std::chrono::steady_clock::now();
        const auto ms = [](auto time) {
            return std::chrono::duration<double, std::milli>(time).count();
        };
        std::cout << "curved text: " << soup.indices.size() / 3 << " triangles, height " << height
                  << ": " << ms(middle - start) << " ms, its room " << ms(end - middle) << " ms, "
                  << meshes->report(made).triangles << " triangles after\n";
        CHECK(room.size > 5.0);
    }
}
