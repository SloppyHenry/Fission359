// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The steps "fillet" and "chamfer" (AP-2.5): the edge comes from a persistent reference, the
// result keeps the names of the body, and a size that is too large tells the largest that works.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "../naming/refs_support.h"

using Catch::Approx;
using namespace fission::test;
namespace core = fission::core;

namespace {

constexpr double kPi = std::numbers::pi;

// The edge along z with the smallest x and y of the body `step` made, by its name.
std::string verticalEdge(RefWorld& world, const core::RecomputeResult& result,
                         const core::FeatureId& step) {
    const core::BodyLooks looks = world.looksOf(result, step);
    const core::NamedLook* best = nullptr;
    for (const core::NamedLook& edge : looks.edges) {
        if (std::abs(edge.look.direction.z) < 0.9) {
            continue;
        }
        if (best == nullptr || edge.look.centroid.x + edge.look.centroid.y <
                                   best->look.centroid.x + best->look.centroid.y) {
            best = &edge;
        }
    }
    REQUIRE(best != nullptr);
    return best->name;
}

// The real kernel, counting how often it was asked to blend.
class CountingKernel final : public fission::geo::GeometryKernel {
public:
    explicit CountingKernel(const fission::geo::GeometryKernel& inner) : inner_(inner) {}

    fission::geo::NamedSolid makeBox(double x, double y, double z, fission::geo::Point3d corner,
                                     double cornerRadius) const override {
        return inner_.makeBox(x, y, z, corner, cornerRadius);
    }
    fission::geo::NamedSolid makeCylinder(double r, double h,
                                          fission::geo::Point3d base) const override {
        return inner_.makeCylinder(r, h, base);
    }
    fission::geo::NamedSolid makePrimitive(const fission::geo::PrimitiveSpec& spec,
                                           fission::geo::Point3d base) const override {
        return inner_.makePrimitive(spec, base);
    }
    fission::geo::SolidReport measure(const fission::geo::Solid& s) const override {
        return inner_.measure(s);
    }
    fission::geo::TriangleMesh
    tessellate(const fission::geo::Solid& s,
               const fission::geo::TessellationParams& p) const override {
        return inner_.tessellate(s, p);
    }
    fission::geo::BodySignatures signatures(const fission::geo::Solid& s) const override {
        return inner_.signatures(s);
    }
    fission::geo::NamedSolid blendEdges(const fission::geo::NamedSolid& solid,
                                        const std::vector<fission::geo::BlendEdge>& edges,
                                        const fission::geo::BlendSpec& spec,
                                        const std::string& prefix) const override {
        ++blends;
        return inner_.blendEdges(solid, edges, spec, prefix);
    }

    mutable int blends = 0;

private:
    const fission::geo::GeometryKernel& inner_;
};

core::FeatureId blend(RefWorld& world, const char* type, const core::FeatureId& target,
                      core::PersistentRef edge, const char* size) {
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find(type));
    draft.inputs = {world.bodyOf(target)};
    draft.refs["edges"] = {std::move(edge)};
    draft.params.at(std::string(type) == "fillet" ? "radius" : "distance").expression = size;
    return *world.document.addFeature(std::move(draft));
}

} // namespace

TEST_CASE("fillet: two equal bodies each find their own edge", "[blend][naming]") {
    RefWorld world;
    // Equal steps share their result, but the faces are named after the step each.
    const core::FeatureId one = world.plate("40", "40", "10");
    const core::FeatureId two = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    for (const core::FeatureId& plate : {one, two}) {
        const std::string name = verticalEdge(world, first, plate);
        const core::FeatureId round = blend(
            world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "3");
        const core::RecomputeResult result = world.run();
        REQUIRE(result.state(round) != nullptr);
        CHECK(result.state(round)->status == core::FeatureStatus::ok);
        const auto body = result.bodies.find(world.bodyOf(round));
        REQUIRE(body != result.bodies.end());
        CHECK(world.kernel->measure(body->second.solid).faces == 7);
    }
}

