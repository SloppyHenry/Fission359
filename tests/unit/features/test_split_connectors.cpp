// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Splitting for the printer with pegs or pin holes (AP-3.7): golden volumes, the bounds of the
// parts (they fit a 256 mm bed) and errors that help.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <locale>
#include <numbers>
#include <optional>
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

namespace {

// Splits a body made by `make` and checks both parts: one piece each, valid.
struct Parts {
    geo::NamedSolid lower;
    geo::NamedSolid upper;
    std::vector<std::optional<fission::features::ConnectorSpot>> places;
};
Parts connect(const geo::GeometryKernel& kernel, const geo::NamedSolid& body,
              const fission::features::ConnectorSpec& spec) {
    const geo::Bounds box = kernel.bounds(body.solid);
    const double far = 500.0;
    const auto half = [&](bool lower) {
        const geo::Point3d corner{-far, -far, lower ? spec.at - 2 * far : spec.at};
        return kernel.boolean(geo::BooleanOp::intersect, body,
                              {kernel.makeBox(2 * far, 2 * far, 2 * far, corner, 0.0)});
    };
    REQUIRE(spec.axis == 2);
    Parts parts{half(true), half(false),
                fission::features::connectorPlaces(kernel, body.solid, box, spec)};
    FeatureOutput a{BodyId{"A"}, parts.lower.solid, parts.lower.faces};
    FeatureOutput b{BodyId{"B"}, parts.upper.solid, parts.upper.faces};
    fission::features::addConnectors(kernel, box, spec, parts.places, a, b);
    for (const FeatureOutput* part : {&a, &b}) {
        const geo::SolidReport report = kernel.measure(part->solid);
        CHECK(report.valid);
        CHECK(report.solids == 1);
        CHECK(report.shells == 1);
    }
    const double wide = spec.diameter + 2 * spec.clearance;
    double pegs = 0.0;
    double holes = 0.0;
    for (const auto& place : parts.places) {
        if (place) {
            pegs += kPi * spec.diameter * spec.diameter / 4.0 * spec.length;
            holes += kPi * wide * wide / 4.0 * (spec.length + spec.clearance);
        }
    }
    CHECK(kernel.measure(a.solid).volume ==
          Approx(kernel.measure(parts.lower.solid).volume + pegs).epsilon(1e-6));
    CHECK(kernel.measure(b.solid).volume ==
          Approx(kernel.measure(parts.upper.solid).volume - holes).epsilon(1e-6));
    return parts;
}

fission::features::ConnectorSpec pegsAt(double at, int count) {
    fission::features::ConnectorSpec spec;
    spec.at = at;
    spec.count = count;
    spec.clearance = 0.2;
    return spec;
}

int placed(const Parts& parts) {
    return static_cast<int>(std::count_if(parts.places.begin(), parts.places.end(),
                                          [](const auto& place) { return place.has_value(); }));
}

} // namespace

TEST_CASE("connectors: a block keeps the usual places", "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    for (const double side : {13.0, 20.0, 60.0}) {
        for (const int count : {1, 2}) {
            INFO(side << " mm, " << count);
            const auto block = kernel->makeBox(side, side, 40, {0, 0, 0}, 0.0);
            const auto spec = pegsAt(32.0, count); // the hole of 8.2 mm goes through the upper part
            const auto box = kernel->bounds(block.solid);
            const auto places = fission::features::connectorPlaces(*kernel, block.solid, box, spec);
            const auto usual = fission::features::connectorSpots(box, 2, count);
            REQUIRE(places.size() == usual.size());
            for (std::size_t i = 0; i < usual.size(); ++i) {
                REQUIRE(places[i]);
                CHECK(places[i]->c1 == usual[i].c1);
                CHECK(places[i]->c2 == usual[i].c2);
            }
        }
    }
}

TEST_CASE("connectors: in an angle they go where the material is", "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    // An L seen from above, 80 x 80 mm with arms of 16 mm: its middle is empty.
    const auto angle =
        kernel->boolean(geo::BooleanOp::merge, kernel->makeBox(80, 16, 60, {0, 0, 0}, 0.0),
                        {kernel->makeBox(16, 80, 60, {0, 0, 0}, 0.0)});
    const Parts parts = connect(*kernel, angle, pegsAt(30.0, 2));
    CHECK(placed(parts) == 2);
    for (const auto& place : parts.places) {
        REQUIRE(place);
        CHECK((place->c1 <= 16.0 - 4.4 || place->c2 <= 16.0 - 4.4));
        CHECK(std::min(place->c1, place->c2) >= 4.4 - 1e-9);
    }
    // Not side by side: apart as in the row (a third of 80 mm).
    CHECK(std::hypot(parts.places[0]->c1 - parts.places[1]->c1,
                     parts.places[0]->c2 - parts.places[1]->c2) >= 24.0 - 1e-9);
}

