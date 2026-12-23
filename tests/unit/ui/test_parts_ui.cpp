// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The library and the groups in the interface (AP-5.3): a part catches on tips, edges and faces
// while it is dragged, letting go is one undo, it stays on its tip when the star changes, and a
// tip that is gone asks for help.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/part_controller.h"
#include "fission/ui/snap_session.h"
#include "fission/ui/viewport_3d.h"

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::PartController;
using fission::ui::Viewport3D;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

const QString kEyelet = QStringLiteral("eyelet");
constexpr double kLoop = 10.0; // so far does the loop with its own measures reach beyond a tip

struct PartsWorld {
    explicit PartsWorld(const char* shape) {
        application();
        model = std::make_unique<DocumentModel>(fission::geo::occt::makeKernel(), nullptr, nullptr,
                                                fission::geo::mesh::makeMeshKernel());
        model->addShape(QString::fromLatin1(shape), false);
        set(0, "x", "0");
        set(0, "y", "0");
        if (std::string(shape) == "star") {
            set(0, "points", "8");
            set(0, "radius", "30");
            set(0, "innerRadius", "15");
        }
        viewport.setProperty("animated", false);
        viewport.setWidth(1000.0);
        viewport.setHeight(600.0);
        viewport.setCamera(0.0, 90.0, 300.0); // straight down onto the bed
        parts = std::make_unique<PartController>(model.get());
        parts->attach(&viewport);
        parts->setLanguage(QStringLiteral("de"));
        settle();
    }
    void settle() {
        model->waitForCalculation();
        viewport.setScene(model->scene());
    }
    void set(int step, const char* name, const char* text) {
        model->setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(text));
    }
    bool drag(double x, double y, double z, double dx = 0, double dy = 0,
              const QString& key = kEyelet) {
        const QPointF at = viewport.project(x, y, z);
        return parts->dragTo(key, at.x() + dx, at.y() + dy);
    }
    /// How far everything in the scene reaches along (x, y).
    double reach(double x, double y) const {
        double far = -1e9;
        for (const auto& body : model->scene()->bodies) {
            for (const auto& p : body.geometry().positions) {
                far = std::max(far, static_cast<double>(p.x) * x + static_cast<double>(p.y) * y);
            }
        }
        return far;
    }
    double reachOfTip(int number, int points) const {
        const double angle = std::numbers::pi / 2 + 2 * std::numbers::pi * (number - 1) / points;
        return reach(std::cos(angle), std::sin(angle));
    }
    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }
    int stepOf(const char* type) const {
        for (int i = 0; i < static_cast<int>(model->recipe().size()); ++i) {
            if (step(i).value("type").toString() == QLatin1String(type)) {
                return i;
            }
        }
        return -1;
    }

    std::unique_ptr<DocumentModel> model;
    Viewport3D viewport;
    std::unique_ptr<PartController> parts;
};

} // namespace

TEST_CASE("parts ui: the library lists its parts and finds them by their words", "[ui][parts]") {
    PartsWorld f("box");
    CHECK(f.parts->all().size() == 13);
    CHECK(f.parts->parts().size() == 13);
    // What is needed most stands first; every one of the library has its place.
    QStringList keys;
    for (const QVariant& part : f.parts->parts()) {
        keys << part.toMap().value("key").toString();
    }
    CHECK(keys.mid(0, 3) == QStringList{"eyelet", "screwHoles", "feet"});
    CHECK(keys.mid(11) == QStringList{"snapHook", "snapCatch"});
    f.parts->setSearch(QStringLiteral("aufhänger-"));
    REQUIRE(f.parts->parts().size() == 1);
    const QVariantMap tile = f.parts->parts().first().toMap();
    CHECK(tile.value("key").toString() == kEyelet);
    CHECK(tile.value("name").toString() == QStringLiteral("Aufhänger-Öse"));
    CHECK(tile.value("picture").toString().startsWith("data:image/png;base64,"));
    f.parts->setSearch(QStringLiteral("xyz"));
    CHECK(f.parts->parts().isEmpty());
    for (const QVariant& part : f.parts->all()) { // rule 10
        const QVariantMap words = part.toMap().value("synonyms").toMap();
        CHECK(words.value("de").toStringList().size() >= 3);
        CHECK(words.value("en").toStringList().size() >= 3);
    }
}

