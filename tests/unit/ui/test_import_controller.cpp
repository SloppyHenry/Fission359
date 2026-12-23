// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Import and the new export formats from the interface (AP-2.13): background work, results as
// codes, one step of the history, nothing changed when a file cannot be used.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

#include <cmath>
#include <memory>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/render/scene.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"
#include "fission/ui/import_controller.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::ExportController;
using fission::ui::ImportController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

QString fixture(const char* name) {
    return QStringLiteral(FISSION_TEST_FIXTURES_DIR "/step/") + QString::fromUtf8(name);
}

struct Session {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    ImportController importer{&model, kernel};
    ExportController exporter{&model, kernel};
    QString code = QStringLiteral("none");
    QString fileName;
    int bodies = -1;
    QVariantMap notes;
    QString exportCode = QStringLiteral("none");

    Session() {
        QObject::connect(&importer, &ImportController::finished, &importer,
                         [this](const QString& result, const QString& name, int count,
                                const QVariantMap& details) {
                             code = result;
                             fileName = name;
                             bodies = count;
                             notes = details;
                         });
        QObject::connect(
            &exporter, &ExportController::finished, &exporter,
            [this](const QString& result, const QString&, int) { exportCode = result; });
    }

    // Waits until the answer in `what` is there (it starts as "none").
    void waitFor(const QString& what) {
        QElapsedTimer clock;
        clock.start();
        while (what == QLatin1String("none") && clock.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
    }
    bool import(const char* file) {
        code = QStringLiteral("none");
        const bool started = importer.importFrom(QUrl::fromLocalFile(fixture(file)));
        if (started) {
            waitFor(code);
            model.waitForCalculation();
        }
        return started;
    }
    int steps() const { return static_cast<int>(model.document().features().size()); }
};

} // namespace

TEST_CASE("import: a STEP file becomes a body with its name and colour", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("block-with-hole.step"));
    CHECK(session.code.isEmpty());
    CHECK(session.bodies == 1);
    CHECK(session.fileName == QStringLiteral("block-with-hole.step"));
    CHECK(session.steps() == 1);
    CHECK_FALSE(session.notes.value(QStringLiteral("assembly")).toBool());
    CHECK_FALSE(session.notes.value(QStringLiteral("unitAssumed")).toBool());
    CHECK(session.notes.value(QStringLiteral("repaired")).toInt() == 0);
    REQUIRE(session.model.document().bodies().size() == 1);
    CHECK(session.model.document().bodies().front().name == "Block with hole");
    CHECK(session.model.document().bodies().front().color.red >= 203);
    CHECK_FALSE(session.importer.importing());
}

TEST_CASE("import: an assembly comes in flat and says so", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("assembly-two-parts.step"));
    CHECK(session.code.isEmpty());
    CHECK(session.bodies == 2);
    CHECK(session.steps() == 2);
    CHECK(session.notes.value(QStringLiteral("assembly")).toBool());
}

TEST_CASE("import: one step of the history for the whole file", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("assembly-two-parts.step"));
    REQUIRE(session.model.canUndo());
    REQUIRE(session.model.undo());
    CHECK(session.steps() == 0);
    CHECK(session.model.document().assets().empty());
    CHECK_FALSE(session.model.canUndo());
    REQUIRE(session.model.redo());
    CHECK(session.steps() == 2);
    CHECK(session.model.document().assets().size() == 1);
}

TEST_CASE("import: files that cannot be used leave the project as it was", "[import-ui]") {
    application();
    QTemporaryDir folder;
    Session session;

    SECTION("a kind of file that is not known") {
        CHECK_FALSE(session.importer.importFrom(QUrl::fromLocalFile(folder.filePath("a.blend"))));
        CHECK(session.code == QStringLiteral("unsupported"));
    }
    SECTION("a file that is not there") {
        REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(folder.filePath("gone.step"))));
        session.waitFor(session.code);
        CHECK(session.code == QStringLiteral("cannotRead"));
    }
    SECTION("a file with the right ending and the wrong content") {
        QFile broken(folder.filePath("broken.step"));
        REQUIRE(broken.open(QIODevice::WriteOnly));
        broken.write("this is not a STEP file");
        broken.close();
        REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(broken.fileName())));
        session.waitFor(session.code);
        CHECK(session.code == QStringLiteral("unreadable"));
    }
    SECTION("a file without a solid body") {
        REQUIRE(session.import("sheet-only.step"));
        CHECK(session.code == QStringLiteral("empty"));
    }
    CHECK(session.steps() == 0);
    CHECK(session.model.document().assets().empty());
    CHECK_FALSE(session.model.canUndo());
    CHECK_FALSE(session.importer.importing());
}

