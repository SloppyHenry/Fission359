// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The print check in the interface (AP-3.2b): runs in the background, a view of the model only.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>

#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/viewport_3d.h"

using fission::ui::DocumentModel;
using fission::ui::PrintCheckController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct World {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    PrintCheckController check{&model, kernel};

    World() { application(); }
};

} // namespace

TEST_CASE("printcheck-ui: without a body there is nothing to check", "[printcheck-ui]") {
    World w;
    int nothing = 0;
    QObject::connect(&w.check, &PrintCheckController::nothingToCheck, [&nothing] { ++nothing; });
    w.check.setEnabled(true);
    CHECK(nothing == 1);
    CHECK(w.check.state() == "idle");
    CHECK(w.check.findings().isEmpty());
}

TEST_CASE("printcheck-ui: a plain cube is green, in the background", "[printcheck-ui]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    w.check.setEnabled(true);
    CHECK(w.check.state() == "checking"); // returns at once, the work is on another thread
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK(w.check.state() == "done");
    CHECK(w.check.traffic() == "green");
    CHECK_FALSE(w.check.outdated());
    CHECK(w.check.nozzle() > 0.0);
}

TEST_CASE("printcheck-ui: a change marks the result old and checks again", "[printcheck-ui]") {
    World w;
    w.model.addDemoBox();
    w.model.waitForCalculation();
    w.check.setEnabled(true);
    REQUIRE(w.check.waitUntilIdle(20000));
    w.model.addDemoBox();
    w.model.waitForCalculation();
    CHECK(w.check.outdated());
    CHECK(w.check.state() == "checking");
    REQUIRE(w.check.waitUntilIdle(20000));
    CHECK_FALSE(w.check.outdated());
}

TEST_CASE("printcheck-ui: showing a finding that is not there does nothing", "[printcheck-ui]") {
    World w;
    w.check.showFinding(3);
    CHECK(w.check.shown() == -1);
}
