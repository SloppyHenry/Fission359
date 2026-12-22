// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Free-form bodies in the window's model (AP-4.1b2 and b3): the list says which bodies are
// free-form and since which step, they move, turn and grow like exact ones in one step to undo, and
// holes cut them live.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QVariantMap>

#include <cmath>
#include <memory>
#include <optional>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_file.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/measure_controller.h"
#include "fission/ui/selection_controller.h"

using Catch::Approx;
using fission::ui::DocumentModel;
namespace core = fission::core;
namespace geo = fission::geo;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// A project with one free-form cube of 20 mm (F1, from the corner 0, 0, 0).
core::Document freeCube() {
    geo::TriangleSoup soup;
    for (int i = 0; i < 8; ++i) {
        soup.positions.push_back(
            {(i & 1) != 0 ? 20.0 : 0.0, (i & 2) != 0 ? 20.0 : 0.0, (i & 4) != 0 ? 20.0 : 0.0});
    }
    soup.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                    2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    core::FeatureRegistry registry;
    fission::features::registerBuiltinFeatures(registry);
    core::Document document(5);
    core::FeatureDraft draft = core::defaultDraft(*registry.find("importMesh"));
    draft.texts["asset"] = document.addAsset("cube.fmesh", geo::encodeMeshFile(soup));
    for (const char* anchor : {"anchorX", "anchorY", "anchorZ"}) {
        draft.params.at(anchor).expression = "10";
    }
    REQUIRE(document.addFeature(std::move(draft)));
    document.setBodyColor(document.bodies().front().id, {12, 200, 99});
    return document;
}

struct Fixture {
    Fixture() {
        application();
        kernel = geo::occt::makeKernel();
        model =
            std::make_unique<DocumentModel>(kernel, nullptr, nullptr, geo::mesh::makeMeshKernel());
        model->replaceDocument(freeCube());
        model->waitForCalculation();
        model->selectStep(0);
    }

    QVariantMap body(int index) const { return model->bodies().at(index).toMap(); }
    geo::MeshReport report(int index) const {
        const auto found = model->freeBodyReport(model->bodyIdAt(index));
        REQUIRE(found.has_value());
        return *found;
    }
    // Puts a cylinder of radius 3 upright through the cube.
    int addPin() {
        model->addShape(QStringLiteral("cylinder"), false);
        const int step = static_cast<int>(model->recipe().size()) - 1;
        for (const auto& [name, text] :
             {std::pair{"radius", "3"}, {"height", "40"}, {"x", "10"}, {"y", "10"}, {"z", "-10"}}) {
            REQUIRE(model->setStepValue(step, QLatin1String(name), QLatin1String(text)));
        }
        model->waitForCalculation();
        return static_cast<int>(model->bodies().size()) - 1;
    }

    std::shared_ptr<const geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
};

const double kDrilled = 8000.0 - std::acos(-1.0) * 9.0 * 20.0;
constexpr double kSlack = 3.8; // mm³: 0.01 mm on the wall of the hole

} // namespace

TEST_CASE("free bodies: moving is one step to undo", "[ui][free-bodies]") {
    Fixture f;
    const int before = f.model->historyPosition();
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({30.0, std::nullopt, 5.0}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.report(0).boxMin.x == Approx(30.0));
    CHECK(f.report(0).boxMin.z == Approx(5.0));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.report(0).boxMin.x == Approx(0.0).margin(1e-9));
}

TEST_CASE("free bodies: turning goes about the middle and can be undone", "[ui][free-bodies]") {
    Fixture f;
    const auto centre = f.model->currentTurnCentre();
    REQUIRE(centre.has_value());
    CHECK(centre->x == Approx(10.0));
    CHECK(centre->z == Approx(10.0));
    REQUIRE(f.model->beginTurn());
    REQUIRE(f.model->turnCurrent({0.0, 0.0, 45.0}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.report(0).boxMax.x == Approx(10.0 + 10.0 * std::sqrt(2.0)));
    CHECK(f.report(0).volume == Approx(8000.0));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.report(0).boxMax.x == Approx(20.0));
}

