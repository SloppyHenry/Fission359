// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A hole lies where its cut is, also when the body was laid down after the cut (AP-3.6e): shown,
// measured and pulled there, while the values stay those of its own step.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QPointF>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <memory>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/rotation.h"
#include "fission/ui/distance_controller.h"
#include "fission/ui/document_model.h"
#include "fission/ui/gizmo_controller.h"
#include "fission/ui/rotate_controller.h"
#include "fission/ui/scale_controller.h"
#include "fission/ui/sketch_controller.h"
#include "fission/ui/viewport_3d.h"

using Catch::Approx;
using namespace fission;
using fission::ui::DocumentModel;
using fission::ui::Viewport3D;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

// A box of 20 x 10 mm, 60 mm tall, with a hole of 6 mm from top to bottom at x = 4.
struct Drilled {
    std::shared_ptr<const geo::GeometryKernel> kernel = geo::occt::makeKernel();
    DocumentModel model{kernel};
    Viewport3D viewport;
    int pin = -1;

    Drilled() {
        application();
        model.addDemoBox();
        set(0, "height", "60");
        set(0, "depth", "10");
        pin = drill();
        set(pin, "radius", "3");
        set(pin, "height", "80");
        set(pin, "z", "-5");
        set(pin, "x", "4");
        viewport.setProperty("animated", false);
        viewport.setWidth(1000.0);
        viewport.setHeight(600.0);
        viewport.setCamera(35.0, 30.0, 300.0);
        sync();
    }
    int drill() {
        const int step = model.startPlacing("cylinder", true, 0.0, 0.0, 0.0);
        model.finishPlacing();
        model.waitForCalculation();
        return step;
    }
    void sync() {
        model.waitForCalculation();
        viewport.setScene(model.scene());
    }
    void set(int step, const char* name, const char* value) {
        model.waitForCalculation();
        REQUIRE(model.setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(value)));
        model.waitForCalculation();
    }
    QString ghost() const { return model.bodyOfStep(pin); }
    QString shown() {
        model.waitForCalculation();
        const auto bodies = model.exportBodies({});
        REQUIRE(bodies.size() == 1);
        return QString::fromStdString(bodies.front().id.value);
    }
    // Tips it over about the X axis; returns the number of the step that does it.
    int layDown() {
        REQUIRE_FALSE(
            model.orientBody(shown(), {1, 0, 0, 0, 0, 1, 0, -1, 0}, {0, 1, 0}, 5.0).isEmpty());
        sync();
        return static_cast<int>(model.recipe().size()) - 1;
    }
    geo::Bounds box(const QString& body) {
        model.waitForCalculation();
        const auto found = model.bodyBounds(body);
        REQUIRE(found.has_value());
        return *found;
    }
    geo::Point3d middle(const QString& body) {
        const auto b = box(body);
        return {(b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, (b.min.z + b.max.z) / 2};
    }
    double value(int step, const char* name) const {
        const auto& feature = model.document().features()[static_cast<std::size_t>(step)];
        return model.result()->state(feature.id)->params.at(name).value;
    }
    const render::RenderBody& drawn(const QString& body) {
        const auto scene = model.scene();
        for (const auto& candidate : scene->bodies) {
            if (candidate.id == body.toStdString()) {
                return candidate;
            }
        }
        FAIL("the body is not in the scene");
        return scene->bodies.front();
    }
    // The hole as it is shown has no material of the body in it, and touches the body.
    bool fits(int hole) {
        model.waitForCalculation();
        model.selectStep(hole);
        const auto place = model.currentShownPlace();
        const auto& bodies = model.result()->bodies;
        const geo::NamedSolid there = kernel->transformed(
            {bodies.at(core::BodyId{model.bodyOfStep(hole).toStdString()}).solid, {}}, place);
        const geo::NamedSolid body{bodies.at(core::BodyId{shown().toStdString()}).solid, {}};
        try {
            const auto shared = kernel->boolean(geo::BooleanOp::intersect, there, {body});
            return kernel->measure(shared.solid).volume < 1e-3;
        } catch (const geo::GeometryError& error) {
            return error.code() == geo::GeometryErrorCode::emptyResult;
        }
    }
};

} // namespace

