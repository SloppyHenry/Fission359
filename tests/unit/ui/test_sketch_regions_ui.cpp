// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The regions of a sketch through the controller (AP-2.1g): calculated in the background, kept
// until the new ones are there, stable ids after moving and after undo and redo, shown under the
// pointer, chosen by a click, let go by Esc or a click beside. No window: the clicks are lines of
// sight straight down onto the ground plane.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QString>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/selection_controller.h"
#include "fission/ui/sketch_controller.h"
#include "fission/ui/snap_session.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::SelectionController;
using fission::ui::SketchController;
namespace core = fission::core;
namespace interaction = fission::interaction;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct NoCatching {
    NoCatching() { fission::ui::setSnappingSuppressedForTests(true); }
    ~NoCatching() { fission::ui::setSnappingSuppressedForTests(false); }
};

struct Sketching {
    Sketching() {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel);
        selection = std::make_unique<SelectionController>(model.get());
        sketch = std::make_unique<SketchController>(model.get(), selection.get());
        sketch->start();
        REQUIRE(sketch->pickGround());
        model->waitForCalculation();
        QCoreApplication::processEvents();
        REQUIRE(sketch->planeReady());
    }

    static interaction::PlaneRay down(double u, double v) {
        return {{u, v, 100.0}, {0.0, 0.0, -1.0}};
    }
    void click(double u, double v) { sketch->clickAt(down(u, v), 2.0); }
    void move(double u, double v) { sketch->pointAt(down(u, v), 2.0); }

    // A 40 x 30 rectangle and a circle of radius 10 round the middle of its right side.
    void drawRectangleAndCircle() {
        sketch->chooseTool(QStringLiteral("rectangle"));
        click(0, 0);
        click(40, 30);
        sketch->chooseTool(QStringLiteral("circle"));
        click(40, 15);
        click(50, 15);
        sketch->chooseTool(QString());
    }
    bool regionsReady() { return sketch->waitForRegions(5000); }
    std::vector<std::string> ids() const {
        std::vector<std::string> out;
        for (const auto& info : sketch->regions().regions) {
            out.push_back(info.id);
        }
        std::ranges::sort(out);
        return out;
    }

    std::shared_ptr<fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    std::unique_ptr<SelectionController> selection;
    std::unique_ptr<SketchController> sketch;
};

} // namespace

TEST_CASE("sketch regions: a rectangle and a circle over its edge show three regions",
          "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    CHECK(f.sketch->regionCount() == 0);
    f.drawRectangleAndCircle();
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->regionCount() == 3);
    // the lens is half a circle: r = 10
    double smallest = 1e300;
    for (const auto& info : f.sketch->regions().regions) {
        smallest = std::min(smallest, info.shape.area);
    }
    CHECK(smallest == Approx(3.14159265358979 * 100.0 / 2.0).epsilon(1e-9));
    CHECK(f.sketch->regions().rejected == 0);
}

TEST_CASE("sketch regions: the old regions stay until the new ones are there",
          "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(0, 0);
    f.click(40, 30);
    REQUIRE(f.regionsReady());
    REQUIRE(f.sketch->regionCount() == 1);
    f.sketch->chooseTool(QStringLiteral("circle"));
    f.click(20, 15);
    f.click(25, 15); // the calculation is asked for now, its result comes with the next events
    CHECK(f.sketch->regionsBusy());
    CHECK(f.sketch->regionCount() == 1); // still the old one
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->regionCount() == 2);
    CHECK_FALSE(f.sketch->regionsBusy());
}

TEST_CASE("sketch regions: ids stay when an element moves and after undo and redo",
          "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    f.drawRectangleAndCircle();
    REQUIRE(f.regionsReady());
    const auto before = f.ids();
    REQUIRE(before.size() == 3);

    // the circle (the last element) moves a little to the left and gets smaller
    const auto elements = f.model->sketchElements(f.sketch->step());
    const std::string circle = elements.back().id;
    interaction::SketchEdit edit;
    edit.moves.push_back({circle, {{38, 14}, {44, 14}}});
    REQUIRE(f.model->applySketchEdit(f.sketch->step(), edit, QStringLiteral("trimSketch")));
    REQUIRE(f.regionsReady());
    CHECK(f.ids() == before);

    REQUIRE(f.model->undo());
    REQUIRE(f.regionsReady());
    CHECK(f.ids() == before);
    REQUIRE(f.model->redo());
    REQUIRE(f.regionsReady());
    CHECK(f.ids() == before);

    // taking the circle away leaves the rectangle's region with a new id
    interaction::SketchEdit remove;
    remove.removed.push_back(circle);
    REQUIRE(f.model->applySketchEdit(f.sketch->step(), remove, QStringLiteral("trimSketch")));
    REQUIRE(f.regionsReady());
    REQUIRE(f.sketch->regionCount() == 1);
    CHECK(std::ranges::find(before, f.ids().front()) == before.end());
}

