// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The kaleidoscope mode of the sketch mode (AP-4.9b): switching it on and off is one undo step,
// what is drawn outside the first segment is turned back into it (with one hint per session), the
// copies are derived (they follow, and undo of a drawing takes them all away). No window.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>

#include "fission/core/kaleidoscope.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/sketch/planegcs_solver.h"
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

// Pointer snapping is off for the tests that put points at odd numbers.
struct NoCatching {
    NoCatching() { fission::ui::setSnappingSuppressedForTests(true); }
    ~NoCatching() { fission::ui::setSnappingSuppressedForTests(false); }
};

struct Drawing {
    // `unitMillimetres`: what a bare number means in the document (1 for mm, 25.4 for inches).
    explicit Drawing(double unitMillimetres = 1.0) {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel, nullptr,
                                                fission::geo::sketch::makePlaneGcsSolver());
        if (unitMillimetres != 1.0) {
            core::Document document;
            core::DocumentSettings settings = document.settings();
            settings.defaultUnitMillimetres = unitMillimetres;
            document.setSettings(settings);
            model->replaceDocument(std::move(document));
            model->waitForCalculation();
        }
        selection = std::make_unique<SelectionController>(model.get());
        sketch = std::make_unique<SketchController>(model.get(), selection.get());
        QObject::connect(sketch.get(), &SketchController::notice, &holder,
                         [this](const QString& code) { notices << code; });
        sketch->start();
        REQUIRE(sketch->pickGround());
        settle();
        REQUIRE(sketch->planeReady());
    }

    void settle() {
        model->waitForCalculation();
        QCoreApplication::processEvents();
    }

    // The line of sight straight down onto the point (u, v) of the ground plane.
    static interaction::PlaneRay down(double u, double v) {
        return {{u, v, 100.0}, {0.0, 0.0, -1.0}};
    }
    void move(double u, double v) { sketch->pointAt(down(u, v), 2.0); }
    void click(double u, double v, bool alt = false) { sketch->clickAt(down(u, v), 2.0, alt); }

    std::vector<core::SketchElement> elements() const {
        return model->sketchElements(sketch->step());
    }
    QString nextUndo() const { return model->nextUndo().value("key").toString(); }

    std::shared_ptr<fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    std::unique_ptr<SelectionController> selection;
    std::unique_ptr<SketchController> sketch;
    QObject holder;
    QStringList notices;
};

core::SketchData shown(Drawing& f) {
    core::SketchData data;
    data.elements = f.elements();
    data.kaleidoscope = f.model->sketchKaleidoscope(f.sketch->step());
    return data;
}

} // namespace

TEST_CASE("sketch kaleidoscope: on and off are one undo step each", "[ui][sketchkaleido]") {
    NoCatching free;
    Drawing f;
    CHECK_FALSE(f.sketch->kaleidoscopeOn());
    f.sketch->toggleKaleidoscope();
    f.settle();
    CHECK(f.sketch->kaleidoscopeOn());
    CHECK(f.sketch->kaleidoN() == 6);
    CHECK(f.nextUndo() == "setSketchKaleidoscope");
    f.sketch->chooseKaleidoscopeWay(4); // 8 segments
    f.sketch->chooseKaleidoscopeWay(6); // mirrored
    f.settle();
    CHECK(f.sketch->kaleidoN() == 8);
    CHECK(f.sketch->kaleidoMirror());
    REQUIRE(f.model->undo()); // mirrored off again
    f.settle();
    CHECK_FALSE(f.sketch->kaleidoMirror());
    CHECK(f.sketch->kaleidoN() == 8);
    f.sketch->toggleKaleidoscope(); // off
    f.settle();
    CHECK_FALSE(f.sketch->kaleidoscopeOn());
    CHECK_FALSE(f.sketch->setKaleidoscope(1, false));
    CHECK(f.notices.contains(QStringLiteral("kaleidoBadN")));
}

