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

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <numbers>
#include <vector>

#include "fission/analysis/orientation.h"
#include "fission/analysis/printcheck.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/export.h"
#include "fission/io/mesh_import.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"

#include <lib3mf_implicit.hpp>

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

using fission::geo::Point3d;

// The largest value of `away` (the distance to the true surface) on 15 places of every triangle.
template <typename Away>
double worst(const std::vector<std::array<Point3d, 3>>& triangles, const Away& away) {
    double most = 0.0;
    for (const auto& [a, b, c] : triangles) {
        for (int i = 0; i <= 4; ++i) {
            for (int j = 0; i + j <= 4; ++j) {
                const double u = i / 4.0;
                const double v = j / 4.0;
                const double w = 1.0 - u - v;
                most = std::max(
                    most, std::abs(away({a.x * w + b.x * u + c.x * v, a.y * w + b.y * u + c.y * v,
                                         a.z * w + b.z * u + c.z * v})));
            }
        }
    }
    return most;
}

double areaOf(const std::array<Point3d, 3>& t) {
    const Point3d u{t[1].x - t[0].x, t[1].y - t[0].y, t[1].z - t[0].z};
    const Point3d v{t[2].x - t[0].x, t[2].y - t[0].y, t[2].z - t[0].z};
    return 0.5 * std::hypot(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x);
}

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

