// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "motif" (AP-5.9b): its four kinds on every kind of surface, its names, its hints, and
// what happens when the face changes or goes.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/element_names.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/features/motif_step.h"
#include "fission/features/surface_lettering.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

#include "motif_sample.h"

using Catch::Approx;
using namespace fission::core;
namespace features = fission::features;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

std::string digits(double value) {
    std::array<char, 40> text{};
    std::snprintf(text.data(), text.size(), "%.12f", value);
    return text.data();
}

// One ring of 40 mm with a wall of 5: what it surrounds falls out when it is cut through.
std::vector<std::uint8_t> ringMotif() {
    const std::string svg =
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="40mm" height="40mm" viewBox="0 0 40 40">
<title>Frame</title>
<metadata>
<f:motif xmlns:f="urn:fission359:motif:1" id="patterns-frame" category="patterns" min-width="15" author="Fission359 contributors" source="own work" license="CC0-1.0">
<f:name de="Rahmen" en="Frame"/>
<f:keywords de="Muster, Rand" en="pattern, border"/>
<f:layer id="ring" de="Ring" en="Ring"/>
</f:motif>
</metadata>
<g id="ring" fill="#2f74b5"><path d="M0 0L40 0L40 40L0 40ZM5 5L5 35L35 35L35 5Z"/></g>
</svg>
)";
    return {svg.begin(), svg.end()};
}

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    Document document{59};
    RecomputeResult result;

    World() { features::registerBuiltinFeatures(registry); }

    void run() {
        auto made = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get());
        REQUIRE(made.has_value());
        result = std::move(*made);
    }
    BodyId bodyOf(const FeatureId& step) const {
        return document.findFeature(step)->outputs.front();
    }
    FeatureId add(const char* type, const Values& values) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        const FeatureId id = *document.addFeature(std::move(draft));
        run();
        return id;
    }
    // The motif on the face whose name ends so, or alone when there is none.
    FeatureId put(const std::optional<FeatureId>& on, const std::string& faceName, const char* mode,
                  const Values& values = {}, const std::optional<geo::Point3d>& at = {},
                  const std::vector<std::uint8_t>& svg = sampleMotif()) {
        FeatureDraft draft = defaultDraft(*registry.find("motif"));
        if (on) {
            const BodyId id = bodyOf(*on);
            const BodyResult& made = result.bodies.at(id);
            draft.inputs = {id};
            std::optional<features::InkGround> ground;
            if (made.isFree()) {
                ground = features::InkGround::onBody(
                    *meshes, made.mesh, turnOfBody(document, registry, result.features, id));
            } else {
                const BodyLooks looks = describeBody(made.faces, kernel->signatures(made.solid));
                const auto face = std::ranges::find_if(looks.faces, [&](const NamedLook& look) {
                    return look.name.ends_with(faceName);
                });
                REQUIRE(face != looks.faces.end());
                draft.refs["face"] = {
                    *makeRef(looks, ElementKind::face, face->id,
                             placementOf(document, registry, result.features, face->name))};
                if (at) {
                    ground = features::InkGround::onFace(
                        *kernel, made.solid, face->id,
                        turnOfBody(document, registry, result.features, id, face->name));
                }
            }
            if (ground) {
                const auto frame = ground->uprightAt(at);
                REQUIRE(frame);
                for (const auto& [name, value] : features::valuesOf(ground->placeOf(*frame))) {
                    draft.params.at(name).expression = digits(value);
                }
            }
        }
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        draft.texts["mode"] = mode;
        draft.texts["asset"] = document.addAsset("motif.svg", svg);
        const FeatureId step = *document.addFeature(std::move(draft));
        run();
        return step;
    }
    void set(const FeatureId& step, const char* name, const std::string& text) {
        REQUIRE(document.setFeatureValue(step, name, text));
        run();
    }
    const FeatureState& state(const FeatureId& step) const { return *result.state(step); }
    bool ok(const FeatureId& step) const {
        const FeatureState& made = state(step);
        if (made.issue) {
            UNSCOPED_INFO("issue: " << made.issue->subject << " / " << made.issue->detail);
        }
        return made.status == FeatureStatus::ok;
    }
    const BodyResult& body(const FeatureId& step) const { return result.bodies.at(bodyOf(step)); }
    geo::SolidReport report(const FeatureId& step) const {
        const geo::SolidReport made = kernel->measure(body(step).solid);
        CHECK(made.valid);
        CHECK(names(step).size() == static_cast<std::size_t>(made.faces));
        return made;
    }
    double meshVolume(const FeatureId& step) const {
        const BodyResult& made = body(step);
        return made.isFree()
                   ? meshes->report(made.mesh).volume
                   : meshes->report(geo::meshOfSolid(*kernel, *meshes, made.solid)).volume;
    }
    std::set<std::string> names(const FeatureId& step) const {
        std::set<std::string> all;
        for (const auto& face : body(step).faces) {
            all.insert(face.name);
        }
        return all;
    }
    double hint(const FeatureId& step, const char* number) const {
        const auto& found = state(step).hint;
        return found && found->numbers.contains(number) ? found->numbers.at(number) : 0.0;
    }
};

