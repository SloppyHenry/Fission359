// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

#include "fission/core/serialize.h"
#include "fission/geo/occt/kernel.h"
#include "fission/services/printer_profiles.h"
#include "fission/ui/document_model.h"
#include "fission/ui/numbers.h"

using Catch::Approx;
using fission::ui::DocumentModel;

namespace {

// The model delivers its results through the event loop of the interface thread.
QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct Extent {
    double minX = 1e300;
    double maxX = -1e300;
    double minZ = 1e300;
    double maxZ = -1e300;
};

Extent extentOf(const fission::render::RenderScene& scene) {
    Extent extent;
    for (const auto& body : scene.bodies) {
        for (const auto& point : body.geometry().positions) {
            extent.minX = std::min(extent.minX, static_cast<double>(point.x));
            extent.maxX = std::max(extent.maxX, static_cast<double>(point.x));
            extent.minZ = std::min(extent.minZ, static_cast<double>(point.z));
            extent.maxZ = std::max(extent.maxZ, static_cast<double>(point.z));
        }
    }
    return extent;
}

// Counts how often a body was really built: undo should come from the cache.
class CountingKernel final : public fission::geo::GeometryKernel {
public:
    explicit CountingKernel(std::unique_ptr<fission::geo::GeometryKernel> inner)
        : inner_(std::move(inner)) {}

    fission::geo::NamedSolid makeBox(double x, double y, double z, fission::geo::Point3d corner,
                                     double cornerRadius) const override {
        ++builds;
        return inner_->makeBox(x, y, z, corner, cornerRadius);
    }
    fission::geo::NamedSolid makePrimitive(const fission::geo::PrimitiveSpec& spec,
                                           fission::geo::Point3d base) const override {
        ++builds;
        return inner_->makePrimitive(spec, base);
    }
    fission::geo::NamedSolid makeCylinder(double radius, double height,
                                          fission::geo::Point3d base) const override {
        ++builds;
        return inner_->makeCylinder(radius, height, base);
    }
    fission::geo::NamedSolid rotate(const fission::geo::NamedSolid& solid,
                                    fission::geo::Point3d centre,
                                    const fission::geo::Angles& angles) const override {
        return inner_->rotate(solid, centre, angles);
    }
    fission::geo::NamedSolid translate(const fission::geo::NamedSolid& solid,
                                       fission::geo::Point3d delta) const override {
        return inner_->translate(solid, delta);
    }
    fission::geo::NamedSolid boolean(fission::geo::BooleanOp op,
                                     const fission::geo::NamedSolid& target,
                                     const std::vector<fission::geo::NamedSolid>& tools,
                                     double fuzzy) const override {
        return inner_->boolean(op, target, tools, fuzzy);
    }
    fission::geo::SolidReport measure(const fission::geo::Solid& solid) const override {
        return inner_->measure(solid);
    }
    fission::geo::Bounds bounds(const fission::geo::Solid& solid) const override {
        return inner_->bounds(solid);
    }
    fission::geo::TriangleMesh
    tessellate(const fission::geo::Solid& solid,
               const fission::geo::TessellationParams& p) const override {
        double finest = finestChord.load();
        while (p.chordTolerance < finest &&
               !finestChord.compare_exchange_weak(finest, p.chordTolerance)) {
        }
        return inner_->tessellate(solid, p);
    }

    mutable std::atomic<int> builds{0};
    mutable std::atomic<double> finestChord{1.0}; ///< the finest tolerance asked for so far

private:
    std::unique_ptr<fission::geo::GeometryKernel> inner_;
};

struct Fixture {
    Fixture() {
        application();
        auto counting = std::make_shared<CountingKernel>(fission::geo::occt::makeKernel());
        counter = counting.get();
        std::shared_ptr<const fission::geo::GeometryKernel> kernel = counting;
        model = std::make_unique<DocumentModel>(kernel);
        model->addDemoBox();
        model->waitForCalculation();
    }

    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }

    std::unique_ptr<DocumentModel> model;
    CountingKernel* counter = nullptr;
};

} // namespace

TEST_CASE("the box of the start is a real step of the document", "[ui][document-model]") {
    Fixture f;
    REQUIRE(f.model->recipe().size() == 1);
    const QVariantMap step = f.step(0);
    CHECK(step["type"].toString() == "box");
    CHECK(step["state"].toString() == "ok");
    const QVariantList values = step["values"].toList();
    REQUIRE(values.size() == 3);
    CHECK(values[0].toDouble() == Approx(20.0));

    REQUIRE(f.model->bodies().size() == 1);
    const QVariantMap body = f.model->bodies().at(0).toMap();
    CHECK(body["type"].toString() == "box");
    CHECK(body["number"].toInt() == 1);
    CHECK(body["visible"].toBool());

    // The scene shows it: 20 mm wide, standing on the bed.
    REQUIRE(f.model->scene() != nullptr);
    REQUIRE(f.model->scene()->bodies.size() == 1);
    const Extent extent = extentOf(*f.model->scene());
    CHECK(extent.minX == Approx(-10.0));
    CHECK(extent.maxX == Approx(10.0));
    CHECK(extent.minZ == Approx(0.0).margin(1e-6));
    CHECK(extent.maxZ == Approx(20.0));
}

TEST_CASE("acceptance: a changed value moves the body", "[ui][document-model][acceptance]") {
    Fixture f;
    REQUIRE(f.model->setStepValue(0, "width", "35"));
    f.model->waitForCalculation();

    const Extent extent = extentOf(*f.model->scene());
    CHECK(extent.minX == Approx(-17.5));
    CHECK(extent.maxX == Approx(17.5));
    CHECK(f.step(0)["values"].toList()[0].toDouble() == Approx(35.0));
    CHECK(f.step(0)["state"].toString() == "ok");

    // Height too: it grows upwards from the bed, it is not scaled around the middle.
    REQUIRE(f.model->setStepValue(0, "height", "2 cm + 5"));
    f.model->waitForCalculation();
    const Extent taller = extentOf(*f.model->scene());
    CHECK(taller.minZ == Approx(0.0).margin(1e-6));
    CHECK(taller.maxZ == Approx(25.0));
    CHECK(taller.maxX == Approx(17.5)); // width untouched
}

TEST_CASE("values of the chosen step, formulas stay visible", "[ui][document-model]") {
    Fixture f;
    CHECK(f.model->currentStep() == -1);
    CHECK(f.model->stepValues().isEmpty());

    f.model->selectStep(0);
    CHECK(f.model->currentStep() == 0);
    QVariantList values = f.model->stepValues();
    REQUIRE(values.size() == 11); // width depth height cornerRadius x y z rotX rotY rotZ through
    CHECK(values[0].toMap()["name"].toString() == "width");
    CHECK(values[0].toMap()["group"].toString() == "size");
    CHECK(values[0].toMap()["expression"].toString().isEmpty()); // typed as a plain number
    CHECK(values[3].toMap()["name"].toString() == "cornerRadius");
    CHECK(values[4].toMap()["group"].toString() == "position");
    CHECK(values[4].toMap()["axis"].toString() == "x");
    CHECK(values[7].toMap()["name"].toString() == "rotX");
    CHECK(values[7].toMap()["group"].toString() == "rotation");
    CHECK(values[7].toMap()["axis"].toString() == "x");
    CHECK(values[7].toMap()["kind"].toString() == "angle");
    CHECK(values[9].toMap()["axis"].toString() == "z");
    // Only what is rarely changed hides behind "More": "through", not the corner radius.
    CHECK_FALSE(values[3].toMap()["advanced"].toBool());
    CHECK(values[10].toMap()["name"].toString() == "through");
    CHECK(values[10].toMap()["advanced"].toBool());

    f.model->setStepValue(0, "depth", "10 + 5");
    f.model->waitForCalculation();
    const QVariantMap depth = f.model->stepValues().at(1).toMap();
    CHECK(depth["expression"].toString() == "10 + 5"); // the formula, not just 15
    CHECK(depth["value"].toDouble() == Approx(15.0));

    f.model->selectStep(7); // there is no such step
    CHECK(f.model->currentStep() == -1);
}

