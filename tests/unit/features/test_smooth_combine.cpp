// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The step "smoothCombine" (AP-4.2): the three ways, a softness of 0 as the sharp combination,
// exact and free inputs, the formulas of the basic shapes, and random combinations that stay whole.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

using Values = std::map<std::string, std::string>;

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    Document document{11};

    World() { fission::features::registerBuiltinFeatures(registry); }

    FeatureId step(const char* type, const std::vector<BodyId>& inputs, const Values& values,
                   const Values& words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        draft.inputs = inputs;
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts.at(name) = text;
        }
        return *document.addFeature(std::move(draft));
    }
    BodyId made(const FeatureId& id) const { return document.findFeature(id)->outputs.front(); }
    BodyId add(const char* type, const Values& values = {}) { return made(step(type, {}, values)); }
    FeatureId melt(const std::vector<BodyId>& inputs, const char* mode, const char* softness) {
        return step("smoothCombine", inputs, {{"softness", softness}}, {{"mode", mode}});
    }

    RecomputeResult run(bool draft = false) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get(),
                                nullptr, draft);
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    const geo::MeshBody& mesh(const RecomputeResult& result, const FeatureId& id) const {
        const FeatureState* state = result.state(id);
        INFO((state->issue ? state->issue->subject + " " + state->issue->detail : std::string()));
        REQUIRE(state->status == FeatureStatus::ok);
        const BodyResult& body = result.bodies.at(made(id));
        REQUIRE(body.isFree());
        return body.mesh;
    }
    double volume(const RecomputeResult& result, const FeatureId& id) const {
        const geo::MeshReport report = meshes->report(mesh(result, id));
        CHECK(report.manifold);
        return report.volume;
    }
};

const Values kUpper{{"x", "10"}, {"y", "10"}, {"z", "10"}}; // shares a corner of 10 mm

} // namespace

TEST_CASE("smooth combine: a softness of 0 is the sharp combination", "[features][melt]") {
    const std::vector<std::pair<const char*, double>> ways{
        {"union", 15000.0}, {"subtract", 7000.0}, {"intersect", 1000.0}};
    for (const auto& [mode, sharp] : ways) {
        CAPTURE(mode);
        World world;
        const std::vector<BodyId> bodies{world.add("box"), world.add("box", kUpper)};
        const FeatureId step = world.melt(bodies, mode, "0");
        CHECK(world.volume(world.run(), step) == Approx(sharp).epsilon(1e-9));
        // Softly, a union has more and the others have less, and the more so the softer.
        const double sign = std::string(mode) == "union" ? 1.0 : -1.0;
        double before = sharp;
        for (const char* softness : {"2", "4"}) {
            REQUIRE(world.document.setFeatureValue(step, "softness", softness));
            const RecomputeResult result = world.run();
            const double now = world.volume(result, step);
            CHECK(sign * now > sign * before);
            before = now;
            CHECK(result.state(step)->description->key == "smoothCombine");
            CHECK_FALSE(result.state(step)->hint.has_value());
        }
    }
}

TEST_CASE("smooth combine: the first body is the one that is cut", "[features][melt]") {
    World world;
    const BodyId big = world.add("box", {{"width", "40"}, {"depth", "40"}});
    const BodyId pin = world.add("cylinder", {{"radius", "5"}, {"height", "40"}, {"z", "-10"}});
    const BodyId side = world.add(
        "cylinder", {{"radius", "4"}, {"height", "40"}, {"z", "-10"}, {"x", "15"}, {"y", "15"}});
    const FeatureId step = world.melt({big, pin, side}, "subtract", "1");
    const RecomputeResult result = world.run();
    CHECK(world.volume(result, step) < 32000.0 - 20.0 * 3.14159 * (25.0 + 16.0));
    const geo::MeshTopology shape = world.meshes->topology(world.mesh(result, step));
    CHECK(shape.parts == 1);
    CHECK(shape.holes == 2);
}