const Values kPlate{{"width", "80"}, {"depth", "50"}, {"height", "4"}};
constexpr double kPlateVolume = 80.0 * 50.0 * 4.0;
constexpr double kPi = std::numbers::pi;

// Volume of the layers with these heights (below zero: depths) round an axis; 0: flat.
double layers(double ground, double middle, double tip, double radius = 0.0) {
    const auto one = [&](double area, double height) {
        return area * height * (radius > 0.0 ? 1.0 + height / (2.0 * radius) : 1.0);
    };
    return one(kSampleGround, ground) + one(kSampleMiddle, middle) + one(kSampleTip, tip);
}

} // namespace

TEST_CASE("motif: the usual heights of the layers", "[motif]") {
    using features::MotifMode;
    const std::vector<int> levels{0, 1, 1, 2};
    CHECK(features::motifHeights(MotifMode::raised, levels) ==
          std::vector<double>{0.6, 1.0, 1.0, 0.6 + 0.4 * 2});
    CHECK(features::motifHeights(MotifMode::engraved, levels) ==
          std::vector<double>{0.6 + 0.4 * 2, 1.0, 1.0, 0.6});
    CHECK(features::motifHeights(MotifMode::body, levels) ==
          std::vector<double>{2.0, 2.6, 2.6, 2.0 + 0.6 * 2});
}

TEST_CASE("motif: raised and engraved on a plate", "[motif][golden]") {
    World world;
    const FeatureId plate = world.add("box", kPlate);
    const FeatureId step = world.put(plate, "/top", "raised");
    REQUIRE(world.ok(step));
    CHECK_FALSE(world.state(step).hint);
    CHECK(world.report(step).volume == Approx(kPlateVolume + layers(0.6, 1.0, 1.4)).epsilon(1e-7));
    CHECK(world.report(step).boxMax.z - world.report(step).boxMin.z == Approx(5.4));
    const auto names = world.names(step);
    CHECK(names.contains("F1/box/top"));
    CHECK(names.contains("F2/motif/layer1/top1"));
    CHECK(names.contains("F2/motif/layer3/top1"));

    world.set(step, "layer2", "2,5");
    REQUIRE(world.ok(step));
    CHECK(world.report(step).volume == Approx(kPlateVolume + layers(0.6, 2.5, 1.4)).epsilon(1e-7));
    CHECK(world.names(step) == names); // the names do not depend on the heights
    world.set(step, "width", "20");
    world.set(step, "angle", "30");
    world.set(step, "u", "7");
    REQUIRE(world.ok(step));
    CHECK(world.report(step).volume ==
          Approx(kPlateVolume + layers(0.6, 2.5, 1.4) / 4.0).epsilon(1e-7));
    CHECK(world.names(step) == names);

    World other;
    const FeatureId wall = other.add("box", kPlate);
    const FeatureId cut = other.put(wall, "/top", "engraved");
    REQUIRE(other.ok(cut));
    CHECK(other.report(cut).volume == Approx(kPlateVolume - layers(1.4, 1.0, 0.6)).epsilon(1e-7));
    CHECK(other.names(cut).contains("F2/motif/layer1/floor1"));
    other.set(cut, "layer1", "9");
    CHECK(other.state(cut).status == FeatureStatus::error);
    CHECK(other.state(cut).issue->subject == "layer1");
    other.set(cut, "layer1", digits(other.state(cut).issue->numbers.at("maxValue")));
    CHECK(other.ok(cut));
}