TEST_CASE("a value that cannot be calculated is an error on the step, the body stays",
          "[ui][document-model]") {
    Fixture f;
    f.model->setStepValue(0, "width", "Breitee");
    f.model->waitForCalculation();

    const QVariantMap step = f.step(0);
    CHECK(step["state"].toString() == "fails");
    const QVariantMap problem = step["problem"].toMap();
    CHECK(problem["code"].toString() == "parameterInvalid");
    CHECK(problem["field"].toString() == "width");
    CHECK(problem["detail"].toString() == "unknownName");
    CHECK(problem["subject"].toString() == "Breitee");

    // The last valid shape is still shown (and marked in the core as stale).
    REQUIRE(f.model->scene()->bodies.size() == 1);
    CHECK(extentOf(*f.model->scene()).maxX == Approx(10.0));

    f.model->setStepValue(0, "width", "30");
    f.model->waitForCalculation();
    CHECK(f.step(0)["state"].toString() == "ok");
    CHECK(f.step(0)["problem"].isNull());
}

TEST_CASE("hiding a body does not calculate again", "[ui][document-model]") {
    Fixture f;
    const auto revision = f.model->result()->revision;
    f.model->setBodyVisible(0, false);
    CHECK(f.model->scene()->bodies.empty());
    CHECK_FALSE(f.model->bodies().at(0).toMap()["visible"].toBool());
    CHECK_FALSE(f.model->calculating());
    CHECK(f.model->result()->revision == revision);
    f.model->setBodyVisible(0, true);
    CHECK(f.model->scene()->bodies.size() == 1);
}

TEST_CASE("renaming a body is one step of the history", "[ui][document-model]") {
    Fixture f;
    const auto revision = f.model->result()->revision;
    const QString before = f.model->bodies().at(0).toMap()["name"].toString();
    CHECK(f.model->setBodyName(0, QStringLiteral("  Deckel ")));
    CHECK(f.model->bodies().at(0).toMap()["name"].toString() == "Deckel");
    CHECK_FALSE(f.model->calculating()); // a name is no geometry
    CHECK(f.model->result()->revision == revision);
    CHECK(f.model->nextUndo()["key"].toString() == "nameBody");

    CHECK_FALSE(f.model->setBodyName(0, QStringLiteral("   ")));    // a body always has a name
    CHECK_FALSE(f.model->setBodyName(0, QStringLiteral("Deckel"))); // nothing changes

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->bodies().at(0).toMap()["name"].toString() == before);
}

TEST_CASE("number fields know the named measures of the document", "[ui][numbers]") {
    fission::ui::Numbers numbers;
    CHECK(std::isnan(numbers.evaluate("Breite * 2")));
    numbers.setNamedMeasures({{"Breite", 25.0}});
    CHECK(numbers.evaluate("Breite * 2") == Approx(50.0));
    CHECK(numbers.evaluate("breite + 1 cm") == Approx(35.0));
}

TEST_CASE("undo and redo bring the old shape back, without building it again",
          "[ui][document-model][history]") {
    Fixture f;
    CHECK_FALSE(f.model->canUndo()); // the box of the start is not something the person did
    CHECK_FALSE(f.model->canRedo());

    REQUIRE(f.model->setStepValue(0, "width", "35"));
    f.model->waitForCalculation();
    CHECK(f.model->canUndo());
    CHECK(extentOf(*f.model->scene()).maxX == Approx(17.5));
    const int builds = f.counter->builds;

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(extentOf(*f.model->scene()).maxX == Approx(10.0));
    CHECK(f.step(0)["values"].toList()[0].toDouble() == Approx(20.0));
    CHECK_FALSE(f.model->canUndo());
    CHECK(f.model->canRedo());

    REQUIRE(f.model->redo());
    f.model->waitForCalculation();
    CHECK(extentOf(*f.model->scene()).maxX == Approx(17.5));
    CHECK(f.counter->builds == builds); // both came from the cache
}

TEST_CASE("every change of the interface is a step, and says what it was",
          "[ui][document-model][history]") {
    Fixture f;
    f.model->setStepValue(0, "width", "35");
    f.model->setBodyVisible(0, false);
    f.model->waitForCalculation();

    const QVariantList history = f.model->history();
    REQUIRE(history.size() == 2);
    const QVariantMap first = history.at(0).toMap();
    CHECK(first["key"].toString() == "setValue");
    CHECK(first["field"].toString() == "width");
    CHECK(first["value"].toString() == "35");
    CHECK(first["type"].toString() == "box");
    CHECK(first["done"].toBool());
    CHECK(history.at(1).toMap()["key"].toString() == "hideBody");
    CHECK(f.model->nextUndo()["key"].toString() == "hideBody");

    // Undoing the hiding shows the body; the list keeps it as something that can be redone.
    REQUIRE(f.model->undo());
    CHECK(f.model->scene()->bodies.size() == 1);
    CHECK(f.model->historyPosition() == 1);
    CHECK_FALSE(f.model->history().at(1).toMap()["done"].toBool());
    CHECK(f.model->nextRedo()["key"].toString() == "hideBody");
}

TEST_CASE("a value typed again that did not change is no step", "[ui][document-model][history]") {
    Fixture f;
    CHECK(f.model->setStepValue(0, "width", "20")); // it is 20 already
    CHECK_FALSE(f.model->canUndo());
    CHECK(f.model->history().isEmpty());
    CHECK_FALSE(f.model->setStepValue(0, "nonsense", "3")); // refused, no step either
    CHECK_FALSE(f.model->canUndo());
}

TEST_CASE("a drag is one step", "[ui][document-model][history]") {
    Fixture f;
    f.model->beginChange("width");
    for (int width = 21; width <= 60; ++width) {
        REQUIRE(f.model->setStepValue(0, "width", QString::number(width)));
    }
    f.model->commitChange();
    f.model->waitForCalculation();

    CHECK(f.model->history().size() == 1);
    CHECK(extentOf(*f.model->scene()).maxX == Approx(30.0));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(extentOf(*f.model->scene()).maxX == Approx(10.0));
    CHECK_FALSE(f.model->canUndo());

    // Esc during a drag: back to where it started, no step.
    f.model->beginChange("width");
    f.model->setStepValue(0, "width", "99");
    f.model->cancelChange();
    f.model->waitForCalculation();
    CHECK(f.step(0)["values"].toList()[0].toDouble() == Approx(20.0));
    CHECK(f.model->history().size() == 1); // only the undone drag is left to redo
}

TEST_CASE("going to a step of the list", "[ui][document-model][history]") {
    Fixture f;
    f.model->setStepValue(0, "width", "30");
    f.model->setStepValue(0, "depth", "40");
    f.model->setStepValue(0, "height", "50");
    f.model->waitForCalculation();

    REQUIRE(f.model->goToHistory(1));
    f.model->waitForCalculation();
    const QVariantList values = f.step(0)["values"].toList();
    CHECK(values[0].toDouble() == Approx(30.0));
    CHECK(values[1].toDouble() == Approx(20.0));
    CHECK(values[2].toDouble() == Approx(20.0));
    CHECK_FALSE(f.model->goToHistory(9));
}

TEST_CASE("the chosen step stays chosen while its values go back and forth",
          "[ui][document-model][history]") {
    Fixture f;
    f.model->selectStep(0);
    f.model->setStepValue(0, "width", "44");
    f.model->waitForCalculation();
    f.model->undo();
    f.model->waitForCalculation();
    CHECK(f.model->currentStep() == 0);
    const QVariantMap width = f.model->stepValues().at(0).toMap();
    CHECK(width["value"].toDouble() == Approx(20.0));
}

