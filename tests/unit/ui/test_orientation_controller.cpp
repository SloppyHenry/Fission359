// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Print orientation in the interface (AP-3.6b): suggests, runs in the background, turns on request.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QImage>

#include <cmath>
#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/orientation_controller.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::OrientationController;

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
    OrientationController orient{&model, kernel};

    // A box of 20 x 10 mm standing 60 mm tall.
    World() {
        application();
        model.addDemoBox();
        model.waitForCalculation();
        REQUIRE(model.setStepValue(0, QStringLiteral("height"), QStringLiteral("60")));
        REQUIRE(model.setStepValue(0, QStringLiteral("depth"), QStringLiteral("10")));
        model.waitForCalculation();
    }
    QString id() const { return model.bodyOfStep(0); }
    fission::geo::Bounds bounds() {
        model.waitForCalculation();
        const auto found = model.bodyBounds(id());
        REQUIRE(found.has_value());
        return *found;
    }
};

} // namespace

TEST_CASE("orientation-ui: a tall box is suggested to lie down, in the background",
          "[orientation-ui]") {
    World w;
    w.orient.run(w.id());
    CHECK(w.orient.state() == "checking"); // returns at once
    REQUIRE(w.orient.waitUntilIdle(20000));
    CHECK(w.orient.state() == "done");
    REQUIRE_FALSE(w.orient.suggestions().isEmpty());
    const auto first = w.orient.suggestions().front().toMap();
    CHECK(first["height"].toDouble() == Approx(10.0));
    CHECK(w.orient.current()["height"].toDouble() == Approx(60.0));
    const auto reasons = first["reasons"].toList();
    CHECK(reasons.contains(QStringLiteral("lower")));
}

TEST_CASE("orientation-ui: applying turns the body onto the bed in one undo step",
          "[orientation-ui]") {
    World w;
    w.orient.run(w.id());
    REQUIRE(w.orient.waitUntilIdle(20000));
    const int before = w.model.historyPosition();
    const double x = w.bounds().min.x;
    REQUIRE(w.orient.apply(0));
    CHECK(w.model.historyPosition() == before + 1);
    CHECK(w.model.nextUndo()["key"].toString() == QStringLiteral("orientBody"));
    const auto box = w.bounds();
    CHECK(box.min.z == Approx(0.0).margin(0.02));
    CHECK(box.max.z - box.min.z == Approx(10.0).margin(0.02));
    // Turning about the middle of the box keeps x and y of that middle.
    CHECK((box.min.x + box.max.x) / 2 == Approx(x + 10.0).margin(1.0));
    REQUIRE(w.model.undo());
    CHECK(w.bounds().max.z == Approx(60.0).margin(1e-6));
}

TEST_CASE("orientation-ui: a body that is turned already is laid down just as well",
          "[orientation-ui]") {
    World w;
    REQUIRE(w.model.setStepValue(0, QStringLiteral("rotX"), QStringLiteral("30")));
    w.model.waitForCalculation();
    REQUIRE(w.model.dropToBed({w.id()}));
    w.model.waitForCalculation();
    w.orient.run(w.id());
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE_FALSE(w.orient.suggestions().isEmpty());
    REQUIRE(w.orient.apply(0));
    const auto box = w.bounds();
    CHECK(box.min.z == Approx(0.0).margin(0.05));
    CHECK(box.max.z - box.min.z == Approx(10.0).margin(0.05));
}

TEST_CASE("orientation-ui: every suggestion has a picture of the turned body on the bed",
          "[orientation-ui]") {
    World w;
    w.orient.run(w.id());
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE_FALSE(w.orient.suggestions().isEmpty());
    for (const QVariant& entry : w.orient.suggestions()) {
        const QString url = entry.toMap()["picture"].toString();
        REQUIRE(url.startsWith(QStringLiteral("data:image/png;base64,")));
        QImage picture;
        REQUIRE(picture.loadFromData(
            QByteArray::fromBase64(url.section(QLatin1Char(','), 1).toLatin1()), "PNG"));
        CHECK(picture.size() == QSize(176, 132));
    }
}

TEST_CASE("orientation-ui: the load stays with its face, can be turned round and taken away",
          "[orientation-ui][load]") {
    World w;
    // The face on top: the load pulls up, along the tall box; it has to lie down.
    int top = 0;
    for (int face = 1; face <= 6; ++face) {
        if (w.model.faceAnchor(w.id(), face)["dz"].toDouble() > 0.9) {
            top = face;
        }
    }
    REQUIRE(top > 0);
    CHECK_FALSE(w.orient.load()["valid"].toBool());
    REQUIRE(w.orient.setLoadFromFace(w.id(), top));
    CHECK(w.orient.load()["valid"].toBool());
    CHECK(w.orient.load()["z"].toDouble() == Approx(60.0));
    CHECK(w.orient.load()["dz"].toDouble() == Approx(1.0));
    REQUIRE(w.orient.waitUntilIdle(20000));
    const auto first = w.orient.suggestions().front().toMap();
    CHECK(first["reasons"].toList().contains(QStringLiteral("stronger")));
    CHECK(first["loadAcross"].toDouble() == Approx(0.0).margin(1e-6));

    // Turned round: another arrow, the same suggestions.
    w.orient.flipLoad();
    CHECK(w.orient.load()["dz"].toDouble() == Approx(-1.0));
    CHECK(w.orient.suggestions().front().toMap()["loadAcross"] == first["loadAcross"]);

    // The body is laid down: the load lies with it, so that no way is stronger any more.
    w.orient.setEnabled(true);
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE(w.orient.apply(0));
    w.model.waitForCalculation();
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE(w.orient.hasLoad());
    CHECK(std::abs(w.orient.load()["dz"].toDouble()) < 1e-3);
    for (const QVariant& entry : w.orient.suggestions()) {
        CHECK_FALSE(entry.toMap()["reasons"].toList().contains(QStringLiteral("stronger")));
    }

    w.orient.clearLoad();
    CHECK_FALSE(w.orient.hasLoad());
    CHECK_FALSE(w.orient.load()["valid"].toBool());
    CHECK_FALSE(w.orient.setLoadFromFace(w.id(), 99)); // no such face
}

TEST_CASE("orientation-ui: without a body there is nothing to turn", "[orientation-ui]") {
    application();
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    OrientationController orient{&model, kernel};
    int nothing = 0;
    QObject::connect(&orient, &OrientationController::nothingToTurn, [&nothing] { ++nothing; });
    orient.run({});
    CHECK(nothing == 1);
    CHECK_FALSE(orient.apply(0));
}