TEST_CASE("import: an IGES file works, and the ending may be wrong", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("block-with-hole.iges"));
    CHECK(session.code.isEmpty());
    CHECK(session.bodies == 1);
    CHECK(session.importer.canImport(QUrl::fromLocalFile("/x/part.IGS")));
    CHECK(session.importer.canImport(QUrl::fromLocalFile("/x/part.STP")));
    CHECK_FALSE(session.importer.canImport(QUrl::fromLocalFile("/x/part.stl")));
}

TEST_CASE("import: surfaces that close up come in as a body and say so", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("block-faces-only.iges"));
    CHECK(session.code.isEmpty());
    CHECK(session.bodies == 1);
    CHECK(session.notes.value(QStringLiteral("joined")).toInt() == 1);
    CHECK(session.notes.value(QStringLiteral("repaired")).toInt() == 0);
}

TEST_CASE("import: 'it was inches' makes the whole file larger, in one step", "[import-ui]") {
    application();
    Session session;
    REQUIRE(session.import("block-with-hole.step"));
    const QString asset = session.notes.value(QStringLiteral("asset")).toString();
    REQUIRE_FALSE(asset.isEmpty());
    const int before = session.model.historyPosition();
    REQUIRE(session.importer.setInches(asset));
    session.model.waitForCalculation();
    CHECK(session.model.historyPosition() == before + 1);
    CHECK(session.model.document().features().front().params.at("unitFactor").expression ==
          "25.400000");
    CHECK_FALSE(session.importer.setInches(QStringLiteral("no-such-file.step")));
    REQUIRE(session.model.undo());
    CHECK(session.model.document().features().front().params.at("unitFactor").expression == "1");
}

TEST_CASE("export: OBJ and STEP files are written", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    session.model.addDemoBox();
    session.model.waitForCalculation();
    for (const char* format : {"obj", "step"}) {
        session.exportCode = QStringLiteral("none");
        const QString file = folder.filePath(QStringLiteral("out"));
        REQUIRE(session.exporter.start(QString::fromLatin1(format), QStringLiteral("normal"), {},
                                       QUrl::fromLocalFile(file), {}));
        session.waitFor(session.exportCode);
        CHECK(session.exportCode.isEmpty());
        CHECK(QFile::exists(file + QLatin1Char('.') + QString::fromLatin1(format)));
    }
    CHECK(QFile::exists(folder.filePath(QStringLiteral("out.mtl"))));
}

TEST_CASE("export: the outline of a flat face, and a refusal for a round one", "[export-ui]") {
    application();
    QTemporaryDir folder;
    Session session;
    session.model.addDemoBox();
    REQUIRE(session.model.addShape(QStringLiteral("cylinder"), false) >= 0);
    session.model.waitForCalculation();
    const QString box = session.model.bodyIdAt(0);
    const QString cylinder = session.model.bodyIdAt(1);

    const auto run = [&](const QString& format, const QString& body, int face,
                         const QString& name) {
        session.exportCode = QStringLiteral("none");
        REQUIRE(session.exporter.startOutline(format, body, face,
                                              QUrl::fromLocalFile(folder.filePath(name))));
        session.waitFor(session.exportCode);
    };
    // Face 1 of a box is flat; a cylinder's side is the face that is not.
    run(QStringLiteral("svg"), box, 1, QStringLiteral("face"));
    CHECK(session.exportCode.isEmpty());
    CHECK(QFile::exists(folder.filePath(QStringLiteral("face.svg"))));
    run(QStringLiteral("dxf"), box, 1, QStringLiteral("face"));
    CHECK(session.exportCode.isEmpty());
    CHECK(QFile::exists(folder.filePath(QStringLiteral("face.dxf"))));

    bool refused = false;
    for (int face = 1; face <= 3 && !refused; ++face) {
        run(QStringLiteral("svg"), cylinder, face, QStringLiteral("round%1").arg(face));
        refused = session.exportCode == QStringLiteral("notFlat");
    }
    CHECK(refused);
    CHECK_FALSE(session.exporter.startOutline(QStringLiteral("svg"), box, 0,
                                              QUrl::fromLocalFile(folder.filePath("no.svg"))));
    CHECK(session.exportCode == QStringLiteral("nothing"));
}