TEST_CASE("zooming in gets a finer mesh in the background, zooming out the basic one again",
          "[ui][document-model][detail]") {
    Fixture f;
    const auto basic = f.model->scene()->bodies.at(0);
    CHECK(f.counter->finestChord.load() == Approx(0.01));

    const auto waitFor = [&](int level) {
        QElapsedTimer timer;
        timer.start();
        while (f.model->shownDetailLevel() != level && timer.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        return f.model->shownDetailLevel() == level;
    };

    f.model->setDetailLevel(3);
    REQUIRE(waitFor(3));
    const auto fine = f.model->scene()->bodies.at(0);
    CHECK(fine.id == basic.id);
    CHECK(fine.meshVersion != basic.meshVersion); // the renderer sends the new mesh
    CHECK(f.counter->finestChord.load() == Approx(0.01 / 8.0));

    f.model->setDetailLevel(0);
    REQUIRE(waitFor(0));
    CHECK(f.model->scene()->bodies.at(0).meshVersion == basic.meshVersion);
}

TEST_CASE("a change of the document gives the new body its fine mesh too",
          "[ui][document-model][detail]") {
    Fixture f;
    f.model->setDetailLevel(2);
    QElapsedTimer timer;
    timer.start();
    while (f.model->shownDetailLevel() != 2 && timer.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    REQUIRE(f.model->shownDetailLevel() == 2);

    REQUIRE(f.model->setStepValue(0, "width", "35"));
    f.model->waitForCalculation();
    // the new body is shown at once with the basic mesh, then the fine one follows
    timer.restart();
    const auto version = [&] { return f.model->scene()->bodies.at(0).meshVersion; };
    while (version() % 16 != 2 && timer.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(version() % 16 == 2);
}

TEST_CASE("the print bed has the size of the chosen printer", "[ui][document-model][printer]") {
    Fixture f;
    CHECK(f.model->printerId() == "generic");
    CHECK(f.model->scene()->bed.sizeX == Approx(256.0F));

    REQUIRE(f.model->setPrinter("prusa-mk4"));
    CHECK(f.model->printerName() == "Prusa MK4");
    CHECK(f.model->bedX() == Approx(250.0));
    CHECK(f.model->bedY() == Approx(210.0));
    // the scene for the 3D view follows, the bodies stay as they are
    CHECK(f.model->scene()->bed.sizeX == Approx(250.0F));
    CHECK(f.model->scene()->bed.sizeY == Approx(210.0F));
    CHECK(f.model->scene()->bed.height == Approx(220.0F));
    CHECK(f.model->scene()->bodies.size() == 1);

    // an unknown printer changes nothing
    CHECK_FALSE(f.model->setPrinter("nobody"));
    CHECK(f.model->printerId() == "prusa-mk4");
    // choosing a printer is a setting, not a change of the model: no step in the history
    CHECK_FALSE(f.model->canUndo());
}

TEST_CASE("an own printer changes the bed without an undo step", "[ui][document-model][printer]") {
    Fixture f;
    QTemporaryDir folder;
    REQUIRE(folder.isValid());
    fission::services::PrinterProfiles profiles(folder.path());
    f.model->setPrinterProfiles(&profiles);

    REQUIRE(f.model->setPrinter("prusa-mini"));
    CHECK_FALSE(f.model->printerIsOwn());
    CHECK_FALSE(f.model->setPrinterNumber("prusa-mini", "bedX", 300.0)); // shipped: fixed

    const QString id = f.model->createOwnPrinter("Mein Drucker");
    REQUIRE_FALSE(id.isEmpty());
    CHECK(f.model->printerId() == id); // chosen at once
    CHECK(f.model->printerIsOwn());
    CHECK(f.model->printerName() == "Mein Drucker");
    CHECK(f.model->bedX() == Approx(180.0)); // a copy of the Prusa MINI+

    REQUIRE(f.model->setPrinterNumber(id, "bedX", 310.0));
    REQUIRE(f.model->setPrinterNumber(id, "nozzle", 0.6));
    CHECK(f.model->bedX() == Approx(310.0));
    CHECK(f.model->nozzle() == Approx(0.6));
    CHECK(f.model->scene()->bed.sizeX == Approx(310.0F));    // the 3D view follows
    CHECK_FALSE(f.model->setPrinterNumber(id, "bedX", 5.0)); // out of range
    CHECK_FALSE(f.model->setPrinterNumber(id, "nothing", 5.0));
    CHECK(f.model->bedX() == Approx(310.0));
    CHECK_FALSE(f.model->canUndo());

    // The saved document names the printer, never its values.
    const auto text = fission::core::toJson(f.model->documentForSaving());
    CHECK(text.find(id.toStdString()) != std::string::npos);
    // ("310." and the key, not "310": the digits can be part of a random id.)
    CHECK(text.find("310.") == std::string::npos);
    CHECK(text.find("bedX") == std::string::npos);
    CHECK(f.model->knowsPrinter(id));

    REQUIRE(f.model->removePrinter(id)); // the generic printer takes over
    CHECK(f.model->printerId() == "generic");
    CHECK_FALSE(f.model->knowsPrinter(id));
}

TEST_CASE("quick changes never take a body out of the view", "[ui][document-model]") {
    // While a handle is dragged, changes come faster than they are shown: results pile up before
    // the interface applies them. An older result must not sweep away the meshes of a newer one
    // (the body left the view and the selection was let go of).
    Fixture f;
    for (int width = 21; width <= 80; ++width) {
        REQUIRE(f.model->setStepValue(0, "width", QString::number(width)));
        QThread::msleep(6); // the worker finishes some of them while the interface is busy
    }
    f.model->waitForCalculation();

    REQUIRE(f.model->scene() != nullptr);
    CHECK(f.model->scene()->bodies.size() == 1);
    REQUIRE(f.model->elementNames() != nullptr);
    CHECK(f.model->elementNames()->size() == 1);
    CHECK(extentOf(*f.model->scene()).maxX == Approx(40.0));
}

TEST_CASE("combining: parts of a result leave the list, tools of a cut stay as ghosts",
          "[ui][document-model][combine]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    // In the box, where it is a cutter that touches it.
    f.model->setStepValue(1, "radius", "4");
    f.model->setStepValue(1, "x", "0");
    f.model->setStepValue(1, "y", "0");
    f.model->waitForCalculation();
    REQUIRE(f.model->scene()->bodies.size() == 2);

    const QString box = f.model->bodyIdAt(0);
    const QString pin = f.model->bodyIdAt(1);
    const QString cut = f.model->combineBodies({box, pin}, "subtract");
    REQUIRE_FALSE(cut.isEmpty());
    f.model->waitForCalculation();

    // The box is part of the result now; the cylinder stays, as a ghost.
    const QVariantList bodies = f.model->bodies();
    REQUIRE(bodies.size() == 3);
    CHECK(bodies.at(0).toMap()["consumed"].toBool());
    CHECK_FALSE(bodies.at(1).toMap()["consumed"].toBool());
    CHECK_FALSE(bodies.at(2).toMap()["consumed"].toBool());
    CHECK(bodies.at(2).toMap()["cut"].toBool());
    CHECK_FALSE(bodies.at(0).toMap()["cut"].toBool());

    REQUIRE(f.model->scene()->bodies.size() == 2);
    CHECK(f.model->scene()->bodies[0].id == pin.toStdString());
    CHECK(f.model->scene()->bodies[0].color.alpha() < 255);
    CHECK(f.model->scene()->bodies[1].id == cut.toStdString());
    CHECK(f.model->scene()->bodies[1].color.alpha() == 255);

    // The recipe says what happened, and the step is one entry in "last actions".
    CHECK(f.model->recipe().size() == 3);
    CHECK(f.step(2)["type"].toString() == "combine");
    CHECK(f.step(2)["state"].toString() == "ok");
    CHECK(f.step(2)["values"].toList().at(0).toDouble() == Approx(1.0));
    CHECK(f.model->nextUndo()["key"].toString() == "combineBodies");

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->scene()->bodies.size() == 2);
    CHECK_FALSE(f.model->bodies().at(0).toMap()["consumed"].toBool());
    CHECK(f.model->recipe().size() == 2);
}

TEST_CASE("combining: merged bodies all leave the list, bad requests do nothing",
          "[ui][document-model][combine]") {
    Fixture f;
    f.model->addShape("cylinder", false);
    f.model->waitForCalculation();
    const QString box = f.model->bodyIdAt(0);
    const QString pin = f.model->bodyIdAt(1);

    CHECK(f.model->combineBodies({box}, "merge").isEmpty());
    CHECK(f.model->combineBodies({box, pin}, "glue").isEmpty());
    CHECK(f.model->combineBodies({box, "nobody"}, "merge").isEmpty());
    CHECK(f.model->recipe().size() == 2);

    const QString merged = f.model->combineBodies({box, pin}, "merge");
    REQUIRE_FALSE(merged.isEmpty());
    f.model->waitForCalculation();
    REQUIRE(f.model->scene()->bodies.size() == 1);
    CHECK(f.model->scene()->bodies[0].id == merged.toStdString());
    // A body that is part of a result cannot be combined again.
    CHECK(f.model->combineBodies({box, pin}, "merge").isEmpty());
}

TEST_CASE("holes cut live: a hole put down on a body cuts it, in one step",
          "[ui][document-model][combine][acceptance]") {
    Fixture f; // a box 20 x 20 x 20 on the bed
    const int step = f.model->startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    REQUIRE(step >= 0);
    REQUIRE(f.model->setStepValue(step, "radius", "4"));
    REQUIRE(f.model->finishPlacing());
    f.model->waitForCalculation();

    // The recipe has box, cylinder and the cut; there is no step "group".
    REQUIRE(f.model->recipe().size() == 3);
    CHECK(f.step(2)["type"].toString() == "combine");
    CHECK(f.step(2)["state"].toString() == "ok");
    const QVariantList bodies = f.model->bodies();
    CHECK(bodies.at(0).toMap()["consumed"].toBool());
    CHECK(bodies.at(2).toMap()["cut"].toBool());
    // The result is a solid body, the hole stays in the scene as a ghost.
    REQUIRE(f.model->scene()->bodies.size() == 2);
    CHECK(f.model->scene()->bodies[0].color.alpha() < 255);

    // Putting it down was one step to undo.
    CHECK(f.model->historyPosition() == 1);
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.model->scene()->bodies.size() == 1);
    REQUIRE(f.model->redo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("holes cut live: moving the hole away takes the cut back, in one step",
          "[ui][document-model][combine][acceptance]") {
    Fixture f;
    const int step = f.model->startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    f.model->setStepValue(step, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 3);
    const int steps = f.model->historyPosition();

    REQUIRE(f.model->setStepValue(step, "x", "100"));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2); // the cut is gone ...
    CHECK_FALSE(f.model->bodies().at(0).toMap()["consumed"].toBool());
    CHECK(f.model->historyPosition() == steps + 1); // ... in the very step of the move

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("holes cut live: switching 'as hole' on and off", "[ui][document-model][combine]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->setStepValue(1, "radius", "4");
    f.model->setStepValue(1, "x", "0");
    f.model->setStepValue(1, "y", "0");
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);

    f.model->setBodyHole(1, true);
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3); // it cuts the box
    CHECK(f.model->nextUndo()["key"].toString() == "holeBody");

    f.model->setBodyHole(1, false);
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);
    CHECK(f.model->scene()->bodies.size() == 2);
}