TEST_CASE("shown holes: a hole lies with the body that was laid down, its values stay",
          "[ui][shown]") {
    Drilled w;
    const auto upright = w.box(w.ghost());
    CHECK(w.fits(w.pin));
    const int steps = static_cast<int>(w.model.recipe().size());
    w.layDown();
    CHECK(static_cast<int>(w.model.recipe().size()) == steps + 1);

    CHECK(w.fits(w.pin));
    const auto lying = w.box(w.ghost());
    CHECK(lying.max.y - lying.min.y == Approx(80.0));
    CHECK(lying.max.x - lying.min.x == Approx(6.0));
    CHECK((lying.min.x + lying.max.x) / 2 == Approx(4.0));
    CHECK((lying.min.z + lying.max.z) / 2 == Approx(5.0)); // in the middle of 10 mm
    CHECK(w.value(w.pin, "x") == Approx(4.0));
    CHECK(w.value(w.pin, "z") == Approx(-5.0));
    CHECK(w.value(w.pin, "rotX") == 0.0);

    // What is drawn (and hit by a click) is there, too: faces, edges and the points to catch on.
    const auto& drawn = w.drawn(w.ghost());
    for (const auto& p : drawn.mesh->positions) {
        CHECK((p.z > 1.9F && p.z < 8.1F));
    }
    for (const auto& edge : drawn.mesh->edges) {
        for (const auto& p : edge.points) {
            CHECK((p.z > 1.9F && p.z < 8.1F));
        }
    }
    REQUIRE(drawn.snapPoints);
    for (const auto& point : *drawn.snapPoints) {
        CHECK((point.position.z > 1.9 && point.position.z < 8.1));
    }

    REQUIRE(w.model.undo());
    CHECK(w.box(w.ghost()).max.z == Approx(upright.max.z));
    CHECK(w.fits(w.pin));
    REQUIRE(w.model.redo());
    CHECK(w.box(w.ghost()).max.z == Approx(lying.max.z));
}

TEST_CASE("shown holes: laid down twice, every hole lies where its cut is", "[ui][shown]") {
    Drilled w;
    w.layDown();
    // A second hole, through the lying body, and down once more: two steps move the first hole.
    const int second = w.drill();
    w.set(second, "radius", "2");
    w.set(second, "height", "30");
    w.set(second, "z", "-5");
    w.set(second, "x", "-5");
    CHECK(w.fits(second));
    CHECK(w.fits(w.pin));
    REQUIRE_FALSE(
        w.model.orientBody(w.shown(), {0, 0, 1, 0, 1, 0, -1, 0, 0}, {1, 0, 0}, 10.0).isEmpty());
    w.sync();
    int places = 0;
    for (const auto& step : w.model.document().features()) {
        places += step.type == "place" ? 1 : 0;
    }
    REQUIRE(places == 2);
    CHECK(w.fits(w.pin));
    CHECK(w.fits(second));
    REQUIRE(w.model.undo());
    CHECK(w.fits(w.pin));
    CHECK(w.fits(second));
}

TEST_CASE("shown holes: the hole follows when the body is only moved", "[ui][shown]") {
    Drilled w;
    const int place = w.layDown();
    w.set(place, "x", "12.5");
    CHECK(w.middle(w.ghost()).x == Approx(16.5));
    CHECK(w.fits(w.pin));
}

TEST_CASE("shown holes: the arrows move the hole the way they point", "[ui][shown]") {
    Drilled w;
    w.layDown();
    ui::GizmoController gizmo(&w.model);
    gizmo.attach(&w.viewport);
    gizmo.setEnabled(true);
    w.model.selectStep(w.pin);
    const auto pull = [&](const char* name, QPointF by) {
        w.sync();
        gizmo.refresh();
        QPointF at;
        for (const QVariant& entry : gizmo.parts()) {
            if (entry.toMap()["part"].toString() == QLatin1String(name)) {
                at = {entry.toMap()["x"].toDouble(), entry.toMap()["y"].toDouble()};
            }
        }
        REQUIRE(gizmo.beginDrag(QLatin1String(name), at.x(), at.y()));
        for (int i = 1; i <= 4; ++i) {
            gizmo.dragTo(at.x() + by.x() * i / 4, at.y() + by.y() * i / 4);
        }
        REQUIRE(gizmo.endDrag());
        w.sync();
    };
    const int done = w.model.historyPosition();
    const auto before = w.middle(w.ghost());
    pull("z", {0.0, -4.0}); // up on the screen
    const auto after = w.middle(w.ghost());
    CHECK(after.z > before.z + 0.5);
    CHECK(after.z < before.z + 6.0);
    CHECK(after.x == Approx(before.x));
    CHECK(after.y == Approx(before.y));
    CHECK(w.fits(w.pin)); // the cut in the body went the same way
    CHECK(w.model.historyPosition() == done + 1);
    CHECK(w.model.recipe().size() == 4);

    // Typed while pulling: along the arrow as seen.
    w.model.selectStep(w.pin);
    gizmo.refresh();
    for (const QVariant& entry : gizmo.parts()) {
        const QVariantMap part = entry.toMap();
        if (part["part"].toString() == QLatin1String("x")) {
            REQUIRE(
                gizmo.beginDrag(QStringLiteral("x"), part["x"].toDouble(), part["y"].toDouble()));
            break;
        }
    }
    REQUIRE(gizmo.typeInsteadOfDrag());
    REQUIRE(gizmo.setOffset(0, -7.0));
    REQUIRE(gizmo.commitEdit());
    CHECK(w.middle(w.ghost()).x == Approx(before.x - 7.0));
    CHECK(w.fits(w.pin));

    // The arrow keys, too.
    const auto still = w.middle(w.ghost());
    REQUIRE(gizmo.nudge(0, 0, -1, false));
    CHECK(w.middle(w.ghost()).z == Approx(still.z - 1.0));
    CHECK(w.middle(w.ghost()).x == Approx(still.x));
    CHECK(w.fits(w.pin));
}