TEST_CASE(
    "sketch regions: the pointer shows one, a click chooses it, Esc and a click beside let go",
    "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    f.drawRectangleAndCircle();
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->hoveredRegion().isEmpty());
    f.move(10, 15); // inside the rectangle only
    const QString rectangleOnly = f.sketch->hoveredRegion();
    CHECK_FALSE(rectangleOnly.isEmpty());
    f.move(40, 15); // in the lens
    CHECK_FALSE(f.sketch->hoveredRegion().isEmpty());
    CHECK(f.sketch->hoveredRegion() != rectangleOnly);
    f.move(-30, -30); // beside everything
    CHECK(f.sketch->hoveredRegion().isEmpty());

    CHECK(f.sketch->selectedRegion().isEmpty());
    f.click(10, 15);
    CHECK(f.sketch->selectedRegion() == rectangleOnly);
    // the other part of the circle (8 px from its rim: nearer would choose the circle itself)
    f.click(46, 15);
    CHECK_FALSE(f.sketch->selectedRegion().isEmpty());
    CHECK(f.sketch->selectedRegion() != rectangleOnly);
    f.click(-30, -30); // a click beside lets go
    CHECK(f.sketch->selectedRegion().isEmpty());

    f.click(10, 15);
    REQUIRE_FALSE(f.sketch->selectedRegion().isEmpty());
    f.sketch->escape(); // lets go, the sketch stays
    CHECK(f.sketch->selectedRegion().isEmpty());
    CHECK(f.sketch->active());
    f.sketch->escape();
    CHECK_FALSE(f.sketch->active());
}

TEST_CASE("sketch regions: a click with a tool on draws and does not choose",
          "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    f.drawRectangleAndCircle();
    REQUIRE(f.regionsReady());
    f.sketch->chooseTool(QStringLiteral("point"));
    f.click(10, 15);
    CHECK(f.sketch->selectedRegion().isEmpty());
    CHECK(f.model->sketchElements(f.sketch->step()).back().kind == core::SketchElementKind::point);
}

TEST_CASE("sketch regions: an open chain and helper lines give none; leaving forgets them",
          "[ui][sketchregions]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(0, 0);
    f.click(40, 0);
    f.click(40, 30);
    f.sketch->escape();
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->regionCount() == 0);
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.sketch->toggleHelperLine();
    f.click(0, 0);
    f.click(20, 20);
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->regionCount() == 0); // a helper rectangle forms no area
    f.sketch->toggleHelperLine();
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(0, 0);
    f.click(20, 20);
    REQUIRE(f.regionsReady());
    CHECK(f.sketch->regionCount() == 1);
    f.sketch->finish();
    CHECK(f.sketch->regionCount() == 0);
}

TEST_CASE("sketch regions: a chosen region is pulled into a body of 10 mm (AP-2.3b)",
          "[ui][sketchregions][extrude]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(0, 0);
    f.click(40, 30);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    REQUIRE(f.ids().size() == 1);
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantList before = f.model->recipe();
    REQUIRE_FALSE(before.isEmpty());
    const QVariantMap sketchStep = before.back().toMap();
    REQUIRE(sketchStep.value(QStringLiteral("type")).toString() == QStringLiteral("sketch"));
    const QString sketchId = sketchStep.value(QStringLiteral("id")).toString();

    // An unknown region still makes the step; the step shows the error (never a guessed region).
    CHECK_FALSE(f.model->addExtrude(sketchId, QStringLiteral("nothing"), 20, 15).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() !=
          QStringLiteral("ok"));
    f.model->undo();
    CHECK(f.model->addExtrude(QStringLiteral("not-a-step"), region, 20, 15).isEmpty());

    const QString body = f.model->addExtrude(sketchId, region, 20, 15);
    REQUIRE_FALSE(body.isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantMap last = f.model->recipe().back().toMap();
    CHECK(last.value(QStringLiteral("type")).toString() == QStringLiteral("extrude"));
    CHECK(last.value(QStringLiteral("state")).toString() == QStringLiteral("ok"));
    CHECK(f.model->nextUndo().value(QStringLiteral("key")).toString() == QStringLiteral("extrude"));
}

namespace {

// The face called `name` of the first body (its number), 0 if there is none.
int faceNamed(DocumentModel& model, const QString& name) {
    const auto result = model.result();
    for (const auto& [id, body] : result->bodies) {
        for (const auto& face : body.faces) {
            if (face.name.ends_with(name.toStdString())) {
                return static_cast<int>(face.faceId);
            }
        }
    }
    return 0;
}

// The word "mode" of the step `stepId`, "" when it has none.
// The bodies listed on their own (not used up in a result).
int shownBodies(const DocumentModel& model) {
    int count = 0;
    for (const QVariant& body : model.bodies()) {
        count += body.toMap().value(QStringLiteral("consumed")).toBool() ? 0 : 1;
    }
    return count;
}

std::string modeOf(DocumentModel& model, const QString& stepId) {
    const core::Feature* step = model.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr) {
        return {};
    }
    const auto mode = step->texts.find("mode");
    return mode != step->texts.end() ? mode->second : std::string();
}

} // namespace