TEST_CASE("motif: a body of its own, moved and turned", "[motif][golden]") {
    World world;
    const FeatureId step = world.put({}, "", "body", {{"x", "10"}, {"z", "5"}});
    REQUIRE(world.ok(step));
    const geo::SolidReport made = world.report(step);
    CHECK(made.volume == Approx(layers(2.0, 2.6, 3.2)).epsilon(1e-7));
    CHECK(made.solids == 1);
    CHECK(made.boxMin.x == Approx(-10.0));
    CHECK(made.boxMin.z == Approx(5.0));
    CHECK(made.boxMax.z == Approx(8.2));
    CHECK(world.names(step).contains("F1/motif/layer2/top1"));
    world.set(step, "rotX", "90");
    REQUIRE(world.ok(step));
    CHECK(world.report(step).volume == Approx(made.volume).epsilon(1e-7));
    CHECK(world.report(step).boxMax.z - world.report(step).boxMin.z == Approx(20.0));
    CHECK(world.names(step).contains("F1/motif/layer2/top1"));
}

TEST_CASE("motif: cut through, and what falls out is said", "[motif][golden]") {
    World world;
    const FeatureId plate = world.add("box", kPlate);
    const FeatureId step = world.put(plate, "/top", "through");
    REQUIRE(world.ok(step));
    CHECK(world.report(step).volume == Approx(kPlateVolume - 800.0 * 4.0).epsilon(1e-7));
    CHECK_FALSE(world.state(step).hint);

    World other;
    const FeatureId wall = other.add("box", kPlate);
    const FeatureId ring = other.put(wall, "/top", "through", {}, {}, ringMotif());
    REQUIRE(other.ok(ring));
    CHECK(other.report(ring).solids == 2);
    CHECK(other.hint(ring, "looseParts") == 2.0);
    REQUIRE(other.state(ring).hint->where);
    // The piece inside lies in the middle of the plate.
    const geo::SolidReport base = other.report(wall);
    CHECK(other.state(ring).hint->where->x ==
          Approx((base.boxMin.x + base.boxMax.x) / 2).margin(1e-3));
    CHECK(other.state(ring).hint->where->y ==
          Approx((base.boxMin.y + base.boxMax.y) / 2).margin(1e-3));
}

TEST_CASE("motif: on a cylinder", "[motif][golden]") {
    World world;
    const FeatureId cup = world.add("cylinder", {{"radius", "30"}, {"height", "50"}});
    const double before = kPi * 900.0 * 50.0;
    const FeatureId step = world.put(cup, "/side", "raised", {{"around", "-90"}});
    REQUIRE(world.ok(step));
    CHECK(world.report(step).volume - before == Approx(layers(0.6, 1.0, 1.4, 30.0)).epsilon(1e-4));
    CHECK(world.names(step).contains("F2/motif/layer3/top1"));

    World other;
    const FeatureId pin = other.add("cylinder", {{"radius", "30"}, {"height", "50"}});
    const FeatureId cut = other.put(pin, "/side", "engraved");
    REQUIRE(other.ok(cut));
    CHECK(other.report(cut).volume - before ==
          Approx(layers(-1.4, -1.0, -0.6, 30.0)).epsilon(1e-4));
}

TEST_CASE("motif: on a ball, a cone and a free-form body", "[motif][golden][curved]") {
    const bool raised = GENERATE(true, false);
    const bool ball = GENERATE(true, false);
    CAPTURE(raised, ball);
    World world;
    const FeatureId base =
        ball ? world.add("sphere", {{"radius", "60"}})
             : world.add("cone", {{"radius", "50"}, {"topRadius", "30"}, {"height", "60"}});
    const char* const mode = raised ? "raised" : "engraved";
    const FeatureId step = world.put(base, ball ? "/sphere/surface" : "/cone/side", mode,
                                     {{"width", "20"}}, geo::Point3d{0, -60, ball ? 60.0 : 30.0});
    REQUIRE(world.ok(step));
    REQUIRE(world.body(step).isFree());
    CHECK_NOTHROW(world.meshes->fromTriangles(world.meshes->triangles(world.body(step).mesh)));
    CHECK(world.hint(step, "oneColour") == 1.0); // no faces to paint, and that is said
    const double expected =
        (raised ? layers(0.6, 1.0, 1.4) : -layers(1.4, 1.0, 0.6)) / 4.0; // at half the width
    CHECK(world.meshVolume(step) - world.meshVolume(base) == Approx(expected).epsilon(0.04));

    // On the free-form body that this made, at the back.
    const FeatureId second =
        world.put(step, "", mode, {{"width", "20"}}, geo::Point3d{0, 60, ball ? 60.0 : 30.0});
    REQUIRE(world.ok(second));
    CHECK(world.meshVolume(second) - world.meshVolume(step) == Approx(expected).epsilon(0.04));
}