TEST_CASE("a cut body moves as one, its hole with it", "[ui][document-model][combine]") {
    Fixture f;
    const int step = f.model->startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    f.model->setStepValue(step, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 3);
    const auto xOf = [&](int index) {
        return f.model->document()
            .features()
            .at(static_cast<std::size_t>(index))
            .params.at("x")
            .expression;
    };

    // By the gizmo: choose the cut body, drag it 30 mm.
    f.model->selectStep(2);
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({30.0, std::nullopt, std::nullopt}));
    f.model->commitChange();
    f.model->waitForCalculation();

    CHECK(xOf(0) == "30");
    CHECK(xOf(1) == "30");
    CHECK(f.model->recipe().size() == 3); // the hole went along: it still cuts
    CHECK(f.model->historyPosition() == 2);

    // By align / drop (a list of bodies and distances).
    const QString cut = f.model->bodyIdAt(2);
    REQUIRE(f.model->moveBodiesBy({{cut, {-10.0, 0.0, 0.0}}}, "moveBody"));
    f.model->waitForCalculation();
    CHECK(xOf(0) == "20");
    CHECK(xOf(1) == "20");
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("the label of a hole names what it cuts and lets the person change that",
          "[ui][document-model][combine]") {
    Fixture f;
    const int step = f.model->startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    f.model->setStepValue(step, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    const int hole = 1; // the second body of the document

    QVariantMap label = f.model->cutLabel(hole);
    REQUIRE(label["valid"].toBool());
    CHECK(label["z"].toDouble() == Approx(20.0));
    REQUIRE(label["targets"].toList().size() == 1);
    const QVariantMap target = label["targets"].toList().at(0).toMap();
    CHECK(target["index"].toInt() == 0); // the box it started as
    CHECK(target["cut"].toBool());
    CHECK_FALSE(f.model->cutLabel(0)["valid"].toBool()); // the box is no hole

    // Taking the box off the label: no cut any more, one step, and it stays so.
    const int position = f.model->historyPosition();
    REQUIRE(f.model->setCutTarget(hole, 0, false));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);
    CHECK(f.model->historyPosition() == position + 1);
    CHECK_FALSE(f.model->cutLabel(hole)["targets"].toList().at(0).toMap()["cut"].toBool());
    REQUIRE(f.model->setStepValue(step, "radius", "5")); // a change next to it brings no cut back
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);

    REQUIRE(f.model->setCutTarget(hole, 0, true));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);
    CHECK_FALSE(f.model->setCutTarget(0, 0, true)); // the box is no hole
}

