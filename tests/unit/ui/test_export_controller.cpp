// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Export from the interface (AP-1.10e): which bodies go in, background work, results as codes.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"

using fission::ui::DocumentModel;
using fission::ui::ExportController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct Session {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    ExportController exporter{&model, kernel};
    QString code = QStringLiteral("none");
    int bodies = -1;

    Session() {
        model.addDemoBox();
        model.waitForCalculation();
        QObject::connect(&exporter, &ExportController::finished, &exporter,
                         [this](const QString& result, const QString&, int count) {
                             code = result;
                             bodies = count;
                         });
    }

    // Waits for the answer of the background thread.
    void waitForAnswer() {
        QElapsedTimer clock;
        clock.start();
        while (code == QLatin1String("none") && clock.elapsed() < 20000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
    }
};

} // namespace

TEST_CASE("export writes the visible bodies and reports how many", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) >= 0);
    session.model.waitForCalculation();
    CHECK(session.exporter.exportableCount({}) == 2);

    const QString file = folder.filePath(QStringLiteral("out"));
    REQUIRE(session.exporter.start(QStringLiteral("3mf"), QStringLiteral("normal"), {},
                                   QUrl::fromLocalFile(file), {}));
    CHECK(session.exporter.exporting());
    session.waitForAnswer();
    CHECK(session.code.isEmpty());
    CHECK(session.bodies == 2);
    CHECK_FALSE(session.exporter.exporting());
    CHECK(QFile::exists(file + QStringLiteral(".3mf"))); // the ending was added
}

TEST_CASE("only the chosen bodies, and never holes or hidden bodies", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) >= 0);
    session.model.waitForCalculation();
    const QString first = session.model.bodyIdAt(0);
    CHECK(session.exporter.exportableCount({first}) == 1);

    session.model.setBodyHole(1, true);
    CHECK(session.exporter.exportableCount({}) == 1); // the hole is a tool, not a part
    session.model.setBodyVisible(0, false);
    CHECK(session.exporter.exportableCount({}) == 0);

    CHECK_FALSE(
        session.exporter.start(QStringLiteral("stl"), QStringLiteral("coarse"), {},
                               QUrl::fromLocalFile(folder.filePath(QStringLiteral("x.stl"))), {}));
    CHECK(session.code == QStringLiteral("nothing"));
    CHECK_FALSE(QFile::exists(folder.filePath(QStringLiteral("x.stl"))));
}

TEST_CASE("the body a subtract takes away is a tool and is not exported", "[export-ui]") {
    application();
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) == 1);
    // In the box, so that the subtract cuts something.
    session.model.setStepValue(1, QStringLiteral("radius"), QStringLiteral("4"));
    session.model.setStepValue(1, QStringLiteral("x"), QStringLiteral("0"));
    session.model.setStepValue(1, QStringLiteral("y"), QStringLiteral("0"));
    session.model.waitForCalculation();
    const QString box = session.model.bodyIdAt(0);
    const QString pin = session.model.bodyIdAt(1);
    const QString cut = session.model.combineBodies({box, pin}, QStringLiteral("subtract"));
    REQUIRE_FALSE(cut.isEmpty());
    session.model.waitForCalculation();
    // Only the box with the cut: the cylinder stays a ghost, but it is no part to print.
    CHECK(session.exporter.exportableCount({}) == 1);
    CHECK(session.exporter.exportableCount({pin}) == 0);
    CHECK(session.exporter.exportableCount({cut}) == 1);
}

TEST_CASE("an export into a missing folder says so and leaves nothing", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    REQUIRE(session.exporter.start(QStringLiteral("stl"), QStringLiteral("normal"), {},
                                   QUrl::fromLocalFile(folder.filePath(QStringLiteral("no/x.stl"))),
                                   {}));
    session.waitForAnswer();
    CHECK(session.code == QStringLiteral("cannotWrite"));
}