TEST_CASE("shown holes: rings, corners and size handles work where the hole is seen",
          "[ui][shown]") {
    Drilled w;
    w.layDown();
    w.model.selectStep(w.pin);

    SECTION("a ring turns it about the axis it stands for") {
        ui::RotateController rings(&w.model);
        rings.attach(&w.viewport);
        rings.setEnabled(true);
        rings.refresh();
        const auto before = *w.drawn(w.ghost()).mesh;
        const auto centre = w.middle(w.ghost());
        const double from = rings.grabAngle(QStringLiteral("z"));
        const QPointF start = rings.ringPoint(QStringLiteral("z"), from);
        REQUIRE(rings.beginDrag(QStringLiteral("z"), start.x(), start.y()));
        REQUIRE(rings.typeInsteadOfDrag());
        REQUIRE(rings.setTurn(2, 10.0));
        REQUIRE(rings.commitEdit());
        w.sync();
        const auto& after = *w.drawn(w.ghost()).mesh;
        REQUIRE(after.positions.size() == before.positions.size());
        for (std::size_t i = 0; i < before.positions.size(); ++i) {
            const auto& p = before.positions[i];
            const auto want = geo::rotatedAbout({p.x, p.y, p.z}, centre, {0.0, 0.0, 10.0});
            CHECK(std::abs(want.x - after.positions[i].x) < 1e-3);
            CHECK(std::abs(want.y - after.positions[i].y) < 1e-3);
            CHECK(std::abs(want.z - after.positions[i].z) < 1e-3);
        }
        CHECK(w.fits(w.pin));
    }
    SECTION("a corner makes it larger, the opposite corner stays") {
        ui::ScaleController corners(&w.model);
        corners.attach(&w.viewport);
        corners.setEnabled(true);
        corners.refresh();
        const auto before = w.box(w.ghost());
        const QVariantMap corner = corners.corners().at(2).toMap(); // back right
        REQUIRE(corners.beginDrag(2, corner["x"].toDouble(), corner["y"].toDouble()));
        REQUIRE(corners.typeInsteadOfDrag());
        REQUIRE(corners.setPercent(120.0));
        REQUIRE(corners.commitEdit());
        const auto after = w.box(w.ghost());
        CHECK(after.min.x == Approx(before.min.x));
        CHECK(after.min.y == Approx(before.min.y));
        CHECK(after.min.z == Approx(before.min.z));
        CHECK(after.max.y - after.min.y == Approx(96.0));
        CHECK(w.fits(w.pin));
    }
    SECTION("a typed distance to the edge of the bed is the one that is seen") {
        ui::DistanceController distances(&w.model);
        distances.attach(&w.viewport);
        distances.setEnabled(true);
        distances.refresh();
        const int left = distances.indexOfSide(QStringLiteral("left"));
        REQUIRE(left >= 0);
        const double was = distances.labels().at(left).toMap()["value"].toDouble();
        const auto before = w.box(w.ghost());
        REQUIRE(distances.setDistance(left, was - 2.0));
        CHECK(w.box(w.ghost()).min.x == Approx(before.min.x - 2.0));
        CHECK(w.box(w.ghost()).min.z == Approx(before.min.z));
        CHECK(w.fits(w.pin));
    }
    SECTION("the handle of the height stands at its end and points along it") {
        const auto box = w.box(w.ghost());
        bool found = false;
        for (const QVariant& entry : w.model.stepHandles()) {
            const QVariantMap handle = entry.toMap();
            if (handle["parameter"].toString() == QLatin1String("height")) {
                found = true;
                const double way = handle["dy"].toDouble();
                CHECK(std::abs(way) == Approx(1.0));
                CHECK(handle["y"].toDouble() == Approx(way > 0 ? box.max.y : box.min.y));
                CHECK(handle["z"].toDouble() == Approx(5.0));
            }
        }
        CHECK(found);
    }
}

