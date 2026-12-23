// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The print check in the interface (AP-3.2b): runs in the background, a view of the model only.

#include <catch2/catch_test_macros.hpp>

#include <QColor>
#include <QCoreApplication>

#include <cmath>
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

TEST_CASE("printcheck-ui: a change during a check never leaves the old result as the new one",
          "[printcheck-ui]") {
    World w;
    w.check.setAutomatic(false);
    hollowBox(w.model, "0.4");
    w.check.setEnabled(true);
    REQUIRE(w.check.state() == "checking");
    REQUIRE(
        w.model.setStepValue(lastStep(w.model), QStringLiteral("thickness"), QStringLiteral("2")));
    w.model.waitForCalculation();
    REQUIRE(w.check.waitUntilIdle(20000));
    // Either measured on the new shape, or marked as old.
    CHECK((w.check.outdated() || w.check.traffic() == "green"));
}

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

namespace {

QVariantMap findingOf(const PrintCheckController& check, const char* code) {
    for (const QVariant& entry : check.findings()) {
        if (entry.toMap()[QStringLiteral("code")].toString() == QLatin1String(code)) {
            return entry.toMap();
        }
    }
    return {};
}

int indexOf(const PrintCheckController& check, const char* code) {
    for (qsizetype i = 0; i < check.findings().size(); ++i) {
        if (check.findings()[i].toMap()[QStringLiteral("code")].toString() == QLatin1String(code)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

QString solutionOf(const PrintCheckController& check, const char* code) {
    return findingOf(check, code)[QStringLiteral("solution")].toString();
}

void setValue(DocumentModel& model, int step, const char* name, const char* text) {
    REQUIRE(model.setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(text)));
    model.waitForCalculation();
}

} // namespace

TEST_CASE("printcheck-ui: the wall of a hollow body is set to the safe wall, in one step",
          "[printcheck-ui][solutions]") {
    World w;
    w.check.setAutomatic(false); // the solution checks again all the same
    hollowBox(w.model, "0.4");
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    REQUIRE(w.check.traffic() == "red");
    REQUIRE(solutionOf(w.check, "thinWall") == "shellThickness");
    const int step = lastStep(w.model);
    const auto wall = [&] {
        return w.model.document()
            .features()[static_cast<std::size_t>(step)]
            .params.at("thickness")
            .expression;
    };

    REQUIRE(w.check.solve(indexOf(w.check, "thinWall")));
    CHECK(wall() == "0.8");
    w.model.waitForCalculation();
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK_FALSE(w.check.outdated());
    CHECK(w.check.traffic() == "green");
    CHECK(w.check.findings().isEmpty());

    w.model.undo();
    w.model.waitForCalculation();
    CHECK(wall() == "0.4");
    CHECK(w.check.outdated());
    CHECK_FALSE(w.check.solve(0)); // nothing is solved from an old list
}

TEST_CASE("printcheck-ui: no solution for a thin wall that is not surely the hollow's",
          "[printcheck-ui][solutions]") {
    World w;
    SECTION("a thin box has no hollow") {
        w.model.addDemoBox();
        w.model.waitForCalculation();
        setValue(w.model, 0, "height", "0.4");
    }
    SECTION("the wall is a formula") {
        hollowBox(w.model, "0.2+0.2");
    }
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    REQUIRE(indexOf(w.check, "thinWall") >= 0);
    CHECK(solutionOf(w.check, "thinWall").isEmpty());
    CHECK_FALSE(w.check.solve(indexOf(w.check, "thinWall")));
}

TEST_CASE("printcheck-ui: a floating or sunken body is dropped to the bed",
          "[printcheck-ui][solutions]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    const char* code = "floating";
    SECTION("floating") {
        setValue(w.model, 0, "z", "5");
    }
    SECTION("sunken") {
        setValue(w.model, 0, "z", "-5");
        code = "belowBed";
    }
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    REQUIRE(solutionOf(w.check, code) == "dropToBed");
    REQUIRE(w.check.solve(indexOf(w.check, code)));
    w.model.waitForCalculation();
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(w.check.traffic() == "green");
    w.model.undo();
    w.model.waitForCalculation();
    const QString body = QString::fromStdString(w.model.exportBodies({}).front().id.value);
    CHECK(std::abs(w.model.bodyBounds(body)->min.z) > 4.9);
}

TEST_CASE("printcheck-ui: a body is not dropped into another, nor over its formula",
          "[printcheck-ui][solutions]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    SECTION("another body is in the way") {
        w.model.addShape(QStringLiteral("box"), false);
        w.model.waitForCalculation();
        for (const char* axis : {"x", "y"}) {
            setValue(w.model, 0, axis, "0");
            setValue(w.model, 1, axis, "0");
        }
        setValue(w.model, 1, "z", "50");
    }
    SECTION("the height is a formula") {
        setValue(w.model, 0, "z", "2*5");
    }
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    REQUIRE(indexOf(w.check, "floating") >= 0);
    CHECK(solutionOf(w.check, "floating").isEmpty());
}

TEST_CASE("printcheck-ui: only a body that is too large by itself is offered to be split",
          "[printcheck-ui][solutions]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    SECTION("one long body") {
        setValue(w.model, 0, "width", "400");
        w.check.setEnabled(true);
        REQUIRE(w.check.waitUntilIdle(20000));
        CHECK(solutionOf(w.check, "tooLargeForBed") == "split");
        // The window starts the tool; the check itself changes nothing.
        CHECK_FALSE(w.check.solve(indexOf(w.check, "tooLargeForBed")));
    }
    SECTION("two small ones far apart") {
        w.model.addShape(QStringLiteral("box"), false);
        w.model.waitForCalculation();
        setValue(w.model, 1, "x", "500");
        w.check.setEnabled(true);
        REQUIRE(w.check.waitUntilIdle(20000));
        CHECK(indexOf(w.check, "tooLargeForBed") == -1); // each of them fits
        REQUIRE(indexOf(w.check, "tooLargeTogether") >= 0);
        CHECK(solutionOf(w.check, "tooLargeTogether").isEmpty());
        CHECK(w.check.traffic() == "yellow");
    }
}