TEST_CASE("cancelling stops the export without a half file", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    const QString file = folder.filePath(QStringLiteral("c.stl"));
    REQUIRE(session.exporter.start(QStringLiteral("stl"), QStringLiteral("fine"), {},
                                   QUrl::fromLocalFile(file), {}));
    session.exporter.cancel();
    session.waitForAnswer();
    // Either it was stopped in time or it was already done: never something in between.
    CHECK((session.code == QStringLiteral("cancelled") || session.code.isEmpty()));
    if (session.code == QStringLiteral("cancelled")) {
        CHECK_FALSE(QFile::exists(file));
    }
    CHECK_FALSE(session.exporter.exporting());
}

TEST_CASE("estimate: triangles grow with quality, STL size is exact, same values are kept",
          "[export][ui]") {
    application();
    Session session;
    const auto run = [&](const QString& format, const QString& quality, double chord = 0.01) {
        session.exporter.estimate(format, quality, chord, 5.0, {});
        QElapsedTimer clock;
        clock.start();
        while ((session.exporter.estimating() || session.exporter.estimatedTriangles() < 0) &&
               clock.elapsed() < 20000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        return session.exporter.estimatedTriangles();
    };
    const double coarse = run(QStringLiteral("stl"), QStringLiteral("coarse"));
    const double fine = run(QStringLiteral("stl"), QStringLiteral("fine"));
    CHECK(coarse > 0);
    CHECK(fine >= coarse);
    CHECK(session.exporter.estimateExact());
    CHECK(session.exporter.estimatedBytes() == 84.0 + 50.0 * fine);

    // Custom values equal to "Normal" give the triangles of "Normal".
    const double normal = run(QStringLiteral("stl"), QStringLiteral("normal"));
    CHECK(run(QStringLiteral("stl"), QStringLiteral("custom"), 0.01) == normal);

    session.exporter.estimate(QStringLiteral("3mf"), QStringLiteral("normal"), 0.01, 5.0, {});
    while (session.exporter.estimating()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK_FALSE(session.exporter.estimateExact());

    session.exporter.estimate(QStringLiteral("step"), QStringLiteral("normal"), 0.01, 5.0, {});
    CHECK(session.exporter.estimatedBytes() < 0);
}

TEST_CASE("estimate: a body with another shape is counted again", "[export][export-ui]") {
    application();
    Session session;
    const auto run = [&] {
        session.exporter.estimate(QStringLiteral("stl"), QStringLiteral("normal"), 0.01, 5.0, {});
        QElapsedTimer clock;
        clock.start();
        while (session.exporter.estimating() && clock.elapsed() < 20000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        return session.exporter.estimatedTriangles();
    };
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) == 1);
    session.model.setStepValue(1, QStringLiteral("radius"), QStringLiteral("2"));
    session.model.waitForCalculation();
    const double small = run();
    CHECK(small > 0);
    // Same bodies, same settings: nothing to count again.
    session.exporter.estimate(QStringLiteral("stl"), QStringLiteral("normal"), 0.01, 5.0, {});
    CHECK_FALSE(session.exporter.estimating());

    // The same body, but larger: a round shape needs more triangles.
    session.model.setStepValue(1, QStringLiteral("radius"), QStringLiteral("60"));
    session.model.waitForCalculation();
    const double large = run();
    CHECK(large > small);
    CHECK(session.exporter.estimatedBytes() == 84.0 + 50.0 * large);
}

TEST_CASE("a colour change at a height goes into the 3MF", "[export][ui][colour]") {
    application();
    Session session;
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString file = folder.filePath(QStringLiteral("change.3mf"));
    QVariantMap change;
    change.insert(QStringLiteral("height"), 2.4);
    change.insert(QStringLiteral("color"), QStringLiteral("#ff0000"));
    REQUIRE(session.exporter.start(QStringLiteral("3mf"), QStringLiteral("normal"), {},
                                   QUrl::fromLocalFile(file), {}, 0.01, 5.0, {change}));
    session.waitForAnswer();
    REQUIRE(session.code == QString());
    QFile written(file);
    REQUIRE(written.open(QIODevice::ReadOnly));
    CHECK(written.readAll().contains("Prusa_Slicer_custom_gcode_per_print_z.xml"));
}