TEST_CASE("fillet: the edge comes from a reference and the body keeps its names", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round =
        blend(world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "3");

    const core::RecomputeResult result = world.run();
    const core::FeatureState* state = result.state(round);
    REQUIRE(state != nullptr);
    CHECK(state->status == core::FeatureStatus::ok);
    const core::BodyResult& body = result.bodies.at(world.bodyOf(round));
    const fission::geo::SolidReport report = world.kernel->measure(body.solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(16000.0 - 9.0 * (1.0 - kPi / 4.0) * 10.0).epsilon(1e-6));
    CHECK(report.faces == 7);

    bool top = false;
    bool made = false;
    for (const core::BodyFace& face : body.faces) {
        top = top || face.name == "F1/box/top";
        made = made || face.name.rfind("F2/fillet/round[", 0) == 0;
    }
    CHECK(top);
    CHECK(made);
}

TEST_CASE("fillet: a size that is too large names the largest that works", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round = blend(
        world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "80");

    const core::RecomputeResult result = world.run();
    const core::FeatureState* state = result.state(round);
    REQUIRE(state != nullptr);
    CHECK(state->status == core::FeatureStatus::error);
    REQUIRE(state->issue.has_value());
    CHECK(state->issue->code == core::FeatureIssueCode::kernelRejected);
    CHECK(state->issue->subject == "radius");
    CHECK(state->issue->numbers.at("given") == Approx(80.0));
    REQUIRE(state->issue->numbers.count("maxValue") == 1);
    const double largest = state->issue->numbers.at("maxValue");
    CHECK(largest >= 0.1);
    CHECK(largest < 80.0);
    CHECK(state->issue->where.has_value());
    CHECK(state->issue->elements.size() == 1);

    // The number is good: with it the step works.
    REQUIRE(world.document.setFeatureValue(round, "radius", std::to_string(largest)));
    const core::RecomputeResult again = world.run();
    CHECK(again.state(round)->status == core::FeatureStatus::ok);
    CHECK(world.kernel->measure(again.bodies.at(world.bodyOf(round)).solid).valid);
}

TEST_CASE("chamfer: a bevel keeps the names and takes the volume of its triangle", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId bevel = blend(
        world, "chamfer", plate, world.pick(first, plate, core::ElementKind::edge, name), "2");

    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(bevel)->status == core::FeatureStatus::ok);
    const fission::geo::SolidReport report =
        world.kernel->measure(result.bodies.at(world.bodyOf(bevel)).solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(16000.0 - 0.5 * 2.0 * 2.0 * 10.0));
}

TEST_CASE("fillet: the rounding stays on its edge when the body grows", "[blend][naming]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round =
        blend(world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "3");
    REQUIRE(world.run().state(round)->status == core::FeatureStatus::ok);

    REQUIRE(world.document.setFeatureValue(plate, "height", "25"));
    const core::RecomputeResult taller = world.run();
    REQUIRE(taller.state(round)->status == core::FeatureStatus::ok);
    CHECK(world.kernel->measure(taller.bodies.at(world.bodyOf(round)).solid).volume ==
          Approx(40.0 * 40.0 * 25.0 - 9.0 * (1.0 - kPi / 4.0) * 25.0).epsilon(1e-6));
}

TEST_CASE("chamfer: with an angle the step cuts distance and angle", "[blend][golden]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId bevel = blend(
        world, "chamfer", plate, world.pick(first, plate, core::ElementKind::edge, name), "2");
    REQUIRE(world.document.setFeatureValue(bevel, "angle", "30"));

    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(bevel)->status == core::FeatureStatus::ok);
    const fission::geo::SolidReport report =
        world.kernel->measure(result.bodies.at(world.bodyOf(bevel)).solid);
    CHECK(report.valid);
    CHECK(report.volume == Approx(16000.0 - 0.5 * 2.0 * 2.0 * std::tan(kPi / 6.0) * 10.0));

    // A second distance on top of the angle: neither is silently left out.
    REQUIRE(world.document.setFeatureValue(bevel, "distance2", "3"));
    const core::RecomputeResult both = world.run();
    const core::FeatureState* state = both.state(bevel);
    REQUIRE(state->status == core::FeatureStatus::error);
    CHECK(state->issue->code == core::FeatureIssueCode::parameterOutOfRange);
    CHECK(state->issue->subject == "angle");
    CHECK(state->issue->numbers.at("secondDistance") == Approx(3.0));

    REQUIRE(world.document.setFeatureValue(bevel, "distance2", "0"));
    REQUIRE(world.document.setFeatureValue(bevel, "angle", "90"));
    const core::RecomputeResult steep = world.run();
    REQUIRE(steep.state(bevel)->status == core::FeatureStatus::error);
    CHECK(steep.state(bevel)->issue->subject == "angle");
    CHECK(steep.state(bevel)->issue->numbers.count("secondDistance") == 0);
}