TEST_CASE("sketch regions: pulled from a sketch on a face, it joins that body; pulled in, it "
          "cuts (AP-2.3b3)",
          "[ui][sketchregions][extrude]") {
    NoCatching free;
    Sketching f;
    f.sketch->finish(); // the ground sketch is empty: leaving it removes it
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    REQUIRE(f.model->addShape(QStringLiteral("box"), false) >= 0);
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const int bodiesBefore = shownBodies(*f.model);
    REQUIRE(bodiesBefore == 1);

    f.sketch->start();
    REQUIRE(f.sketch->pickFace(f.model->bodyIdAt(0), faceNamed(*f.model, "/box/top")));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(-2, -2);
    f.click(2, 2);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    REQUIRE(f.ids().size() == 1);
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantMap sketchStep = f.model->recipe().back().toMap();
    REQUIRE(sketchStep.value(QStringLiteral("type")).toString() == QStringLiteral("sketch"));
    const QString sketchId = sketchStep.value(QStringLiteral("id")).toString();

    const QString body = f.model->addExtrude(sketchId, region, 0, 0);
    REQUIRE_FALSE(body.isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantList recipe = f.model->recipe();
    const QVariantMap last = recipe.back().toMap();
    REQUIRE(last.value(QStringLiteral("type")).toString() == QStringLiteral("extrude"));
    CHECK(last.value(QStringLiteral("state")).toString() == QStringLiteral("ok"));
    const QString lastId = last.value(QStringLiteral("id")).toString();
    const int lastIndex = f.model->stepIndexOfId(lastId);
    REQUIRE(lastIndex >= 0);
    CHECK(modeOf(*f.model, lastId) == "merge");
    CHECK(shownBodies(*f.model) == bodiesBefore);

    // Pulled into the body it cuts it: the mode follows the sign of the distance.
    REQUIRE(f.model->setStepValue(lastIndex, QStringLiteral("distance"), QStringLiteral("-1")));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    CHECK(modeOf(*f.model, lastId) == "subtract");
    CHECK(shownBodies(*f.model) == bodiesBefore);

    // One undo step brings the distance and the mode back.
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(modeOf(*f.model, lastId) == "merge");
    f.model->selectStep(lastIndex);
    bool distanceSeen = false;
    for (const QVariant& entry : f.model->stepValues()) {
        const QVariantMap value = entry.toMap();
        if (value.value(QStringLiteral("name")).toString() == QStringLiteral("distance")) {
            CHECK(value.value(QStringLiteral("value")).toDouble() == Approx(10.0));
            distanceSeen = true;
        }
    }
    CHECK(distanceSeen);
}

TEST_CASE("sketch regions: the mode of a pull on a body goes round new, join, cut (AP-2.3)",
          "[ui][sketchregions][extrude]") {
    NoCatching free;
    Sketching f;
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    REQUIRE(f.model->addShape(QStringLiteral("box"), false) >= 0);
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    f.sketch->start();
    REQUIRE(f.sketch->pickFace(f.model->bodyIdAt(0), faceNamed(*f.model, "/box/top")));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(-2, -2);
    f.click(2, 2);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QString sketchId =
        f.model->recipe().back().toMap().value(QStringLiteral("id")).toString();
    REQUIRE_FALSE(f.model->addExtrude(sketchId, region, 0, 0).isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QString id = f.model->recipe().back().toMap().value(QStringLiteral("id")).toString();
    const int index = f.model->stepIndexOfId(id);
    REQUIRE(index >= 0);
    CHECK(modeOf(*f.model, id) == "merge");

    CHECK(f.model->cycleExtrudeMode(index) == QStringLiteral("subtract"));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(modeOf(*f.model, id) == "subtract");
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    // The faces to stop at: the box has a bottom 20 mm below the sketch on its top (and the top
    // itself lies in the sketch plane and is left out).
    const QVariantList reach = f.model->extrudeReachFaces(index);
    REQUIRE(reach.size() == 1);
    CHECK(reach.front().toMap().value(QStringLiteral("number")).toInt() ==
          faceNamed(*f.model, "/box/bottom"));
    CHECK(std::abs(reach.front().toMap().value(QStringLiteral("distance")).toDouble()) ==
          Approx(20.0));
    CHECK(f.model->extrudeReachFaces(-1).isEmpty());
    // Cut as far as the bottom face of the box, or clean through.
    CHECK(f.model->setExtrudeReach(index, QStringLiteral("toFace"),
                                   faceNamed(*f.model, "/box/bottom")));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    // The typed distance does not act up to a face or through everything: no field, no arrow.
    const auto distanceShown = [&] {
        f.model->selectStep(index);
        f.model->waitForCalculation();
        QCoreApplication::processEvents();
        bool field = false;
        for (const QVariant& entry : f.model->stepValues()) {
            const QVariantMap value = entry.toMap();
            field = field || (value.value(QStringLiteral("name")).toString() == "distance" &&
                              value.value(QStringLiteral("group")).toString() == "size");
        }
        bool arrow = false;
        for (const QVariant& entry : f.model->stepHandles()) {
            arrow = arrow || entry.toMap().value(QStringLiteral("parameter")).toString() ==
                                 QStringLiteral("distance");
        }
        return std::pair{field, arrow};
    };
    CHECK(f.model->setExtrudeReach(index, QStringLiteral("throughAll"), 0));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(distanceShown() == std::pair{false, false});
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    CHECK(f.model->setExtrudeReach(index, QStringLiteral("distance"), 0));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(distanceShown() == std::pair{true, true});
    CHECK_FALSE(f.model->setExtrudeReach(index, QStringLiteral("toFace"), 4242));
    CHECK_FALSE(f.model->setExtrudeReach(index, QStringLiteral("sideways"), 0));
    f.model->waitForCalculation();
    CHECK(f.model->cycleExtrudeMode(index) == QStringLiteral("new"));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(modeOf(*f.model, id) == "new");
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    CHECK(f.model->cycleExtrudeMode(index) == QStringLiteral("merge"));
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(modeOf(*f.model, id) == "merge");

    // One undo step goes back one mode.
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    CHECK(modeOf(*f.model, id) == "new");
    // Not a pull, or a pull on the ground: nothing to cycle.
    CHECK(f.model->cycleExtrudeMode(-1).isEmpty());
    CHECK(f.model->cycleExtrudeMode(0).isEmpty());
}

TEST_CASE("sketch regions: a chosen region is spun into a round body (AP-2.3c)",
          "[ui][sketchregions][revolve]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(10, 0);
    f.click(20, 30);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QString sketchId =
        f.model->recipe().back().toMap().value(QStringLiteral("id")).toString();
    CHECK(f.model->addRevolve(QStringLiteral("not-a-step"), region, 15, 15).isEmpty());
    REQUIRE_FALSE(f.model->addRevolve(sketchId, region, 15, 15).isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantMap last = f.model->recipe().back().toMap();
    CHECK(last.value(QStringLiteral("type")).toString() == QStringLiteral("revolve"));
    CHECK(last.value(QStringLiteral("state")).toString() == QStringLiteral("ok"));
    CHECK(f.model->nextUndo().value(QStringLiteral("key")).toString() == QStringLiteral("revolve"));
}

TEST_CASE("sketch regions: pulled from the ground, a new body (AP-2.3b3)",
          "[ui][sketchregions][extrude]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(0, 0);
    f.click(40, 30);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    REQUIRE(f.ids().size() == 1);
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantMap sketchStep = f.model->recipe().back().toMap();
    REQUIRE(sketchStep.value(QStringLiteral("type")).toString() == QStringLiteral("sketch"));
    const QString sketchId = sketchStep.value(QStringLiteral("id")).toString();
    const int bodiesBefore = shownBodies(*f.model);
    REQUIRE(bodiesBefore == 0);

    const QString body = f.model->addExtrude(sketchId, region, 20, 15);
    REQUIRE_FALSE(body.isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantMap last = f.model->recipe().back().toMap();
    CHECK(last.value(QStringLiteral("type")).toString() == QStringLiteral("extrude"));
    CHECK(last.value(QStringLiteral("state")).toString() == QStringLiteral("ok"));
    CHECK(modeOf(*f.model, last.value(QStringLiteral("id")).toString()) == "new");
    CHECK(shownBodies(*f.model) == bodiesBefore + 1);
}

TEST_CASE("sketch regions: deleting a sketch that is pulled names the pull as needing help "
          "(AP-2.3b3)",
          "[ui][sketchregions][extrude]") {
    NoCatching free;
    Sketching f;
    f.sketch->chooseTool(QStringLiteral("rectangle"));
    f.click(0, 0);
    f.click(40, 30);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    REQUIRE(f.ids().size() == 1);
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    int sketchIndex = -1;
    const QVariantList recipe = f.model->recipe();
    for (int i = 0; i < recipe.size(); ++i) {
        const QVariantMap entry = recipe.at(i).toMap();
        if (entry.value(QStringLiteral("type")).toString() == QStringLiteral("sketch")) {
            sketchIndex = i;
        }
    }
    REQUIRE(sketchIndex >= 0);
    const QString sketchId = recipe.at(sketchIndex).toMap().value(QStringLiteral("id")).toString();

    const QString body = f.model->addExtrude(sketchId, region, 20, 15);
    REQUIRE_FALSE(body.isEmpty());
    f.model->waitForCalculation();
    QCoreApplication::processEvents();
    const QVariantList after = f.model->recipe();
    REQUIRE(after.size() == sketchIndex + 2);
    const int extrudeIndex = static_cast<int>(after.size()) - 1;
    CHECK(after.back().toMap().value(QStringLiteral("type")).toString() ==
          QStringLiteral("extrude"));

    const QVariantMap plan = f.model->deletionOfStep(sketchIndex);
    CHECK(plan.value(QStringLiteral("dependents")).toList().contains(QVariant(extrudeIndex)));
}

namespace {

void settle(DocumentModel& model) {
    model.waitForCalculation();
    QCoreApplication::processEvents();
}

QString lastStepId(const DocumentModel& model) {
    return model.recipe().back().toMap().value(QStringLiteral("id")).toString();
}

// A circle of radius 5 on the ground (finished sketch); gives the id of the sketch and the region.
std::pair<QString, QString> circleOnTheGround(Sketching& f) {
    f.sketch->chooseTool(QStringLiteral("circle"));
    f.click(0, 0);
    f.click(5, 0);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    settle(*f.model);
    return {lastStepId(*f.model), region};
}

// A second sketch on the upright XZ plane with two separate upright lines from the ground.
QString twoUprightLines(Sketching& f) {
    f.sketch->start();
    REQUIRE(f.sketch->pickGround());
    settle(*f.model);
    const QString id = lastStepId(*f.model);
    f.model->setStepText(f.model->stepIndexOfId(id), QStringLiteral("basePlane"),
                         QStringLiteral("xz"));
    settle(*f.model);
    REQUIRE(f.sketch->planeReady());
    const auto along = [&](double u, double v) {
        f.sketch->clickAt({{u, -100.0, v}, {0.0, 1.0, 0.0}}, 2.0);
    };
    for (const double u : {0.0, 20.0}) {
        f.sketch->chooseTool(QStringLiteral("line"));
        along(u, 0);
        along(u, 30);
        f.sketch->chooseTool(QString());
    }
    REQUIRE(f.model->sketchElements(id).size() == 2);
    f.sketch->finish();
    settle(*f.model);
    return id;
}

QString chosenPath(const DocumentModel& model, int index) {
    for (const QVariant& entry : model.sweepPaths(index)) {
        const QVariantMap path = entry.toMap();
        if (path.value(QStringLiteral("chosen")).toBool()) {
            return path.value(QStringLiteral("elements")).toString();
        }
    }
    return {};
}

} // namespace

TEST_CASE("sketch regions: an area is swept along a path of another sketch (AP-2.3f)",
          "[ui][sketchregions][sweep]") {
    NoCatching free;
    Sketching f;
    const auto [profile, region] = circleOnTheGround(f);
    // Without a second sketch there is no path, and nothing is added.
    const auto stepsBefore = f.model->recipe().size();
    CHECK_FALSE(f.model->canSweep(profile, region, 0, 0));
    CHECK(f.model->addSweep(profile, region, 0, 0).isEmpty());
    CHECK(f.model->recipe().size() == stepsBefore);

    const QString path = twoUprightLines(f);
    CHECK(f.model->canSweep(profile, region, 0, 0));
    CHECK(f.model->addSweep(QStringLiteral("not-a-step"), region, 0, 0).isEmpty());
    const QString body = f.model->addSweep(profile, region, 0, 0);
    REQUIRE_FALSE(body.isEmpty());
    settle(*f.model);
    const QVariantMap last = f.model->recipe().back().toMap();
    CHECK(last.value(QStringLiteral("type")).toString() == QStringLiteral("sweep"));
    CHECK(last.value(QStringLiteral("state")).toString() == QStringLiteral("ok"));
    CHECK(shownBodies(*f.model) == 1);
    CHECK(f.model->nextUndo().value(QStringLiteral("key")).toString() == QStringLiteral("sweep"));

    const int index = f.model->stepIndexOfId(lastStepId(*f.model));
    const QVariantList paths = f.model->sweepPaths(index);
    REQUIRE(paths.size() == 2);
    int chosen = 0;
    for (const QVariant& entry : paths) {
        const QVariantMap option = entry.toMap();
        CHECK(option.value(QStringLiteral("sketch")).toString() == path);
        CHECK(option.value(QStringLiteral("sketchNumber")).toInt() == 2);
        CHECK(option.value(QStringLiteral("lines")).toInt() == 1);
        CHECK_FALSE(option.value(QStringLiteral("closed")).toBool());
        chosen += option.value(QStringLiteral("chosen")).toBool() ? 1 : 0;
    }
    CHECK(chosen == 1);
    CHECK(f.model->sweepPaths(-1).isEmpty());
    CHECK(f.model->sweepPaths(0).isEmpty());

    // One undo step removes the sweep and its body.
    REQUIRE(f.model->undo());
    settle(*f.model);
    CHECK(f.model->recipe().size() == stepsBefore + 1);
    CHECK(shownBodies(*f.model) == 0);
    REQUIRE(f.model->redo());
    settle(*f.model);
    CHECK(shownBodies(*f.model) == 1);
}

TEST_CASE("sketch regions: the path of a sweep is changed in one step (AP-2.3f)",
          "[ui][sketchregions][sweep]") {
    NoCatching free;
    Sketching f;
    const auto [profile, region] = circleOnTheGround(f);
    const QString path = twoUprightLines(f);
    REQUIRE_FALSE(f.model->addSweep(profile, region, 0, 0).isEmpty());
    settle(*f.model);
    const int index = f.model->stepIndexOfId(lastStepId(*f.model));
    const QString first = chosenPath(*f.model, index);
    REQUIRE_FALSE(first.isEmpty());
    QString other;
    for (const QVariant& entry : f.model->sweepPaths(index)) {
        const QString elements = entry.toMap().value(QStringLiteral("elements")).toString();
        if (elements != first) {
            other = elements;
        }
    }
    REQUIRE_FALSE(other.isEmpty());

    // Another chain of the same sketch.
    CHECK(f.model->setSweepPath(index, path, other));
    settle(*f.model);
    CHECK(chosenPath(*f.model, index) == other);
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    // Choosing it again changes nothing, so one undo goes back to the first path.
    CHECK(f.model->setSweepPath(index, path, other));
    REQUIRE(f.model->undo());
    settle(*f.model);
    CHECK(chosenPath(*f.model, index) == first);

    CHECK_FALSE(f.model->setSweepPath(-1, path, other));
    CHECK_FALSE(f.model->setSweepPath(99, path, other));
    CHECK_FALSE(f.model->setSweepPath(0, path, other)); // not a sweep
    CHECK_FALSE(f.model->setSweepPath(index, QStringLiteral("not-a-step"), other));
    CHECK_FALSE(f.model->setSweepPath(index, path, QString()));
}

TEST_CASE("sketch regions: a circle on a side of a box is swept along a line on the ground "
          "(AP-2.3f)",
          "[ui][sketchregions][sweep]") {
    NoCatching free;
    Sketching f;
    f.sketch->finish();
    settle(*f.model);
    f.model->addDemoBox(); // the box a new document starts with
    settle(*f.model);
    // The path: from the right side of the box (x = 10) away from it, on the ground.
    f.sketch->start();
    REQUIRE(f.sketch->pickGround());
    settle(*f.model);
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(10, 0);
    f.click(40, 0);
    f.sketch->chooseTool(QString());
    f.sketch->finish();
    settle(*f.model);
    // The profile: a circle on that side.
    f.sketch->start();
    const int right = faceNamed(*f.model, "/box/right");
    REQUIRE(f.sketch->pickFace(f.model->bodyIdAt(0), right));
    settle(*f.model);
    const QString profile = lastStepId(*f.model);
    const auto plane = f.model->sketchResult(profile)->plane;
    REQUIRE(plane.has_value());
    CHECK(plane->origin().x == Approx(10.0));
    f.sketch->chooseTool(QStringLiteral("circle"));
    const auto onFace = [&](double u, double v) {
        const auto o = plane->origin();
        const auto a = plane->uAxis();
        const auto b = plane->vAxis();
        const interaction::PlaneRay ray{
            {o.x + u * a.x + v * b.x + 100.0, o.y + u * a.y + v * b.y, o.z + u * a.z + v * b.z},
            {-1.0, 0.0, 0.0}};
        f.sketch->clickAt(ray, 2.0);
    };
    onFace(0, 0);
    onFace(4, 0);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    // The button asks while the sketch of the profile is still open.
    settle(*f.model);
    CHECK(f.model->canSweep(profile, region, 0, 0));
    f.sketch->finish();
    settle(*f.model);

    REQUIRE_FALSE(f.model->addSweep(profile, region, 0, 0).isEmpty());
    settle(*f.model);
    const QString step = lastStepId(*f.model);
    const int index = f.model->stepIndexOfId(step);
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
    // A sketch on a body: the sweep can join it or cut it, like a pull.
    CHECK(f.model->canCycleExtrudeMode(index));
    CHECK(f.model->cycleExtrudeMode(index) == QStringLiteral("merge"));
    settle(*f.model);
    CHECK(modeOf(*f.model, step) == "merge");
    CHECK(f.model->recipe().back().toMap().value(QStringLiteral("state")).toString() ==
          QStringLiteral("ok"));
}

namespace {

// A circle (centre at the origin) on the ground plane, moved up to the height `z`; gives the id of
// the sketch and the region.
std::pair<QString, QString> circleAtHeight(Sketching& f, double radius, const char* z) {
    f.sketch->start();
    REQUIRE(f.sketch->pickGround());
    settle(*f.model);
    const QString id = lastStepId(*f.model);
    f.sketch->chooseTool(QStringLiteral("circle"));
    f.click(0, 0);
    f.click(radius, 0);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    settle(*f.model);
    REQUIRE(f.model->setStepValue(f.model->stepIndexOfId(id), QStringLiteral("z"),
                                  QString::fromLatin1(z)));
    settle(*f.model);
    return {id, region};
}

// Which sketches (by number) the loft at `index` blends.
std::vector<int> chosenSketches(const DocumentModel& model, int index) {
    std::vector<int> chosen;
    for (const QVariant& entry : model.loftProfiles(index)) {
        const QVariantMap profile = entry.toMap();
        if (profile.value(QStringLiteral("chosen")).toBool()) {
            chosen.push_back(profile.value(QStringLiteral("sketchNumber")).toInt());
        }
    }
    return chosen;
}

QString stateOfLastStep(const DocumentModel& model) {
    return model.recipe().back().toMap().value(QStringLiteral("state")).toString();
}

} // namespace

TEST_CASE("sketch regions: an area is blended with the areas of other sketches (AP-2.3g)",
          "[ui][sketchregions][loft]") {
    NoCatching free;
    Sketching f;
    const auto [lower, region] = circleOnTheGround(f);
    // Without a second sketch there is no partner, and nothing is added.
    const auto stepsBefore = f.model->recipe().size();
    CHECK_FALSE(f.model->canLoft(lower, region));
    CHECK(f.model->addLoft(lower, region, 0, 0).isEmpty());
    CHECK(f.model->recipe().size() == stepsBefore);
    // A sketch in the same plane is no partner either.
    const QString flat = circleAtHeight(f, 3, "0").first;
    CHECK_FALSE(f.model->canLoft(lower, region));

    const auto [upper, upperRegion] = circleAtHeight(f, 3, "20");
    CHECK(f.model->canLoft(lower, region));
    CHECK(f.model->addLoft(QStringLiteral("not-a-step"), region, 0, 0).isEmpty());
    CHECK(f.model->addLoft(lower, QStringLiteral("not-an-area"), 0, 0).isEmpty());
    const QString body = f.model->addLoft(lower, region, 0, 0);
    REQUIRE_FALSE(body.isEmpty());
    settle(*f.model);
    const QVariantMap last = f.model->recipe().back().toMap();
    CHECK(last.value(QStringLiteral("type")).toString() == QStringLiteral("loft"));
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));
    CHECK(shownBodies(*f.model) == 1);
    CHECK(f.model->nextUndo().value(QStringLiteral("key")).toString() == QStringLiteral("loft"));

    const int index = f.model->stepIndexOfId(lastStepId(*f.model));
    CHECK(f.model->loftProfiles(index).size() == 3);
    // The sketch in the plane of the chosen one is left out.
    CHECK(chosenSketches(*f.model, index) == std::vector<int>{1, 3});
    CHECK(f.model->loftProfiles(-1).isEmpty());
    CHECK(f.model->loftProfiles(0).isEmpty());
    // On the ground there is nothing to join or cut.
    CHECK_FALSE(f.model->canCycleExtrudeMode(index));

    // One undo step removes the loft and its body.
    REQUIRE(f.model->undo());
    settle(*f.model);
    CHECK(f.model->recipe().size() == stepsBefore + 2);
    CHECK(shownBodies(*f.model) == 0);
}

TEST_CASE("sketch regions: the profiles of a loft follow the recipe and change in one step "
          "(AP-2.3g)",
          "[ui][sketchregions][loft]") {
    NoCatching free;
    Sketching f;
    const QString first = circleOnTheGround(f).first;
    const auto [middle, region] = circleAtHeight(f, 3, "10");
    const QString last = circleAtHeight(f, 6, "20").first;
    // Started in the middle sketch, the profiles still follow the recipe.
    REQUIRE_FALSE(f.model->addLoft(middle, region, 0, 0).isEmpty());
    settle(*f.model);
    const QString step = lastStepId(*f.model);
    const int index = f.model->stepIndexOfId(step);
    CHECK(chosenSketches(*f.model, index) == std::vector<int>{1, 2, 3});
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));

    CHECK(f.model->setLoftProfile(index, middle, false));
    settle(*f.model);
    CHECK(chosenSketches(*f.model, index) == std::vector<int>{1, 3});
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));
    // Two profiles always stay.
    CHECK_FALSE(f.model->setLoftProfile(index, first, false));
    CHECK_FALSE(f.model->setLoftProfile(index, last, false));
    CHECK_FALSE(f.model->setLoftProfile(index, QStringLiteral("not-a-step"), true));
    CHECK_FALSE(f.model->setLoftProfile(0, first, false)); // not a loft
    // Switching it off again changes nothing, so one undo brings the middle profile back.
    CHECK(f.model->setLoftProfile(index, middle, false));
    REQUIRE(f.model->undo());
    settle(*f.model);
    CHECK(chosenSketches(*f.model, index) == std::vector<int>{1, 2, 3});
    // Back in, it takes its place in the middle.
    CHECK(f.model->setLoftProfile(index, middle, false));
    CHECK(f.model->setLoftProfile(index, middle, true));
    settle(*f.model);
    CHECK(chosenSketches(*f.model, index) == std::vector<int>{1, 2, 3});
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));

    // Straight edges: one undo step, and the switch is not a text field.
    CHECK(f.model->setStepText(index, QStringLiteral("ruled"), QStringLiteral("true")));
    settle(*f.model);
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));
    const auto ruled = [&] {
        return f.model->document()
            .findFeature(core::FeatureId{step.toStdString()})
            ->texts.at("ruled");
    };
    CHECK(ruled() == "true");
    REQUIRE(f.model->undo());
    settle(*f.model);
    CHECK(ruled() == "false");
}