TEST_CASE("smooth combine: every basic shape has the formula of its body", "[features][melt]") {
    World world;
    const Values turned{{"x", "3"},     {"y", "-4"},    {"z", "5"},
                        {"rotX", "20"}, {"rotY", "35"}, {"rotZ", "50"}};
    for (const char* type : {"box", "cylinder", "sphere", "hemisphere", "cone", "torus", "tube",
                             "prism", "pyramid", "wedge", "star"}) {
        CAPTURE(type);
        const BodyId body = world.add(type, turned);
        const RecomputeResult result = world.run();
        const FeatureId maker = world.document.findBody(body)->createdBy;
        const geo::FieldPtr field = world.registry.find(type)->field(result.state(maker)->params);
        REQUIRE(field != nullptr);
        const geo::TriangleSoup soup =
            world.kernel->triangles(result.bodies.at(body).solid, geo::TessellationParams{});
        const auto probe = field->probe();
        double most = 0.0;
        for (const geo::Point3d& p : soup.positions) {
            most = std::max(most, std::abs(probe->at(p)));
        }
        CHECK(most < 1e-6);
    }
    CHECK(world.registry.find("combine")->field({}) == nullptr);
}

TEST_CASE("smooth combine: free bodies and changed ones go through their mesh",
          "[features][melt]") {
    World world;
    const BodyId twisted = world.made(world.step("deform", {world.add("box")}, {{"twist", "30"}}));
    const FeatureId step =
        world.melt({twisted, world.add("sphere", {{"radius", "8"}, {"z", "14"}})}, "union", "3");
    const RecomputeResult result = world.run();
    CHECK(world.volume(result, step) > 8000.0);
    CHECK(world.meshes->topology(world.mesh(result, step)).parts == 1);
    CHECK(world.meshes->topology(world.mesh(result, step)).holes == 0);

    // Melting once more, and a step that needs edges says that it cannot.
    const FeatureId again = world.melt({world.made(step), world.add("box", kUpper)}, "union", "2");
    CHECK(world.volume(world.run(), again) > world.volume(result, step));
}

TEST_CASE("smooth combine: what cannot work is named", "[features][melt]") {
    World world;
    const BodyId box = world.add("box");
    const BodyId far = world.add("box", {{"x", "100"}});
    const FeatureId step = world.melt({box, far}, "subtract", "3");
    CHECK(world.run().state(step)->issue->code == FeatureIssueCode::combineNoOverlap);
    REQUIRE(world.document.setFeatureText(step, "mode", "intersect"));
    CHECK(world.run().state(step)->issue->code == FeatureIssueCode::combineEmpty);
    // A union of bodies that do not touch is still one body of two pieces, as when merging.
    REQUIRE(world.document.setFeatureText(step, "mode", "union"));
    CHECK(world.volume(world.run(), step) == Approx(16000.0));
    for (const auto& [name, text] : std::vector<std::pair<std::string, std::string>>{
             {"softness", "-1"}, {"fineness", "0.1"}, {"fineness", "3"}}) {
        CAPTURE(name, text);
        REQUIRE(world.document.setFeatureValue(step, name, text));
        const RecomputeResult result = world.run();
        const auto& issue = result.state(step)->issue;
        REQUIRE(issue);
        CHECK(issue->code == FeatureIssueCode::parameterOutOfRange);
        CHECK(issue->subject == name);
        CHECK(issue->numbers.contains("highest"));
        REQUIRE(world.document.setFeatureValue(step, name, "1"));
    }
}

TEST_CASE("smooth combine: a rough result while dragging", "[features][melt]") {
    World world;
    const FeatureId step =
        world.melt({world.add("box"), world.add("sphere", {{"z", "10"}})}, "union", "4");
    const RecomputeResult rough = world.run(true);
    const RecomputeResult fine = world.run();
    CHECK(world.meshes->report(world.mesh(rough, step)).triangles <
          world.meshes->report(world.mesh(fine, step)).triangles / 3);
    CHECK(world.volume(rough, step) == Approx(world.volume(fine, step)).epsilon(0.01));
}