TEST_CASE("parts ui: a part waits for the bodies instead of going elsewhere", "[ui][parts][dock]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "10");
    f.settle();
    const QPointF at = f.viewport.project(0, 0, 10);
    // The box is being calculated anew while the part comes into the view.
    f.set(0, "width", "70");
    REQUIRE(f.model->calculating());
    CHECK_FALSE(f.parts->dragTo(kEyelet, at.x(), at.y()));
    CHECK(f.parts->waiting());
    CHECK_FALSE(f.parts->active());
    CHECK(f.parts->add(kEyelet, f.model->bodyIdAt(0), "face", 1).isEmpty());
    CHECK_FALSE(f.parts->waiting());
    CHECK_FALSE(f.parts->dragTo(kEyelet, at.x(), at.y()));
    CHECK(f.model->recipe().size() == 1);
    f.settle(); // now it is there, without another move of the pointer
    CHECK_FALSE(f.parts->waiting());
    CHECK(f.parts->target() == "face");
    CHECK_FALSE(f.parts->drop().isEmpty());
    // Let go too early, nothing is put down.
    f.settle();
    const auto steps = f.model->recipe().size();
    f.set(0, "width", "80");
    f.parts->dragTo(kEyelet, at.x(), at.y());
    CHECK(f.parts->drop().isEmpty());
    f.settle();
    CHECK(f.model->recipe().size() == steps);
}

TEST_CASE("parts ui: a loop catches on a tip, is one undo, and stays there", "[ui][parts][dock]") {
    PartsWorld f("star");
    const int before = f.model->historyPosition();
    REQUIRE(f.drag(0, 70, 0)); // beside the star
    CHECK(f.parts->target() == "ground");
    REQUIRE(f.drag(0, 30, 6, 12, -9)); // near tip 1
    CHECK(f.parts->target() == "tip");
    f.settle();
    CHECK(f.reachOfTip(1, 8) == Approx(30 + kLoop).margin(0.05));
    REQUIRE(f.drag(-30, 0, 6, 5, 5)); // on to tip 3
    const QString group = f.parts->drop();
    REQUIRE_FALSE(group.isEmpty());
    CHECK_FALSE(f.parts->active());
    f.settle();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.reachOfTip(1, 8) == Approx(30).margin(0.05));
    CHECK(f.reachOfTip(3, 8) == Approx(30 + kLoop).margin(0.05));

    REQUIRE(f.model->groups().size() == 1);
    const QVariantMap shown = f.model->groups().first().toMap();
    CHECK(shown.value("name").toString() == QStringLiteral("Aufhänger-Öse"));
    CHECK(shown.value("measures").toStringList() == QStringList{QStringLiteral("Ösenloch"),
                                                                QStringLiteral("Ösenrand"),
                                                                QStringLiteral("Ösendicke")});
    CHECK(shown.value("steps").toList().size() == 7);
    const int dock = f.stepOf("dock");
    REQUIRE(dock > 0);
    CHECK(f.step(dock).value("dockOn").toString() == "tip");
    // Only the star with its loop is there to see: no leftover of the hole of the loop.
    CHECK(std::ranges::count_if(f.model->scene()->bodies,
                                [](const auto& body) { return body.tool; }) == 0);
    CHECK(f.model->scene()->bodies.size() == 1);
    f.model->selectStep(dock);
    for (const QVariant& text : f.model->stepTexts()) {
        CHECK(text.toMap().value("kind").toString() == "hidden");
    }

    // The star grows: the loop goes along. Its own measure changes it too.
    f.set(0, "radius", "42");
    f.settle();
    CHECK(f.reachOfTip(3, 8) == Approx(42 + kLoop).margin(0.05));
    REQUIRE(f.model->setMeasureExpression(QStringLiteral("Ösenloch"), QStringLiteral("8")));
    f.settle();
    CHECK(f.reachOfTip(3, 8) == Approx(42 + kLoop + 3).margin(0.05));

    // Six points: tip 3 is still there, at its new place.
    f.set(0, "points", "6");
    f.settle();
    CHECK(f.step(dock).value("state").toString() == "ok");
    CHECK(f.reachOfTip(3, 6) == Approx(42 + kLoop + 3).margin(0.05));

    CHECK(f.model->undo());
    CHECK(f.model->undo());
    CHECK(f.model->undo());
    CHECK(f.model->undo());
    CHECK(f.model->historyPosition() == before);
    CHECK(f.model->groups().isEmpty());
    CHECK(f.model->measures().isEmpty());
}