TEST_CASE("shown holes: a hole pulled out of the lying body stays where it was put",
          "[ui][shown]") {
    Drilled w;
    w.layDown();
    ui::GizmoController gizmo(&w.model);
    gizmo.attach(&w.viewport);
    gizmo.setEnabled(true);
    w.model.selectStep(w.pin);
    gizmo.refresh();
    const auto before = w.middle(w.ghost());
    const int done = w.model.historyPosition();
    const auto xArrow = [&] {
        for (const QVariant& entry : gizmo.parts()) {
            if (entry.toMap()["part"].toString() == QLatin1String("x")) {
                return entry.toMap();
            }
        }
        return QVariantMap{};
    }();
    REQUIRE(gizmo.beginDrag(QStringLiteral("x"), xArrow["x"].toDouble(), xArrow["y"].toDouble()));
    REQUIRE(gizmo.typeInsteadOfDrag());
    REQUIRE(gizmo.setOffset(0, 50.0));
    REQUIRE(gizmo.commitEdit());
    CHECK(w.model.historyPosition() == done + 1);
    for (const auto& step : w.model.document().features()) {
        CHECK(step.type != "combine"); // it cuts nothing any more
    }
    const auto out = w.middle(w.ghost());
    CHECK(out.x == Approx(before.x + 50.0));
    CHECK(out.y == Approx(before.y));
    CHECK(out.z == Approx(before.z));
    CHECK(w.box(w.ghost()).max.y - w.box(w.ghost()).min.y == Approx(80.0)); // lying as shown

    // Back in, it cuts the lying body.
    w.model.selectStep(w.pin);
    REQUIRE(gizmo.nudge(0, 0, 0, false) == false);
    w.set(w.pin, "x", "0");
    CHECK(w.fits(w.pin));

    REQUIRE(w.model.undo());
    REQUIRE(w.model.undo());
    w.sync();
    CHECK(w.middle(w.ghost()).x == Approx(before.x));
    CHECK(w.fits(w.pin));
}

TEST_CASE("shown holes: put on the bed together with its body, a hole does not go twice as far",
          "[ui][shown]") {
    Drilled w;
    const int place = w.layDown();
    const double onBed = w.value(place, "z");
    w.set(place, "z", QString::number(onBed + 20.0).toLatin1().constData());
    REQUIRE(w.box(w.shown()).min.z == Approx(20.0));
    REQUIRE(w.box(w.ghost()).min.z == Approx(22.0));
    REQUIRE(w.model.dropToBed({w.ghost(), w.shown()}));
    CHECK(w.box(w.shown()).min.z == Approx(0.0).margin(1e-6));
    CHECK(w.box(w.ghost()).min.z == Approx(0.0).margin(1e-6));
    CHECK(w.fits(w.pin));
}

TEST_CASE("shown holes: no sketch opens on a hole that cuts, wherever it lies", "[ui][shown]") {
    Drilled w;
    ui::SketchController sketch(&w.model, nullptr);
    QString said;
    QObject::connect(&sketch, &ui::SketchController::notice, &sketch,
                     [&](const QString& what) { said = what; });
    const auto flatFace = [&] {
        for (int face = 1; face < 10; ++face) {
            if (w.model.faceIsFlat(w.ghost(), face)) {
                return face;
            }
        }
        return 0;
    };
    // Its own step may stand somewhere else than the hole one sees, so a sketch there could open in
    // the wrong place (rule 6).
    for (const bool lying : {false, true}) {
        if (lying) {
            w.layDown();
        }
        const auto steps = w.model.recipe().size();
        sketch.start();
        REQUIRE(flatFace() > 0);
        said.clear();
        CHECK_FALSE(sketch.pickFace(w.ghost(), flatFace()));
        CHECK(said == QStringLiteral("faceUnusable"));
        CHECK(w.model.recipe().size() == steps);
    }
}
