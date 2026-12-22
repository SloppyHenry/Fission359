// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Free-form and exact bodies together (AP-4.1b2, ADR-0015): as soon as one body of a combine step
// is a mesh, all of them are calculated as meshes, the exact ones as fine as an export (0.01 mm),
// and the result is free-form. Golden values against formulas.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <unistd.h>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_file.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/fission_file.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;
namespace fs = std::filesystem;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kDeviation = 0.01; // mm, what an export may differ from the exact face

// A closed cube from (0, 0, 0) to (size, size, size).
geo::TriangleSoup cubeSoup(double size) {
    geo::TriangleSoup soup;
    for (int i = 0; i < 8; ++i) {
        soup.positions.push_back(
            {(i & 1) != 0 ? size : 0.0, (i & 2) != 0 ? size : 0.0, (i & 4) != 0 ? size : 0.0});
    }
    soup.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                    2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    return soup;
}

using Values = std::map<std::string, std::string>;

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    RecomputeCache cutCache;
    History history{Document(11)};

    World() { fission::features::registerBuiltinFeatures(registry); }

    // A free-form cube from (0, 0, 0) to (size, size, size), changed by `values`.
    BodyId freeCube(double size, const Values& values = {}) {
        FeatureDraft draft = defaultDraft(*registry.find("importMesh"));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        REQUIRE(history.execute(makeImportFile("cube.fmesh", geo::encodeMeshFile(cubeSoup(size)),
                                               {{std::move(draft), "Cube", std::nullopt}})));
        return history.document().bodies().back().id;
    }

    BodyId add(const char* type, const Values& values, std::vector<BodyId> inputs = {},
               const Values& words = {}) {
        FeatureDraft draft = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        for (const auto& [name, text] : words) {
            draft.texts.at(name) = text;
        }
        draft.inputs = std::move(inputs);
        const auto id = history.addFeature(std::move(draft));
        REQUIRE(id.has_value());
        return history.document().findFeature(*id)->outputs.front();
    }

    // Radius 3, upright through the middle of a cube of 20 mm.
    BodyId pin(const char* x = "10") {
        return add("cylinder",
                   {{"radius", "3"}, {"height", "40"}, {"x", x}, {"y", "10"}, {"z", "-10"}});
    }

    BodyId combine(const char* mode, std::vector<BodyId> bodies) {
        return add("combine", {}, std::move(bodies), {{"mode", mode}});
    }

    RecomputeResult run(const Document& document) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get());
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    RecomputeResult run() { return run(history.document()); }

    geo::MeshReport report(const BodyId& id) {
        const RecomputeResult result = run();
        REQUIRE(result.bodies.contains(id));
        REQUIRE(result.bodies.at(id).isFree());
        CHECK(result.bodies.at(id).solid.empty());
        CHECK(result.bodies.at(id).faces.empty());
        return meshes->report(result.bodies.at(id).mesh);
    }

    bool reconcile() { return reconcileCuts(history, registry, *kernel, cutCache, meshes.get()); }
};

} // namespace

// The first file with a free-form body (format 8), also used by a window test: a free-form
// cube of 20 mm round the origin and an upright exact cylinder of radius 3 through it. Written
// once, never changed.
TEST_CASE("write the version 8 fixture file with a free-form body", "[.generate-fixtures]") {
    const fs::path target =
        fs::path(FISSION_TEST_FIXTURES_DIR) / "files" / "v8" / "free_body.fission";
    fs::create_directories(target.parent_path());
    if (fs::exists(target)) {
        return;
    }
    World world;
    world.freeCube(
        20.0,
        {{"x", "-10"}, {"y", "-10"}, {"anchorX", "10"}, {"anchorY", "10"}, {"anchorZ", "10"}});
    world.add("cylinder",
              {{"radius", "3"}, {"height", "40"}, {"x", "0"}, {"y", "0"}, {"z", "-10"}});
    const fission::io::SaveExtras fixed{{}, "0.1.0", "2026-12-22T12:00:00Z"};
    REQUIRE(fission::io::save(world.history.document(), target, fixed).ok);
}