TEST_CASE("import: an SVG becomes a sketch at the chosen width, in one step", "[import-ui][svg]") {
    application();
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("circle.svg"));
    {
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns='http://www.w3.org/2000/svg' width='50mm' height='50mm' "
                   "viewBox='0 0 50 50'><circle cx='25' cy='25' r='25'/></svg>");
    }
    Session session;
    double naturalWidth = 0.0;
    QObject::connect(&session.importer, &ImportController::svgReady, &session.importer,
                     [&](const QString&, double width, double) { naturalWidth = width; });
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    CHECK(naturalWidth == Approx(50.0).margin(0.1));
    CHECK(session.steps() == 0); // nothing changes before the person says "Import"

    REQUIRE(session.importer.importSvg(80.0));
    CHECK(session.code.isEmpty());
    REQUIRE(session.steps() == 1);
    const auto& step = session.model.document().features().front();
    CHECK(step.type == "sketch");
    REQUIRE(step.sketch.has_value());
    REQUIRE(step.sketch->elements.size() == 1);
    const auto& circle = step.sketch->elements.front();
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(40.0).margin(0.05));
    CHECK(session.model.document().usedAssetNames().size() == 1);

    REQUIRE(session.model.undo());
    CHECK(session.steps() == 0);
    CHECK(session.model.document().assets().empty());
    REQUIRE(session.model.redo());
    CHECK(session.steps() == 1);
}

TEST_CASE("import: a broken SVG changes nothing", "[import-ui][svg]") {
    application();
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("broken.svg"));
    {
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("this is not a drawing");
    }
    Session session;
    session.importer.importFrom(QUrl::fromLocalFile(path));
    CHECK(session.code == QStringLiteral("unreadable"));
    CHECK(session.steps() == 0);
    CHECK_FALSE(session.importer.importSvg(10.0));
}

TEST_CASE("import: a DXF becomes a sketch at the chosen width, in one step", "[import-ui][dxf]") {
    application();
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("square.dxf"));
    {
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("0\nSECTION\n2\nENTITIES\n0\nCIRCLE\n10\n0\n20\n0\n40\n10\n0\nENDSEC\n0\nEOF\n");
    }
    Session session;
    double naturalWidth = 0.0;
    QObject::connect(&session.importer, &ImportController::svgReady, &session.importer,
                     [&](const QString&, double width, double) { naturalWidth = width; });
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    CHECK(naturalWidth == Approx(20.0).margin(0.05));
    REQUIRE(session.importer.importSvg(50.0));
    REQUIRE(session.steps() == 1);
    const auto& circle = session.model.document().features().front().sketch->elements.front();
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(25.0).margin(0.05));
    REQUIRE(session.model.undo());
    CHECK(session.steps() == 0);
    CHECK(session.model.document().assets().empty());
}

TEST_CASE("import: a picture is traced into outlines, in one step", "[import-ui][trace]") {
    application();
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString path = folder.filePath(QStringLiteral("dot.png"));
    {
        QImage picture(240, 240, QImage::Format_RGB32);
        picture.fill(Qt::white);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(Qt::black);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(120, 120), 70, 70);
        painter.end();
        REQUIRE(picture.save(path));
    }
    Session session;
    int otsu = 0;
    QObject::connect(&session.importer, &ImportController::imageReady, &session.importer,
                     [&](const QString&, int, int, int threshold, bool) { otsu = threshold; });
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    CHECK(otsu > 1);
    CHECK(otsu < 255);
    const QVariantMap live = session.importer.traceOutline(otsu, false, false);
    CHECK(live.value(QStringLiteral("ok")).toBool());
    CHECK(live.value(QStringLiteral("count")).toInt() == 1);
    CHECK(session.steps() == 0); // the live outline changes nothing

    REQUIRE(session.importer.importImage(80.0, otsu, false, false));
    REQUIRE(session.steps() == 1);
    const auto& circle = session.model.document().features().front().sketch->elements.front();
    CHECK(circle.kind == fission::core::SketchElementKind::circle);
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(40.0).margin(0.5));
    REQUIRE(session.model.undo());
    CHECK(session.steps() == 0);
    CHECK(session.model.document().assets().empty());
}