TEST_CASE("parts ui: a tip that is gone asks for help, one click takes the nearest one",
          "[ui][parts][dock]") {
    PartsWorld f("star");
    const double angle = std::numbers::pi / 2 + 2 * std::numbers::pi * 7 / 8; // tip 8
    REQUIRE(f.drag(30 * std::cos(angle), 30 * std::sin(angle), 6));
    REQUIRE_FALSE(f.parts->drop().isEmpty());
    f.settle();
    CHECK(f.reachOfTip(8, 8) == Approx(30 + kLoop).margin(0.05));
    const int dock = f.stepOf("dock");

    f.set(0, "points", "6");
    f.settle();
    const QVariantMap lost = f.step(dock);
    CHECK(lost.value("state").toString() != "ok");
    CHECK(lost.value("problem").toMap().value("kind").toString() == "tip");
    CHECK(lost.value("otherTip").toBool());
    // Nothing was moved by itself: no tip has a loop now.
    for (int tip = 2; tip <= 6; ++tip) {
        CHECK(f.reachOfTip(tip, 6) < 30 + kLoop - 1);
    }

    const int before = f.model->historyPosition();
    REQUIRE(f.model->putOnNearestTip(dock));
    f.settle();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(dock).value("state").toString() == "ok");
    // Tip 8 was at 45° right of the top; of the six the ones at 30° and 90° are 15° and 45° away.
    CHECK(f.reachOfTip(6, 6) == Approx(30 + kLoop).margin(0.05));
}

TEST_CASE("parts ui: on a face it catches in the middle, on an edge too, and Esc leaves nothing",
          "[ui][parts][dock]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "20");
    f.settle();
    const int before = f.model->historyPosition();
    REQUIRE(f.drag(0.6, -0.5, 20));
    CHECK(f.parts->target() == "face");
    const int dock = f.stepOf("dock");
    REQUIRE(dock > 0);
    f.settle();
    const auto valueOf = [&](const char* name) {
        f.model->selectStep(dock);
        for (const QVariant& entry : f.model->stepValues()) {
            if (entry.toMap().value("name").toString() == QLatin1String(name)) {
                return entry.toMap().value("value").toDouble();
            }
        }
        return -999.0;
    };
    CHECK(valueOf("along") == Approx(0).margin(1e-9));
    CHECK(valueOf("across") == Approx(0).margin(1e-9));
    REQUIRE(f.drag(10.3, 14.8, 20)); // whole millimetres
    f.settle();
    CHECK(std::hypot(valueOf("along"), valueOf("across")) ==
          Approx(std::hypot(10, 15)).margin(1e-6));
    fission::ui::setSnappingSuppressedForTests(true);
    REQUIRE(f.drag(10.3, 14.8, 20));
    fission::ui::setSnappingSuppressedForTests(false);
    f.settle();
    CHECK(std::hypot(valueOf("along"), valueOf("across")) ==
          Approx(std::hypot(10.3, 14.8)).margin(1e-2));

    REQUIRE(f.drag(29.5, 4, 20)); // near the right edge
    CHECK(f.parts->target() == "edge");
    f.model->cancelPlacing(); // Esc in the view
    f.settle();
    CHECK_FALSE(f.parts->active());
    CHECK(f.model->historyPosition() == before);
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.model->groups().isEmpty());
}