TEST_CASE("export for games and AR takes the same bodies as STL, and stops when asked",
          "[export-ui][scene]") {
    application();
    Session s;
    REQUIRE(s.model.addShape(QStringLiteral("cylinder"), true) >= 0); // a hole
    REQUIRE(s.model.addShape(QStringLiteral("sphere"), false) >= 0);
    s.model.waitForCalculation();
    QTemporaryDir folder;
    const auto run = [&](const char* format, const char* name) {
        s.code = QStringLiteral("none");
        s.exporter.start(QLatin1String(format), QStringLiteral("normal"), {},
                         QUrl::fromLocalFile(folder.filePath(QLatin1String(name))), {});
        s.waitForAnswer();
        CHECK(s.code == QString());
        return s.bodies;
    };
    const int inStl = run("stl", "a.stl");
    CHECK(inStl == 2);               // the box and the sphere
    CHECK(run("glb", "a") == inStl); // the ending is added
    CHECK(run("usdz", "a.usdz") == inStl);
    QFile glb(folder.filePath(QStringLiteral("a.glb")));
    REQUIRE(glb.open(QIODevice::ReadOnly));
    CHECK(glb.readAll().startsWith("glTF"));
    QFile usdz(folder.filePath(QStringLiteral("a.usdz")));
    REQUIRE(usdz.open(QIODevice::ReadOnly));
    CHECK(usdz.readAll().startsWith("PK"));

    s.code = QStringLiteral("none");
    REQUIRE(s.exporter.start(QStringLiteral("glb"), QStringLiteral("fine"), {},
                             QUrl::fromLocalFile(folder.filePath(QStringLiteral("b.glb"))), {}));
    s.exporter.cancel();
    s.waitForAnswer();
    CHECK(s.code == QStringLiteral("cancelled"));
    CHECK_FALSE(QFile::exists(folder.filePath(QStringLiteral("b.glb"))));

    s.exporter.estimate(QStringLiteral("glb"), QStringLiteral("normal"), 0.01, 5.0, {});
    QElapsedTimer clock;
    clock.start();
    while (s.exporter.estimatedBytes() < 0.0 && clock.elapsed() < 20000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK(s.exporter.estimatedBytes() > 1000.0);
    CHECK_FALSE(s.exporter.estimateExact());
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

namespace {

void waitForEstimate(const ExportController& exporter) {
    QElapsedTimer clock;
    clock.start();
    while (exporter.estimating() && clock.elapsed() < 20000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    REQUIRE_FALSE(exporter.estimating());
}

const fission::render::RenderBody& shownBody(const DocumentModel& model, std::size_t index) {
    return model.scene()->bodies.at(index);
}

} // namespace

TEST_CASE("show triangles: the view has exactly the triangles of the file", "[export][net]") {
    application();
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) == 1);
    session.model.waitForCalculation();
    const auto basic = shownBody(session.model, 1);
    const auto estimate = [&](const QString& format, const QString& quality) {
        session.exporter.estimate(format, quality, 0.01, 5.0, {});
    };

    // Counted first, shown later: the triangles are there already, only the net is made.
    estimate(QStringLiteral("stl"), QStringLiteral("normal"));
    waitForEstimate(session.exporter);
    CHECK(shownBody(session.model, 1).net == nullptr);
    session.exporter.setShowNet(true);
    estimate(QStringLiteral("stl"), QStringLiteral("normal"));
    waitForEstimate(session.exporter);
    const auto net = shownBody(session.model, 1);
    REQUIRE(net.net != nullptr);
    CHECK_FALSE(net.netPale);
    CHECK_FALSE(session.exporter.netTooLarge());
    const auto count = [&] {
        return static_cast<double>(shownBody(session.model, 0).mesh->triangleCount() +
                                   shownBody(session.model, 1).mesh->triangleCount());
    };
    CHECK(count() == session.exporter.estimatedTriangles());
    // Choosing goes on: the numbers of the edges and corners are those of the body.
    CHECK(net.mesh->edges.size() == basic.mesh->edges.size());
    CHECK(net.mesh->corners.size() == basic.mesh->corners.size());

    // The file holds the same triangles, in the same order: 84 bytes, then 50 for each.
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("net.stl"));
    REQUIRE(session.exporter.start(QStringLiteral("stl"), QStringLiteral("normal"), {},
                                   QUrl::fromLocalFile(path), {}));
    session.waitForAnswer();
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QByteArray read = file.readAll();
    const std::vector<char> bytes(read.begin(), read.end());
    std::vector<fission::geo::Point3f> shown = shownBody(session.model, 0).mesh->positions;
    shown.insert(shown.end(), net.mesh->positions.begin(), net.mesh->positions.end());
    REQUIRE(bytes.size() == 84 + 50 * (shown.size() / 3));
    std::size_t different = 0;
    for (std::size_t i = 0; i < shown.size(); ++i) {
        std::array<float, 3> point{};
        std::memcpy(point.data(), bytes.data() + 84 + 50 * (i / 3) + 12 + 12 * (i % 3),
                    sizeof point);
        different += point[0] == shown[i].x && point[1] == shown[i].y && point[2] == shown[i].z
                         ? std::size_t{0}
                         : std::size_t{1};
    }
    CHECK(different == 0);

    // Another file type has the same triangles: the net stays as it is.
    estimate(QStringLiteral("3mf"), QStringLiteral("normal"));
    CHECK_FALSE(shownBody(session.model, 1).netPale);
    waitForEstimate(session.exporter);
    CHECK(shownBody(session.model, 1).net == net.net);

    // Another quality: pale until the new one is there.
    estimate(QStringLiteral("3mf"), QStringLiteral("coarse"));
    CHECK(shownBody(session.model, 1).netPale);
    CHECK(shownBody(session.model, 1).net == net.net);
    waitForEstimate(session.exporter);
    const auto coarse = shownBody(session.model, 1);
    CHECK_FALSE(coarse.netPale);
    CHECK(coarse.meshVersion != net.meshVersion);
    CHECK(coarse.mesh->triangleCount() < net.mesh->triangleCount());
    CHECK(count() == session.exporter.estimatedTriangles());

    // Another shape: the old net is gone at once, the other body keeps its own.
    session.model.setStepValue(1, QStringLiteral("radius"), QStringLiteral("30"));
    session.model.waitForCalculation();
    CHECK(shownBody(session.model, 1).net == nullptr);
    CHECK(shownBody(session.model, 0).net != nullptr);
    estimate(QStringLiteral("3mf"), QStringLiteral("coarse"));
    waitForEstimate(session.exporter);
    CHECK(shownBody(session.model, 1).net != nullptr);

    // Only the chosen body goes into the file, so only that one has a net.
    session.exporter.estimate(QStringLiteral("3mf"), QStringLiteral("coarse"), 0.01, 5.0,
                              {session.model.bodyIdAt(1)});
    waitForEstimate(session.exporter);
    CHECK(shownBody(session.model, 0).net == nullptr);
    CHECK(shownBody(session.model, 1).net != nullptr);

    session.exporter.setShowNet(false);
    CHECK(shownBody(session.model, 1).net == nullptr);
    CHECK(session.exporter.estimatedTriangles() > 0);
}