TEST_CASE("sketch regions: a loft from a sketch on a body can join or cut it (AP-2.3g)",
          "[ui][sketchregions][loft]") {
    NoCatching free;
    Sketching f;
    f.sketch->finish();
    settle(*f.model);
    REQUIRE(f.model->addShape(QStringLiteral("box"), false) >= 0);
    settle(*f.model);
    // A profile far above the box and one on its top.
    const QString above = circleAtHeight(f, 2, "40").first;
    f.sketch->start();
    const int top = faceNamed(*f.model, "/box/top");
    REQUIRE(f.sketch->pickFace(f.model->bodyIdAt(0), top));
    settle(*f.model);
    const QString onTop = lastStepId(*f.model);
    const auto plane = f.model->sketchResult(onTop)->plane;
    REQUIRE(plane.has_value());
    f.sketch->chooseTool(QStringLiteral("circle"));
    const auto onFace = [&](double u, double v) {
        const auto o = plane->origin();
        const auto a = plane->uAxis();
        const auto b = plane->vAxis();
        const interaction::PlaneRay ray{
            {o.x + u * a.x + v * b.x, o.y + u * a.y + v * b.y, o.z + u * a.z + v * b.z + 100.0},
            {0.0, 0.0, -1.0}};
        f.sketch->clickAt(ray, 2.0);
    };
    onFace(0, 0);
    onFace(4, 0);
    f.sketch->chooseTool(QString());
    REQUIRE(f.regionsReady());
    const QString region = QString::fromStdString(f.ids().front());
    f.sketch->finish();
    settle(*f.model);

    REQUIRE_FALSE(f.model->addLoft(onTop, region, 0, 0).isEmpty());
    settle(*f.model);
    const QString step = lastStepId(*f.model);
    const int index = f.model->stepIndexOfId(step);
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));
    CHECK(modeOf(*f.model, step) == "new");
    CHECK(f.model->canCycleExtrudeMode(index));
    CHECK(f.model->cycleExtrudeMode(index) == QStringLiteral("merge"));
    settle(*f.model);
    CHECK(modeOf(*f.model, step) == "merge");
    CHECK(stateOfLastStep(*f.model) == QStringLiteral("ok"));
    CHECK(shownBodies(*f.model) == 1);
    CHECK_FALSE(above.isEmpty());
}