TEST_CASE("parts ui: holes cut on a face and are lifted on the bed", "[ui][parts]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "20");
    f.settle();
    const auto listed = [&] {
        const auto bodies = f.model->bodies();
        return std::ranges::count_if(bodies, [](const QVariant& body) {
            return !body.toMap().value("consumed").toBool() && !body.toMap().value("hole").toBool();
        });
    };
    REQUIRE(f.drag(0, 0, 20, 0, 0, QStringLiteral("screwHoles")));
    REQUIRE_FALSE(f.parts->drop().isEmpty());
    f.settle();
    CHECK(listed() == 2); // the box with its holes, and the holes as a ghost to grab (rule 13)
    for (const QVariant& step : f.model->recipe()) {
        CHECK(step.toMap().value("state").toString() == "ok");
    }
    // A click on the tile without anything chosen: it stands beside, on the bed.
    REQUIRE_FALSE(f.parts->add(QStringLiteral("feet")).isEmpty());
    f.settle();
    CHECK(listed() == 3);
    double low = 1e9;
    for (const auto& body : f.model->scene()->bodies) {
        for (const auto& p : body.geometry().positions) {
            low = std::min(low, static_cast<double>(p.z));
        }
    }
    CHECK(low == Approx(0).margin(1e-3));
}

TEST_CASE("parts ui: a group can be renamed, taken apart and deleted", "[ui][parts]") {
    PartsWorld f("star");
    REQUIRE(f.drag(0, 30, 6));
    const QString group = f.parts->drop();
    f.settle();
    const int steps = static_cast<int>(f.model->recipe().size());
    CHECK(f.model->renameGroup(group, QStringLiteral("Aufhängung")));
    CHECK(f.model->groups().first().toMap().value("name").toString() ==
          QStringLiteral("Aufhängung"));
    CHECK(f.model->deletionOfGroup(group).value("steps").toList().size() == 7);
    CHECK(f.model->dissolveGroup(group));
    f.settle();
    CHECK(f.model->groups().isEmpty());
    CHECK(static_cast<int>(f.model->recipe().size()) == steps);
    CHECK(f.reachOfTip(1, 8) == Approx(30 + kLoop).margin(0.05));
}

TEST_CASE("parts ui: a free-form body is no place for a part", "[ui][parts][free]") {
    PartsWorld f("box");
    f.model->addShape(QStringLiteral("sphere"), false);
    f.set(1, "x", "0");
    f.set(1, "y", "0");
    f.settle();
    REQUIRE_FALSE(
        f.model
            ->meltBodies({f.model->bodyOfStep(0), f.model->bodyOfStep(1)}, QStringLiteral("union"))
            .isEmpty());
    f.settle();
    REQUIRE(f.drag(0, 0, 20));
    CHECK(f.parts->target() == "freeForm");
    CHECK(f.stepOf("dock") == -1);
    f.parts->cancel();
    CHECK(f.model->recipe().size() == 3);
}

TEST_CASE("parts ui: moving the whole takes the part along once", "[ui][parts][dock]") {
    PartsWorld f("star");
    REQUIRE(f.drag(0, 30, 6));
    REQUIRE_FALSE(f.parts->drop().isEmpty());
    f.settle();
    f.model->selectStep(static_cast<int>(f.model->recipe().size()) - 1); // star and loop merged
    REQUIRE(f.model->beginMove());
    REQUIRE(f.model->moveCurrent({std::nullopt, 25.0, std::nullopt}));
    f.model->commitChange();
    f.settle();
    CHECK(f.reach(0, 1) == Approx(25 + 30 + kLoop).margin(0.05));
    CHECK(f.reach(0, -1) == Approx(30 - 25).margin(0.05));
    CHECK(f.step(f.stepOf("dock")).value("state").toString() == "ok");
}