TEST_CASE("sketch kaleidoscope: points outside the segment are turned back, once a hint",
          "[ui][sketchkaleido]") {
    NoCatching free;
    Drawing f;
    f.sketch->toggleKaleidoscope(); // 6 segments of 60 degrees from the u axis
    f.settle();
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(10, 0);
    f.click(20, 5); // inside the first segment: stays
    REQUIRE(f.elements().size() == 1);
    CHECK(f.elements()[0].points[1].u == Approx(20).margin(1e-9));
    CHECK_FALSE(f.notices.contains(QStringLiteral("kaleidoFolded")));
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(10, 0);
    f.click(-20, 0); // 180 degrees: turned back into the segment
    REQUIRE(f.elements().size() == 2);
    const core::SketchPoint end = f.elements()[1].points[1];
    const double angle = std::atan2(end.v, end.u);
    CHECK(angle >= -1e-9);
    CHECK(angle <= std::numbers::pi / 3.0 + 1e-9);
    CHECK(std::hypot(end.u, end.v) == Approx(20.0));
    CHECK(f.notices.count(QStringLiteral("kaleidoFolded")) == 1);
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(10, 0);
    f.click(0, -30);
    CHECK(f.notices.count(QStringLiteral("kaleidoFolded")) == 1); // once per session
}

TEST_CASE("sketch kaleidoscope: copies follow live and undo takes them all away",
          "[ui][sketchkaleido]") {
    NoCatching free;
    Drawing f;
    f.sketch->toggleKaleidoscope();
    f.settle();
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(10, 0);
    f.click(20, 5);
    REQUIRE(f.elements().size() == 1);
    CHECK(core::kaleidoscopeCopies(shown(f)).size() == 5); // n = 6: five copies
    f.sketch->chooseKaleidoscopeWay(6);
    f.settle();
    CHECK(core::kaleidoscopeCopies(shown(f)).size() == 11); // mirrored: twelve segments
    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo()); // the drawing is gone, and with it every copy
    f.settle();
    CHECK(f.elements().empty());
    CHECK(core::kaleidoscopeCopies(shown(f)).empty());
}

TEST_CASE("sketch kaleidoscope: the pointer catches on the borders, the areas count the copies",
          "[ui][sketchkaleido]") {
    Drawing f; // catching is on
    REQUIRE(f.sketch->setKaleidoscope(6, true));
    f.settle();
    f.sketch->chooseTool(QStringLiteral("line"));
    f.click(20.4, 0.8);
    CHECK(f.sketch->snap().value("kind").toString() == "border");
    f.click(8.4, 5.4); // near the second border, at 30 degrees
    REQUIRE(f.elements().size() == 1);
    const std::vector<core::SketchPoint> points = f.elements()[0].points;
    CHECK(points[0].u == Approx(20.0));
    CHECK(points[0].v == Approx(0.0).margin(1e-9));
    CHECK(std::hypot(points[1].u, points[1].v) == Approx(10.0));
    CHECK(std::atan2(points[1].v, points[1].u) == Approx(std::numbers::pi / 6.0));
    CHECK_FALSE(f.notices.contains(QStringLiteral("kaleidoFolded")));
    f.settle();
    REQUIRE(f.sketch->waitForRegions(20000));
    CHECK(f.sketch->regionCount() == 1);
    // The area is chosen and pulled into a body; undo takes the body away, then the line.
    f.sketch->chooseTool(QString());
    f.click(3, 1);
    REQUIRE(f.sketch->selectedRegion() == "L1@*");
    const QString body =
        f.model->addExtrude(f.sketch->step(), f.sketch->selectedRegion(), 3.0, 1.0);
    REQUIRE_FALSE(body.isEmpty());
    f.settle();
    CHECK(f.model->result()->bodies.size() == 1);
    REQUIRE(f.model->undo());
    f.settle();
    CHECK(f.model->result()->bodies.empty());
    REQUIRE(f.model->undo());
    f.settle();
    REQUIRE(f.sketch->waitForRegions(20000));
    CHECK(f.sketch->regionCount() == 0);
}