TEST_CASE("import: a blank picture traces to nothing and changes nothing", "[import-ui][trace]") {
    application();
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("blank.png"));
    {
        QImage picture(100, 100, QImage::Format_RGB32);
        picture.fill(Qt::white);
        REQUIRE(picture.save(path));
    }
    Session session;
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    CHECK_FALSE(session.importer.importImage(50.0, -1, false, false));
    CHECK(session.code == QStringLiteral("nothingTraced"));
    CHECK(session.steps() == 0);
}

namespace {

struct PictureSession {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    std::shared_ptr<const fission::geo::MeshKernel> meshKernel =
        fission::geo::mesh::makeMeshKernel();
    DocumentModel model{kernel, nullptr, nullptr, meshKernel};
    ImportController importer{&model, kernel};
    QString code = QStringLiteral("none");
    QVariantMap notes;

    PictureSession() {
        QObject::connect(
            &importer, &ImportController::finished, &importer,
            [this](const QString& result, const QString&, int, const QVariantMap& details) {
                code = result;
                notes = details;
            });
    }
    // As the card does it: read the picture, then make a relief of it.
    bool relief(const QString& path, const char* use, const char* shape, double size) {
        code = QStringLiteral("none");
        if (!importer.importFrom(QUrl::fromLocalFile(path)) ||
            !importer.importRelief(QString::fromLatin1(use), QString::fromLatin1(shape), size)) {
            return false;
        }
        QElapsedTimer clock;
        clock.start();
        while (code == QLatin1String("none") && clock.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        }
        model.waitForCalculation();
        return code.isEmpty();
    }
    std::string expression(const char* name) const {
        return model.document().features().back().params.at(name).expression;
    }
    std::string state() const {
        return model.recipe()
            .back()
            .toMap()
            .value(QStringLiteral("state"))
            .toString()
            .toStdString();
    }
};

QString pictureFile(const QTemporaryDir& folder, const char* name, int width, int height) {
    QImage picture(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int grey = 255 * x / width;
            picture.setPixel(x, y, qRgb(grey, grey, grey));
        }
    }
    const QString path = folder.filePath(QString::fromLatin1(name));
    return picture.save(path) ? path : QString();
}

} // namespace

TEST_CASE("import: a picture becomes finished cookie cutters, in one step", "[import-ui][cutter]") {
    application();
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("cookies.png"));
    {
        // A ring drawn with a pen, with an eye in it, and a dot beside it: two cookies.
        QImage picture(400, 300, QImage::Format_RGB32);
        picture.fill(Qt::white);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::black, 10));
        painter.drawEllipse(QPointF(140, 150), 110, 110);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawEllipse(QPointF(140, 150), 20, 20);
        painter.drawEllipse(QPointF(330, 150), 45, 45);
        painter.end();
        REQUIRE(picture.save(path));
    }
    PictureSession session;
    int otsu = 0;
    QObject::connect(&session.importer, &ImportController::imageReady, &session.importer,
                     [&](const QString&, int, int, int threshold, bool) { otsu = threshold; });
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    REQUIRE(session.importer.importCutter(100.0, otsu, false, false));
    CHECK(session.code.isEmpty());
    REQUIRE(session.model.document().features().size() ==
            3); // the drawing and two cutters; the eye belongs to the first
    session.model.waitForCalculation();
    const QVariantList recipe = session.model.recipe();
    for (const QVariant& entry : recipe) {
        CHECK_FALSE(entry.toMap().contains("problem"));
    }
    CHECK(session.notes["cutters"].toInt() == 2);
    CHECK(session.notes["left"].toInt() == 0);
    CHECK(recipe.at(1).toMap()["type"].toString() == "cookieCutter");
    CHECK(session.model.document().bodies().size() == 2);
    REQUIRE(session.model.undo());
    CHECK(session.model.document().features().size() == 0);
    CHECK(session.model.document().assets().empty());
}