TEST_CASE("free bodies: the version 8 fixture file still opens and calculates",
          "[fission-file][importMesh]") {
    World world;
    const fission::io::OpenResult opened = fission::io::open(fs::path(FISSION_TEST_FIXTURES_DIR) /
                                                             "files" / "v8" / "free_body.fission");
    REQUIRE(opened.document.has_value());
    CHECK(opened.problems.empty());
    CHECK(opened.documentProblems.empty());
    CHECK(opened.info.formatVersion == 8);
    REQUIRE(opened.document->bodies().size() == 2);
    const RecomputeResult result = world.run(*opened.document);
    const BodyId cube = opened.document->bodies().front().id;
    REQUIRE(result.bodies.contains(cube));
    REQUIRE(result.bodies.at(cube).isFree());
    const geo::MeshReport report = world.meshes->report(result.bodies.at(cube).mesh);
    CHECK(report.volume == Approx(8000.0));
    CHECK(report.boxMin.x == Approx(-10.0));
}

TEST_CASE("free combine: an exact cylinder cuts a free-form cube", "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const geo::MeshReport left = world.report(world.combine("subtract", {cube, world.pin()}));
    CHECK(left.manifold);
    // The wall of the hole may lie up to the export deviation off the exact cylinder.
    CHECK(std::abs(left.volume - (8000.0 - kPi * 9.0 * 20.0)) <=
          2.0 * kPi * 3.0 * 20.0 * kDeviation);
    CHECK(left.boxMin.z == Approx(0.0).margin(1e-9));
    CHECK(left.boxMax.z == Approx(20.0));
}

TEST_CASE("free combine: a free-form cube cuts an exact box", "[features][free-combine]") {
    World world;
    const BodyId box = world.add(
        "box", {{"width", "40"}, {"depth", "40"}, {"height", "30"}, {"x", "10"}, {"y", "10"}});
    const BodyId cube = world.freeCube(20.0, {{"z", "5"}});
    const geo::MeshReport left = world.report(world.combine("subtract", {box, cube}));
    CHECK(left.manifold); // a closed hollow inside
    CHECK(left.volume == Approx(40.0 * 40.0 * 30.0 - 8000.0));
}

TEST_CASE("free combine: merging adds, the shared part counts once", "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const geo::MeshReport all = world.report(world.combine("merge", {cube, world.pin()}));
    CHECK(all.manifold);
    CHECK(std::abs(all.volume - (8000.0 + kPi * 9.0 * 20.0)) <=
          2.0 * kPi * 3.0 * 20.0 * kDeviation);
    CHECK(all.boxMin.z == Approx(-10.0));
    CHECK(all.boxMax.z == Approx(30.0));
}

TEST_CASE("free combine: only the common part of a cube and a cylinder stays",
          "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const geo::MeshReport both = world.report(world.combine("intersect", {cube, world.pin()}));
    CHECK(both.manifold);
    CHECK(std::abs(both.volume - kPi * 9.0 * 20.0) <= 2.0 * kPi * 3.0 * 20.0 * kDeviation);
}

TEST_CASE("free combine: several tools, exact and free-form, in one step",
          "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const BodyId corner = world.freeCube(5.0, {{"x", "-1"}, {"y", "-1"}, {"z", "-1"}});
    const geo::MeshReport left =
        world.report(world.combine("subtract", {cube, world.pin(), corner}));
    CHECK(left.manifold);
    CHECK(std::abs(left.volume - (8000.0 - kPi * 9.0 * 20.0 - 64.0)) <=
          2.0 * kPi * 3.0 * 20.0 * kDeviation);
}