TEST_CASE("sketch kaleidoscope: switching it changes the areas although no element changes",
          "[ui][sketchkaleido]") {
    NoCatching free;
    Drawing f;
    f.sketch->chooseTool(QStringLiteral("circle"));
    f.click(20, 5);
    f.click(22, 5);
    f.settle();
    REQUIRE(f.sketch->waitForRegions(20000));
    CHECK(f.sketch->regionCount() == 1);
    REQUIRE(f.sketch->setKaleidoscope(7, false));
    f.settle();
    REQUIRE(f.sketch->waitForRegions(20000));
    CHECK(f.sketch->regionCount() == 7);
}

TEST_CASE("sketch kaleidoscope: the centre is typed or dragged, one undo step each",
          "[ui][sketchkaleido]") {
    NoCatching free;
    Drawing f;
    CHECK_FALSE(f.sketch->setKaleidoscopeCentre(1, 2)); // the mode is off
    f.sketch->toggleKaleidoscope();
    f.settle();
    REQUIRE(f.sketch->setKaleidoscopeCentre(12.5, -3.0));
    f.settle();
    CHECK(f.sketch->kaleidoU() == Approx(12.5));
    CHECK(f.sketch->kaleidoV() == Approx(-3.0));

    f.sketch->pressAt(Drawing::down(12.5, -3.0), 2.0);
    REQUIRE(f.sketch->draggingCentre());
    f.sketch->dragTo(Drawing::down(20, 4), 2.0);
    CHECK(f.sketch->kaleidoU() == Approx(20.0)); // live
    f.sketch->dragTo(Drawing::down(30, 8), 2.0);
    f.sketch->releaseAt(Drawing::down(30, 8), 2.0, false, true);
    f.settle();
    CHECK_FALSE(f.sketch->draggingCentre());
    CHECK(f.sketch->kaleidoU() == Approx(30.0));
    CHECK(f.sketch->kaleidoV() == Approx(8.0));
    REQUIRE(f.model->undo()); // the whole drag
    f.settle();
    CHECK(f.sketch->kaleidoU() == Approx(12.5));

    f.sketch->pressAt(Drawing::down(12.5, -3.0), 2.0);
    f.sketch->dragTo(Drawing::down(50, 50), 2.0);
    f.sketch->escape(); // back to where it was
    CHECK_FALSE(f.sketch->draggingCentre());
    CHECK(f.sketch->kaleidoU() == Approx(12.5));
    f.sketch->pressAt(Drawing::down(40, 40), 2.0); // beside it: nothing is taken
    CHECK_FALSE(f.sketch->draggingCentre());
}

TEST_CASE("sketch kaleidoscope: 200 curves in 12 segments are redrawn in under 50 ms",
          "[ui][sketchkaleido][performance]") {
    NoCatching free;
    Drawing f;
    REQUIRE(f.sketch->setKaleidoscope(12, false));
    f.settle();
    interaction::SketchBatch batch;
    for (int i = 0; i < 200; ++i) {
        core::SketchElement element;
        const double r = 10.0 + 0.4 * i;
        element.kind = i % 2 == 0 ? core::SketchElementKind::line : core::SketchElementKind::circle;
        element.points = {{r, 0.5}, {r + 0.3, 1.0}};
        batch.push_back(std::move(element));
    }
    REQUIRE(f.model->addSketchElements(f.sketch->step(), batch, QStringLiteral("line"), false));
    f.settle();
    double best = 1e9;
    for (int i = 0; i < 5; ++i) {
        const auto begin = std::chrono::steady_clock::now();
        f.move(60.0 + i, 40.0);
        const std::chrono::duration<double, std::milli> took =
            std::chrono::steady_clock::now() - begin;
        best = std::min(best, took.count());
    }
    WARN("redraw of 200 curves x 12: " << best << " ms");
#ifdef NDEBUG // the budget is for the program as people get it
    CHECK(best < 50.0);
#else
    CHECK(best < 1000.0);
#endif
}