TEST_CASE("a cut body keeps its name, a symbol says it was cut", "[ui][document-model][combine]") {
    Fixture f;
    f.model->startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    f.model->setStepValue(1, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    const QVariantMap box = f.model->bodies().at(0).toMap();
    const QVariantMap cut = f.model->bodies().at(2).toMap();
    CHECK(cut["type"].toString() == "box");
    CHECK(cut["number"].toInt() == 1);
    CHECK(cut["name"].toString() == box["name"].toString());
    CHECK(cut["cut"].toBool());
    CHECK(f.model->bodies().at(1).toMap()["number"].toInt() == 1); // "Cylinder 1"
}

TEST_CASE("combining: a step that fails leaves what it was to combine in view",
          "[ui][document-model][combine]") {
    Fixture f;
    REQUIRE(f.model->addShape("box", false) == 1);
    f.model->setStepValue(1, "x", "500"); // far from the first box
    f.model->waitForCalculation();
    const QString first = f.model->bodyIdAt(0);
    const QString second = f.model->bodyIdAt(1);

    REQUIRE_FALSE(f.model->combineBodies({first, second}, "intersect").isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(2)["state"].toString() == "fails");
    CHECK(f.step(2)["problem"].toMap()["code"].toString() == "combineEmpty");
    // Nothing disappeared: both boxes are still there to be moved together.
    CHECK(f.model->scene()->bodies.size() == 2);
    CHECK_FALSE(f.model->bodies().at(0).toMap()["consumed"].toBool());
}

TEST_CASE("combining: cutters can be kept as bodies", "[ui][document-model][combine]") {
    Fixture f;
    f.model->addShape("cylinder", false);
    f.model->setStepValue(1, "radius", "4");
    f.model->setStepValue(1, "x", "0");
    f.model->setStepValue(1, "y", "0");
    f.model->waitForCalculation();
    const QString cut =
        f.model->combineBodies({f.model->bodyIdAt(0), f.model->bodyIdAt(1)}, "subtract");
    REQUIRE_FALSE(cut.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->scene()->bodies[0].color.alpha() < 255); // the cutter is a ghost

    REQUIRE(f.model->setStepText(2, "keepTools", "yes"));
    f.model->waitForCalculation();
    REQUIRE(f.model->scene()->bodies.size() == 2);
    CHECK(f.model->scene()->bodies[0].color.alpha() == 255); // an ordinary body again
    CHECK_FALSE(f.model->bodies().at(1).toMap()["consumed"].toBool());

    f.model->selectStep(2);
    bool flag = false;
    for (const QVariant& text : f.model->stepTexts()) {
        flag = flag || text.toMap()["kind"].toString() == "flag";
    }
    CHECK(flag);
}

TEST_CASE("splitting: a body becomes two parts that can be moved one by one",
          "[ui][document-model][split]") {
    Fixture f; // a box 20 x 20 x 20
    const int step = f.model->splitBody(f.model->bodyIdAt(0));
    REQUIRE(step == 1);
    f.model->waitForCalculation();

    // The cut and one placing step for each part; the whole is one step to undo.
    REQUIRE(f.model->recipe().size() == 4);
    CHECK(f.step(1)["type"].toString() == "split");
    CHECK(f.step(2)["type"].toString() == "place");
    CHECK(f.step(1)["state"].toString() == "ok");
    CHECK(f.model->historyPosition() == 1);
    CHECK(f.model->currentStep() == 1); // chosen: its arrow is shown
    REQUIRE(f.model->scene()->bodies.size() == 2);

    // The longest side was cut in the middle (all sides are equal here: x), parts named.
    const QVariantList bodies = f.model->bodies();
    REQUIRE(bodies.size() == 5);
    CHECK(f.step(2)["state"].toString() == "ok");
    CHECK(f.step(3)["state"].toString() == "ok");
    CHECK(bodies.at(0).toMap()["consumed"].toBool());
    CHECK(bodies.at(1).toMap()["consumed"].toBool());
    CHECK(bodies.at(3).toMap()["part"].toInt() == 1);
    CHECK(bodies.at(4).toMap()["part"].toInt() == 2);
    CHECK(bodies.at(3).toMap()["type"].toString() == "box");

    // A part moves through its own step, the other one stays.
    REQUIRE(f.model->moveBodiesBy({{f.model->bodyIdAt(3), {-30.0, 0.0, 0.0}}}, "moveBody"));
    f.model->waitForCalculation();
    CHECK(f.model->document().features().at(2).params.at("x").expression == "-30");
    CHECK(f.model->document().features().at(3).params.at("x").expression == "0");

    // Moving the arrow of the cut changes where it is cut.
    REQUIRE(f.model->setStepValue(1, "position", "4"));
    f.model->waitForCalculation();
    CHECK(f.step(1)["state"].toString() == "ok");

    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("splitting: what cannot be split", "[ui][document-model][split]") {
    Fixture f;
    CHECK(f.model->splitBody("nobody") == -1);
    const QString box = f.model->bodyIdAt(0);
    REQUIRE(f.model->splitBody(box) >= 0);
    f.model->waitForCalculation();
    CHECK(f.model->splitBody(box) == -1); // it is part of the split now
}

namespace {

// A cut body: the box 20 x 20 x 20 with a hole of radius 4 at x = 5 (the hole is the 2nd step).
void cutBoxWithOffCentreHole(Fixture& f) {
    const int step = f.model->startPlacing("cylinder", true, 5.0, 0.0, 0.0);
    f.model->setStepValue(step, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 3);
}

double valueOfStep(const Fixture& f, int step, const char* name) {
    return std::stod(f.model->document()
                         .features()
                         .at(static_cast<std::size_t>(step))
                         .params.at(name)
                         .expression);
}

} // namespace

TEST_CASE("a cut body turns as one, its hole about the middle of the whole",
          "[ui][document-model][combine]") {
    Fixture f;
    cutBoxWithOffCentreHole(f);
    f.model->selectStep(2);
    REQUIRE(f.model->currentTurn().has_value());
    const auto centre = f.model->currentTurnCentre();
    REQUIRE(centre.has_value());
    CHECK(centre->z == Approx(10.0));

    REQUIRE(f.model->beginTurn());
    REQUIRE(f.model->turnCurrent({0.0, 0.0, 90.0}));
    f.model->commitChange();
    f.model->waitForCalculation();

    CHECK(valueOfStep(f, 0, "rotZ") == Approx(90.0));
    CHECK(valueOfStep(f, 1, "rotZ") == Approx(90.0));
    // The hole was at x = 5; a quarter turn about the middle (0, 0) takes it to y = 5.
    CHECK(valueOfStep(f, 1, "x") == Approx(0.0).margin(1e-9));
    CHECK(valueOfStep(f, 1, "y") == Approx(5.0));
    CHECK(f.model->recipe().size() == 3); // it still cuts
    CHECK(f.step(2)["state"].toString() == "ok");

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(valueOfStep(f, 1, "x") == Approx(5.0));
    CHECK(valueOfStep(f, 1, "rotZ") == Approx(0.0));
}

TEST_CASE("a cut body is made larger as one, its hole with it", "[ui][document-model][combine]") {
    Fixture f;
    cutBoxWithOffCentreHole(f);
    f.model->selectStep(2);

    REQUIRE(f.model->beginScale());
    CHECK(f.model->acceptsScale(2.0));
    CHECK_FALSE(f.model->acceptsScale(1000.0));
    REQUIRE(f.model->scaleCurrent(2.0, {0.0, 0.0, 0.0}));
    f.model->commitChange();
    f.model->waitForCalculation();

    CHECK(valueOfStep(f, 0, "width") == Approx(40.0));
    CHECK(valueOfStep(f, 1, "radius") == Approx(8.0));
    CHECK(valueOfStep(f, 1, "x") == Approx(10.0)); // its place moved away from the anchor, too
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("the parts of a split turn about their middle, and cannot be made larger yet",
          "[ui][document-model][split]") {
    Fixture f;
    REQUIRE(f.model->splitBody(f.model->bodyIdAt(0)) >= 0);
    f.model->waitForCalculation();
    f.model->selectStep(2); // the first part: a placing step
    CHECK_FALSE(f.model->beginScale());
    // The upper or lower half of the box: its own middle, not that of the whole.
    const auto before = f.model->currentBodyBounds();
    REQUIRE(before.has_value());
    const auto centre = f.model->currentTurnCentre();
    REQUIRE(centre.has_value());
    CHECK(centre->z == Approx((before->min.z + before->max.z) / 2).margin(1e-3));
    const int position = f.model->historyPosition();
    REQUIRE(f.model->beginTurn());
    REQUIRE(f.model->turnCurrent({0.0, 0.0, 30.0}));
    REQUIRE(f.model->turnCurrent({0.0, 90.0, 0.0}));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == position + 1);
    CHECK(valueOfStep(f, 2, "rotY") == Approx(90.0));
    const auto after = f.model->currentBodyBounds();
    REQUIRE(after.has_value());
    CHECK((after->min.x + after->max.x) == Approx(before->min.x + before->max.x).margin(2e-3));
    CHECK((after->min.z + after->max.z) == Approx(before->min.z + before->max.z).margin(2e-3));
    CHECK(after->max.z - after->min.z == Approx(before->max.x - before->min.x).margin(1e-3));
}

TEST_CASE("holes cut live while they are dragged, and all of it is one step",
          "[ui][document-model][combine][acceptance]") {
    Fixture f;
    const int step = f.model->startPlacing("cylinder", true, 100.0, 0.0, 0.0);
    f.model->setStepValue(step, "radius", "4");
    f.model->finishPlacing();
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 2); // far away: it cuts nothing
    const int position = f.model->historyPosition();

    f.model->selectStep(step);
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({0.0, 0.0, std::nullopt}));
    // The pointer rests for a moment: the cut appears while the button is still down.
    QElapsedTimer waited;
    waited.start();
    while (f.model->recipe().size() < 3 && waited.elapsed() < 3000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    CHECK(f.model->recipe().size() == 3);
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == position + 1);
    CHECK(f.model->recipe().size() == 3);

    // Pulled away again: back to two steps, still one step to undo.
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({100.0, 0.0, std::nullopt}));
    waited.restart();
    while (f.model->recipe().size() > 2 && waited.elapsed() < 3000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    CHECK(f.model->recipe().size() == 2);
    f.model->cancelChange(); // Esc: all of it is taken back, the cut comes back with it
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("colouring bodies is one step, undoable, and recomputes nothing",
          "[ui][document-model][color]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    const auto versionBefore = f.model->scene()->bodies[0].meshVersion;
    const int steps = f.model->historyPosition();

    CHECK_FALSE(f.model->setBodiesColor({0, 1}, "not a colour"));
    CHECK_FALSE(f.model->setBodiesColor({}, "#d93f36"));
    REQUIRE(f.model->setBodiesColor({0, 1}, "#d93f36"));
    CHECK(f.model->historyPosition() == steps + 1); // both bodies, one step
    CHECK(f.model->bodies().at(0).toMap()["color"].toString() == "#d93f36");
    CHECK(f.model->bodies().at(1).toMap()["color"].toString() == "#d93f36");
    CHECK(f.model->scene()->bodies[0].meshVersion == versionBefore); // same mesh, new colour
    CHECK(f.model->nextUndo()["key"].toString() == "colorBody");
    CHECK_FALSE(f.model->setBodiesColor({0, 1}, "#d93f36")); // nothing changes

    REQUIRE(f.model->undo());
    CHECK(f.model->bodies().at(0).toMap()["color"].toString() != "#d93f36");
    CHECK(f.model->bodies().at(1).toMap()["color"].toString() != "#d93f36");
}

TEST_CASE("colouring one face is one undoable step that the export carries",
          "[ui][document-model][color][facecolor]") {
    Fixture f;
    REQUIRE(f.model->addShape("box", false) == 1);
    f.model->waitForCalculation();
    const QString body = f.model->bodyOfStep(0);
    const int steps = f.model->historyPosition();
    const auto versionBefore = f.model->scene()->bodies[0].meshVersion;

    CHECK(f.model->faceColorOf(body, 1).isEmpty());
    CHECK_FALSE(f.model->setFaceColor(body, 1, "not a colour"));
    CHECK_FALSE(f.model->setFaceColor(body, 0, "#d93f36"));   // there is no face 0
    CHECK_FALSE(f.model->setFaceColor("gone", 1, "#d93f36")); // nor such a body
    REQUIRE(f.model->setFaceColor(body, 1, "#d93f36"));
    CHECK(f.model->historyPosition() == steps + 1);
    CHECK(f.model->nextUndo()["key"].toString() == "colorFace");
    CHECK(f.model->faceColorOf(body, 1) == "#d93f36");
    CHECK(f.model->faceColorOf(body, 2).isEmpty()); // the other faces keep the colour of the body
    CHECK(f.model->scene()->bodies[0].meshVersion == versionBefore); // a colour is no geometry
    CHECK_FALSE(f.model->setFaceColor(body, 1, "#d93f36"));          // nothing changes
    // The 3D view gets it at once, by the number the face has in the mesh.
    REQUIRE(f.model->scene()->bodies[0].faceColors.size() == 1);
    CHECK(f.model->scene()->bodies[0].faceColors.at(1) == QColor("#d93f36"));

    // The export hands the colour on, by the number of the face.
    const auto exportedColors = [&] {
        for (const auto& item : f.model->exportBodies({})) {
            if (item.id.value == body.toStdString()) {
                return item.faceColors;
            }
        }
        return std::map<std::uint32_t, fission::core::Color>{};
    };
    REQUIRE(exportedColors().size() == 1);
    CHECK(exportedColors().begin()->first == 1);
    CHECK(exportedColors().begin()->second == fission::core::Color{0xd9, 0x3f, 0x36});

    REQUIRE(f.model->undo());
    CHECK(f.model->faceColorOf(body, 1).isEmpty());
    CHECK(f.model->scene()->bodies[0].faceColors.empty());
    CHECK(exportedColors().empty());
    REQUIRE(f.model->redo());
    REQUIRE(f.model->setFaceColor(body, 1, "")); // takes the colour off again
    CHECK(f.model->faceColorOf(body, 1).isEmpty());
}

TEST_CASE("the box round several bodies is the box of all of them", "[ui][document-model]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    const QString first = f.model->bodyIdAt(0);
    const QString second = f.model->bodyIdAt(1);
    const auto a = f.model->boundsOfBodies({first});
    const auto b = f.model->boundsOfBodies({second});
    const auto both = f.model->boundsOfBodies({first, second});
    REQUIRE(a["valid"].toBool());
    REQUIRE(both["valid"].toBool());
    for (int axis = 0; axis < 3; ++axis) {
        CHECK(both["min"].toList()[axis].toDouble() ==
              std::min(a["min"].toList()[axis].toDouble(), b["min"].toList()[axis].toDouble()));
        CHECK(both["max"].toList()[axis].toDouble() ==
              std::max(a["max"].toList()[axis].toDouble(), b["max"].toList()[axis].toDouble()));
    }
    CHECK_FALSE(f.model->boundsOfBodies({}).value("valid").toBool());
}

TEST_CASE("the palette can be adjusted and extended per project", "[ui][document-model][color]") {
    Fixture f;
    const auto start = f.model->palette();
    REQUIRE(start.size() == 10);
    const QString red = start.at(3).toMap()["color"].toString();

    CHECK_FALSE(f.model->setPaletteColor(3, "nonsense"));
    CHECK_FALSE(f.model->setPaletteColor(99, "#112233"));
    REQUIRE(f.model->setPaletteColor(3, "#112233"));
    CHECK(f.model->palette().at(3).toMap()["color"].toString() == "#112233");
    CHECK_FALSE(f.model->setPaletteColor(3, "#112233"));                     // unchanged
    CHECK(f.model->palette().at(3).toMap()["nameKey"].toString() == "blue"); // the word follows
    CHECK(f.model->resetPaletteColor(3));
    CHECK(f.model->palette().at(3).toMap()["nameKey"].toString() == "red");
    CHECK(f.model->palette().at(3).toMap()["color"].toString() == red);
    CHECK_FALSE(f.model->resetPaletteColor(3));

    const int own = f.model->addPaletteColor("#abcdef");
    REQUIRE(own == 10);
    CHECK(f.model->palette().at(own).toMap()["custom"].toBool());
    CHECK_FALSE(f.model->resetPaletteColor(own));
    CHECK_FALSE(f.model->removePaletteColor(3)); // a filament colour stays
    CHECK(f.model->removePaletteColor(own));
    CHECK(f.model->palette().size() == 10);

    f.model->setPaletteColor(0, "#445566");
    Fixture other; // a new project starts with the defaults again
    CHECK(other.model->palette().at(0).toMap()["color"].toString() ==
          start.at(0).toMap()["color"].toString());
    // ... and nothing of this is a step of the history
    CHECK_FALSE((f.model->canUndo() && f.model->nextUndo()["key"].toString() == "colorBody"));
}

TEST_CASE("filaments have a name and a material, and one colour is one filament",
          "[ui][document-model][filament]") {
    Fixture f;
    const auto entry = [&](int index) { return f.model->palette().at(index).toMap(); };
    CHECK(entry(3)["material"].toString() == "plaMatte");
    CHECK(entry(3)["name"].toString().isEmpty());
    CHECK(f.model->documentForSaving().settings().palette.empty()); // nothing adjusted

    REQUIRE(f.model->setFilamentName(3, "  Rot   PLA "));
    CHECK(entry(3)["name"].toString() == "Rot PLA");
    CHECK_FALSE(f.model->setFilamentName(3, "Rot PLA"));
    CHECK_FALSE(f.model->setFilamentName(99, "x"));
    REQUIRE(f.model->setFilamentMaterial(3, "silk"));
    CHECK_FALSE(f.model->setFilamentMaterial(3, "silk"));
    CHECK_FALSE(f.model->setFilamentMaterial(3, "gold"));
    CHECK(f.model->hasUnsavedChanges());
    const auto saved = f.model->documentForSaving().settings().palette;
    REQUIRE(saved.size() == 10);
    CHECK(saved[3].name == "Rot PLA");
    CHECK(saved[3].material == fission::core::FilamentMaterial::silk);

    // Bodies find their filament by its colour, so a colour is there only once.
    const QString blue = entry(4)["color"].toString();
    CHECK_FALSE(f.model->setPaletteColor(3, blue));
    CHECK(f.model->addPaletteColor(blue) == 4);
    CHECK(f.model->palette().size() == 10);
    CHECK(f.model->filamentIndexOf(blue) == 4);
    CHECK(f.model->filamentIndexOf("#010203") == -1);
    CHECK(f.model->filamentIndexOf("") == -1);

    REQUIRE(f.model->resetPaletteColor(3)); // back to standard: all of it
    CHECK(f.model->documentForSaving().settings().palette.empty());
}

TEST_CASE("deleting a step is one undo step and brings back the same step",
          "[ui][document-model][recipe]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    const fission::core::Document before = f.model->document();
    const int steps = f.model->historyPosition();

    REQUIRE(f.model->deletionOfStep(1)["dependents"].toList().isEmpty());
    REQUIRE(f.model->deleteSteps({1}));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.model->bodies().size() == 1);
    CHECK(f.model->historyPosition() == steps + 1);

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->document().sameContentAs(before)); // same id, number and body
    CHECK(f.model->recipe().size() == 2);
    CHECK_FALSE(f.model->deleteSteps({}));
    CHECK_FALSE(f.model->deleteSteps({7}));
}