TEST_CASE("show triangles: closing the page stops the work", "[export][net]") {
    application();
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) == 1);
    session.model.waitForCalculation();
    session.exporter.setShowNet(true);
    session.exporter.estimate(QStringLiteral("stl"), QStringLiteral("fine"), 0.01, 5.0, {});
    CHECK(session.exporter.estimating());
    session.exporter.setShowNet(false);
    session.exporter.stopEstimate();
    CHECK_FALSE(session.exporter.estimating());
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 500) { // nothing arrives afterwards
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK(session.exporter.estimatedTriangles() < 0);
    CHECK(shownBody(session.model, 1).net == nullptr);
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

TEST_CASE("the file of a ball keeps to the promised distance, and the card tells its size",
          "[export][export-ui]") {
    application();
    Session session;
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const int step = session.model.addShape(QStringLiteral("sphere"), false);
    REQUIRE(step == 1);
    session.model.setStepValue(step, QStringLiteral("radius"), QStringLiteral("20"));
    session.model.waitForCalculation();
    const QStringList only{session.model.bodyOfStep(step)};
    const QString file = folder.filePath(QStringLiteral("ball.stl"));
    REQUIRE(session.exporter.start(QStringLiteral("stl"), QStringLiteral("normal"), only,
                                   QUrl::fromLocalFile(file), {}));
    session.waitForAnswer();
    REQUIRE(session.code == QString());

    QFile written(file);
    REQUIRE(written.open(QIODevice::ReadOnly));
    const QByteArray bytes = written.readAll();
    const auto meshes = fission::geo::mesh::makeMeshKernel();
    const fission::io::MeshFile back = fission::io::importMeshFile(
        {bytes.begin(), bytes.end()}, fission::io::MeshFormat::stl, *meshes);
    REQUIRE(back.parts.size() == 1);
    CHECK(back.repairs.closedGaps == 0);
    const fission::geo::TriangleSoup& soup = back.parts.front().soup;
    std::vector<std::array<Point3d, 3>> triangles;
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        triangles.push_back({soup.positions[soup.indices[t]], soup.positions[soup.indices[t + 1]],
                             soup.positions[soup.indices[t + 2]]});
    }
    const fission::geo::Bounds round =
        session.model.exportBodies(only).front().bounds(*session.kernel);
    const Point3d middle{0.5 * (round.min.x + round.max.x), 0.5 * (round.min.y + round.max.y),
                         0.5 * (round.min.z + round.max.z)};
    CHECK(worst(triangles, [&](const Point3d& p) {
              return std::hypot(p.x - middle.x, p.y - middle.y, p.z - middle.z) - 20.0;
          }) <= 0.01 + 1e-5); // the file has single precision

    session.exporter.estimate(QStringLiteral("stl"), QStringLiteral("normal"), 0.01, 5.0, only);
    QElapsedTimer clock;
    clock.start();
    while (session.exporter.estimating() && clock.elapsed() < 20000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK(session.exporter.estimatedBytes() == static_cast<double>(bytes.size()));
}

TEST_CASE("the faces of a rounded box keep their colours in the 3MF",
          "[export][export-ui][colour]") {
    application();
    Session session;
    for (const char* side : {"width", "depth", "height"}) {
        session.model.setStepValue(0, QString::fromLatin1(side), QStringLiteral("60"));
    }
    session.model.waitForCalculation();
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString box = session.model.bodyOfStep(0);
    QVariantList edges;
    for (int i = 1; i <= 12; ++i) {
        edges << i;
    }
    const QString body = session.model.blendEdges(box, edges, QStringLiteral("fillet"));
    REQUIRE_FALSE(body.isEmpty());
    session.model.setStepValue(1, QStringLiteral("radius"), QStringLiteral("20"));
    session.model.waitForCalculation();
    const auto bodies = session.model.exportBodies({body});
    REQUIRE(bodies.size() == 1);

    // On every flat face and every rounded edge a colour of its own; the corners stay as they are.
    // `beyond`: which sides of the box a place is on; a rounded edge is on two of them.
    const fission::geo::Bounds round = bodies.front().bounds(*session.kernel);
    const Point3d middle{0.5 * (round.min.x + round.max.x), 0.5 * (round.min.y + round.max.y),
                         0.5 * (round.min.z + round.max.z)};
    const auto beyond = [&](const Point3d& p) {
        const std::array<double, 3> d{p.x - middle.x, p.y - middle.y, p.z - middle.z};
        std::array<int, 3> side{};
        for (std::size_t i = 0; i < 3; ++i) {
            side[i] = d[i] > 10.0 ? 1 : d[i] < -10.0 ? -1 : 0;
        }
        return side;
    };
    const auto sides = [](const std::array<int, 3>& side) {
        return std::abs(side[0]) + std::abs(side[1]) + std::abs(side[2]);
    };
    const fission::geo::TriangleMesh shown = session.kernel->tessellate(bodies.front().solid, {});
    std::map<std::array<int, 3>, int> colors; // place -> red value
    std::uint32_t last = 0;
    for (std::size_t t = 0; t < shown.faceIds.size(); ++t) {
        if (shown.faceIds[t] == last) {
            continue;
        }
        last = shown.faceIds[t];
        Point3d p{};
        for (std::size_t k = 0; k < 3; ++k) {
            const auto& corner = shown.positions[shown.indices[3 * t + k]];
            p = {p.x + corner.x / 3.0, p.y + corner.y / 3.0, p.z + corner.z / 3.0};
        }
        const auto place = beyond(p);
        if (sides(place) > 2) {
            continue;
        }
        const int red = 100 + 5 * static_cast<int>(colors.size());
        REQUIRE(session.model.setFaceColor(
            body, static_cast<int>(last),
            QStringLiteral("#%1ff01").arg(red, 2, 16, QLatin1Char('0'))));
        REQUIRE(colors.emplace(place, red).second);
    }
    REQUIRE(colors.size() == 18);

    const QString file = folder.filePath(QStringLiteral("box.3mf"));
    REQUIRE(session.exporter.start(QStringLiteral("3mf"), QStringLiteral("normal"), {body},
                                   QUrl::fromLocalFile(file), {}));
    session.waitForAnswer();
    REQUIRE(session.code == QString());

    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    const auto model = wrapper->CreateModel();
    model->QueryReader("3mf")->ReadFromFile(file.toStdString());
    const auto objects = model->GetMeshObjects();
    REQUIRE(objects->Count() == 1);
    REQUIRE(objects->MoveNext());
    const auto object = objects->GetCurrentMeshObject();
    std::vector<std::array<Point3d, 3>> triangles;
    std::map<int, double> areas; // red value -> area in the file
    int wrong = 0;
    for (Lib3MF_uint32 i = 0; i < object->GetTriangleCount(); ++i) {
        const Lib3MF::sTriangle triangle = object->GetTriangle(i);
        std::array<Point3d, 3> at{};
        for (std::size_t k = 0; k < 3; ++k) {
            const Lib3MF::sPosition p = object->GetVertex(triangle.m_Indices[k]);
            at[k] = {p.m_Coordinates[0], p.m_Coordinates[1], p.m_Coordinates[2]};
        }
        triangles.push_back(at);
        Lib3MF::sTriangleProperties properties{};
        object->GetTriangleProperties(i, properties);
        const auto color = model->GetBaseMaterialGroupByID(properties.m_ResourceID)
                               ->GetDisplayColor(properties.m_PropertyIDs[0]);
        const auto place =
            beyond({(at[0].x + at[1].x + at[2].x) / 3.0, (at[0].y + at[1].y + at[2].y) / 3.0,
                    (at[0].z + at[1].z + at[2].z) / 3.0});
        const auto expected = colors.find(place);
        const bool own = color.m_Green == 255 && color.m_Blue == 1;
        if (own != (expected != colors.end()) || (own && color.m_Red != expected->second)) {
            ++wrong;
        }
        if (own) {
            areas[color.m_Red] += areaOf(at);
        }
    }
    CHECK(wrong == 0);
    for (const auto& [place, red] : colors) { // every coloured face is there as a whole
        const double area = sides(place) == 1 ? 20.0 * 20.0 : 0.5 * std::numbers::pi * 20.0 * 20.0;
        CHECK(std::abs(areas[red] - area) < 0.5);
    }
    // The rounded corners are curved both ways: the file is as true there as anywhere.
    CHECK(worst(triangles, [&](const Point3d& p) {
              const std::array<double, 3> d{std::abs(p.x - middle.x) - 10.0,
                                            std::abs(p.y - middle.y) - 10.0,
                                            std::abs(p.z - middle.z) - 10.0};
              return std::hypot(std::max(d[0], 0.0), std::max(d[1], 0.0), std::max(d[2], 0.0)) -
                     20.0;
          }) <= 0.01 + 1e-5);
}

// How long the triangles of an export take, and the checks on them. Not part of the normal run.
TEST_CASE("export: times for large bodies", "[.time][export-ui]") {
    using Clock = std::chrono::steady_clock;
    using fission::io::ExportQuality;
    const auto kernel = fission::geo::occt::makeKernel();
    const auto ms = [](Clock::time_point from) {
        return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
    };
    for (const double radius : {20.0, 60.0, 100.0}) {
        const fission::geo::Solid ball =
            kernel->makePrimitive(fission::geo::SphereSpec{radius}, {}).solid;
        for (const auto quality : {ExportQuality::normal, ExportQuality::fine}) {
            const auto params = fission::io::exportTessellation(quality);
            for (const bool close : {false, true}) {
                auto start = Clock::now();
                fission::geo::TriangleMesh mesh;
                if (close) {
                    const auto soup = kernel->faceTriangles(ball, params, mesh.faceIds);
                    mesh.indices = soup.indices;
                    for (const Point3d& p : soup.positions) {
                        mesh.positions.push_back({static_cast<float>(p.x), static_cast<float>(p.y),
                                                  static_cast<float>(p.z)});
                    }
                } else {
                    mesh = kernel->tessellate(ball, params);
                }
                const double made = ms(start);
                start = Clock::now();
                const auto report = fission::analysis::checkPrintability(mesh, {});
                const double checked = ms(start);
                start = Clock::now();
                const auto turned = fission::analysis::suggestOrientations(mesh, {});
                std::printf("ball %3.0f %-6s %-9s %8zu triangles %6.0f ms, print check %6.0f ms "
                            "(%zu findings), orientation %6.0f ms\n",
                            radius, quality == ExportQuality::fine ? "fine" : "normal",
                            close ? "true" : "displayed", mesh.triangleCount(), made, checked,
                            report ? report->findings.size() : 0, ms(start));
                CHECK(turned.has_value());
            }
        }
    }
}