TEST_CASE("import: a picture becomes a lithophane with printable thicknesses, in one step",
          "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(session.relief(pictureFile(folder, "photo.png", 120, 90), "lithophane", "flat", 60.0));
    const auto& step = session.model.document().features().front();
    CHECK(step.type == "heightmap");
    CHECK(step.texts.at("asset") == "photo.png");
    CHECK(step.texts.at("invert") == "true");
    CHECK(step.texts.at("use") == "lithophane");
    CHECK(session.expression("minThickness") == "0.8");
    CHECK(session.expression("maxThickness") == "3.2");
    CHECK(session.expression("pointSpacing") == "0.2");
    CHECK(session.state() == "ok");
    const QString body = session.notes.value(QStringLiteral("body")).toString();
    const auto box = session.model.bodyBounds(body);
    REQUIRE(box.has_value());
    CHECK(box->max.x - box->min.x == Approx(60.0));
    CHECK(box->max.y - box->min.y == Approx(54.0 * 0.75 + 6.0)); // the frame is 3 mm wide

    REQUIRE(session.model.undo());
    CHECK(session.model.document().features().empty());
    CHECK(session.model.document().assets().empty());
    CHECK_FALSE(session.model.canUndo());
}

TEST_CASE("import: a relief that is bent gets a radius that works", "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(session.relief(pictureFile(folder, "tall.png", 60, 180), "relief", "sphere", 100.0));
    CHECK(session.state() == "ok");
    CHECK(session.expression("minThickness") == "0");
    CHECK(session.model.document().features().front().texts.at("invert") == "false");

    // The same when the shape is changed later: one step of the history.
    PictureSession other;
    REQUIRE(other.relief(pictureFile(folder, "wide.png", 180, 60), "relief", "flat", 400.0));
    REQUIRE(other.model.setReliefWord(0, QStringLiteral("shape"), QStringLiteral("curved")));
    other.model.waitForCalculation();
    CHECK(other.state() == "ok");
    CHECK(other.expression("radius") != "40");
    REQUIRE(other.model.undo());
    CHECK(other.expression("radius") == "40");
    CHECK(other.model.document().features().front().texts.at("shape") == "flat");
}

TEST_CASE("import: a cylinder takes the diameter inside", "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(
        session.relief(pictureFile(folder, "lamp.png", 200, 40), "lithophane", "cylinder", 80.0));
    CHECK(session.expression("radius") == "40");
    CHECK(session.state() == "ok");
    CHECK_FALSE(session.importer.importRelief(QStringLiteral("relief"), QStringLiteral("flat"),
                                              50.0)); // no picture is waiting any more
}