TEST_CASE("deleting a step that others use says who needs help", "[ui][document-model][recipe]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    const QString box = f.model->bodyIdAt(0);
    const QString pin = f.model->bodyIdAt(1);
    REQUIRE_FALSE(f.model->combineBodies({box, pin}, "merge").isEmpty());
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 3);

    const QVariantMap plan = f.model->deletionOfStep(0);
    CHECK(plan["steps"].toList() == QVariantList{0});
    CHECK(plan["dependents"].toList() == QVariantList{2}); // the merge needs the box

    REQUIRE(f.model->deleteSteps({0}));
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 2);
    CHECK(f.step(1)["state"].toString() == "fails"); // the merge reports the missing input
    CHECK(f.step(1)["problem"].toMap()["code"].toString() == "inputMissing");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.step(2)["state"].toString() == "ok");
}

TEST_CASE("deleting a body that is a result takes the shapes that are only there for it",
          "[ui][document-model][recipe]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    const QString made =
        f.model->combineBodies({f.model->bodyIdAt(0), f.model->bodyIdAt(1)}, "merge");
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();

    const QVariantMap plan = f.model->deletionOfBodies({made});
    CHECK(plan["steps"].toList() == QVariantList{0, 1, 2});
    CHECK(plan["dependents"].toList().isEmpty());
    const int steps = f.model->historyPosition();
    REQUIRE(f.model->deleteSteps(plan["steps"].toList()));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().isEmpty());
    CHECK(f.model->historyPosition() == steps + 1); // all of it one step
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);

    // A shape somebody else uses stays: only the box is used by a second merge.
    Fixture g;
    REQUIRE(g.model->addShape("cylinder", false) == 1);
    REQUIRE(g.model->addShape("sphere", false) == 2);
    g.model->waitForCalculation();
    const QString box = g.model->bodyIdAt(0);
    const QString first = g.model->combineBodies({box, g.model->bodyIdAt(1)}, "merge");
    g.model->waitForCalculation();
    REQUIRE_FALSE(first.isEmpty());
    const QVariantMap sphereOnly = g.model->deletionOfBodies({g.model->bodyIdAt(1)});
    CHECK(sphereOnly["steps"].toList().size() == 1);
}

