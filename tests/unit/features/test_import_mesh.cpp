// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Free-form bodies in the recipe (AP-4.1b1, ADR-0015): the step `importMesh` reads a mesh file from
// the project's assets, the recompute keeps the result as a mesh, remembers it, refuses steps
// that need exact faces, and the mesh survives saving and opening.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <unistd.h>

#include "fission/core/commands.h"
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

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshKernel = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    History history{Document(11)};

    World() { fission::features::registerBuiltinFeatures(registry); }

    bool importCube(double size, const std::string& unit = "mm", const std::string& x = "0") {
        FeatureDraft draft = defaultDraft(*registry.find("importMesh"));
        draft.texts["unit"] = unit;
        draft.params["x"] = {x, QuantityKind::length};
        return history.execute(
            makeImportFile("cube.fmesh", geo::encodeMeshFile(cubeSoup(size)),
                           {{std::move(draft), "Printables cube", std::nullopt}}));
    }

    RecomputeResult calculate(const Document& document, const geo::MeshKernel* mesh) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, mesh);
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    RecomputeResult calculate() { return calculate(history.document(), meshKernel.get()); }

    double volumeOf(const RecomputeResult& result, const BodyId& id) const {
        return meshKernel->report(result.bodies.at(id).mesh).volume;
    }
};

} // namespace

TEST_CASE("importMesh: the body is a mesh, not a solid", "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0));
    const BodyId id = world.history.document().bodies().at(0).id;
    const RecomputeResult result = world.calculate();
    REQUIRE(result.bodies.contains(id));
    const BodyResult& body = result.bodies.at(id);
    CHECK(body.isFree());
    CHECK(body.solid.empty());
    CHECK(body.faces.empty());
    CHECK(world.volumeOf(result, id) == Approx(1000.0));
    CHECK(result.features.at(0).status == FeatureStatus::ok);
}

TEST_CASE("importMesh: unit and place change the mesh", "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0, "in", "5"));
    const BodyId id = world.history.document().bodies().at(0).id;
    const RecomputeResult result = world.calculate();
    CHECK(world.volumeOf(result, id) == Approx(254.0 * 254.0 * 254.0));
    const auto report = world.meshKernel->report(result.bodies.at(id).mesh);
    CHECK(report.boxMin.x == Approx(5.0));
    CHECK(report.boxMax.x == Approx(5.0 + 254.0));
}

TEST_CASE("importMesh: an unknown unit is refused as a value problem", "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0, "furlong"));
    const RecomputeResult result = world.calculate();
    CHECK(result.bodies.empty());
    REQUIRE(result.features.at(0).issue.has_value());
    CHECK(result.features.at(0).issue->code == FeatureIssueCode::kernelRejected);
}

TEST_CASE("importMesh: the result is remembered and undo needs no calculation",
          "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0));
    const RecomputeResult first = world.calculate();
    CHECK(first.executed == 1);
    const RecomputeResult second = world.calculate();
    CHECK(second.executed == 0);
    CHECK(second.remembered == 1);

    REQUIRE(world.history.undo());
    CHECK(world.calculate().bodies.empty());
    REQUIRE(world.history.redo());
    const RecomputeResult again = world.calculate();
    CHECK(again.executed == 0);
    CHECK(again.bodies.size() == 1);
}

TEST_CASE("importMesh: without a mesh kernel or with a broken file the step reports",
          "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0));
    {
        const RecomputeResult none = world.calculate(world.history.document(), nullptr);
        CHECK(none.bodies.empty());
        REQUIRE(none.features.at(0).issue.has_value());
        CHECK(none.features.at(0).issue->code == FeatureIssueCode::kernelFailed);
    }
    Document broken(3);
    FeatureDraft draft = defaultDraft(*world.registry.find("importMesh"));
    draft.texts["asset"] = "cube.fmesh";
    broken.addAsset("cube.fmesh", {'n', 'o', 'p', 'e'});
    REQUIRE(broken.addFeature(std::move(draft)));
    const RecomputeResult result = world.calculate(broken, world.meshKernel.get());
    REQUIRE(result.features.at(0).issue.has_value());
    CHECK(result.features.at(0).issue->code == FeatureIssueCode::importFileUnreadable);
}

TEST_CASE("a step that needs exact faces refuses a free-form body", "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0));
    Document document = world.history.document();
    FeatureDraft hollow = defaultDraft(*world.registry.find("shell"));
    hollow.inputs = {document.bodies().at(0).id};
    REQUIRE(document.addFeature(std::move(hollow)));
    const RecomputeResult result = world.calculate(document, world.meshKernel.get());
    REQUIRE(result.features.size() == 2);
    CHECK(result.features.at(0).status == FeatureStatus::ok);
    REQUIRE(result.features.at(1).issue.has_value());
    CHECK(result.features.at(1).issue->code == FeatureIssueCode::inputFreeForm);
    CHECK(result.features.at(1).status == FeatureStatus::error);
}

TEST_CASE("the mesh is part of the saved file and comes back as a mesh", "[features][importMesh]") {
    World world;
    REQUIRE(world.importCube(10.0));
    const fs::path folder =
        fs::temp_directory_path() / ("fission-mesh-test-" + std::to_string(::getpid()));
    fs::create_directories(folder);
    const fs::path file = folder / "free.fission";
    REQUIRE(fission::io::save(world.history.document(), file, {{}, "test", ""}).ok);

    const fission::io::OpenResult opened = fission::io::open(file);
    REQUIRE(opened.document.has_value());
    CHECK(opened.info.formatVersion == currentFormatVersion);
    REQUIRE(opened.document->assets().contains("cube.fmesh"));
    CHECK(*opened.document->assets().at("cube.fmesh") ==
          geo::encodeMeshFile(cubeSoup(10.0))); // the same bytes, nothing lost

    const RecomputeResult result = world.calculate(*opened.document, world.meshKernel.get());
    const BodyId id = opened.document->bodies().at(0).id;
    CHECK(result.bodies.at(id).isFree());
    CHECK(world.volumeOf(result, id) == Approx(1000.0));

    std::error_code ignored;
    fs::remove_all(folder, ignored);
}
