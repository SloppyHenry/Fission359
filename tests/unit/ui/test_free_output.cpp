// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What leaves the program or looks at it (AP-4.1d) understands free-form bodies: export (also next
// to exact bodies and with holes), print check, print orientation, measuring and the section view.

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
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_file.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/mesh_import.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"
#include "fission/ui/measure_controller.h"
#include "fission/ui/orientation_controller.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/section_controller.h"
#include "fission/ui/selection_controller.h"
#include "fission/ui/viewport_3d.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::ExportController;
using fission::ui::Viewport3D;
namespace core = fission::core;
namespace geo = fission::geo;
namespace io = fission::io;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// A free-form cube of 20 mm from the corner 0, 0, 0.
geo::TriangleSoup cube() {
    geo::TriangleSoup soup;
    for (int i = 0; i < 8; ++i) {
        soup.positions.push_back(
            {(i & 1) != 0 ? 20.0 : 0.0, (i & 2) != 0 ? 20.0 : 0.0, (i & 4) != 0 ? 20.0 : 0.0});
    }
    soup.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                    2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    return soup;
}

// A ball of radius 20 mm that stands on 0, 0, 0 with fine triangles.
geo::TriangleSoup ball(int around, int along) {
    const double pi = std::acos(-1.0);
    geo::TriangleSoup soup;
    soup.positions.push_back({0.0, 0.0, 0.0});
    for (int k = 1; k < along; ++k) {
        for (int i = 0; i < around; ++i) {
            const double turn = 2.0 * pi * i / around;
            const double tilt = pi * k / along;
            soup.positions.push_back({20.0 * std::sin(tilt) * std::cos(turn),
                                      20.0 * std::sin(tilt) * std::sin(turn),
                                      20.0 - 20.0 * std::cos(tilt)});
        }
    }
    soup.positions.push_back({0.0, 0.0, 40.0});
    const auto top = static_cast<std::uint32_t>(soup.positions.size() - 1);
    const auto at = [&](int k, int i) {
        return static_cast<std::uint32_t>(1 + (k - 1) * around + i % around);
    };
    for (int i = 0; i < around; ++i) {
        soup.indices.insert(soup.indices.end(), {0, at(1, i + 1), at(1, i)});
        for (int k = 1; k + 1 < along; ++k) {
            soup.indices.insert(soup.indices.end(), {at(k, i), at(k, i + 1), at(k + 1, i + 1)});
            soup.indices.insert(soup.indices.end(), {at(k, i), at(k + 1, i + 1), at(k + 1, i)});
        }
        soup.indices.insert(soup.indices.end(), {at(along - 1, i), at(along - 1, i + 1), top});
    }
    return soup;
}