TEST_CASE("deleting a hole takes its cut with it, in the same step",
          "[ui][document-model][recipe]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->setStepValue(1, "radius", "4");
    f.model->setStepValue(1, "x", "0");
    f.model->setStepValue(1, "y", "0");
    f.model->setBodyHole(1, true);
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 3); // the box, the hole and the cut

    const QVariantMap plan = f.model->deletionOfStep(1);
    CHECK(plan["dependents"].toList().isEmpty()); // the cut is no step somebody built on
    const int steps = f.model->historyPosition();
    REQUIRE(f.model->deleteSteps({1}));
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.step(0)["state"].toString() == "ok");
    CHECK(f.model->historyPosition() == steps + 1);
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("a step can be hidden and named; both undo", "[ui][document-model][recipe]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    f.model->waitForCalculation();
    REQUIRE(f.model->setStepSuppressed(1, true));
    f.model->waitForCalculation();
    CHECK(f.step(1)["state"].toString() == "off");
    CHECK(f.step(1)["suppressed"].toBool());
    CHECK(f.model->nextUndo()["key"].toString() == "suppress");
    CHECK_FALSE(f.model->setStepSuppressed(1, true)); // already off

    REQUIRE(f.model->setStepLabel(1, "  The pin "));
    CHECK(f.step(1)["label"].toString() == "The pin");
    CHECK_FALSE(f.model->setStepLabel(1, "The pin"));
    REQUIRE(f.model->undo());
    CHECK(f.step(1)["label"].toString().isEmpty());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.step(1)["state"].toString() == "ok");
}

TEST_CASE("the time marker shows an earlier state and new steps go in at it",
          "[ui][document-model][recipe][marker]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    REQUIRE(f.model->addShape("sphere", false) == 2);
    f.model->waitForCalculation();
    REQUIRE(f.model->scene()->bodies.size() == 3);
    CHECK(f.model->marker() == -1);
    const fission::core::Document everything = f.model->document();

    REQUIRE(f.model->moveMarker(2));
    f.model->waitForCalculation();
    CHECK(f.model->marker() == 2);
    CHECK(f.step(1)["state"].toString() == "ok");
    CHECK(f.step(2)["state"].toString() == "pending"); // not calculated, not "hidden"
    CHECK_FALSE(f.step(2)["suppressed"].toBool());
    CHECK(f.model->scene()->bodies.size() == 2);
    CHECK(f.model->bodies().at(2).toMap()["beyond"].toBool());
    CHECK(f.model->bodies().at(2).toMap()["consumed"].toBool()); // not listed
    CHECK(f.model->nextUndo()["key"].toString() == "setRollback");
    CHECK_FALSE(f.model->moveMarker(2)); // already there

    // A new step lands at the marker (before the sphere) and the marker moves behind it.
    REQUIRE(f.model->addShape("cone", false) >= 0);
    f.model->waitForCalculation();
    CHECK(f.step(2)["type"].toString() == "cone");
    CHECK(f.step(3)["type"].toString() == "sphere");
    CHECK(f.model->marker() == 3);
    CHECK(f.model->scene()->bodies.size() == 3);

    // Everything undoes, step by step, to the full recipe.
    REQUIRE(f.model->undo()); // the cone
    REQUIRE(f.model->undo()); // the marker
    f.model->waitForCalculation();
    CHECK(f.model->marker() == -1);
    CHECK(f.model->document().sameContentAs(everything));
    CHECK(f.model->scene()->bodies.size() == 3);

    // Back at the end with one move.
    REQUIRE(f.model->moveMarker(1));
    REQUIRE(f.model->moveMarker(-1));
    f.model->waitForCalculation();
    CHECK(f.model->marker() == -1);
}