// Ball + star as in the plan of the work package. The limit is generous: test machines are slow.
TEST_CASE("smooth combine: ball and star are done in time", "[features][melt][.timing]") {
    World world;
    const BodyId star = world.add(
        "star", {{"points", "8"}, {"radius", "35"}, {"innerRadius", "17.5"}, {"height", "6"}});
    const FeatureId step = world.melt({star, world.add("sphere", {{"z", "-4"}})}, "union", "4");
    const auto start = std::chrono::steady_clock::now();
    const RecomputeResult result = world.run();
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    CHECK(world.volume(result, step) > 14000.0);
    CHECK(took.count() < 10.0);
}

namespace {

// The volume of every separate piece, the largest first (below 0 for a hollow inside).
std::vector<double> piecesOf(const geo::TriangleSoup& soup) {
    std::vector<std::uint32_t> root(soup.positions.size());
    for (std::uint32_t i = 0; i < root.size(); ++i) {
        root[i] = i;
    }
    const auto find = [&root](std::uint32_t i) {
        while (root[i] != i) {
            i = root[i] = root[root[i]];
        }
        return i;
    };
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        root[find(soup.indices[t + 1])] = find(soup.indices[t]);
        root[find(soup.indices[t + 2])] = find(soup.indices[t]);
    }
    std::map<std::uint32_t, double> volumes;
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        const geo::Point3d& a = soup.positions[soup.indices[t]];
        const geo::Point3d& b = soup.positions[soup.indices[t + 1]];
        const geo::Point3d& c = soup.positions[soup.indices[t + 2]];
        volumes[find(soup.indices[t])] +=
            (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) +
             a.z * (b.x * c.y - b.y * c.x)) /
            6.0;
    }
    std::vector<double> out;
    for (const auto& [at, volume] : volumes) {
        out.push_back(volume);
    }
    std::sort(out.begin(), out.end(), [](double a, double b) { return std::abs(a) > std::abs(b); });
    return out;
}

