// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The print check in the interface (AP-3.2b): runs in the background, a view of the model only.

#include <catch2/catch_test_macros.hpp>

#include <QColor>
#include <QCoreApplication>

#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/viewport_3d.h"

using fission::ui::DocumentModel;
using fission::ui::PrintCheckController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct World {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    PrintCheckController check{&model, kernel};

    World() { application(); }
};

} // namespace

TEST_CASE("printcheck-ui: without a body there is nothing to check", "[printcheck-ui]") {
    World w;
    int nothing = 0;
    QObject::connect(&w.check, &PrintCheckController::nothingToCheck, [&nothing] { ++nothing; });
    w.check.setEnabled(true);
    CHECK(nothing == 1);
    CHECK(w.check.state() == "idle");
    CHECK(w.check.findings().isEmpty());
}

TEST_CASE("printcheck-ui: a plain cube is green, in the background", "[printcheck-ui]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    w.check.setEnabled(true);
    CHECK(w.check.state() == "checking"); // returns at once, the work is on another thread
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(w.check.state() == "done");
    CHECK(w.check.traffic() == "green");
    CHECK_FALSE(w.check.outdated());
    CHECK(w.check.nozzle() > 0.0);
}

TEST_CASE("printcheck-ui: a change marks the result old and checks again", "[printcheck-ui]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    w.model.addDemoBox();
    w.model.waitForCalculation();
    CHECK(w.check.outdated());
    CHECK(w.check.state() == "checking");
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK_FALSE(w.check.outdated());
}

namespace {

int lastStep(const DocumentModel& model) {
    return static_cast<int>(model.document().features().size()) - 1;
}

QString hollowBox(DocumentModel& model, const char* wall) {
    model.addDemoBox();
    model.waitForCalculation();
    const QString body = QString::fromStdString(model.exportBodies({}).front().id.value);
    const QString made = model.shellBody(body, {});
    model.waitForCalculation();
    CHECK(model.setStepValue(lastStep(model), QStringLiteral("thickness"),
                             QString::fromLatin1(wall)));
    model.waitForCalculation();
    return made;
}

double shareOf(const PrintCheckController& check, const char* key) {
    for (const QVariant& line : check.legend()) {
        if (line.toMap()[QStringLiteral("key")].toString() == QLatin1String(key)) {
            return line.toMap()[QStringLiteral("share")].toDouble();
        }
    }
    return -1.0;
}

const QVariantList kColors{QColor(Qt::red), QColor(Qt::yellow), QColor(Qt::cyan), QColor(Qt::blue),
                           QColor(Qt::gray)};

} // namespace

TEST_CASE("printcheck-ui: the heat map shows the checked triangles, never on a new shape",
          "[printcheck-ui][heat]") {
    World w;
    fission::ui::Viewport3D view;
    QObject::connect(&w.model, &DocumentModel::sceneReady, &view,
                     [&view](auto scene) { view.setScene(scene); });
    w.check.attach(&view);
    w.check.setHeatColors(kColors);
    hollowBox(w.model, "0.4");
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(w.check.traffic() == "red");
    CHECK(w.check.heat() == "off"); // colours only when asked for
    CHECK_FALSE(view.heatmapShown());

    w.check.setHeat(QStringLiteral("wall"));
    CHECK(view.heatmapShown());
    CHECK(shareOf(w.check, "tooThin") > 70.0);
    CHECK(shareOf(w.check, "none") > 5.0); // the underside lies on the bed
    w.check.setHeat(QStringLiteral("overhang"));
    CHECK(shareOf(w.check, "overhang") == 0.0);
    CHECK(shareOf(w.check, "bed") > 5.0);
    CHECK(shareOf(w.check, "tooThin") == -1.0); // the other legend

    // The wall changes: no colours until the new shape is measured.
    w.check.setHeat(QStringLiteral("wall"));
    REQUIRE(
        w.model.setStepValue(lastStep(w.model), QStringLiteral("thickness"), QStringLiteral("2")));
    w.model.waitForCalculation();
    CHECK(w.check.outdated());
    CHECK_FALSE(view.heatmapShown());
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(view.heatmapShown());
    CHECK(shareOf(w.check, "tooThin") == 0.0);
    CHECK(shareOf(w.check, "thick") > 70.0);

    // Another printer has other limits.
    REQUIRE(w.model.setPrinter(QStringLiteral("prusa-mini")));
    CHECK(w.check.outdated());
    CHECK_FALSE(view.heatmapShown());
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(view.heatmapShown());

    w.check.setEnabled(false);
    CHECK(w.check.heat() == "off");
    CHECK(w.check.legend().isEmpty());
    CHECK_FALSE(view.heatmapShown());
}

TEST_CASE("printcheck-ui: without the automatic an old result keeps no colours",
          "[printcheck-ui][heat]") {
    World w;
    fission::ui::Viewport3D view;
    QObject::connect(&w.model, &DocumentModel::sceneReady, &view,
                     [&view](auto scene) { view.setScene(scene); });
    w.check.attach(&view);
    w.check.setHeatColors(kColors);
    w.check.setAutomatic(false);
    hollowBox(w.model, "2");
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    w.check.setHeat(QStringLiteral("wall"));
    CHECK(view.heatmapShown());
    REQUIRE(w.model.setStepValue(lastStep(w.model), QStringLiteral("thickness"),
                                 QStringLiteral("0.4")));
    w.model.waitForCalculation();
    CHECK(w.check.state() == "done"); // nothing runs by itself
    CHECK(w.check.outdated());
    CHECK_FALSE(view.heatmapShown());
    w.check.run();
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(view.heatmapShown());
    CHECK(shareOf(w.check, "tooThin") > 70.0);
}

TEST_CASE("printcheck-ui: showing a finding that is not there does nothing", "[printcheck-ui]") {
    World w;
    w.check.showFinding(3);
    CHECK(w.check.shown() == -1);
}
