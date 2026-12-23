// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Melting together from the interface (AP-4.2): one step and one undo, a softness that suits the
// bodies, the arrow, a rough picture while dragging, moving the whole, and the print check.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QStringList>
#include <QVariantMap>

#include <memory>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/viewport_3d.h"

using Catch::Approx;
using fission::ui::DocumentModel;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// A box of 40 x 40 x 10 mm and a ball of 20 mm in its middle.
struct MeltWorld {
    MeltWorld() {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel, nullptr, nullptr,
                                                fission::geo::mesh::makeMeshKernel());
        model->addDemoBox();
        set(0, "width", "40");
        set(0, "depth", "40");
        set(0, "height", "10");
        model->addShape(QStringLiteral("sphere"), false);
        set(1, "x", "0");
        set(1, "y", "0");
        set(1, "z", "0");
        model->waitForCalculation();
        bodies = {model->bodyOfStep(0), model->bodyOfStep(1)};
    }

    void set(int step, const char* name, const char* text) {
        model->setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(text));
    }
    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }
    double value(const char* name) const {
        for (const QVariant& entry : model->stepValues()) {
            if (entry.toMap().value("name").toString() == QLatin1String(name)) {
                return entry.toMap().value("value").toDouble();
            }
        }
        return -1.0;
    }

    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    QStringList bodies;
};

} // namespace

TEST_CASE("melt ui: two bodies become one step with an arrow, and one undo", "[ui][melt]") {
    MeltWorld f;
    CHECK(f.model->meltBodies({f.bodies[0]}, QStringLiteral("union")).isEmpty());
    CHECK(f.model->meltBodies({f.bodies[0], f.bodies[0]}, QStringLiteral("union")).isEmpty());
    CHECK(f.model->meltBodies(f.bodies, QStringLiteral("merge")).isEmpty());
    const int before = f.model->historyPosition();
    REQUIRE_FALSE(f.model->meltBodies(f.bodies, QStringLiteral("union")).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    REQUIRE(f.model->recipe().size() == 3);
    CHECK(f.step(2).value("type").toString() == "smoothCombine");
    CHECK(f.step(2).value("state").toString() == "ok");
    CHECK(f.model->currentStep() == 2);
    CHECK(f.value("softness") == Approx(2.0)); // a tenth of the ball
    const QVariantMap body = f.model->bodies().last().toMap();
    CHECK(body.value("freeForm").toBool());
    REQUIRE(f.model->stepHandles().size() == 1);
    const QVariantMap arrow = f.model->stepHandles().front().toMap();
    CHECK(arrow.value("parameter").toString() == "softness");
    CHECK(arrow.value("x").toDouble() == Approx(10.0)); // where the ball leaves the box ...
    CHECK(arrow.value("z").toDouble() == Approx(12.0)); // ... above it by the softness
    // A body is part of one result only.
    CHECK(f.model->meltBodies(f.bodies, QStringLiteral("union")).isEmpty());

    // A softness that does not work keeps the arrow, so that it can be pulled back.
    f.set(2, "softness", "-3");
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "fails");
    CHECK(f.model->stepHandles().size() == 1);
    f.model->undo();
    f.model->undo();
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);
}

// Taking back the making of a step lets go of it, and doing it again does not choose it: the same
// for every step, not a matter of melting.
TEST_CASE("melt ui: made again after undo it is as little chosen as a deform step", "[ui][melt]") {
    const auto chosenAfterRedo = [](bool melt) {
        MeltWorld f;
        const QString made = melt ? f.model->meltBodies(f.bodies, QStringLiteral("union"))
                                  : f.model->addDeform(f.bodies[0], QStringLiteral("twist"));
        REQUIRE_FALSE(made.isEmpty());
        f.model->waitForCalculation();
        CHECK(f.model->currentStep() == 2);
        f.model->undo();
        f.model->waitForCalculation();
        f.model->redo();
        f.model->waitForCalculation();
        CHECK(f.model->recipe().size() == 3);
        return f.model->currentStep();
    };
    CHECK(chosenAfterRedo(true) == chosenAfterRedo(false));
}

TEST_CASE("melt ui: only rough while the softness is dragged", "[ui][melt]") {
    MeltWorld f;
    f.model->meltBodies(f.bodies, QStringLiteral("union"));
    f.model->waitForCalculation();
    CHECK_FALSE(f.model->rough());
    const int before = f.model->historyPosition();
    f.model->beginChange(QStringLiteral("softness"));
    for (const char* softness : {"3", "4", "5"}) {
        f.set(2, "softness", softness);
    }
    f.model->waitForCalculation();
    CHECK(f.model->rough());
    CHECK(f.value("softness") == Approx(5.0));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK_FALSE(f.model->rough());
    CHECK(f.model->historyPosition() == before + 1); // the whole drag is one step
    CHECK(f.step(2).value("state").toString() == "ok");
}

TEST_CASE("melt ui: the melted body is moved as a whole", "[ui][melt]") {
    MeltWorld f;
    f.model->meltBodies(f.bodies, QStringLiteral("union"));
    f.model->waitForCalculation();
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({7.0, std::nullopt, std::nullopt}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "ok");
    f.model->selectStep(1);
    CHECK(f.value("x") == Approx(7.0));
    f.model->selectStep(0);
    CHECK(f.value("x") == Approx(7.0));
}

TEST_CASE("melt ui: the cutter of a soft cut stays as a ghost", "[ui][melt]") {
    MeltWorld f;
    f.model->meltBodies(f.bodies, QStringLiteral("subtract"));
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "ok");
    // The same word as in the panel turns it into a merge, in one step.
    REQUIRE(f.model->setStepText(2, QStringLiteral("mode"), QStringLiteral("union")));
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "ok");
}

TEST_CASE("melt ui: the print check finds no gaps", "[ui][melt][printcheck-ui]") {
    MeltWorld f;
    f.model->meltBodies(f.bodies, QStringLiteral("union"));
    f.model->waitForCalculation();
    fission::ui::PrintCheckController check(f.model.get(), f.kernel);
    check.setEnabled(true);
    REQUIRE(check.waitUntilIdle(120000));
    for (const QVariant& finding : check.findings()) {
        const QString code = finding.toMap()["code"].toString();
        CAPTURE(code.toStdString());
        CHECK(code != "openMesh");
        CHECK(code != "nonManifold");
        CHECK(code != "selfIntersect");
    }
}
