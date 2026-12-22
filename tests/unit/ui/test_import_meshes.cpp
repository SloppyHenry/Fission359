// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Mesh files from the interface (AP-4.1c): read in the background, one step of the history, on the
// middle of the print bed, turning about their own middle, and the unit put right with one click.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

#include <memory>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/import_controller.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::ImportController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// A box with a corner at (x, y, z) as an object of an OBJ; `first`: number of its first point.
QByteArray box(const char* name, double x, double y, double z, double size, int first) {
    QByteArray out = QByteArray("o ") + name + "\n";
    for (int i = 0; i < 8; ++i) {
        out += "v " + QByteArray::number(x + ((i & 1) != 0 ? size : 0.0)) + " " +
               QByteArray::number(y + ((i & 2) != 0 ? size : 0.0)) + " " +
               QByteArray::number(z + ((i & 4) != 0 ? size : 0.0)) + "\n";
    }
    const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4},
                             {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& face : faces) {
        out += "f";
        for (const int corner : face) {
            out += " " + QByteArray::number(first + corner);
        }
        out += "\n";
    }
    return out;
}

struct Session {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    std::shared_ptr<const fission::geo::MeshKernel> meshes = fission::geo::mesh::makeMeshKernel();
    DocumentModel model{kernel, nullptr, nullptr, meshes};
    ImportController importer{&model, kernel, nullptr, meshes};
    QTemporaryDir folder;
    QString code = QStringLiteral("none");
    int bodies = -1;
    QVariantMap notes;

    Session() {
        QObject::connect(
            &importer, &ImportController::finished, &importer,
            [this](const QString& result, const QString&, int count, const QVariantMap& details) {
                code = result;
                bodies = count;
                notes = details;
            });
    }
    QUrl write(const char* name, const QByteArray& content) {
        QFile file(folder.filePath(QString::fromUtf8(name)));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(content);
        return QUrl::fromLocalFile(file.fileName());
    }
    void wait() {
        QElapsedTimer clock;
        clock.start();
        while (code == QLatin1String("none") && clock.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        model.waitForCalculation();
    }
    void import(const char* name, const QByteArray& content) {
        code = QStringLiteral("none");
        REQUIRE(importer.importFrom(write(name, content)));
        wait();
    }
    fission::geo::MeshReport report(int index) const {
        const auto found = model.freeBodyReport(model.bodyIdAt(index));
        REQUIRE(found.has_value());
        return *found;
    }
};

} // namespace

TEST_CASE("mesh import: the bodies stand together on the middle of the bed", "[import-ui]") {
    application();
    Session s;
    s.import("two.obj", box("pot", 100, 100, 50, 20, 1) + box("lid", 130, 100, 50, 10, 9));
    REQUIRE(s.code.isEmpty());
    CHECK(s.bodies == 2);
    REQUIRE(s.model.document().bodies().size() == 2);
    CHECK(s.model.document().bodies()[0].name == "pot");
    CHECK(s.model.document().bodies()[1].name == "lid");
    CHECK(s.report(0).volume == Approx(8000.0));
    CHECK(s.report(0).boxMin.x == Approx(-20.0)); // 100 to 140 lies round 0 now
    CHECK(s.report(0).boxMin.z == Approx(0.0).margin(1e-6));
    CHECK(s.report(1).boxMin.x == Approx(10.0)); // still 10 mm beside the pot
    CHECK(s.notes["suspect"].toString().isEmpty());

    // One step of the history, with everything that came in.
    REQUIRE(s.model.undo());
    CHECK(s.model.document().features().empty());
    CHECK(s.model.document().assets().empty());
    CHECK_FALSE(s.model.canUndo());
    REQUIRE(s.model.redo());
    s.model.waitForCalculation();
    CHECK(s.model.document().assets().size() == 2);
    CHECK(s.report(1).volume == Approx(1000.0));
}

TEST_CASE("mesh import: a body turns about its own middle", "[import-ui]") {
    application();
    Session s;
    s.import("one.obj", box("block", 100, 0, 0, 20, 1));
    s.model.selectStep(0);
    const auto centre = s.model.currentTurnCentre();
    REQUIRE(centre.has_value());
    CHECK(centre->x == Approx(0.0).margin(1e-6));
    CHECK(centre->z == Approx(10.0));
    CHECK(s.model.document().bodies()[0].name == "one"); // one body: named after the file
}

TEST_CASE("mesh import: a tiny body asks for its unit, one click puts it right", "[import-ui]") {
    application();
    Session s;
    s.import("tiny.obj", box("a", 5, 5, 1, 0.5, 1));
    REQUIRE(s.code.isEmpty());
    CHECK(s.notes["suspect"].toString() == QStringLiteral("tiny"));
    const QStringList assets = s.notes["assets"].toStringList();
    REQUIRE(assets.size() == 1);
    const int before = s.model.historyPosition();
    REQUIRE(s.importer.setMeshUnit(assets, QStringLiteral("in")));
    s.model.waitForCalculation();
    CHECK(s.model.historyPosition() == before + 1);
    CHECK(s.report(0).boxMax.x == Approx(6.35)); // 12.7 mm wide, still in the middle
    CHECK(s.report(0).boxMin.x == Approx(-6.35));
    CHECK(s.report(0).boxMin.z == Approx(0.0).margin(1e-6));
    s.model.selectStep(0);
    CHECK(s.model.currentTurnCentre()->z == Approx(6.35));             // the anchor went along
    CHECK_FALSE(s.importer.setMeshUnit(assets, QStringLiteral("in"))); // is inches already
    CHECK_FALSE(s.importer.setMeshUnit(assets, QStringLiteral("cubit")));
    REQUIRE(s.model.undo());
    s.model.waitForCalculation();
    CHECK(s.report(0).boxMax.x == Approx(0.25));
}

TEST_CASE("mesh import: metres and a much too large body", "[import-ui]") {
    application();
    Session s;
    s.import("metres.obj", box("a", 0, 0, 0, 0.05, 1));
    REQUIRE(s.importer.setMeshUnit(s.notes["assets"].toStringList(), QStringLiteral("m")));
    s.model.waitForCalculation();
    CHECK(s.report(0).volume == Approx(125000.0));

    Session large;
    large.import("huge.obj", box("a", 0, 0, 0, 30000, 1));
    CHECK(large.notes["suspect"].toString() == QStringLiteral("huge"));
    REQUIRE(large.importer.setMeshUnit(large.notes["assets"].toStringList(), QStringLiteral("um")));
    large.model.waitForCalculation();
    CHECK(large.report(0).volume == Approx(27000.0));
}

TEST_CASE("mesh import: a file that cannot be used changes nothing", "[import-ui]") {
    application();
    Session s;
    s.import("broken.stl", "solid x\nfacet");
    CHECK(s.code == QStringLiteral("unreadable"));
    CHECK(s.model.document().features().empty());
    CHECK_FALSE(s.model.canUndo());
    CHECK_FALSE(s.importer.importing());
}