// A project with this one free-form body; it turns about 10, 10, 10.
core::Document freeBody(const geo::TriangleSoup& soup) {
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
    explicit Fixture(const geo::TriangleSoup& soup = cube()) {
        application();
        kernel = geo::occt::makeKernel();
        model =
            std::make_unique<DocumentModel>(kernel, nullptr, nullptr, geo::mesh::makeMeshKernel());
        model->replaceDocument(freeBody(soup));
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

struct Answer {
    QString code = QStringLiteral("none");
    int bodies = -1;
};

// Exports everything into `file` and waits for the answer.
Answer exportAll(const Fixture& f, const char* format, const QString& file) {
    ExportController exporter(f.model.get(), f.kernel);
    Answer answer;
    QObject::connect(&exporter, &ExportController::finished, &exporter,
                     [&answer](const QString& code, const QString&, int count) {
                         answer.code = code;
                         answer.bodies = count;
                     });
    QVariantMap names;
    for (int i = 0; i < static_cast<int>(f.model->bodies().size()); ++i) {
        names[f.model->bodyIdAt(i)] = QStringLiteral("Body no. %1").arg(i);
    }
    exporter.start(QLatin1String(format), QStringLiteral("normal"), {}, QUrl::fromLocalFile(file),
                   names);
    QElapsedTimer clock;
    clock.start();
    while (answer.code == QLatin1String("none") && clock.elapsed() < 30000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return answer;
}

std::vector<std::uint8_t> contentOf(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    return {bytes.begin(), bytes.end()};
}

io::MeshFile readBack(const QString& path, io::MeshFormat format) {
    const auto kernel = geo::mesh::makeMeshKernel();
    io::MeshFile file = io::importMeshFile(contentOf(path), format, *kernel);
    // Written closed: nothing to repair but the merging of points an STL always needs.
    CHECK(file.repairs.closedGaps == 0);
    CHECK(file.repairs.turned == 0);
    CHECK(file.repairs.removed == 0);
    CHECK(file.leftOut == 0);
    return file;
}

double volumeOf(const geo::TriangleSoup& soup) {
    const auto kernel = geo::mesh::makeMeshKernel();
    return kernel->report(kernel->fromTriangles(soup)).volume;
}

bool hasColor(const io::MeshPart& part, core::Color color) {
    return part.color && part.color->red == color.red && part.color->green == color.green &&
           part.color->blue == color.blue;
}

// The free-form cube with a hole through it and, beside it, an exact box.
void drilledCubeAndBox(Fixture& f) {
    f.model->setBodyHole(f.addPin(), true);
    const int step = f.model->addShape(QStringLiteral("box"), false);
    REQUIRE(step >= 0);
    REQUIRE(f.model->setStepValue(step, QStringLiteral("x"), QStringLiteral("60")));
    f.model->waitForCalculation();
}

} // namespace

TEST_CASE("free output: a drilled free-form body and an exact one in one file",
          "[export-ui][free-bodies]") {
    Fixture f;
    drilledCubeAndBox(f);
    QTemporaryDir folder;
    const double box = 8000.0; // the box as it is put down: 20 mm

    SECTION("3MF keeps names and colours") {
        const QString path = folder.filePath(QStringLiteral("both.3mf"));
        const Answer answer = exportAll(f, "3mf", path);
        CHECK(answer.code.isEmpty());
        CHECK(answer.bodies == 2);
        const io::MeshFile file = readBack(path, io::MeshFormat::threeMf);
        REQUIRE(file.parts.size() == 2);
        double drilled = 0.0;
        double exact = 0.0;
        for (const io::MeshPart& part : file.parts) {
            (hasColor(part, {12, 200, 99}) ? drilled : exact) = volumeOf(part.soup);
            CHECK(part.name.starts_with("Body no. "));
        }
        CHECK(std::abs(drilled - kDrilled) <= kSlack);
        CHECK(exact == Approx(box));
        CHECK(file.parts[0].name != file.parts[1].name);
    }
    SECTION("OBJ keeps names, and the colours in the second file") {
        const QString path = folder.filePath(QStringLiteral("both.obj"));
        CHECK(exportAll(f, "obj", path).code.isEmpty());
        const io::MeshFile file = readBack(path, io::MeshFormat::obj);
        REQUIRE(file.parts.size() == 2);
        CHECK(volumeOf(file.parts[0].soup) + volumeOf(file.parts[1].soup) ==
              Approx(kDrilled + box).margin(kSlack));
        CHECK(file.parts[0].name.starts_with("Body no. "));
        const auto colours = contentOf(folder.filePath(QStringLiteral("both.mtl")));
        const std::string text(colours.begin(), colours.end());
        CHECK(text.find("Kd 0.04705882 0.7843137 0.3882353") != std::string::npos);
    }
    SECTION("STL holds both") {
        const QString path = folder.filePath(QStringLiteral("both.stl"));
        CHECK(exportAll(f, "stl", path).code.isEmpty());
        const io::MeshFile file = readBack(path, io::MeshFormat::stl);
        REQUIRE(file.parts.size() == 1);
        CHECK(volumeOf(file.parts[0].soup) == Approx(kDrilled + box).margin(kSlack));
        CHECK(file.box.max.x == Approx(70.0));
    }
}

TEST_CASE("free output: STEP says which bodies it leaves out", "[export-ui][free-bodies]") {
    Fixture f;
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("part.step"));
    ExportController exporter(f.model.get(), f.kernel);
    CHECK(exporter.freeFormIds({}) == QStringList{f.model->bodyIdAt(0)});

    // Nothing but a free-form body: no file, and a reason.
    CHECK(exportAll(f, "step", path).code == QStringLiteral("onlyFreeForm"));
    CHECK_FALSE(QFile::exists(path));

    const int step = f.model->addShape(QStringLiteral("box"), false);
    REQUIRE(step >= 0);
    f.model->waitForCalculation();
    CHECK(exporter.exportableCount({}) == 2);
    CHECK(exporter.freeFormIds({}) == QStringList{f.model->bodyIdAt(0)});
    CHECK(exporter.freeFormIds({f.model->bodyIdAt(1)}).isEmpty());
    const Answer answer = exportAll(f, "step", path);
    CHECK(answer.code.isEmpty());
    CHECK(answer.bodies == 1); // the exact one
}

TEST_CASE("free output: a free-form body has no outline to export", "[export-ui][free-bodies]") {
    Fixture f;
    ExportController exporter(f.model.get(), f.kernel);
    QString code;
    QObject::connect(&exporter, &ExportController::finished, &exporter,
                     [&code](const QString& result) { code = result; });
    QTemporaryDir folder;
    CHECK_FALSE(exporter.startOutline(QStringLiteral("svg"), f.model->bodyIdAt(0), 1,
                                      QUrl::fromLocalFile(folder.filePath("a.svg"))));
    CHECK(code == QStringLiteral("freeForm"));
}

TEST_CASE("free output: triangles and size are counted before", "[export-ui][free-bodies]") {
    Fixture f;
    ExportController exporter(f.model.get(), f.kernel);
    exporter.estimate(QStringLiteral("stl"), QStringLiteral("normal"), 0.01, 5.0, {});
    QElapsedTimer clock;
    clock.start();
    while (exporter.estimating() && clock.elapsed() < 10000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK(exporter.estimatedTriangles() == 12.0);
    CHECK(exporter.estimatedBytes() == 84.0 + 12 * 50);
}

TEST_CASE("free output: the print check looks at free-form bodies",
          "[printcheck-ui][free-bodies]") {
    const auto codes = [](const fission::ui::PrintCheckController& check) {
        QStringList found;
        for (const QVariant& finding : check.findings()) {
            found << finding.toMap()["code"].toString();
        }
        return found;
    };
    SECTION("a cube on the bed is ready to print") {
        Fixture f;
        fission::ui::PrintCheckController check(f.model.get(), f.kernel);
        check.setEnabled(true);
        REQUIRE(check.waitUntilIdle(20000));
        CHECK(check.findings().isEmpty());
        CHECK(check.traffic() == QStringLiteral("green"));
    }
    SECTION("above the bed it floats") {
        Fixture f;
        REQUIRE(f.model->setStepValue(0, QStringLiteral("z"), QStringLiteral("7")));
        f.model->waitForCalculation();
        fission::ui::PrintCheckController check(f.model.get(), f.kernel);
        check.setEnabled(true);
        REQUIRE(check.waitUntilIdle(20000));
        CHECK(codes(check).contains(QStringLiteral("floating")));
        CHECK(check.traffic() == QStringLiteral("red"));
    }
    SECTION("a drilled ball of fine triangles is closed and does not cut itself") {
        Fixture f(ball(300, 100));
        f.model->setBodyHole(f.addPin(), true); // 10 mm beside the middle: a slanted cut
        f.model->waitForCalculation();
        CHECK(f.report(2).manifold);
        fission::ui::PrintCheckController check(f.model.get(), f.kernel);
        check.setEnabled(true);
        REQUIRE(check.waitUntilIdle(60000));
        for (const char* wrong : {"openMesh", "nonManifold", "selfIntersect"}) {
            CAPTURE(wrong);
            CHECK_FALSE(codes(check).contains(QLatin1String(wrong)));
        }
        CHECK(codes(check).contains(QStringLiteral("overhang"))); // the lower half of a ball
    }
}

TEST_CASE("free output: a free-form body is laid flat", "[orientation-ui][free-bodies]") {
    // A slab of 20 x 20 x 4 mm that stands on its edge.
    geo::TriangleSoup slab = cube();
    for (geo::Point3d& p : slab.positions) {
        p.y *= 0.2;
    }
    Fixture f(slab);
    fission::ui::OrientationController orientation(f.model.get(), f.kernel);
    orientation.run(f.model->bodyIdAt(0));
    REQUIRE(orientation.waitUntilIdle(20000));
    REQUIRE_FALSE(orientation.suggestions().isEmpty());
    const int before = f.model->historyPosition();
    REQUIRE(orientation.apply(0));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.report(0).boxMin.z == Approx(0.0).margin(0.02));
    CHECK(f.report(0).boxMax.z == Approx(4.0).margin(0.02));

    // It has no exact face a load could hang on.
    Viewport3D viewport;
    orientation.attach(&viewport);
    viewport.setScene(f.model->scene());
    CHECK_FALSE(orientation.setLoadFromFace(f.model->bodyIdAt(0), 1));
    CHECK_FALSE(orientation.hasLoad());
}

TEST_CASE("free output: measuring says that nothing is exact here", "[measure-ui][free-bodies]") {
    Fixture f;
    CHECK(f.model->isFreeForm(f.model->bodyIdAt(0)));
    CHECK_FALSE(f.model->isFreeForm(QStringLiteral("nobody")));
    fission::ui::SelectionController selection(f.model.get());
    fission::ui::MeasureController measure(f.model.get(), &selection, f.kernel);
    Viewport3D viewport;
    selection.attach(&viewport);
    measure.attach(&viewport);
    viewport.setScene(f.model->scene());
    measure.setEnabled(true);
    CHECK(measure.result().isEmpty());
    emit viewport.picked(static_cast<int>(Viewport3D::PickIntent::click), false,
                         f.model->bodyIdAt(0), static_cast<int>(core::SelectableKind::face), 1);
    CHECK(measure.result()["freeForm"].toBool());
    CHECK_FALSE(measure.result().contains(QStringLiteral("count")));
}

TEST_CASE("free output: the section view fills the cut of a free-form body",
          "[section-ui][free-bodies]") {
    Fixture f;
    f.model->setBodyHole(f.addPin(), true);
    f.model->waitForCalculation();
    Viewport3D viewport;
    fission::ui::SectionController section(f.model.get(), f.kernel);
    section.attach(&viewport);
    viewport.setScene(f.model->scene());
    section.setEnabled(true);
    REQUIRE(section.enabled());
    CHECK(section.rangeMin() == Approx(0.0).margin(1e-6));
    CHECK(section.rangeMax() == Approx(20.0));
    section.setAxis(QStringLiteral("z"));
    REQUIRE(section.waitForCaps(10000));
    REQUIRE(viewport.sectionCaps() != nullptr);
    REQUIRE(viewport.sectionCaps()->size() == 1);
    const fission::render::CapMesh& cap = viewport.sectionCaps()->front();
    double area = 0.0;
    for (std::size_t i = 0; i + 2 < cap.indices.size(); i += 3) {
        const auto x = [&](std::size_t k) { return cap.positions[3 * cap.indices[i + k]]; };
        const auto y = [&](std::size_t k) { return cap.positions[3 * cap.indices[i + k] + 1]; };
        area += 0.5 * ((x(1) - x(0)) * (y(2) - y(0)) - (x(2) - x(0)) * (y(1) - y(0)));
    }
    CHECK(area == Approx(400.0 - std::acos(-1.0) * 9.0).margin(0.2)); // the hole stays open
}

// Not part of the usual run (the times depend on the computer):
//   fission_unit_tests "[.performance]"
TEST_CASE("free output: how long a large mesh takes", "[.performance][free-bodies]") {
    Fixture f(ball(1000, 250));
    WARN("triangles: " << f.report(0).triangles);
    QTemporaryDir folder;
    QElapsedTimer clock;
    for (const char* format : {"stl", "3mf", "obj"}) {
        clock.restart();
        CHECK(exportAll(f, format, folder.filePath(QStringLiteral("ball.") + QLatin1String(format)))
                  .code.isEmpty());
        WARN(format << ": " << clock.elapsed() << " ms");
    }
    clock.restart();
    fission::ui::PrintCheckController check(f.model.get(), f.kernel);
    check.setEnabled(true);
    const auto started = clock.elapsed();
    REQUIRE(check.waitUntilIdle(120000));
    WARN("print check: " << clock.elapsed() << " ms, of the interface " << started << " ms");
    clock.restart();
    fission::ui::OrientationController orientation(f.model.get(), f.kernel);
    orientation.run(f.model->bodyIdAt(0));
    REQUIRE(orientation.waitUntilIdle(120000));
    WARN("print orientation: " << clock.elapsed() << " ms");
    clock.restart();
    Viewport3D viewport;
    fission::ui::SectionController section(f.model.get(), f.kernel);
    section.attach(&viewport);
    section.setEnabled(true);
    const auto shown = clock.elapsed();
    REQUIRE(section.waitForCaps(60000));
    WARN("cut face: " << clock.elapsed() << " ms, of the interface " << shown << " ms");
}
