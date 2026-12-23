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

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>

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
    double longestStop = 0.0; ///< Of the interface while waiting (ms).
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
            QElapsedTimer event;
            event.start();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
            longestStop = std::max(longestStop, static_cast<double>(event.nsecsElapsed()) / 1e6);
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

TEST_CASE("mesh import: another file with the same name is another shape", "[import-ui]") {
    application();
    Session s;
    s.import("model.obj", box("a", 0, 0, 0, 10, 1));
    CHECK(s.report(0).volume == Approx(1000.0));
    REQUIRE(s.model.undo());
    s.model.waitForCalculation();
    // A corner of the cube, in the same box: every value of the step is the same as before, only
    // the content of the file differs.
    s.import("model.obj", "v 0 0 0\nv 10 0 0\nv 0 10 0\nv 0 0 10\n"
                          "f 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n");
    CHECK(s.report(0).volume == Approx(1000.0 / 6.0)); // not the remembered one
}

TEST_CASE("mesh import: two holes cut an imported body and leave it again", "[import-ui]") {
    application();
    Session s;
    s.import("block.obj", box("a", 0, 0, 0, 40, 1));
    const auto addHole = [&s](const char* x) {
        const int step = s.model.addShape(QStringLiteral("cylinder"), true);
        for (const auto& [name, text] :
             {std::pair{"radius", "3"}, {"height", "60"}, {"x", x}, {"y", "0"}, {"z", "-10"}}) {
            REQUIRE(s.model.setStepValue(step, QLatin1String(name), QLatin1String(text)));
        }
        s.model.waitForCalculation();
        return step;
    };
    // The last free-form body is what is left of the block (after it there may be a hole).
    const auto shown = [&s] {
        fission::geo::MeshReport last;
        for (int i = 0; i < static_cast<int>(s.model.bodies().size()); ++i) {
            if (const auto found = s.model.freeBodyReport(s.model.bodyIdAt(i))) {
                last = *found;
            }
        }
        return last;
    };
    const double pin = std::acos(-1.0) * 9.0 * 40.0;
    addHole("-10");
    CHECK(shown().volume == Approx(64000.0 - pin).epsilon(1e-3));
    const int second = addHole("10");
    CHECK(shown().volume == Approx(64000.0 - 2 * pin).epsilon(1e-3));
    // Dragged out of the body: its cut goes away, the other one stays.
    s.model.selectStep(second);
    REQUIRE(s.model.beginMove());
    REQUIRE(s.model.moveCurrent({80.0, 0.0, 0.0}));
    s.model.commitChange();
    s.model.waitForCalculation();
    CHECK(shown().volume == Approx(64000.0 - pin).epsilon(1e-3));
    REQUIRE(s.model.undo());
    s.model.waitForCalculation();
    CHECK(shown().volume == Approx(64000.0 - 2 * pin).epsilon(1e-3));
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

TEST_CASE("mesh import: what was repaired is told", "[import-ui]") {
    application();
    Session s;
    QByteArray open = box("a", 0, 0, 0, 10, 1);
    open.chop(static_cast<int>(open.size() - open.lastIndexOf("f "))); // without the last side
    s.import("open.obj", open);
    REQUIRE(s.code.isEmpty());
    CHECK(s.notes["closedGaps"].toInt() == 1);
    CHECK(s.report(0).volume == Approx(1000.0));
}

TEST_CASE("mesh import: cancelling changes nothing", "[import-ui]") {
    application();
    Session s;
    s.code = QStringLiteral("none");
    REQUIRE(s.importer.importFrom(s.write("a.obj", box("a", 0, 0, 0, 10, 1))));
    CHECK(s.importer.readingMesh() == QStringLiteral("a.obj"));
    s.importer.cancelMesh();
    s.wait();
    CHECK(s.code == QStringLiteral("cancelled"));
    CHECK(s.importer.readingMesh().isEmpty());
    CHECK(s.model.document().features().empty());
    s.import("b.obj", box("b", 0, 0, 0, 10, 1)); // the next one is not cancelled
    CHECK(s.code.isEmpty());
}

// Not part of the usual run (the times depend on the computer):
//   fission_unit_tests "[.performance]"
TEST_CASE("mesh import: how long a large mesh takes, and a hole dragged in it",
          "[.performance][import-ui]") {
    application();
    Session s;
    // A ball of about 500 000 triangles as a binary STL.
    constexpr int kAround = 1000;
    constexpr int kAlong = 250;
    const auto at = [](int i, int k) {
        const double turn = 2.0 * 3.14159265358979323846 * (i % kAround) / kAround;
        const double tilt = 3.14159265358979323846 * k / kAlong;
        return std::array<float, 3>{static_cast<float>(40.0 * std::sin(tilt) * std::cos(turn)),
                                    static_cast<float>(40.0 * std::sin(tilt) * std::sin(turn)),
                                    static_cast<float>(-40.0 * std::cos(tilt))};
    };
    QByteArray stl(84, '\0');
    std::uint32_t count = 0;
    const auto add = [&](const std::array<float, 3>& a, const std::array<float, 3>& b,
                         const std::array<float, 3>& c) {
        const std::array<float, 3> normal{};
        for (const auto* p : {&normal, &a, &b, &c}) {
            stl.append(reinterpret_cast<const char*>(p->data()), 12);
        }
        stl.append(2, '\0');
        ++count;
    };
    for (int k = 0; k < kAlong; ++k) {
        for (int i = 0; i < kAround; ++i) {
            const auto south = k == 0 ? std::array<float, 3>{0, 0, -40} : at(i, k);
            if (k > 0) {
                add(south, at(i + 1, k),
                    k + 1 == kAlong ? std::array<float, 3>{0, 0, 40} : at(i + 1, k + 1));
            }
            if (k + 1 < kAlong) {
                add(south, at(i + 1, k + 1), at(i, k + 1));
            }
        }
    }
    std::memcpy(stl.data() + 80, &count, 4);
    QElapsedTimer clock;
    clock.start();
    s.import("ball.stl", stl);
    REQUIRE(s.code.isEmpty());
    WARN("triangles: " << count << ", import: " << clock.elapsed()
                       << " ms, longest stop of the interface " << s.longestStop << " ms");

    // The hole beside the ball, then dragged through it.
    clock.restart();
    const int step = s.model.addShape(QStringLiteral("cylinder"), true);
    REQUIRE(step >= 0);
    WARN("adding the hole: " << clock.elapsed() << " ms");
    s.model.waitForCalculation();
    s.model.selectStep(step);
    REQUIRE(s.model.beginMove());
    double longestMove = 0.0;
    double longestEvent = 0.0;
    int stops = 0;
    clock.restart();
    for (int i = 0; i < 40; ++i) {
        QElapsedTimer part;
        part.start();
        s.model.moveCurrent({-20.0 + i, 0.0, 10.0});
        longestMove = std::max(longestMove, static_cast<double>(part.nsecsElapsed()) / 1e6);
        QElapsedTimer frame;
        frame.start();
        while (frame.elapsed() < 50) {
            part.restart();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
            const double took = static_cast<double>(part.nsecsElapsed()) / 1e6;
            longestEvent = std::max(longestEvent, took);
            stops += took > 100.0 ? 1 : 0;
        }
    }
    WARN("drag, 40 moves in " << clock.elapsed() << " ms; longest move " << longestMove
                              << " ms; longest stop of the interface " << longestEvent
                              << " ms; stops over 100 ms: " << stops);
    clock.restart();
    s.model.commitChange();
    WARN("letting go: " << clock.elapsed() << " ms");
    clock.restart();
    s.model.waitForCalculation();
    WARN("calculation after it: " << clock.elapsed() << " ms");
    CHECK(s.model.document().bodies().size() == 3);
}