TEST_CASE("import: a picture goes onto a face of a body, in one step", "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(session.model.addShape(QStringLiteral("box"), false) >= 0);
    session.model.waitForCalculation();
    const QString box = session.model.bodyIdAt(0);
    int top = 0;
    int wall = 0;
    for (int face = 1; face <= 6; ++face) {
        const QVariantMap anchor = session.model.faceAnchor(box, face);
        if (anchor.value(QStringLiteral("dz")).toDouble() > 0.9) {
            top = face;
        } else if (anchor.value(QStringLiteral("dx")).toDouble() > 0.9) {
            wall = face;
        }
    }
    REQUIRE(top > 0);
    REQUIRE(wall > 0);
    const QVariantMap room = session.model.reliefRoom(box, wall);
    REQUIRE(room.value(QStringLiteral("ok")).toBool());
    const auto size = session.model.bodyBounds(box);
    REQUIRE(size.has_value());
    CHECK(room.value(QStringLiteral("height")).toDouble() == Approx(size->max.z - size->min.z));
    CHECK_FALSE(session.model.reliefRoom(box, 99).value(QStringLiteral("ok")).toBool());

    const QString path = pictureFile(folder, "coat.png", 120, 60);
    session.code = QStringLiteral("none");
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(path)));
    REQUIRE(session.importer.importFaceRelief(box, wall, QStringLiteral("raised"), 10.0));
    QElapsedTimer clock;
    clock.start();
    while (session.code == QLatin1String("none") && clock.elapsed() < 30000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    session.model.waitForCalculation();
    REQUIRE(session.code.isEmpty());
    CHECK(session.state() == "ok");
    const auto& step = session.model.document().features().back();
    CHECK(step.texts.at("side") == "raised");
    CHECK_FALSE(step.params.contains("x")); // it has no place of its own: it moves with the body
    const QString made = session.notes.value(QStringLiteral("body")).toString();
    const auto after = session.model.bodyBounds(made);
    REQUIRE(after.has_value());
    CHECK(after->max.x == Approx(size->max.x + 1.0).margin(0.02));
    CHECK(after->max.z == Approx(size->max.z));

    // The dots stand on the face and follow it.
    session.model.selectStep(1);
    const auto dot = [&session](const char* name) {
        for (const QVariant& entry : session.model.stepHandles()) {
            if (entry.toMap().value(QStringLiteral("parameter")).toString() ==
                QLatin1String(name)) {
                return entry.toMap();
            }
        }
        return QVariantMap();
    };
    CHECK(dot("maxThickness").value(QStringLiteral("x")).toDouble() == Approx(size->max.x + 1.0));
    CHECK(dot("maxThickness").value(QStringLiteral("dx")).toDouble() == Approx(1.0));
    CHECK(dot("width").value(QStringLiteral("value")).toDouble() == Approx(10.0));
    // Upright: the width runs level.
    CHECK(dot("width").value(QStringLiteral("dz")).toDouble() == Approx(0.0).margin(1e-9));
    CHECK_FALSE(dot("u").isEmpty());
    CHECK_FALSE(dot("v").isEmpty());
    const auto names = [&session] {
        QStringList list;
        for (const QVariant& entry : session.model.stepValues()) {
            if (entry.toMap().value(QStringLiteral("group")).toString() !=
                QLatin1String("hidden")) {
                list.push_back(entry.toMap().value(QStringLiteral("name")).toString());
            }
        }
        return list;
    };
    CHECK(names().contains(QStringLiteral("minThickness")));
    CHECK_FALSE(names().contains(QStringLiteral("x")));
    CHECK_FALSE(names().contains(QStringLiteral("radius")));
    REQUIRE(session.model.setReliefWord(1, QStringLiteral("side"), QStringLiteral("engraved")));
    session.model.waitForCalculation();
    CHECK(session.state() == "ok");
    CHECK_FALSE(names().contains(QStringLiteral("minThickness")));
    REQUIRE(session.model.undo());
    REQUIRE(session.model.undo());
    CHECK(session.model.document().features().size() == 1);
    CHECK(session.model.document().assets().empty());
}

TEST_CASE("import: very big pictures are made smaller, other types become PNG",
          "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(session.relief(pictureFile(folder, "big.bmp", 3000, 300), "relief", "flat", 50.0));
    CHECK(session.state() == "ok");
    CHECK(session.model.document().features().front().texts.at("asset") == "big.png");
}

TEST_CASE("import: a relief is coarse only while a value is dragged", "[import-ui][heightmap]") {
    application();
    QTemporaryDir folder;
    PictureSession session;
    REQUIRE(session.relief(pictureFile(folder, "photo.png", 120, 90), "lithophane", "flat", 60.0));
    const auto triangles = [&session] {
        session.model.waitForCalculation();
        REQUIRE(session.model.scene()->bodies.size() == 1);
        return session.model.scene()->bodies.front().mesh->triangleCount();
    };
    const auto before = triangles();
    session.model.beginChange(QStringLiteral("contrast"));
    REQUIRE(session.model.setStepValue(0, QStringLiteral("contrast"), QStringLiteral("1.5")));
    const auto during = triangles();
    session.model.commitChange();
    const auto after = triangles();
    CHECK(during < before / 3);
    CHECK(after == before);
    CHECK(session.expression("contrast") == "1.5");
    REQUIRE(session.model.undo());
    CHECK(triangles() == before);
    CHECK(session.expression("contrast") == "1");

    // Given up: full again, and nothing changed.
    session.model.beginChange(QStringLiteral("contrast"));
    REQUIRE(session.model.setStepValue(0, QStringLiteral("contrast"), QStringLiteral("2")));
    session.model.cancelChange();
    CHECK(triangles() == before);
    CHECK(session.expression("contrast") == "1");
}