TEST_CASE("steps move in the recipe; a move in front of an input is refused",
          "[ui][document-model][recipe][move]") {
    Fixture f;
    REQUIRE(f.model->addShape("cylinder", false) == 1);
    REQUIRE(f.model->addShape("sphere", false) == 2);
    f.model->waitForCalculation();
    std::vector<fission::core::FeatureId> before;
    for (const auto& step : f.model->document().features()) {
        before.push_back(step.id);
    }
    REQUIRE(before.size() == 3);
    CHECK(f.model->canMoveStep(2, 1));
    REQUIRE(f.model->moveStep(2, 1));
    f.model->waitForCalculation();
    const auto& moved = f.model->document().features();
    CHECK(moved[1].id == before[2]);
    CHECK(moved[2].id == before[1]);
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->document().features()[1].id == before[1]);
    CHECK_FALSE(f.model->canMoveStep(1, 1));
    CHECK_FALSE(f.model->moveStep(5, 0));
    CHECK_FALSE(f.model->moveStep(0, -1));
}

TEST_CASE("renaming a body in the list is one step and undoes", "[ui][document-model][recipe]") {
    Fixture f;
    const QString before = f.model->bodies().at(0).toMap()["name"].toString();
    REQUIRE(f.model->setBodyName(0, " Lid "));
    CHECK(f.model->bodies().at(0).toMap()["name"].toString() == "Lid");
    CHECK(f.model->nextUndo()["key"].toString() == "nameBody");
    CHECK_FALSE(f.model->setBodyName(0, "Lid")); // unchanged
    CHECK_FALSE(f.model->setBodyName(0, "   ")); // an empty name is refused
    REQUIRE(f.model->undo());
    CHECK(f.model->bodies().at(0).toMap()["name"].toString() == before);
}

TEST_CASE("the export preview shows the net of the export, and switching it off brings the basic "
          "mesh back",
          "[ui][document-model][detail]") {
    Fixture f;
    const auto basic = f.model->scene()->bodies.at(0);
    const auto waitForVersion = [&](std::uint64_t other, bool different) {
        QElapsedTimer timer;
        timer.start();
        while ((f.model->scene()->bodies.at(0).meshVersion != other) != different &&
               timer.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        return (f.model->scene()->bodies.at(0).meshVersion != other) == different;
    };

    f.model->setExportPreview(true, 0.005, 3.0);
    REQUIRE(waitForVersion(basic.meshVersion, true));
    CHECK(f.counter->finestChord.load() == Approx(0.005));
    const auto net = f.model->scene()->bodies.at(0);
    // Every side of every triangle is a line now, on top of the edges of the body.
    CHECK(net.mesh->edges.size() > basic.mesh->edges.size() + net.mesh->triangleCount());

    f.model->setExportPreview(true, 0.05, 10.0); // other values, other mesh
    REQUIRE(waitForVersion(net.meshVersion, true));

    f.model->setExportPreview(false);
    REQUIRE(waitForVersion(basic.meshVersion, false));
    CHECK(f.model->scene()->bodies.at(0).mesh->edges.size() == basic.mesh->edges.size());
}

// --- generators (AP-4.8) ----------------------------------------------------------------------

namespace {

std::map<QString, double> valuesOf(const DocumentModel& model) {
    std::map<QString, double> values;
    for (const QVariant& entry : model.stepValues()) {
        values[entry.toMap()["name"].toString()] = entry.toMap()["value"].toDouble();
    }
    return values;
}

} // namespace

TEST_CASE("surprise me is one step in the history and undo brings the old values back",
          "[ui][document-model][generator]") {
    Fixture f;
    CHECK_FALSE(f.model->generatorInfo(0)["valid"].toBool()); // the box is none
    CHECK_FALSE(f.model->surpriseStep(0, 1));
    REQUIRE(f.model->addShape("starGenerator", false) == 1);
    f.model->waitForCalculation();
    const QVariantMap info = f.model->generatorInfo(1);
    REQUIRE(info["valid"].toBool());
    CHECK(info["variants"].toInt() == 6);
    CHECK(info["limits"].toList().size() == 6);

    const auto before = valuesOf(*f.model);
    REQUIRE(f.model->surpriseStep(1, 7));
    f.model->waitForCalculation();
    const auto thrown = valuesOf(*f.model);
    CHECK(thrown != before);
    CHECK(thrown.at("x") == before.at("x")); // it stays where it is
    CHECK(f.step(1)["state"].toString() == "ok");
    CHECK(f.model->nextUndo()["key"].toString() == "surprise");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(valuesOf(*f.model) == before);
    CHECK(f.model->nextUndo()["key"].toString() == "addFeature");
}

TEST_CASE("a tile of the gallery is one step in the history", "[ui][document-model][generator]") {
    Fixture f;
    REQUIRE(f.model->addShape("gear", false) == 1);
    f.model->waitForCalculation();
    const auto before = valuesOf(*f.model);
    CHECK_FALSE(f.model->canScale()); // a larger gear would no longer fit the others
    CHECK_FALSE(f.model->applyGeneratorVariant(1, 6));
    REQUIRE(f.model->applyGeneratorVariant(1, 1));
    f.model->waitForCalculation();
    CHECK(valuesOf(*f.model).at("teeth") == 12.0);
    CHECK(valuesOf(*f.model).at("module") == 2.0);
    CHECK(f.step(1)["state"].toString() == "ok");
    CHECK(f.model->nextUndo()["key"].toString() == "generatorVariant");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(valuesOf(*f.model) == before);
}

TEST_CASE("a value out of the limits of a generator goes back to the largest with one click",
          "[ui][document-model][generator]") {
    Fixture f;
    REQUIRE(f.model->addShape("gear", false) == 1);
    f.model->waitForCalculation();
    REQUIRE(f.model->setStepValue(1, "bore", "60"));
    f.model->waitForCalculation();
    CHECK(f.step(1)["state"].toString() != "ok");
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1)["state"].toString() == "ok");
    CHECK(valuesOf(*f.model).at("bore") == Approx(15.5)); // the foot of the teeth less 1 mm
}

TEST_CASE("a box and its lid come as one step and are moved one by one",
          "[ui][document-model][generator]") {
    Fixture f;
    REQUIRE(f.model->addShape("boxWithLid", false) == 1);
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 4); // and a step for each part that puts it in its place
    for (const int step : {1, 2, 3}) {
        CHECK(f.step(step)["state"].toString() == "ok");
    }
    CHECK(f.model->generatorBehind(1) == -1);
    CHECK(f.model->generatorBehind(2) == 1);
    CHECK(f.model->generatorBehind(3) == 1);
    // One number, two parts.
    QVariantList parts;
    for (const QVariant& body : f.model->bodies()) {
        const QVariantMap entry = body.toMap();
        if (entry["type"].toString() == "boxWithLid" && !entry["consumed"].toBool()) {
            CHECK(entry["number"].toInt() == 1);
            parts << entry["part"];
        }
    }
    CHECK(parts == QVariantList{1, 2});
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}