TEST_CASE("free combine: exact bodies among themselves stay exact", "[features][free-combine]") {
    World world;
    world.freeCube(5.0); // a mesh elsewhere in the project changes nothing
    const BodyId box = world.add("box", {{"x", "10"}, {"y", "10"}});
    const BodyId made = world.combine("subtract", {box, world.pin()});
    const RecomputeResult result = world.run();
    CHECK_FALSE(result.bodies.at(made).isFree());
    CHECK(result.bodies.at(made).mesh.empty());
    CHECK(world.kernel->measure(result.bodies.at(made).solid).volume ==
          Approx(8000.0 - kPi * 9.0 * 20.0).epsilon(1e-9));
}

TEST_CASE("free combine: bodies that do not meet are told, not calculated wrongly",
          "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    SECTION("a cutter that misses") {
        world.combine("subtract", {cube, world.pin("100")});
        const RecomputeResult result = world.run();
        REQUIRE(result.features.back().issue.has_value());
        CHECK(result.features.back().issue->code == FeatureIssueCode::combineNoOverlap);
    }
    SECTION("nothing in common") {
        world.combine("intersect", {cube, world.pin("100")});
        const RecomputeResult result = world.run();
        REQUIRE(result.features.back().issue.has_value());
        CHECK(result.features.back().issue->code == FeatureIssueCode::combineEmpty);
    }
}

TEST_CASE("free combine: a hole cuts a free-form body live and all the way through",
          "[features][free-combine][cuts]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    // Reaches only 5 mm into the cube: a hole goes through all the same (rule 13).
    const BodyId pin = world.add(
        "cylinder", {{"radius", "3"}, {"height", "10"}, {"x", "10"}, {"y", "10"}, {"z", "15"}});
    REQUIRE(world.history.execute(makeSetBodyHole(pin, true)));
    REQUIRE(world.reconcile());
    const auto cut = world.history.document().consumerOf(cube);
    REQUIRE(cut.has_value());
    const BodyId left = world.history.document().findFeature(*cut)->outputs.front();
    const geo::MeshReport report = world.report(left);
    CHECK(report.manifold);
    CHECK(std::abs(report.volume - (8000.0 - kPi * 9.0 * 20.0)) <=
          2.0 * kPi * 3.0 * 20.0 * kDeviation);
    CHECK_FALSE(world.reconcile()); // nothing more to do

    // Moved off the cube, the cut goes away.
    const FeatureId step = world.history.document().findBody(pin)->createdBy;
    REQUIRE(world.history.execute(makeSetFeatureValue(step, "x", "200")));
    CHECK(world.reconcile());
    CHECK_FALSE(world.history.document().consumerOf(cube).has_value());
}

TEST_CASE("free combine: a free-form hole cuts an exact body", "[features][free-combine][cuts]") {
    World world;
    const BodyId box = world.add("box", {{"x", "10"}, {"y", "10"}});
    const BodyId cube = world.freeCube(5.0, {{"z", "-1"}});
    REQUIRE(world.history.execute(makeSetBodyHole(cube, true)));
    REQUIRE(world.reconcile());
    const auto cut = world.history.document().consumerOf(box);
    REQUIRE(cut.has_value());
    const BodyId left = world.history.document().findFeature(*cut)->outputs.front();
    CHECK(world.report(left).volume == Approx(8000.0 - 5.0 * 5.0 * 4.0));
}

