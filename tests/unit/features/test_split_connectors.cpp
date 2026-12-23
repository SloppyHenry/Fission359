// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Splitting for the printer with pegs or pin holes (AP-3.7): golden volumes, the bounds of the
// parts (they fit a 256 mm bed) and errors that help.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <locale>
#include <numbers>
#include <sstream>
#include <utility>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/features/print_cuts.h"
#include "fission/features/split_connectors.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

struct World {
    Document document{5};
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    RecomputeCache cache;

    World() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId add(const char* type, std::map<std::string, std::string> values,
                  std::vector<BodyId> inputs = {}, std::map<std::string, std::string> words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts[name] = text;
        }
        draft.inputs = std::move(inputs);
        return *document.addFeature(std::move(draft));
    }

    BodyId bodyOf(const FeatureId& id, std::size_t index = 0) const {
        return document.findFeature(id)->outputs.at(index);
    }

    RecomputeResult run() {
        auto result = recompute(document, registry, *kernel, cache);
        REQUIRE(result.has_value());
        return std::move(*result);
    }

    double volume(const RecomputeResult& result, const BodyId& body) {
        const geo::SolidReport report = kernel->measure(result.bodies.at(body).solid);
        CHECK(report.valid);
        return report.volume;
    }
};

// A bar of 400 x 40 x 20 along x (centred on x and y), cut across its length at `at`.
FeatureId bar(World& world, const char* axis, const char* at, const char* connector,
              std::map<std::string, std::string> more = {}) {
    const bool x = std::string(axis) == "0";
    const FeatureId box = world.add("box", {{"width", x ? "400" : "40"},
                                            {"depth", x ? "40" : "400"},
                                            {"height", "20"},
                                            {"x", "0"},
                                            {"y", "0"}});
    more["axis"] = axis;
    more["position"] = at;
    return world.add("split", more, {world.bodyOf(box)}, {{"connector", connector}});
}

} // namespace

TEST_CASE("split with pegs: 400 mm bar for a 256 mm bed, two pegs of 6 mm with 0.2 mm air",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "0", "0", "pegs");
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    const double whole = 400.0 * 40.0 * 20.0;
    const double pegs = 2.0 * kPi * 3.0 * 3.0 * 8.0;
    const double holes = 2.0 * kPi * 3.2 * 3.2 * 8.2;
    const double a = world.volume(result, world.bodyOf(split, 0));
    const double b = world.volume(result, world.bodyOf(split, 1));
    CHECK(a == Approx(whole / 2.0 + pegs).epsilon(1e-6));
    CHECK(b == Approx(whole / 2.0 - holes).epsilon(1e-6));
    // Pieces together: the original plus the pegs minus the holes.
    CHECK(a + b == Approx(whole + pegs - holes).epsilon(1e-6));
    // Each part fits a bed of 256 mm; the pegs reach 8 mm over the plane.
    const geo::Bounds boxA =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 0)).solid);
    const geo::Bounds boxB =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 1)).solid);
    CHECK(boxA.max.x == Approx(8.0).margin(1e-6));
    CHECK(boxA.max.x - boxA.min.x <= 256.0);
    CHECK(boxB.max.x - boxB.min.x <= 256.0);
}

TEST_CASE("split with pegs: along y the pegs reach into the other part too",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "1", "0", "pegs");
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    const double whole = 400.0 * 40.0 * 20.0;
    const geo::Bounds boxA =
        world.kernel->exactBounds(result.bodies.at(world.bodyOf(split, 0)).solid);
    CHECK(boxA.max.y == Approx(8.0).margin(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 0)) +
              world.volume(result, world.bodyOf(split, 1)) ==
          Approx(whole + 2.0 * kPi * 9.0 * 8.0 - 2.0 * kPi * 3.2 * 3.2 * 8.2).epsilon(1e-6));
}