TEST_CASE("chamfer: a step from before the angle still works", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    core::FeatureDraft draft = core::defaultDraft(*world.registry.find("chamfer"));
    draft.params.erase("angle");
    draft.inputs = {world.bodyOf(plate)};
    draft.refs["edges"] = {world.pick(first, plate, core::ElementKind::edge, name)};
    const core::FeatureId bevel = *world.document.addFeature(std::move(draft));

    const core::RecomputeResult result = world.run();
    REQUIRE(result.state(bevel)->status == core::FeatureStatus::ok);
    CHECK(world.kernel->measure(result.bodies.at(world.bodyOf(bevel)).solid).volume ==
          Approx(16000.0 - 0.5 * 2.0 * 2.0 * 10.0));
}

TEST_CASE("fillet: the largest size is searched once for the same body and edges", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "10");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round = blend(
        world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "80");
    const CountingKernel counting(*world.kernel);
    const auto run = [&] {
        auto result = core::recompute(world.document, world.registry, counting, world.cache);
        REQUIRE(result.has_value());
        REQUIRE(result->state(round)->status == core::FeatureStatus::error);
        return result->state(round)->issue->numbers.at("maxValue");
    };

    const double largest = run();
    CHECK(counting.blends > 10); // the size itself, then the search

    // Another size that is too large: the kernel is asked about that size only.
    counting.blends = 0;
    REQUIRE(world.document.setFeatureValue(round, "radius", "90"));
    CHECK(run() == Approx(largest));
    CHECK(counting.blends == 1);

    // Another body is another question.
    counting.blends = 0;
    REQUIRE(world.document.setFeatureValue(plate, "width", "30"));
    (void)run();
    CHECK(counting.blends > 10);
}

TEST_CASE("fillet: a variable radius rounds by the change from start to end and stays on its edge",
          "[blend][golden][naming]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "20");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round =
        blend(world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "1");
    REQUIRE(world.document.setFeatureValue(round, "endRadius", "4"));
    const core::RecomputeResult done = world.run();
    REQUIRE(done.state(round)->status == core::FeatureStatus::ok);
    const double removed = (1.0 - kPi / 4.0) * 20.0 * (1.0 + 4.0 + 16.0) / 3.0;
    CHECK(world.kernel->measure(done.bodies.at(world.bodyOf(round)).solid).volume ==
          Approx(40.0 * 40.0 * 20.0 - removed).epsilon(5e-3));

    // The body grows: the rounding stays on its edge, with the same two radii.
    REQUIRE(world.document.setFeatureValue(plate, "height", "30"));
    const core::RecomputeResult taller = world.run();
    REQUIRE(taller.state(round)->status == core::FeatureStatus::ok);
    const double removedTall = (1.0 - kPi / 4.0) * 30.0 * (1.0 + 4.0 + 16.0) / 3.0;
    CHECK(world.kernel->measure(taller.bodies.at(world.bodyOf(round)).solid).volume ==
          Approx(40.0 * 40.0 * 30.0 - removedTall).epsilon(5e-3));
}

TEST_CASE("fillet: a negative end radius is out of range, none means the radius stays", "[blend]") {
    RefWorld world;
    const core::FeatureId plate = world.plate("40", "40", "20");
    const core::RecomputeResult first = world.run();
    const std::string name = verticalEdge(world, first, plate);
    const core::FeatureId round =
        blend(world, "fillet", plate, world.pick(first, plate, core::ElementKind::edge, name), "3");
    REQUIRE(world.document.setFeatureValue(round, "endRadius", "-1"));
    CHECK(world.run().state(round)->status != core::FeatureStatus::ok);
    REQUIRE(world.document.setFeatureValue(round, "endRadius", "0"));
    const core::RecomputeResult same = world.run();
    REQUIRE(same.state(round)->status == core::FeatureStatus::ok);
    CHECK(world.kernel->measure(same.bodies.at(world.bodyOf(round)).solid).volume ==
          Approx(40.0 * 40.0 * 20.0 - 9.0 * (1.0 - kPi / 4.0) * 20.0).epsilon(1e-6));
}