TEST_CASE("connectors: in the wall of a tube, or not at all", "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    const auto tube = [&](double inner) {
        return kernel->boolean(geo::BooleanOp::subtract, kernel->makeCylinder(40, 60, {0, 0, 0}),
                               {kernel->makeCylinder(inner, 80, {0, 0, -10})});
    };
    const Parts thick = connect(*kernel, tube(28), pegsAt(30.0, 3));
    CHECK(placed(thick) == 3);
    for (const auto& place : thick.places) {
        REQUIRE(place);
        const double radius = std::hypot(place->c1, place->c2);
        CHECK(radius >= 28 + 4.4 - 0.01);
        CHECK(radius <= 40 - 4.4 + 0.01);
    }
    CHECK(placed(connect(*kernel, tube(35), pegsAt(30.0, 3))) == 0); // a wall of 5 mm
}

TEST_CASE("connectors: a bowl is thick below the cut and hollow above it",
          "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    // 80 x 80 x 40 mm, walls of 12 mm, a floor of 10 mm; the cut lies in the floor.
    const auto bowl =
        kernel->boolean(geo::BooleanOp::subtract, kernel->makeBox(80, 80, 40, {0, 0, 0}, 0.0),
                        {kernel->makeBox(56, 56, 40, {12, 12, 10}, 0.0)});
    const Parts parts = connect(*kernel, bowl, pegsAt(6.0, 2));
    CHECK(placed(parts) == 2);
    for (const auto& place : parts.places) {
        REQUIRE(place);
        const double border = std::min({place->c1, 80 - place->c1, place->c2, 80 - place->c2});
        CHECK(border <= 12.0 - 4.4 + 0.01);
    }
}

TEST_CASE("connectors: one steps aside for a drilled hole, the other stays",
          "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    const auto drilled =
        kernel->boolean(geo::BooleanOp::subtract, kernel->makeBox(90, 30, 40, {0, 0, 0}, 0.0),
                        {kernel->makeCylinder(3, 60, {30, 15, -5})});
    const Parts parts = connect(*kernel, drilled, pegsAt(20.0, 2));
    REQUIRE(placed(parts) == 2);
    CHECK(std::hypot(parts.places[0]->c1 - 30.0, parts.places[0]->c2 - 15.0) >= 3 + 4.4 - 0.01);
    CHECK(std::hypot(parts.places[0]->c1 - 30.0, parts.places[0]->c2 - 15.0) <= 9.0);
    CHECK(parts.places[1]->c1 == Approx(60.0));
    CHECK(parts.places[1]->c2 == Approx(15.0));
    // A blind hole from above, that the cut itself does not show.
    const auto blind =
        kernel->boolean(geo::BooleanOp::subtract, kernel->makeBox(90, 30, 40, {0, 0, 0}, 0.0),
                        {kernel->makeCylinder(3, 60, {30, 15, 25})});
    const Parts aside = connect(*kernel, blind, pegsAt(20.0, 2));
    REQUIRE(placed(aside) == 2);
    CHECK(std::hypot(aside.places[0]->c1 - 30.0, aside.places[0]->c2 - 15.0) >= 3 + 4.4 - 0.01);
}

TEST_CASE("connectors: pin holes and dovetails find their place too",
          "[split][connectors][places]") {
    const auto kernel = geo::occt::makeKernel();
    const auto angle =
        kernel->boolean(geo::BooleanOp::merge, kernel->makeBox(80, 20, 60, {0, 0, 0}, 0.0),
                        {kernel->makeBox(20, 80, 60, {0, 0, 0}, 0.0)});
    const geo::Bounds box = kernel->bounds(angle.solid);
    for (const bool dovetail : {false, true}) {
        auto spec = pegsAt(30.0, 2);
        spec.dovetail = dovetail;
        spec.pegs = dovetail;
        const auto places = fission::features::connectorPlaces(*kernel, angle.solid, box, spec);
        for (const auto& place : places) {
            REQUIRE(place);
            CHECK((place->c1 < 20.0 || place->c2 < 20.0));
        }
    }
}

TEST_CASE("connectors: a step says how many found no place", "[split][connectors][places]") {
    World world;
    const FeatureId outer = world.add("cylinder", {{"radius", "40"}, {"height", "60"}});
    const FeatureId inner = world.add("cylinder", {{"radius", "35"}, {"height", "60"}});
    const FeatureId tube = world.add("combine", {}, {world.bodyOf(outer), world.bodyOf(inner)},
                                     {{"mode", "subtract"}});
    const FeatureId split = world.add("split", {{"axis", "2"}, {"position", "30"}},
                                      {world.bodyOf(tube)}, {{"connector", "pegs"}});
    const RecomputeResult result = world.run();
    REQUIRE(result.state(split)->status == FeatureStatus::ok);
    REQUIRE(result.state(split)->hint);
    CHECK(result.state(split)->hint->code == FeatureIssueCode::connectorsLeftOut);
    CHECK(result.state(split)->hint->numbers.at("missing") == 2.0);
    REQUIRE(result.state(split)->places.size() == 2);
    CHECK_FALSE(result.state(split)->places[0].used);
}