TEST_CASE("split with pin holes: both parts get a hole, half as deep each", "[split][connectors]") {
    World world;
    const FeatureId split = bar(world, "0", "10", "pinHoles", {{"pegCount", "1"}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    // A hole of 6.4 mm; the pin is 8 mm long, so each part takes 4.2 mm.
    const double hole = kPi * 3.2 * 3.2 * 4.2;
    CHECK(world.volume(result, world.bodyOf(split, 0)) ==
          Approx(210.0 * 40.0 * 20.0 - hole).epsilon(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 1)) ==
          Approx(190.0 * 40.0 * 20.0 - hole).epsilon(1e-6));
}

TEST_CASE("split: no connector is the plain split, a bad connector is refused",
          "[split][connectors]") {
    World world;
    const FeatureId plain = bar(world, "0", "0", "none");
    const RecomputeResult result = world.run();
    CHECK(world.volume(result, world.bodyOf(plain, 0)) == Approx(160000.0).epsilon(1e-9));

    World wide;
    const FeatureId big = bar(wide, "0", "0", "pegs", {{"pegDiameter", "15"}});
    const RecomputeResult tooWide = wide.run();
    REQUIRE(tooWide.state(big)->issue.has_value()); // 15 mm pegs do not fit a 20 mm side

    World odd;
    const FeatureId unknown = bar(odd, "0", "0", "zigzag");
    CHECK(odd.run().state(unknown)->status != FeatureStatus::ok);

    World count;
    const FeatureId five = bar(count, "0", "0", "pegs", {{"pegCount", "5"}});
    REQUIRE(count.run().state(five)->issue.has_value());
}

TEST_CASE("split with dovetails: a trapezoid peg into a slightly larger hole",
          "[split][connectors][golden]") {
    World world;
    const FeatureId split = bar(world, "0", "0", "dovetail", {{"pegCount", "1"}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    // Section of the peg: 6 wide far, 3.6 wide near, 6 deep = 28.8 mm2, 8 mm long.
    const double peg = 0.5 * (6.0 + 3.6) * 6.0 * 8.0;
    // The hole is 0.2 mm larger on every side and 0.2 mm deeper: 6.4 / 4.0 wide, 6.4 deep.
    const double hole = 0.5 * (6.4 + 4.0) * 6.4 * 8.2;
    CHECK(world.volume(result, world.bodyOf(split, 0)) == Approx(160000.0 + peg).epsilon(1e-6));
    CHECK(world.volume(result, world.bodyOf(split, 1)) == Approx(160000.0 - hole).epsilon(1e-6));
}

TEST_CASE("split: a connector left out is plain material on both sides",
          "[split][connectors][golden]") {
    const double whole = 400.0 * 40.0 * 20.0;
    const double peg = kPi * 3.0 * 3.0 * 8.0;
    const double hole = kPi * 3.2 * 3.2 * 8.2;
    const auto parts = [&](const char* without) {
        World world;
        const FeatureId box = world.add(
            "box", {{"width", "400"}, {"depth", "40"}, {"height", "20"}, {"x", "0"}, {"y", "0"}});
        const FeatureId split =
            world.add("split", {{"axis", "0"}, {"position", "0"}, {"pegCount", "3"}},
                      {world.bodyOf(box)}, {{"connector", "pegs"}, {"without", without}});
        const RecomputeResult result = world.run();
        REQUIRE(result.state(split)->status == FeatureStatus::ok);
        return std::pair{world.volume(result, world.bodyOf(split, 0)),
                         world.volume(result, world.bodyOf(split, 1))};
    };
    for (const auto& [without, left] : {std::pair{"", 3},
                                        {"2", 2},
                                        {"1, 3", 1},
                                        {"1,2,3", 0},
                                        {"4", 3}}) { // there is no fourth: nothing changes
        INFO(without);
        const auto [a, b] = parts(without);
        CHECK(a == Approx(whole / 2.0 + left * peg).epsilon(1e-6));
        CHECK(b == Approx(whole / 2.0 - left * hole).epsilon(1e-6));
    }
}

TEST_CASE("split: a step of an older file has no list and can get one",
          "[split][connectors][commands]") {
    Document document{5};
    FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    const FeatureId box = *document.addFeature(defaultDraft(*registry.find("box")));
    FeatureDraft draft = defaultDraft(*registry.find("split"));
    draft.texts.erase("without");
    draft.inputs = {document.findFeature(box)->outputs.at(0)};
    const FeatureId split = *document.addFeature(std::move(draft));
    CHECK(makeSetFeatureText(split, "without", "1")->apply(document) == ApplyResult::refused);
    const auto command = makeSetFeatureTextOr(split, "without", "1", "");
    CHECK(command->apply(document) == ApplyResult::applied);
    CHECK(document.findFeature(split)->texts.at("without") == "1");
    command->revert(document);
    CHECK(document.findFeature(split)->texts.at("without").empty());
}

TEST_CASE("split: the list of connectors left out", "[split][connectors]") {
    using fission::features::parseWithout;
    CHECK(parseWithout("")->empty());
    CHECK(parseWithout("  ")->empty());
    CHECK(*parseWithout(" 1, 3 ") == std::vector<int>{1, 3});
    for (const char* bad : {"0", "1,,2", "1 2", "a", "-1", "1,", "99999999999"}) {
        INFO(bad);
        CHECK_FALSE(parseWithout(bad).has_value());
    }
}

namespace {

// Cuts a block as planned and gives the boxes of all parts, pegs included.
std::vector<geo::Bounds> cutAsPlanned(World& world, const std::array<const char*, 3>& size,
                                      const std::array<double, 3>& bed) {
    const FeatureId box = world.add(
        "box",
        {{"width", size[0]}, {"depth", size[1]}, {"height", size[2]}, {"x", "0"}, {"y", "0"}});
    std::vector<BodyId> parts{world.bodyOf(box)};
    {
        const RecomputeResult result = world.run();
        const geo::Solid& solid = result.bodies.at(parts[0]).solid;
        const auto cuts = fission::features::planPrintCuts(
            world.kernel->tessellate(solid, {}), world.kernel->exactBounds(solid), bed, 8.0, 0.2);
        REQUIRE(cuts);
        const auto text = [](double value) {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out.precision(12);
            out << value;
            return out.str();
        };
        for (const auto& cut : *cuts) {
            const FeatureId split = world.add("split",
                                              {{"axis", std::to_string(cut.axis)},
                                               {"position", text(cut.position)},
                                               {"pegDiameter", text(cut.diameter)},
                                               {"pegCount", std::to_string(cut.pegs)}},
                                              {parts.at(cut.part)}, {{"connector", "pegs"}});
            parts[cut.part] = world.bodyOf(split, 0);
            parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(cut.part) + 1,
                         world.bodyOf(split, 1));
        }
    }
    const RecomputeResult result = world.run();
    std::vector<geo::Bounds> boxes;
    for (const BodyId& part : parts) {
        const geo::Solid& solid = result.bodies.at(part).solid;
        CHECK(world.kernel->measure(solid).valid);
        CHECK(world.kernel->measure(solid).solids == 1);
        boxes.push_back(world.kernel->exactBounds(solid));
        CHECK(boxes.back().max.x - boxes.back().min.x <= bed[0] + 1e-6);
        CHECK(boxes.back().max.y - boxes.back().min.y <= bed[1] + 1e-6);
        CHECK(boxes.back().max.z - boxes.back().min.z <= bed[2] + 1e-6);
    }
    return boxes;
}

} // namespace

TEST_CASE("split for printing: as many cuts as needed, every part fits with its pegs",
          "[split][connectors][printcuts]") {
    struct Case {
        std::array<const char*, 3> size;
        std::size_t parts;
    };
    for (const Case& given : {Case{{"100", "40", "20"}, 2},  // fits: one cut in the middle
                              Case{{"400", "40", "20"}, 2},  // the middle
                              Case{{"500", "40", "20"}, 2},  // not the middle: 250 + 8 is too long
                              Case{{"505", "40", "20"}, 3},  // two parts cannot do
                              Case{{"1000", "40", "20"}, 4}, //
                              Case{{"40", "1300", "20"}, 6}, //
                              Case{{"500", "500", "20"}, 4}, // a plate: across both sides
                              Case{{"700", "300", "20"}, 6}, //
                              Case{{"300", "280", "400"}, 8}}) {
        INFO(given.size[0] << " x " << given.size[1] << " x " << given.size[2]);
        World world;
        CHECK(cutAsPlanned(world, given.size, {256, 256, 256}).size() == given.parts);
    }
}

TEST_CASE("split for printing: there is a wall between the holes of two pegs",
          "[split][connectors][printcuts]") {
    const auto kernel = geo::occt::makeKernel();
    struct Case {
        double side;
        double diameter;
        int pegs;
    };
    for (const Case& given : {Case{40, 6.0, 2}, Case{20, 4.0, 2}, Case{12, 4.0, 1}}) {
        INFO(given.side);
        const auto bar = kernel->makeBox(400, given.side, given.side, {0, 0, 0}, 0.0);
        const auto cuts = fission::features::planPrintCuts(kernel->tessellate(bar.solid, {}),
                                                           kernel->exactBounds(bar.solid),
                                                           {256, 256, 256}, 8.0, 0.2);
        REQUIRE(cuts);
        REQUIRE(cuts->size() == 1);
        CHECK(cuts->front().diameter == Approx(given.diameter));
        CHECK(cuts->front().pegs == given.pegs);
        const double pitch = given.side / (given.pegs + 1);
        CHECK(pitch - given.diameter / (given.pegs == 1 ? 2 : 1) - 0.4 >= 1.6);
    }
}

TEST_CASE("split for printing: only what is there counts, and there is an end",
          "[split][connectors][printcuts]") {
    // A thin arm of 400 mm along x and one along y: after the first cut, a part is not as wide as
    // the whole body any more.
    World world;
    const auto angle = world.kernel->boolean(geo::BooleanOp::merge,
                                             world.kernel->makeBox(400, 30, 20, {0, 0, 0}, 0.0),
                                             {world.kernel->makeBox(30, 240, 20, {0, 0, 0}, 0.0)});
    const auto mesh = world.kernel->tessellate(angle.solid, {});
    const auto box = world.kernel->exactBounds(angle.solid);
    const auto cuts = fission::features::planPrintCuts(mesh, box, {256, 200, 256}, 8.0, 0.2);
    REQUIRE(cuts);
    CHECK(cuts->size() == 2);
    // Far too large for a tiny bed: said, not tried.
    CHECK_FALSE(fission::features::planPrintCuts(mesh, box, {20, 20, 20}, 8.0, 0.2));
}
