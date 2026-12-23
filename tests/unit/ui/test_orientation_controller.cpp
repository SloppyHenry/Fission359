// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Print orientation in the interface (AP-3.6b): suggests, runs in the background, turns on request.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QImage>
#include <QVariantMap>

#include <cmath>
#include <memory>

#include "fission/geo/mesh/manifold_kernel.h"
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

namespace {

// A body whose last step has no turn of its own, laid down by the first suggestion.
struct Made {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model;
    OrientationController orient{&model, kernel};

    Made()
        : model((application(), kernel), nullptr, nullptr, fission::geo::mesh::makeMeshKernel()) {
        model.addDemoBox();
        set(0, "height", "60");
        set(0, "depth", "10");
    }
    void set(int step, const char* name, const char* value) {
        model.waitForCalculation();
        REQUIRE(model.setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(value)));
        model.waitForCalculation();
    }
    fission::geo::Bounds bounds(const QString& body) {
        model.waitForCalculation();
        const auto found = model.bodyBounds(body);
        REQUIRE(found.has_value());
        return *found;
    }
    // The only body on show that is no hole.
    QString shown() {
        model.waitForCalculation();
        const auto bodies = model.exportBodies({});
        REQUIRE(bodies.size() == 1);
        return QString::fromStdString(bodies.front().id.value);
    }
    double volume() {
        model.waitForCalculation();
        const auto bodies = model.exportBodies({});
        REQUIRE(bodies.size() == 1);
        const auto mesh = bodies.front().triangles(*kernel, {});
        double sum = 0.0;
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto at = [&](std::size_t k, std::size_t axis) {
                const auto& p = mesh.positions[mesh.indices[i + k]];
                return static_cast<double>(axis == 0 ? p.x : axis == 1 ? p.y : p.z);
            };
            sum += at(0, 0) * (at(1, 1) * at(2, 2) - at(1, 2) * at(2, 1)) -
                   at(0, 1) * (at(1, 0) * at(2, 2) - at(1, 2) * at(2, 0)) +
                   at(0, 2) * (at(1, 0) * at(2, 1) - at(1, 1) * at(2, 0));
        }
        return sum / 6.0;
    }
    // Lays it down; the result lies on the bed, `flat` mm high, and is one step to undo.
    QString layDown(double flat) {
        const QString before = shown();
        const auto stood = bounds(before);
        const double held = volume();
        const int steps = static_cast<int>(model.recipe().size());
        const int position = model.historyPosition();
        orient.setEnabled(true);
        orient.run(before);
        REQUIRE(orient.waitUntilIdle(20000));
        REQUIRE_FALSE(orient.suggestions().isEmpty());
        int nothing = 0; // not even for a moment is there "nothing to turn"
        const auto told = QObject::connect(&orient, &OrientationController::nothingToTurn,
                                           [&nothing] { ++nothing; });
        REQUIRE(orient.apply(0));
        const QString after = shown();
        QObject::disconnect(told);
        CHECK(nothing == 0);
        CHECK(model.historyPosition() == position + 1);
        CHECK(model.nextUndo()["key"].toString() == QStringLiteral("orientBody"));
        CHECK(static_cast<int>(model.recipe().size()) == steps + 1);
        const auto lies = bounds(after);
        CHECK(lies.min.z == Approx(0.0).margin(0.02));
        CHECK(lies.max.z == Approx(flat).margin(0.05));
        CHECK((lies.min.x + lies.max.x) / 2 ==
              Approx((stood.min.x + stood.max.x) / 2).margin(0.02));
        CHECK(volume() == Approx(held).epsilon(1e-3));
        // The card goes on with the turned body.
        REQUIRE(orient.waitUntilIdle(20000));
        CHECK(orient.body() == after);
        CHECK(orient.current()["height"].toDouble() == Approx(flat).margin(0.05));
        return after;
    }
};

} // namespace

TEST_CASE("orientation-ui: a drilled body is laid down with its hole, name and colours",
          "[orientation-ui][place]") {
    Made w;
    REQUIRE(w.model.setBodiesColor({0}, QStringLiteral("#c03020")));
    const int pin = w.model.startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    w.model.finishPlacing();
    w.set(pin, "radius", "3");
    w.set(pin, "height", "80");
    const double drilled = w.volume();
    CHECK(drilled < 20.0 * 10 * 60 - 1500);
    const QString upright = w.shown();
    const int steps = static_cast<int>(w.model.recipe().size());

    const QString lying = w.layDown(10.0);
    CHECK(lying != upright);
    CHECK(w.model.exportBodies({}).front().color.red == 0xc0);
    CHECK(w.model.recipe().last().toMap()["type"].toString() == QStringLiteral("place"));

    // A change before the turn goes on working.
    w.set(pin, "radius", "2");
    CHECK(w.volume() > drilled + 700);
    CHECK(w.bounds(w.shown()).max.z == Approx(10.0).margin(0.05));
    CHECK(static_cast<int>(w.model.recipe().size()) == steps + 1);

    REQUIRE(w.model.undo());
    REQUIRE(w.model.undo());
    CHECK(w.shown() == upright);
    REQUIRE(w.orient.waitUntilIdle(20000));
    CHECK(w.orient.body() == upright);
    CHECK_FALSE(w.orient.suggestions().isEmpty());
}