TEST_CASE("an SVG file becomes a logo on a face, or the reason is said", "[ui][import][emboss]") {
    application();
    Session session;
    REQUIRE(session.model.addShape(QStringLiteral("box"), false) == 0);
    session.model.waitForCalculation();
    const QString body = session.model.bodyOfStep(0);
    int top = 0;
    for (const auto& face : session.model.result()->bodies.begin()->second.faces) {
        top = face.name.ends_with("/top") ? static_cast<int>(face.faceId) : top;
    }
    const QString badge = QStringLiteral(FISSION_TEST_FIXTURES_DIR "/drawings/badge.svg");
    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(badge)));
    REQUIRE(session.importer.importLogo(body, top, {}));
    CHECK(session.code.isEmpty());
    CHECK(session.notes.value("logo").toBool());
    session.model.waitForCalculation();
    REQUIRE(session.steps() == 2);
    const QVariantMap step = session.model.recipe().at(1).toMap();
    CHECK(step.value("state").toString() == "ok");
    CHECK(step.value("texts").toMap().value("asset").toString() == "badge.svg");
    CHECK(step.value("hint").toMap().value("logo").toBool());
    CHECK(step.value("hint").toMap().value("numbers").toMap().value("leftOut").toInt() == 1);
    CHECK(session.model.document().assets().contains("badge.svg"));
    CHECK(session.model.nextUndo().value("key").toString() == "embossLogo");

    // Another file: one step back, width and place stay; one that is no logo changes nothing.
    const QTemporaryDir folder;
    const auto write = [&folder](const char* name, const char* shapes) {
        QFile file(folder.filePath(name));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns='http://www.w3.org/2000/svg'>");
        file.write(shapes);
        file.write("</svg>");
        return QUrl::fromLocalFile(folder.filePath(name));
    };
    const QString stepId = step.value("id").toString();
    const auto word = [&] {
        return session.model.recipe().at(1).toMap().value("texts").toMap().value("asset");
    };
    const auto width = [&] {
        return session.model.document().features().back().params.at("size").expression;
    };
    const std::string wide = width();
    REQUIRE(session.importer.importFrom(write("bar.svg", "<rect width='40' height='10'/>")));
    REQUIRE(session.importer.replaceLogo(stepId));
    session.model.waitForCalculation();
    CHECK(session.notes.value("logoReplaced").toBool());
    CHECK(word().toString() == "bar.svg");
    CHECK(width() == wide);
    CHECK(session.model.recipe().at(1).toMap().value("state").toString() == "ok");
    CHECK(session.model.document().assets().size() == 1); // the old file is gone
    REQUIRE(session.importer.importFrom(
        write("line.svg", "<path d='M0 0H9' stroke='red' fill='none'/>")));
    CHECK_FALSE(session.importer.replaceLogo(stepId));
    CHECK(session.code == "logoEmpty");
    CHECK(word().toString() == "bar.svg");
    REQUIRE(session.model.undo());
    session.model.waitForCalculation();
    CHECK(word().toString() == "badge.svg");
    CHECK(session.model.document().assets().size() == 1);
    REQUIRE(session.model.redo());
    CHECK(word().toString() == "bar.svg");
    REQUIRE(session.model.undo());
    session.model.waitForCalculation();

    // Too wide: one click puts it right.
    REQUIRE(session.model.setStepValue(1, "size", "60"));
    session.model.waitForCalculation();
    CHECK(session.model.recipe().at(1).toMap().value("state").toString() == "fails");
    REQUIRE(session.model.fitText(1));
    session.model.waitForCalculation();
    CHECK(session.model.recipe().at(1).toMap().value("state").toString() == "ok");
    REQUIRE(session.model.undo());
    REQUIRE(session.model.undo());
    REQUIRE(session.model.undo()); // the step and its file, in one go
    CHECK(session.steps() == 1);
    CHECK(session.model.document().assets().empty());

    REQUIRE(session.importer.importFrom(QUrl::fromLocalFile(folder.filePath("line.svg"))));
    CHECK_FALSE(session.importer.importLogo(body, top, {}));
    CHECK(session.code == "logoEmpty");
    CHECK(session.steps() == 1);
}