TEST_CASE("parts ui: a hole that cuts already is no place for a part", "[ui][parts][hole]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "10");
    f.model->addShape(QStringLiteral("box"), true); // a hole through the plate, higher than it
    f.set(1, "x", "0");
    f.set(1, "y", "0");
    f.set(1, "height", "30");
    f.settle();
    const QString hole = f.model->bodyOfStep(1);
    REQUIRE(f.model->bodyIsUsedUp(hole));
    // Dragged over it: holes are looked through.
    REQUIRE(f.drag(0, 0, 30));
    CHECK(f.parts->target() == "ground");
    f.parts->cancel();
    // A click with one of its faces chosen puts the part on a free place instead.
    REQUIRE_FALSE(f.parts->add(kEyelet, hole, QStringLiteral("face"), 1).isEmpty());
    f.settle();
    CHECK(f.stepOf("dock") == -1);
    CHECK(f.model->document().findBody(fission::core::BodyId{hole.toStdString()})->hole);
    for (const QVariant& step : f.model->recipe()) {
        CHECK(step.toMap().value("state").toString() == "ok");
    }
}

TEST_CASE("parts ui: arrows push a part along and across its face, a ring turns it",
          "[ui][parts][dock]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "20");
    f.settle();
    REQUIRE(f.drag(0.4, 0.3, 20));
    REQUIRE_FALSE(f.parts->drop().isEmpty());
    f.settle();
    const int dock = f.stepOf("dock");
    CHECK(f.model->currentStep() == dock); // its handles are there at once
    const auto handle = [&](const char* name) {
        for (const QVariant& entry : f.model->stepHandles()) {
            if (entry.toMap().value("parameter").toString() == QLatin1String(name)) {
                return entry.toMap();
            }
        }
        return QVariantMap{};
    };
    const auto middle = [&] { // of what stands on the face
        std::array<double, 4> box{1e9, -1e9, 1e9, -1e9};
        for (const auto& body : f.model->scene()->bodies) {
            for (const auto& p : body.geometry().positions) {
                if (p.z > 20.5F) {
                    box = {std::min(box[0], double{p.x}), std::max(box[1], double{p.x}),
                           std::min(box[2], double{p.y}), std::max(box[3], double{p.y})};
                }
            }
        }
        return std::pair{(box[0] + box[1]) / 2, (box[2] + box[3]) / 2};
    };
    REQUIRE(f.model->stepHandles().size() == 3);
    for (const char* name : {"along", "across"}) {
        INFO(name);
        const QVariantMap before = handle(name);
        CHECK(before.value("kind").toString() == "distance");
        CHECK(before.value("dz").toDouble() == Approx(0).margin(1e-9));
        const auto from = middle();
        f.set(dock, name, "12");
        f.settle();
        const auto to = middle();
        // The part goes where the arrow points, and the arrow goes with it.
        CHECK(to.first - from.first == Approx(12 * before.value("dx").toDouble()).margin(1e-3));
        CHECK(to.second - from.second == Approx(12 * before.value("dy").toDouble()).margin(1e-3));
        const QVariantMap after = handle(name);
        CHECK(after.value("value").toDouble() == Approx(12));
        CHECK(after.value("x").toDouble() - before.value("x").toDouble() ==
              Approx(12 * before.value("dx").toDouble()).margin(1e-3));
        CHECK(after.value("y").toDouble() - before.value("y").toDouble() ==
              Approx(12 * before.value("dy").toDouble()).margin(1e-3));
    }
    const QVariantMap ring = handle("turn");
    CHECK(ring.value("kind").toString() == "angle");
    CHECK(ring.value("turns").toBool());
    CHECK(ring.value("x").toDouble() == Approx(middle().first).margin(1e-3));
    CHECK(ring.value("y").toDouble() == Approx(middle().second).margin(1e-3));
    // Seen from above the dot goes round the way the part turns: counter-clockwise.
    CHECK(ring.value("dx").toDouble() * ring.value("riseDy").toDouble() -
              ring.value("dy").toDouble() * ring.value("riseDx").toDouble() ==
          Approx(1).margin(1e-9));
    const auto wide = [&] {
        double least = 1e9;
        double most = -1e9;
        for (const auto& body : f.model->scene()->bodies) {
            for (const auto& p : body.geometry().positions) {
                if (p.z > 20.5F) {
                    least = std::min(least, double{p.x} + double{p.y});
                    most = std::max(most, double{p.x} + double{p.y});
                }
            }
        }
        return most - least;
    };
    // Long and thin: after 45 degrees counter-clockwise from x (or from y: clockwise reaches the
    // other diagonal) it reaches far along one diagonal and little along the other.
    f.set(dock, "turn", "45");
    f.settle();
    const double turned = wide();
    f.set(dock, "turn", "-45");
    f.settle();
    CHECK(std::abs(turned - wide()) > 3.0);
}