TEST_CASE("orientation-ui: a combined body is laid down, and once more by the same step",
          "[orientation-ui][place]") {
    Made w;
    const QString box = w.shown();
    const int second = w.model.startPlacing("cylinder", false, 0.0, 0.0, 60.0);
    w.model.finishPlacing();
    w.set(second, "radius", "4");
    w.set(second, "height", "20");
    const QString both =
        w.model.combineBodies({box, w.model.bodyOfStep(second)}, QStringLiteral("merge"));
    REQUIRE_FALSE(both.isEmpty());
    w.layDown(10.0);
    const int steps = static_cast<int>(w.model.recipe().size());

    // Stood up again by hand, it is laid down by the step that is there now.
    w.set(steps - 1, "rotX", "0");
    w.set(steps - 1, "rotY", "0");
    w.set(steps - 1, "rotZ", "0");
    const QString upright = w.shown();
    CHECK(w.bounds(upright).max.z - w.bounds(upright).min.z == Approx(80.0).margin(0.01));
    w.orient.run(upright);
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE(w.orient.apply(0));
    CHECK(w.bounds(w.shown()).max.z == Approx(10.0).margin(0.05));
    CHECK(w.bounds(w.shown()).min.z == Approx(0.0).margin(0.02));
    CHECK(static_cast<int>(w.model.recipe().size()) == steps);
}

TEST_CASE("orientation-ui: a free-form body is laid down too", "[orientation-ui][place]") {
    Made w;
    REQUIRE_FALSE(w.model.addDeform(w.shown(), QStringLiteral("bend")).isEmpty());
    w.model.waitForCalculation();
    const QString body = w.shown();
    REQUIRE(w.model.isFreeForm(body));
    w.orient.run(body);
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE_FALSE(w.orient.suggestions().isEmpty());
    const double flat = w.orient.suggestions().front().toMap()["height"].toDouble();
    const QString lying = w.layDown(flat);
    CHECK(w.model.isFreeForm(lying));
}

TEST_CASE("orientation-ui: the load goes along with a drilled body, and back on undo",
          "[orientation-ui][place][load]") {
    Made w;
    const int pin = w.model.startPlacing("cylinder", true, 0.0, 0.0, 0.0);
    w.model.finishPlacing();
    w.set(pin, "radius", "3");
    w.set(pin, "height", "80");
    const QString body = w.shown();
    int top = 0;
    for (int face = 1; face <= 8; ++face) {
        top = w.model.faceAnchor(body, face)["dz"].toDouble() > 0.9 ? face : top;
    }
    REQUIRE(top > 0);
    REQUIRE(w.orient.setLoadFromFace(body, top));
    REQUIRE(w.orient.waitUntilIdle(20000));
    w.layDown(10.0);
    REQUIRE(w.orient.hasLoad());
    CHECK(std::abs(w.orient.load()["dz"].toDouble()) < 1e-3);
    REQUIRE(w.model.undo());
    w.model.waitForCalculation();
    REQUIRE(w.orient.waitUntilIdle(20000));
    REQUIRE(w.orient.hasLoad());
    CHECK(w.orient.load()["dz"].toDouble() == Approx(1.0));
}

TEST_CASE("orientation-ui: positions that read the same are shown once", "[orientation-ui]") {
    World w;
    w.orient.run(w.id());
    REQUIRE(w.orient.waitUntilIdle(20000));
    QStringList seen;
    for (const QVariant& entry : w.orient.suggestions()) {
        const QVariantMap one = entry.toMap();
        const QString text = one["reasons"].toStringList().join(QLatin1Char(',')) +
                             QString::number(one["height"].toDouble(), 'f', 2) +
                             QString::number(one["base"].toDouble(), 'f', 1) +
                             QString::number(one["overhang"].toDouble(), 'f', 1);
        CHECK_FALSE(seen.contains(text));
        seen << text;
    }
    // Lying on the wide side and on the narrow one: two ways, not four.
    CHECK(w.orient.suggestions().size() == 2);
}