TEST_CASE("free combine: undo, redo and a saved file give the same body",
          "[features][free-combine]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const BodyId pin = world.pin();
    const BodyId left = world.combine("subtract", {cube, pin});
    const geo::MeshReport first = world.report(left);

    REQUIRE(world.history.undo());
    CHECK_FALSE(world.run().bodies.contains(left));
    CHECK(world.report(cube).volume == Approx(8000.0));
    REQUIRE(world.history.redo());
    CHECK(world.report(left).volume == Approx(first.volume).epsilon(1e-12));

    const fs::path folder =
        fs::temp_directory_path() / ("fission-free-combine-" + std::to_string(::getpid()));
    fs::create_directories(folder);
    const fs::path file = folder / "mixed.fission";
    REQUIRE(fission::io::save(world.history.document(), file, {{}, "test", ""}).ok);
    const fission::io::OpenResult opened = fission::io::open(file);
    REQUIRE(opened.document.has_value());
    world.cache = RecomputeCache(); // calculated anew, nothing remembered
    const RecomputeResult again = world.run(*opened.document);
    REQUIRE(again.bodies.contains(left));
    const geo::MeshReport report = world.meshes->report(again.bodies.at(left).mesh);
    CHECK(report.volume == Approx(first.volume).epsilon(1e-12));
    CHECK(report.triangles == first.triangles);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE("free bodies: size and turn keep the middle and the shape", "[features][importMesh]") {
    World world;
    const Values middle{{"anchorX", "10"}, {"anchorY", "10"}, {"anchorZ", "10"}};
    SECTION("twice the size") {
        Values values = middle;
        values["scale"] = "2";
        const geo::MeshReport report = world.report(world.freeCube(20.0, values));
        CHECK(report.volume == Approx(8.0 * 8000.0));
        CHECK(report.boxMin.x == Approx(0.0).margin(1e-9));
        CHECK(report.boxMax.x == Approx(40.0));
    }
    SECTION("turned by 45 degrees") {
        Values values = middle;
        values["rotZ"] = "45";
        const geo::MeshReport report = world.report(world.freeCube(20.0, values));
        CHECK(report.volume == Approx(8000.0));
        const double half = 10.0 * std::sqrt(2.0);
        CHECK(report.boxMin.x == Approx(10.0 - half));
        CHECK(report.boxMax.x == Approx(10.0 + half));
        CHECK(report.boxMin.z == Approx(0.0).margin(1e-9));
    }
    SECTION("a size of nothing is refused") {
        world.freeCube(20.0, {{"scale", "0"}});
        const RecomputeResult result = world.run();
        REQUIRE(result.features.at(0).issue.has_value());
        CHECK(result.features.at(0).issue->code == FeatureIssueCode::parameterOutOfRange);
    }
}

TEST_CASE("free bodies: a step from before size and turn existed means what it meant",
          "[features][importMesh]") {
    World world;
    FeatureDraft draft = defaultDraft(*world.registry.find("importMesh"));
    for (const char* late : {"scale", "anchorX", "anchorY", "anchorZ", "rotX", "rotY", "rotZ"}) {
        draft.params.erase(late);
    }
    draft.params.at("x").expression = "5";
    Document document(3);
    draft.texts["asset"] = document.addAsset("cube.fmesh", geo::encodeMeshFile(cubeSoup(20.0)));
    REQUIRE(document.addFeature(std::move(draft)));
    const RecomputeResult result = world.run(document);
    CHECK_FALSE(result.features.at(0).issue.has_value());
    REQUIRE(result.bodies.size() == 1);
    const geo::MeshReport report = world.meshes->report(result.bodies.begin()->second.mesh);
    CHECK(report.volume == Approx(8000.0));
    CHECK(report.boxMin.x == Approx(5.0));
}

TEST_CASE("free bodies: the step `place` moves a mesh", "[features][importMesh]") {
    World world;
    const BodyId cube = world.freeCube(20.0);
    const geo::MeshReport moved =
        world.report(world.add("place", {{"x", "7"}, {"z", "-3"}}, {cube}));
    CHECK(moved.volume == Approx(8000.0));
    CHECK(moved.boxMin.x == Approx(7.0));
    CHECK(moved.boxMax.z == Approx(17.0));
}

TEST_CASE("free bodies: every exact basic shape becomes a closed mesh", "[features][importMesh]") {
    World world;
    for (const char* type : {"box", "cylinder", "sphere", "cone", "torus"}) {
        INFO(type);
        const BodyId id = world.add(type, {});
        const RecomputeResult result = world.run();
        const geo::Solid& solid = result.bodies.at(id).solid;
        const geo::MeshReport mesh =
            world.meshes->report(geo::meshOfSolid(*world.kernel, *world.meshes, solid));
        const geo::SolidReport exact = world.kernel->measure(solid);
        CHECK(mesh.manifold);
        CHECK(std::abs(mesh.volume - exact.volume) <= exact.area * kDeviation);
    }
}