TEST_CASE("printcheck-ui: a tip that hangs in the air is found, one that stands is not",
          "[printcheck-ui]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(indexOf(w.check, "startsInAir") == -1);
    // A roof on a post, and a peg under the roof that ends 10 mm above the bed.
    setValue(w.model, 0, "width", "10");
    const auto place = [&](const char* width, const char* height, const char* x, const char* z) {
        w.model.addShape(QStringLiteral("box"), false);
        w.model.waitForCalculation();
        const int step = lastStep(w.model);
        setValue(w.model, step, "width", width);
        setValue(w.model, step, "height", height);
        setValue(w.model, step, "x", x);
        setValue(w.model, step, "y", "0");
        setValue(w.model, step, "z", z);
    };
    setValue(w.model, 0, "x", "0");
    setValue(w.model, 0, "y", "0");
    place("60", "10", "25", "20");
    place("10", "12", "40", "10");
    QStringList ids;
    for (const auto& body : w.model.exportBodies({})) {
        ids << QString::fromStdString(body.id.value);
    }
    REQUIRE_FALSE(w.model.combineBodies(ids, QStringLiteral("merge")).isEmpty());
    w.model.waitForCalculation();
    REQUIRE(w.check.waitUntilIdle(20000));
    REQUIRE(indexOf(w.check, "startsInAir") >= 0);
    CHECK(std::abs(findingOf(w.check, "startsInAir")[QStringLiteral("value")].toDouble() - 10.0) <
          0.01);
    CHECK(w.check.traffic() == "yellow");
}

TEST_CASE("printcheck-ui: showing a finding that is not there does nothing", "[printcheck-ui]") {
    World w;
    w.check.showFinding(3);
    CHECK(w.check.shown() == -1);
}