TEST_CASE("parts ui: the gap of a hinge is the play of the printer or more", "[ui][parts]") {
    PartsWorld f("box");
    REQUIRE_FALSE(f.parts->add(QStringLiteral("hinge")).isEmpty());
    f.settle();
    const auto index =
        f.model->document().indexOfParameter(QStringLiteral("Scharnierspalt").toStdString());
    REQUIRE(index);
    CHECK(std::stod(f.model->document().parameters()[*index].expression) >=
          f.model->printerClearance());
    for (const QVariant& step : f.model->recipe()) {
        CHECK(step.toMap().value("state").toString() == "ok");
    }
}

TEST_CASE("parts ui: every part goes on a face and is right there", "[ui][parts][dock]") {
    for (const char* key : {"hinge", "magnetPocket", "cableClip", "wallHook", "screwBoss",
                            "snapHook", "snapCatch", "gripRecess", "logoPlate"}) {
        INFO(key);
        PartsWorld f("box");
        f.set(0, "width", "60");
        f.set(0, "depth", "60");
        f.set(0, "height", "20");
        f.settle();
        REQUIRE(f.drag(0, 0, 20, 0, 0, QString::fromLatin1(key)));
        CHECK(f.parts->target() == "face");
        REQUIRE_FALSE(f.parts->drop().isEmpty());
        f.settle();
        for (const QVariant& step : f.model->recipe()) {
            CHECK(step.toMap().value("state").toString() == "ok");
        }
        // One body, and for the pocket its ghost.
        CHECK(std::ranges::count_if(f.model->scene()->bodies,
                                    [](const auto& body) { return !body.tool; }) == 1);
    }
}

TEST_CASE("parts ui: a corner bracket stands on a face as a body of its own", "[ui][parts][dock]") {
    PartsWorld f("box");
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "20");
    f.settle();
    REQUIRE(f.drag(0, 0, 20, 0, 0, QStringLiteral("cornerBracket")));
    REQUIRE_FALSE(f.parts->drop().isEmpty());
    f.settle();
    CHECK(f.model->scene()->bodies.size() == 2);
    for (const QVariant& step : f.model->recipe()) {
        CHECK(step.toMap().value("state").toString() == "ok");
    }
}

TEST_CASE("parts ui: a snap hook that would bend too far says so", "[ui][parts]") {
    PartsWorld f("box");
    REQUIRE_FALSE(f.parts->add(QStringLiteral("snapHook")).isEmpty());
    f.settle();
    const auto measure = [&](const char* name) {
        for (const QVariant& entry : f.model->measures()) {
            if (entry.toMap().value("name").toString() == QLatin1String(name)) {
                return entry.toMap();
            }
        }
        return QVariantMap();
    };
    REQUIRE_FALSE(measure("Einhaken_echt").isEmpty());
    CHECK_FALSE(measure("Einhaken_echt").value("limited").toBool());
    REQUIRE(f.model->setMeasureExpression(QStringLiteral("Einhaken"), QStringLiteral("3")));
    f.settle();
    CHECK(measure("Einhaken_echt").value("limited").toBool());
    CHECK(measure("Einhaken_echt").value("value").toDouble() == Approx(100.0 / 90.0).epsilon(1e-6));
    CHECK_FALSE(measure("Einhaken").value("limited").toBool());
}