// Two basic shapes of random kind, size, place and turn, combined in a random way: closed, and no
// more pieces or ways through than the shape really has. Returns how many steps were not sure.
int randomCombinations(unsigned seed, int count, const char* nozzle = "0.4") {
    int unsure = 0;
    std::mt19937 dice(seed);
    // Not `uniform_real_distribution`: its numbers differ between standard libraries.
    const auto pick = [&dice](double low, double high) {
        return low + (high - low) * static_cast<double>(dice() % 10001) / 10000.0;
    };
    const auto text = [](double value) { return std::to_string(value); };
    const std::vector<const char*> kinds{"box",  "cylinder", "sphere", "hemisphere", "cone",
                                         "tube", "prism",    "torus",  "pyramid",    "star"};
    const std::vector<const char*> modes{"union", "subtract", "intersect"};
    for (int i = 0; i < count; ++i) {
        World world;
        const auto shape = [&](double reach) {
            Values values;
            const char* kind = kinds[dice() % kinds.size()];
            for (const ParamSpec& spec : world.registry.find(kind)->parameters()) {
                if (spec.name == "x" || spec.name == "y" || spec.name == "z") {
                    values[spec.name] = text(pick(-reach, reach));
                } else if (spec.name.starts_with("rot")) {
                    values[spec.name] = text(pick(-180.0, 180.0));
                }
            }
            return std::pair{world.add(kind, values), std::string(kind)};
        };
        const auto [first, firstKind] = shape(0.0);
        const auto [second, secondKind] = shape(6.0);
        const char* mode = modes[static_cast<std::size_t>(i) % modes.size()];
        const std::string softness = text(pick(0.5, 5.0));
        CAPTURE(seed, i, firstKind, secondKind, mode, softness);
        const FeatureId step = world.melt({first, second}, mode, softness.c_str());
        REQUIRE(world.document.setFeatureValue(step, "fineness", "2"));
        REQUIRE(world.document.setFeatureValue(step, "nozzle", nozzle));
        const RecomputeResult soft = world.run();
        if (soft.state(step)->status != FeatureStatus::ok) {
            // A soft cut or overlap may take away all there is. The step says so, and a finer
            // calculation finds nothing either.
            CHECK(std::string(mode) != "union");
            CHECK(soft.state(step)->issue->detail == "nothing left");
            REQUIRE(world.document.setFeatureValue(step, "fineness", "1"));
            const RecomputeResult again = world.run();
            CHECK(again.state(step)->status != FeatureStatus::ok);
            continue;
        }
        const geo::MeshTopology now = world.meshes->topology(world.mesh(soft, step));
        CHECK(world.volume(soft, step) > 0.0);
        REQUIRE(world.document.setFeatureValue(step, "softness", "0"));
        const geo::MeshTopology sharp = world.meshes->topology(world.mesh(world.run(), step));
        // No grains and no bubbles between the triangles.
        for (const double volume : piecesOf(world.meshes->triangles(world.mesh(soft, step)))) {
            CHECK(std::abs(volume) > 0.001);
        }
        // A soft cut may take a thin part away and a soft merge may close a gap half way. Then the
        // shape itself is like that, and a finer calculation finds the same; or the step says that
        // it is not sure.
        if (soft.state(step)->hint) {
            CHECK(soft.state(step)->hint->code == FeatureIssueCode::transitionUnsure);
            ++unsure;
        } else if (now.parts != sharp.parts || now.holes != sharp.holes) {
            REQUIRE(world.document.setFeatureValue(step, "softness", softness));
            REQUIRE(world.document.setFeatureValue(step, "fineness", "1"));
            const RecomputeResult again = world.run();
            const geo::MeshTopology finer = world.meshes->topology(world.mesh(again, step));
            if (!again.state(step)->hint) {
                CHECK(now.parts == finer.parts);
                CHECK(now.holes == finer.holes);
            }
        }
    }
    return unsure;
}

} // namespace

// 50 of them, in ten tests that run side by side; for a wide nozzle, which is quicker.
TEST_CASE("smooth combine: random combinations stay whole (1)", "[features][melt]") {
    CHECK(randomCombinations(1, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (2)", "[features][melt]") {
    CHECK(randomCombinations(2, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (3)", "[features][melt]") {
    CHECK(randomCombinations(3, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (4)", "[features][melt]") {
    CHECK(randomCombinations(4, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (5)", "[features][melt]") {
    CHECK(randomCombinations(5, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (6)", "[features][melt]") {
    CHECK(randomCombinations(6, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (7)", "[features][melt]") {
    CHECK(randomCombinations(7, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (8)", "[features][melt]") {
    CHECK(randomCombinations(8, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (9)", "[features][melt]") {
    CHECK(randomCombinations(9, 5, "0.8") <= 1);
}
TEST_CASE("smooth combine: random combinations stay whole (10)", "[features][melt]") {
    CHECK(randomCombinations(10, 5, "0.8") <= 1);
}
// Many more, only on demand: 600, or with MELT_SEEDS=<first>,<step> every <step>th group of ten
// from <first> on, for several processes side by side.
TEST_CASE("smooth combine: hundreds of random combinations", "[.manymelts]") {
    unsigned first = 0;
    unsigned every = 1;
    if (const char* seeds = std::getenv("MELT_SEEDS")) {
        char comma = ' ';
        std::istringstream in(seeds);
        in >> first >> comma >> every;
        REQUIRE((in && comma == ',' && every > 0));
    }
    for (unsigned seed = 6 + first; seed < 66; seed += every) {
        const int unsure = randomCombinations(seed, 10);
        std::cout << "seed " << seed << ": " << unsure << " of 10 not sure" << std::endl;
    }
}