TEST_CASE("motif: through a ball", "[motif][golden][curved]") {
    World world;
    const FeatureId ball = world.add("sphere", {{"radius", "30"}});
    const FeatureId step =
        world.put(ball, "/sphere/surface", "through", {{"width", "20"}}, geo::Point3d{0, -30, 30});
    REQUIRE(world.ok(step));
    // A square hole of 20 x 10 through the middle of the ball.
    double hole = 0.0;
    constexpr int n = 400;
    for (int i = 0; i < n; ++i) {
        for (int k = 0; k < n; ++k) {
            const double x = 20.0 * ((i + 0.5) / n - 0.5);
            const double y = 10.0 * ((k + 0.5) / n - 0.5);
            hole += 2.0 * std::sqrt(900.0 - x * x - y * y) * 200.0 / (n * n);
        }
    }
    CHECK(world.meshVolume(ball) - world.meshVolume(step) == Approx(hole).epsilon(0.005));
    CHECK(world.hint(step, "oneColour") == 0.0);
    CHECK(world.hint(step, "looseParts") == 0.0);
}

TEST_CASE("motif: too large or too narrow", "[motif]") {
    World world;
    const FeatureId plate = world.add("box", kPlate);
    const FeatureId step = world.put(plate, "/top", "raised", {{"width", "120"}});
    REQUIRE(world.state(step).status == FeatureStatus::error);
    CHECK(world.state(step).issue->subject == "width"); // the name of the value here
    const double most = world.state(step).issue->numbers.at("maxValue");
    CHECK(most == Approx(80.0).margin(0.5));
    world.set(step, "width", digits(most));
    CHECK(world.ok(step));
    world.set(step, "width", "10"); // no ban, a word
    REQUIRE(world.ok(step));
    CHECK(world.hint(step, "leastWidth") == 15.0);
    world.set(step, "width", "0");
    CHECK(world.state(step).issue->code == FeatureIssueCode::parameterOutOfRange);
}

TEST_CASE("motif: a drawing that is none is refused", "[motif]") {
    World world;
    const std::string text = "<svg xmlns='http://www.w3.org/2000/svg'/>";
    const FeatureId step = world.put({}, "", "body", {}, {}, {text.begin(), text.end()});
    CHECK(world.state(step).status == FeatureStatus::error);
    CHECK(world.state(step).issue->subject == "motifUnreadable");
}

TEST_CASE("motif naming: it follows its face, and asks for help when the face is gone",
          "[motif][naming]") {
    World world;
    const FeatureId cone =
        world.add("cone", {{"radius", "50"}, {"topRadius", "40"}, {"height", "20"}});
    const FeatureId step = world.put(cone, "/top", "raised", {{"width", "30"}});
    REQUIRE(world.ok(step));
    const auto names = world.names(step);
    world.set(cone, "height", "35");
    REQUIRE(world.ok(step));
    CHECK(world.names(step) == names);
    CHECK(world.report(step).boxMax.z == Approx(world.report(cone).boxMax.z + 1.4));
    world.set(cone, "topRadius", "10"); // too small now: said, not cut off
    CHECK(world.state(step).status == FeatureStatus::error);
    CHECK(world.state(step).issue->subject == "width");
    world.set(cone, "topRadius", "0"); // a tip: there is no such face
    CHECK(world.state(step).status != FeatureStatus::ok);
    REQUIRE(world.state(step).issue);
    CHECK(world.state(step).issue->code == FeatureIssueCode::referenceNeedsHelp);
    world.set(cone, "topRadius", "40");
    CHECK(world.ok(step));
}

TEST_CASE("motif: one entry paints a layer, one of a face goes before it", "[motif]") {
    const std::vector<FaceColor> paints{{"F2/motif/layer1/*", {1, 1, 1}},
                                        {"F2/motif/layer1/top2", {2, 2, 2}},
                                        {"F2/motif/layer2/*", {3, 3, 3}}};
    CHECK(paintOf(paints, "F2/motif/layer1/top1#3")->color == Color{1, 1, 1});
    CHECK(paintOf(paints, "F2/motif/layer1/top2")->color == Color{2, 2, 2});
    CHECK(paintOf(paints, "F2/motif/layer2/side1")->color == Color{3, 3, 3});
    CHECK(paintOf(paints, "F2/motif/layer12/top1") == nullptr);
    CHECK(paintOf(paints, "F2/motif/wall1") == nullptr);
    CHECK(paintOf(paints, "") == nullptr);
}