TEST_CASE("free bodies: larger in all directions alike, the anchor stays", "[ui][free-bodies]") {
    Fixture f;
    REQUIRE(f.model->beginScale());
    CHECK(f.model->acceptsScale(1.5));
    REQUIRE(f.model->scaleCurrent(1.5, {20.0, 20.0, 0.0}));
    f.model->commitChange();
    f.model->waitForCalculation();
    const geo::MeshReport large = f.report(0);
    CHECK(large.volume == Approx(8000.0 * 1.5 * 1.5 * 1.5));
    CHECK(large.boxMax.x == Approx(20.0));
    CHECK(large.boxMin.x == Approx(-10.0));
    CHECK(large.boxMin.z == Approx(0.0).margin(1e-9));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.report(0).volume == Approx(8000.0));
}

TEST_CASE("free bodies: a turned one grows about the anchor too", "[ui][free-bodies]") {
    Fixture f;
    REQUIRE(f.model->setStepValue(0, QStringLiteral("rotZ"), QStringLiteral("30")));
    f.model->waitForCalculation();
    const geo::MeshReport before = f.report(0);
    REQUIRE(f.model->beginScale());
    REQUIRE(f.model->scaleCurrent(2.0, before.boxMin));
    f.model->commitChange();
    f.model->waitForCalculation();
    const geo::MeshReport after = f.report(0);
    CHECK(after.volume == Approx(64000.0));
    CHECK(after.boxMin.x == Approx(before.boxMin.x).margin(1e-6));
    CHECK(after.boxMin.y == Approx(before.boxMin.y).margin(1e-6));
    CHECK(after.boxMin.z == Approx(before.boxMin.z).margin(1e-6));
}

TEST_CASE("free bodies: the list tells them apart, and since which step", "[ui][free-bodies]") {
    Fixture f;
    CHECK(f.body(0)["freeForm"].toBool());
    CHECK(f.body(0)["freeFormSince"].toInt() == 0); // it came from a file
    const int pin = f.addPin();
    CHECK_FALSE(f.body(pin)["freeForm"].toBool());

    SECTION("merged with an exact body: before the merging the tools still work") {
        const QString made = f.model->combineBodies({f.model->bodyIdAt(0), f.model->bodyIdAt(pin)},
                                                    QStringLiteral("merge"));
        REQUIRE_FALSE(made.isEmpty());
        f.model->waitForCalculation();
        const QVariantMap result = f.model->bodies().last().toMap();
        CHECK(result["freeForm"].toBool());
        CHECK(result["freeFormSince"].toInt() == 3);
        CHECK(result["color"].toString() == f.body(0)["color"].toString()); // the target's
    }
    SECTION("only cut by an exact body: there never was an exact one") {
        REQUIRE_FALSE(f.model
                          ->combineBodies({f.model->bodyIdAt(0), f.model->bodyIdAt(pin)},
                                          QStringLiteral("subtract"))
                          .isEmpty());
        f.model->waitForCalculation();
        CHECK(f.model->bodies().last().toMap()["freeFormSince"].toInt() == 0);
    }
}

TEST_CASE("free bodies: a hole cuts live, moves along and can be undone", "[ui][free-bodies]") {
    Fixture f;
    const int pin = f.addPin();
    const int before = f.model->historyPosition();
    f.model->setBodyHole(pin, true);
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    REQUIRE(f.model->bodies().size() == 3);
    CHECK(f.body(2)["freeForm"].toBool());
    CHECK(f.report(2).manifold);
    CHECK(std::abs(f.report(2).volume - kDrilled) <= kSlack);

    // The cut body moves and turns with its hole: the volume stays.
    f.model->selectStep(static_cast<int>(f.model->recipe().size()) - 1);
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({15.0, std::nullopt, std::nullopt}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.report(2).boxMin.x == Approx(15.0));
    CHECK(std::abs(f.report(2).volume - kDrilled) <= kSlack);
    REQUIRE(f.model->beginTurn());
    REQUIRE(f.model->turnCurrent({0.0, 0.0, 30.0}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(std::abs(f.report(2).volume - kDrilled) <= kSlack);

    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->bodies().size() == 2);
    CHECK(f.report(0).volume == Approx(8000.0));
}

TEST_CASE("free bodies: volume, surface and size are told", "[ui][free-bodies]") {
    Fixture f;
    fission::ui::SelectionController selection(f.model.get());
    fission::ui::MeasureController measure(f.model.get(), &selection, f.kernel);
    const QVariantMap facts = measure.bodyFacts(f.model->bodyIdAt(0));
    CHECK(facts["valid"].toBool());
    CHECK(facts["volume"].toDouble() == Approx(8000.0));
    CHECK(facts["area"].toDouble() == Approx(2400.0));
    CHECK(facts["sizeY"].toDouble() == Approx(20.0));
}
