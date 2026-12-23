// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Pulling a face from the interface (AP-2.4a): one step and one undo, a grip on the face, bad
// requests change nothing.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QVariantMap>

#include <cmath>
#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"

using Catch::Approx;
using fission::ui::DocumentModel;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct Pull {
    Pull() {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel);
        model->addDemoBox(); // 20 × 20 × 20 mm: step 0
        model->waitForCalculation();
        body = model->bodyOfStep(0);
    }

    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }

    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    QString body;
};

} // namespace

TEST_CASE("push face: one pull is one step and one undo", "[ui][faces]") {
    Pull f;
    const int before = f.model->historyPosition();
    const QString made = f.model->pushFace(f.body, 1);
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("type").toString() == "pushFace");
    CHECK(f.step(1).value("state").toString() == "ok");

    // The body is the result now; the box itself is part of it.
    CHECK(f.model->pushFace(f.body, 1).isEmpty());

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("push face: a bad request is refused and changes nothing", "[ui][faces]") {
    Pull f;
    const int before = f.model->historyPosition();
    CHECK(f.model->pushFace(f.body, 0).isEmpty());
    CHECK(f.model->pushFace(f.body, 4242).isEmpty());
    CHECK(f.model->pushFace(QStringLiteral("nobody"), 1).isEmpty());
    CHECK(f.model->historyPosition() == before);
}

TEST_CASE("push face: a body with rounded corners is stretched, its corners stay", "[ui][faces]") {
    Pull f;
    REQUIRE(f.model->roundVerticalEdges(f.body) == f.body); // the box gets a corner radius
    f.model->waitForCalculation();

    // Some flat face of it: the first one that can be pulled makes a stretching step.
    QString made;
    for (int number = 1; number <= 12 && made.isEmpty(); ++number) {
        made = f.model->pushFace(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "stretch");
    CHECK(f.step(1).value("state").toString() == "ok");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("offset faces: no face given moves all faces of the body", "[ui][faces]") {
    Pull f;
    const QString made = f.model->offsetFaces(f.body, {});
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "offsetFaces");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->offsetFaces(QStringLiteral("nobody"), {}).isEmpty());
}

TEST_CASE("tilt face: a flat face turns about its lowest edge", "[ui][faces]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->tiltFace(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "tiltFace");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->tiltFace(f.body, 0).isEmpty());
    CHECK(f.model->tiltFace(QStringLiteral("nobody"), 1).isEmpty());
}

TEST_CASE("helper plane: from the ground or a flat face, without a body",
          "[ui][faces][helperplane]") {
    Pull f;
    const int bodiesBefore = static_cast<int>(f.model->result()->bodies.size());
    CHECK_FALSE(f.model->addHelperPlane(QString(), 0).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "helperPlane");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(static_cast<int>(f.model->result()->bodies.size()) == bodiesBefore);
    CHECK(f.model->helperPlaneCorners().size() == 1);
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->addHelperPlane(f.body, number);
    }
    CHECK_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->helperPlaneCorners().size() == 2);
    // Hidden, the square is not drawn (the plane stays).
    f.model->selectStep(1);
    REQUIRE(f.model->setStepText(1, QStringLiteral("shown"), QStringLiteral("no")));
    f.model->waitForCalculation();
    CHECK(f.model->helperPlaneCorners().size() == 1);
    CHECK(f.model->addHelperPlane(f.body, 0).isEmpty());
    CHECK(f.model->addHelperPlane(QStringLiteral("nobody"), 1).isEmpty());
}

TEST_CASE("helper plane: half way between two faces, one undo step", "[ui][faces][helperplane]") {
    Pull f;
    CHECK(f.model->addMidPlane(f.body, 1, 1).isEmpty());
    CHECK(f.model->addMidPlane(f.body, 0, 2).isEmpty());
    CHECK(f.model->addMidPlane(QStringLiteral("nobody"), 1, 2).isEmpty());
    int made = 0;
    int okPairs = 0;
    for (int a = 1; a <= 6; ++a) {
        for (int b = a + 1; b <= 6; ++b) {
            if (f.model->addMidPlane(f.body, a, b).isEmpty()) {
                continue;
            }
            f.model->waitForCalculation();
            ++made;
            const int step = static_cast<int>(f.model->recipe().size()) - 1;
            const bool ok = f.step(step).value("state").toString() == "ok";
            // Parallel pairs work, the others are an error with a message, never a wrong plane.
            CHECK((ok || f.step(step).value("state").toString() == "fails"));
            okPairs += ok ? 1 : 0;
            f.model->undo();
            f.model->waitForCalculation();
        }
    }
    CHECK(made == 15);
    CHECK(okPairs == 3); // the three pairs of opposite faces
    CHECK(f.model->helperPlaneCorners().empty());
}

TEST_CASE("helper axis and point: typed or on a face, drawn, one undo step",
          "[ui][faces][helperplane]") {
    Pull f;
    CHECK_FALSE(f.model->addHelperAxis(QString(), 0).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->helperDatumLines().size() == 1); // one long line
    CHECK_FALSE(f.model->addHelperPoint(QString(), 0).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->helperDatumLines().size() == 4); // + a cross of three small lines
    QString onFace;
    for (int number = 1; number <= 6 && onFace.isEmpty(); ++number) {
        onFace = f.model->addHelperAxis(f.body, number);
    }
    CHECK_FALSE(onFace.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->helperDatumLines().size() == 5);
    // A hidden axis is not drawn.
    REQUIRE(f.model->setStepText(static_cast<int>(f.model->recipe().size()) - 1,
                                 QStringLiteral("shown"), QStringLiteral("no")));
    f.model->waitForCalculation();
    CHECK(f.model->helperDatumLines().size() == 4);
    CHECK(f.model->addHelperAxis(f.body, 0).isEmpty());
    CHECK(f.model->addHelperPoint(QStringLiteral("nobody"), 1).isEmpty());
    CHECK_FALSE(f.model->faceIsRound(f.body, 1));
}

TEST_CASE("drill hole: a flat face gets a hole step", "[ui][faces][holes]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->drillHole(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "hole");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->drillHole(f.body, 0).isEmpty());
    CHECK(f.model->drillHole(QStringLiteral("nobody"), 1).isEmpty());
}

TEST_CASE("drill hole: the screw size and kind come from the tables", "[ui][faces][holes]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->drillHole(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    const int index = static_cast<int>(f.model->recipe().size()) - 1;
    CHECK(f.model->setHoleScrew(index, QStringLiteral("M3"), QStringLiteral("countersink")));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->setHoleScrew(index, QStringLiteral("M4"), QStringLiteral("counterbore")));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->setHoleScrew(index, QStringLiteral("M3"), QStringLiteral("nutTrap")));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->setHoleScrew(index, QStringLiteral("M3"), QStringLiteral("tapDrill")));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    // One undo step goes back to the previous kind.
    CHECK(f.model->undo());
    CHECK_FALSE(f.model->setHoleScrew(index, QStringLiteral("M99"), QStringLiteral("plain")));
    CHECK_FALSE(f.model->setHoleScrew(index, QStringLiteral("M3"), QStringLiteral("round")));
    CHECK_FALSE(f.model->setHoleScrew(0, QStringLiteral("M3"), QStringLiteral("plain")));
}

TEST_CASE("drill hole: size and kind are read back from the numbers of the step",
          "[ui][faces][holes]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->drillHole(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    const int index = static_cast<int>(f.model->recipe().size()) - 1;
    // A new hole has a typed diameter (3.4 is the M3 clearance hole, so it reads as M3 plain).
    const auto read = [&] { return f.model->holeScrewOf(index); };
    for (const char* kind : {"plain", "tapDrill", "counterbore", "countersink", "nutTrap"}) {
        CHECK(f.model->setHoleScrew(index, QStringLiteral("M5"), QString::fromLatin1(kind)));
        CHECK(read().value("size").toString() == "M5");
        CHECK(read().value("kind").toString() == QString::fromLatin1(kind));
    }
    // A typed diameter matches no row: no size is marked, the kind stays.
    CHECK(f.model->setHoleScrew(index, QStringLiteral("M5"), QStringLiteral("counterbore")));
    CHECK(f.model->setStepValue(index, QStringLiteral("diameter"), QStringLiteral("4.1")));
    CHECK(read().value("size").toString().isEmpty());
    CHECK(read().value("kind").toString() == "counterbore");
    // A kind chosen without a size takes the row with the nearest through hole (4.1 -> M4: 4.5).
    CHECK(f.model->setHoleScrew(index, QString(), QStringLiteral("nutTrap")));
    CHECK(read().value("size").toString() == "M4");
    CHECK(read().value("kind").toString() == "nutTrap");
    // An expression that gives the table value still reads as that row.
    CHECK(f.model->setStepValue(index, QStringLiteral("diameter"), QStringLiteral("9 / 2")));
    CHECK(read().value("size").toString() == "M4");
    // Not a hole: nothing to read.
    CHECK(f.model->holeScrewOf(0).value("size").toString().isEmpty());
}

TEST_CASE("remove faces: a bad request is refused, a flat face is its own feature", "[ui][faces]") {
    Pull f;
    const int before = f.model->historyPosition();
    CHECK(f.model->removeFaces(f.body, {}).isEmpty());
    CHECK(f.model->removeFaces(f.body, QVariantList{4242}).isEmpty());
    CHECK(f.model->removeFaces(QStringLiteral("nobody"), QVariantList{1}).isEmpty());
    CHECK(f.model->historyPosition() == before);

    const QVariantList feature = f.model->faceFeature(f.body, 1);
    REQUIRE(feature.size() == 1);
    CHECK(feature.first().toInt() == 1);
    CHECK(f.model->faceFeature(f.body, 999).isEmpty());
}

TEST_CASE("shell: a body is hollowed with the top open, one step and one undo", "[ui][hollow]") {
    Pull f;
    const int before = f.model->historyPosition();
    const QString made = f.model->shellBody(f.body, {});
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("type").toString() == "shell");
    CHECK(f.step(1).value("state").toString() == "ok");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.model->shellBody(QStringLiteral("nobody"), {}).isEmpty());
}

TEST_CASE("shell: chosen faces get their own wall, one undo step", "[ui][hollow]") {
    Pull f;
    const QString made = f.model->shellBody(f.body, {});
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    const double even =
        f.kernel->measure(f.model->result()->bodies.at({made.toStdString()}).solid).volume;
    // Nothing chosen and a face that is not there: refused. A face of the outside works.
    CHECK_FALSE(f.model->setShellWallFaces(made, {999}));
    int worked = 0;
    for (int number = 1; number <= 12 && worked == 0; ++number) {
        const int before = f.model->historyPosition();
        if (f.model->setShellWallFaces(made, {number})) {
            f.model->waitForCalculation();
            ++worked;
            CHECK(f.model->historyPosition() == before + 1);
        }
    }
    REQUIRE(worked == 1);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.kernel->measure(f.model->result()->bodies.at({made.toStdString()}).solid).volume >
          even); // that wall is twice as thick
    // Switched off: the same wall again.
    REQUIRE(f.model->setShellWallFaces(made, {}));
    f.model->waitForCalculation();
    CHECK(f.kernel->measure(f.model->result()->bodies.at({made.toStdString()}).solid).volume ==
          Approx(even).epsilon(1e-9));
}

namespace {

/// The number of the face of `body` whose middle looks along `way`, the outermost one.
int faceLooking(const Pull& f, const QString& body, double x, double y, double z) {
    const auto& made = f.model->result()->bodies.at({body.toStdString()});
    const auto looks = f.kernel->signatures(made.solid);
    int best = 0;
    double furthest = -1e300;
    for (const auto& face : looks.faces) {
        const double along = face.direction.x * x + face.direction.y * y + face.direction.z * z;
        const double at = face.centroid.x * x + face.centroid.y * y + face.centroid.z * z;
        if (face.shape == fission::geo::SignatureShape::plane && along > 0.9 && at > furthest) {
            furthest = at;
            best = static_cast<int>(face.id);
        }
    }
    return best;
}

double volumeOf(const Pull& f, const QString& body) {
    return f.kernel->measure(f.model->result()->bodies.at({body.toStdString()}).solid).volume;
}

} // namespace

TEST_CASE("draft: the neutral plane is chosen by a face or a helper plane, one undo step",
          "[ui][draft]") {
    Pull f;
    f.model->addHelperPlane(QString(), 0);
    f.model->waitForCalculation();
    REQUIRE(f.model->setStepValue(1, QStringLiteral("distance"), QStringLiteral("10")));
    f.model->waitForCalculation();
    const QString helper = f.model->recipe().at(1).toMap().value("id").toString();
    const QString made = f.model->draftFaces(f.body, {});
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->draftNeutralKind(2) == "values");
    CHECK(f.model->draftNeutralKind(0).isEmpty());
    const double fromBottom = volumeOf(f, made);
    CHECK(fromBottom < 8000.0);
    const int before = f.model->historyPosition();

    // A tilted side cannot be the neutral plane; neither can a face of something else.
    CHECK(f.model->setDraftNeutralFace(2, made, faceLooking(f, made, 1, 0, 0)) == "tilted");
    CHECK(f.model->setDraftNeutralFace(2, QStringLiteral("nobody"), 1) == "other");
    CHECK(f.model->setDraftNeutralFace(0, made, 1) == "failed");
    CHECK(f.model->historyPosition() == before);

    // The top: now the top keeps its 20 x 20 and the body gets narrower downwards.
    REQUIRE(f.model->setDraftNeutralFace(2, made, faceLooking(f, made, 0, 0, 1)) == "set");
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.model->draftNeutralKind(2) == "face");
    CHECK(f.step(2).value("state").toString() == "ok");
    CHECK(volumeOf(f, made) == Approx(fromBottom).epsilon(1e-6));
    CHECK(f.model->setDraftNeutralFace(2, made, faceLooking(f, made, 0, 0, 1)) == "same");

    // The helper plane at half the height takes the place of the face.
    REQUIRE(f.model->setDraftNeutralPlane(2, helper));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 2);
    CHECK(f.model->draftNeutralKind(2) == "plane");
    CHECK(f.step(2).value("state").toString() == "ok");
    CHECK(volumeOf(f, made) > 8000.0);
    CHECK_FALSE(f.model->setDraftNeutralPlane(2, QStringLiteral("nobody")));

    // Back to the bottom, then undo brings the helper plane again.
    REQUIRE(f.model->setDatum(2, -1));
    f.model->waitForCalculation();
    CHECK(f.model->draftNeutralKind(2) == "values");
    CHECK(volumeOf(f, made) == Approx(fromBottom).epsilon(1e-6));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->draftNeutralKind(2) == "plane");
}

TEST_CASE("shell tool: a click hollows the body, clicks on faces choose the openings",
          "[ui][hollow]") {
    Pull f;
    const int before = f.model->historyPosition();
    QVariantMap done = f.model->shellToolClick(QString(), f.body, 1, false);
    REQUIRE(done.value("outcome").toString() == "made");
    const QString hollow = done.value("body").toString();
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    // 20 mm box, 2 mm wall, top open: the cavity is 16 x 16 x 18.
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 16.0 * 16.0 * 18.0).epsilon(1e-6));

    // A plain click moves the opening to the clicked face.
    done = f.model->shellToolClick(hollow, hollow, faceLooking(f, hollow, 1, 0, 0), false);
    REQUIRE(done.value("outcome").toString() == "set");
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 2);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 16.0 * 16.0 * 18.0).epsilon(1e-6));
    CHECK(faceLooking(f, hollow, 0, 0, 1) > 0); // the top is closed again

    // The same face again changes nothing.
    done = f.model->shellToolClick(hollow, hollow, faceLooking(f, hollow, 1, 0, 0), false);
    CHECK(done.value("outcome").toString() == "same");
    CHECK(f.model->historyPosition() == before + 2);
    done = f.model->shellToolClick(hollow, hollow, faceLooking(f, hollow, 1, 0, 0), true);
    CHECK(done.value("outcome").toString() == "last");
    CHECK(f.model->historyPosition() == before + 2);

    // Shift+click opens a second face, and takes it away again.
    done = f.model->shellToolClick(hollow, hollow, faceLooking(f, hollow, -1, 0, 0), true);
    REQUIRE(done.value("outcome").toString() == "added");
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 20.0 * 16.0 * 16.0).epsilon(1e-6));
    done = f.model->shellToolClick(hollow, hollow, faceLooking(f, hollow, -1, 0, 0), true);
    REQUIRE(done.value("outcome").toString() == "removed");
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 4);
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 16.0 * 16.0 * 18.0).epsilon(1e-6));

    // One click is one undo step.
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 20.0 * 16.0 * 16.0).epsilon(1e-6));
    REQUIRE(f.model->redo());
    f.model->waitForCalculation();
    CHECK(volumeOf(f, hollow) == Approx(8000.0 - 16.0 * 16.0 * 18.0).epsilon(1e-6));
}

TEST_CASE("shell tool: a hollowed body is taken over, bad clicks change nothing", "[ui][hollow]") {
    Pull f;
    const QString hollow = f.model->shellBody(f.body, {});
    f.model->waitForCalculation();
    const int before = f.model->historyPosition();
    QVariantMap done = f.model->shellToolClick(QString(), hollow, 1, false);
    CHECK(done.value("outcome").toString() == "chosen");
    CHECK(done.value("body").toString() == hollow);
    // A face of the cavity: the floor looks up and lies lower than the rim.
    const auto& made = f.model->result()->bodies.at({hollow.toStdString()});
    int floor = 0;
    for (const auto& face : f.kernel->signatures(made.solid).faces) {
        if (face.direction.z > 0.9 && face.centroid.z < 10.0) {
            floor = static_cast<int>(face.id);
        }
    }
    REQUIRE(floor > 0);
    done = f.model->shellToolClick(hollow, hollow, floor, false);
    CHECK(done.value("outcome").toString() == "inner");
    CHECK(f.model->shellToolClick(hollow, hollow, 0, false).value("outcome").toString() ==
          "failed");
    CHECK(f.model->shellToolClick(hollow, QStringLiteral("nobody"), 1, false)
              .value("outcome")
              .toString() == "failed");
    CHECK(f.model->historyPosition() == before);

    // After undo the target is gone: a click hollows anew.
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    done = f.model->shellToolClick(hollow, f.body, 1, false);
    CHECK(done.value("outcome").toString() == "made");
}

TEST_CASE("draft: no faces given drafts the sides of the body", "[ui][draft]") {
    Pull f;
    const QString made = f.model->draftFaces(f.body, {});
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("type").toString() == "draft");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->draftFaces(QStringLiteral("nobody"), {}).isEmpty());
}

namespace {

int stepOfType(const Pull& f, const char* type) {
    const QVariantList recipe = f.model->recipe();
    for (int i = 0; i < recipe.size(); ++i) {
        if (recipe[i].toMap().value("type").toString() == QLatin1String(type)) {
            return i;
        }
    }
    return -1;
}

} // namespace

TEST_CASE("helper plane use: a sketch on a helper plane is one step, one undo, and follows it",
          "[ui][helperplane][datum]") {
    Pull f;
    const QString plane = f.model->addHelperPlane(QString(), 0); // 10 mm above the bed
    REQUIRE_FALSE(plane.isEmpty());
    f.model->waitForCalculation();

    // A ray from above meets the square: 90 mm from the eye, and nothing outside it.
    const auto hit = f.model->helperPlaneHit({0, 0, 100}, {0, 0, -1});
    REQUIRE(hit.has_value());
    CHECK(hit->step == plane);
    CHECK(hit->distance == Approx(90.0));
    CHECK_FALSE(f.model->helperPlaneHit({60, 0, 100}, {0, 0, -1}).has_value());
    CHECK_FALSE(f.model->helperPlaneHit({0, 0, 100}, {0, 1, 0}).has_value());

    const int before = f.model->historyPosition();
    const QString sketch = f.model->addSketchOnHelperPlane(plane);
    REQUIRE_FALSE(sketch.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(2).value("type").toString() == "sketch");
    CHECK(f.step(2).value("helperPlane").toInt() == 2); // the place of the plane in the recipe
    // Its place comes from the plane: no numbers of its own to type.
    f.model->selectStep(2);
    for (const QVariant& value : f.model->stepValues()) {
        CHECK(value.toMap().value("group").toString() == "hidden");
    }
    CHECK(f.step(2).value("state").toString() == "ok");
    CHECK(f.model->result()
              ->sketches.at(fission::core::FeatureId{sketch.toStdString()})
              .plane->origin()
              .z == Approx(10.0));

    // Something that is no helper plane is refused and changes nothing.
    CHECK(f.model->addSketchOnHelperPlane(QStringLiteral("nobody")).isEmpty());
    CHECK(f.model->addSketchOnHelperPlane(f.model->recipe().at(0).toMap().value("id").toString())
              .isEmpty());
    CHECK(f.model->historyPosition() == before + 1);

    // The plane moves: the sketch is carried along.
    REQUIRE(f.model->setStepValue(1, QStringLiteral("distance"), QStringLiteral("25")));
    f.model->waitForCalculation();
    CHECK(f.model->result()
              ->sketches.at(fission::core::FeatureId{sketch.toStdString()})
              .plane->origin()
              .z == Approx(25.0));

    // One undo takes back the move, the next one the sketch.
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->result()
              ->sketches.at(fission::core::FeatureId{sketch.toStdString()})
              .plane->origin()
              .z == Approx(10.0));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(stepOfType(f, "sketch") == -1);
}

TEST_CASE("helper plane use: a helper plane has an arrow that moves it",
          "[ui][helperplane][datum]") {
    Pull f;
    REQUIRE_FALSE(f.model->addHelperPlane(QString(), 0).isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    f.model->waitForCalculation();
    const QVariantList handles = f.model->stepHandles();
    REQUIRE(handles.size() == 1);
    const QVariantMap arrow = handles.front().toMap();
    CHECK(arrow.value("parameter").toString() == "distance");
    CHECK(arrow.value("z").toDouble() == Approx(10.0));
    CHECK(arrow.value("dz").toDouble() == Approx(1.0));
    CHECK(arrow.value("value").toDouble() == Approx(10.0));
    // Pulled and typed: one change, one undo step.
    const int before = f.model->historyPosition();
    f.model->beginChange(QStringLiteral("distance"));
    REQUIRE(f.model->setStepValue(1, QStringLiteral("distance"), QStringLiteral("30")));
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
}

TEST_CASE("helper plane use: a split or mirror is put on a helper plane in the panel, one undo",
          "[ui][helperplane][datum]") {
    Pull f;
    REQUIRE_FALSE(f.model->addHelperPlane(QString(), 0).isEmpty());
    f.model->waitForCalculation();
    // The plane first, then the split (the plane has to come before the step): the box is
    // 20 mm high, the plane 10 mm above the bed.
    REQUIRE(f.model->splitBody(f.body) >= 0);
    f.model->waitForCalculation();
    const int split = stepOfType(f, "split");
    REQUIRE(split > 1);

    const QVariantMap choices = f.model->datumChoices(split);
    CHECK(choices.value("current").toInt() == -1);
    REQUIRE(choices.value("planes").toList().size() == 1);
    const int number = choices.value("planes").toList().front().toMap().value("value").toInt();

    const int before = f.model->historyPosition();
    REQUIRE(f.model->setDatum(split, number));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.model->datumChoices(split).value("current").toInt() == number);
    CHECK(f.step(split).value("state").toString() == "ok");
    CHECK(f.step(split).value("helperPlane").toInt() == 2);
    f.model->selectStep(split);
    f.model->waitForCalculation();
    CHECK(f.model->stepHandles().isEmpty()); // the helper plane's arrow is the one to pull

    // Back on the axes, in one step; asking again for the same changes nothing.
    REQUIRE(f.model->setDatum(split, -1));
    CHECK(f.model->setDatum(split, -1));
    CHECK(f.model->historyPosition() == before + 2);
    CHECK(f.model->datumChoices(split).value("current").toInt() == -1);
    // A helper plane that does not exist, or lies behind the step, is refused.
    CHECK_FALSE(f.model->setDatum(split, 9999));
    REQUIRE(f.model->undo());
    CHECK(f.model->datumChoices(split).value("current").toInt() == number);

    // A mirror takes it as well.
    const QString mirror = f.model->addMirror(f.body, QStringLiteral("copy"));
    if (!mirror.isEmpty()) {
        f.model->waitForCalculation();
        const int index = stepOfType(f, "mirror");
        REQUIRE(index >= 0);
        CHECK(f.model->setDatum(index, number) == (index > 1));
    }
}

TEST_CASE("helper plane use: the export ignores helper planes and sketches on them",
          "[ui][helperplane][datum]") {
    Pull f;
    const std::size_t bodies = f.model->exportBodies({}).size();
    const QString plane = f.model->addHelperPlane(QString(), 0);
    REQUIRE_FALSE(plane.isEmpty());
    f.model->waitForCalculation(); // a plane is chosen once it is there to be seen
    REQUIRE_FALSE(f.model->addSketchOnHelperPlane(plane).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->exportBodies({}).size() == bodies);
}

TEST_CASE("fit: one step, one undo, bad requests change nothing", "[ui][faces][fit]") {
    Pull f;
    const int before = f.model->historyPosition();
    CHECK(f.model->applyFit(f.body, {1}, QStringLiteral("tight"), 0.0).isEmpty());
    CHECK(f.model->applyFit(f.body, {}, QStringLiteral("snap"), 0.0).isEmpty());
    CHECK(f.model->applyFit(QStringLiteral("nobody"), {1}, QStringLiteral("snap"), 0.0).isEmpty());
    CHECK(f.model->historyPosition() == before);
    const QString made = f.model->applyFit(f.body, {1}, QStringLiteral("snap"), 0.0);
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("type").toString() == "fit");
    CHECK(f.step(1).value("state").toString() == "ok");
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("fit: the calibration part is one step with two clean bodies", "[ui][fit]") {
    Pull f;
    const int before = f.model->historyPosition();
    const QStringList parts = f.model->addFitTestParts();
    REQUIRE(parts.size() == 2);
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    for (int i = 0; i < f.model->recipe().size(); ++i) {
        INFO("step " << i << " " << f.step(i).value("type").toString().toStdString() << " "
                     << f.step(i).value("state").toString().toStdString());
        CHECK(f.step(i).value("state").toString() == "ok");
    }
    for (const QString& id : parts) {
        const auto found = f.model->result()->bodies.find(fission::core::BodyId{id.toStdString()});
        REQUIRE(found != f.model->result()->bodies.end());
        const fission::geo::SolidReport report = f.kernel->measure(found->second.solid);
        CHECK(report.valid);
    }
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("drill hole: the hole correction of the printer is put into the step",
          "[ui][faces][holes][correction]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->drillHole(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    const int index = static_cast<int>(f.model->recipe().size()) - 1;
    const double wanted = f.model->currentPrinter().holeCorrection;
    const auto correction = [&] {
        f.model->selectStep(index);
        for (const QVariant& entry : f.model->stepValues()) {
            if (entry.toMap().value("name").toString() == QLatin1String("correction")) {
                return entry.toMap().value("value").toDouble();
            }
        }
        return -1.0;
    };
    CHECK(correction() == Catch::Approx(wanted));
    // The assistant keeps it too: the table size stays, the printer's amount is added on top.
    REQUIRE(f.model->setHoleScrew(index, QStringLiteral("M3"), QStringLiteral("countersink")));
    f.model->waitForCalculation();
    CHECK(correction() == Catch::Approx(wanted));
    CHECK(f.model->holeScrewOf(index).value("size").toString() == QLatin1String("M3"));
}

TEST_CASE("drill hole: the new step gets grips on the face it was drilled into",
          "[ui][faces][holes][handles]") {
    Pull f;
    QString made;
    for (int number = 1; number <= 6 && made.isEmpty(); ++number) {
        made = f.model->drillHole(f.body, number);
    }
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(static_cast<int>(f.model->recipe().size()) - 1);
    const QVariantList grips = f.model->stepHandles();
    REQUIRE(grips.size() == 5);
    int depth = 0;
    int diameter = 0;
    for (const QVariant& grip : grips) {
        const QString parameter = grip.toMap().value("parameter").toString();
        depth += parameter == QLatin1String("depth") ? 1 : 0;
        diameter += parameter == QLatin1String("diameter") ? 1 : 0;
    }
    CHECK(depth == 1);
    CHECK(diameter == 4);
}

TEST_CASE("fit: the play 0 takes the standard play of the printer profile", "[ui][fit]") {
    Pull f;
    CHECK(f.model->printerClearance() == Approx(0.2));
    REQUIRE_FALSE(f.model->applyFit(f.body, {1}, QStringLiteral("snap"), 0.0).isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
}

TEST_CASE("split for printing: pegs, one undo, the bed check", "[ui][split][connectors]") {
    Pull f;
    CHECK_FALSE(f.model->exceedsBed(f.body)); // 20 mm fits every bed
    const int before = f.model->historyPosition();
    const int step = f.model->splitForPrint(f.body);
    REQUIRE(step >= 0);
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(step).value("type").toString() == "split");
    CHECK(f.step(step).value("state").toString() == "ok");
    CHECK(f.step(step).value("texts").toMap().value("connector").toString() == "pegs");
    for (const auto& body : f.model->result()->bodies) {
        CHECK(f.kernel->measure(body.second.solid).valid);
    }
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
    CHECK(f.model->splitForPrint(QStringLiteral("nobody")) < 0);
}

TEST_CASE("split for printing: a very long body is cut as often as needed, in one undo step",
          "[ui][split][connectors]") {
    Pull f;
    REQUIRE(f.model->setStepValue(0, QStringLiteral("width"), QStringLiteral("1000")));
    f.model->waitForCalculation();
    REQUIRE(f.model->exceedsBed(f.body));
    const int parts = f.model->printPartCount(f.body);
    CHECK(parts >= 4);
    const int before = f.model->historyPosition();
    REQUIRE(f.model->splitForPrint(f.body) == 1);
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    // The box, a step per cut, one per part to put it where it is wanted.
    REQUIRE(f.model->recipe().size() == 1 + (parts - 1) + parts);
    for (int i = 0; i < f.model->recipe().size(); ++i) {
        CHECK(f.step(i).value("state").toString() == "ok");
    }
    QList<int> numbers; // "Box 1, part 1" to "part n", none twice
    for (const QVariant& body : f.model->bodies()) {
        if (!body.toMap()["consumed"].toBool()) {
            numbers << body.toMap()["part"].toInt();
        }
    }
    REQUIRE(numbers.size() == parts);
    for (int i = 0; i < parts; ++i) {
        CHECK(numbers[i] == i + 1);
        CHECK_FALSE(f.model->exceedsBed(f.model->bodyOfStep(parts + i)));
    }
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("split: a single connector is left out and brought back", "[ui][split][connectors]") {
    Pull f;
    const int step = f.model->splitForPrint(f.body);
    REQUIRE(step >= 0);
    f.model->waitForCalculation();
    f.model->selectStep(step);
    const auto connectors = [&] { return f.model->splitPlane().value("connectors").toList(); };
    REQUIRE(connectors().size() == 2);
    CHECK(connectors()[0].toMap().value("on").toBool());
    const int before = f.model->historyPosition();
    REQUIRE(f.model->setStepText(step, QStringLiteral("without"), QStringLiteral("1")));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(step).value("state").toString() == "ok");
    CHECK_FALSE(connectors()[0].toMap().value("on").toBool());
    CHECK(connectors()[1].toMap().value("on").toBool());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(connectors()[0].toMap().value("on").toBool());
}

TEST_CASE("split: the numbers of the connectors are shown only with a connector",
          "[ui][split][connectors]") {
    Pull f;
    const auto groupOf = [&](const char* name) {
        for (const QVariant& value : f.model->stepValues()) {
            if (value.toMap().value("name").toString() == name) {
                return value.toMap().value("group").toString();
            }
        }
        return QString("none");
    };
    const int step = f.model->splitBody(f.body);
    REQUIRE(step >= 0);
    f.model->waitForCalculation();
    f.model->selectStep(step);
    CHECK(groupOf("pegDiameter") == "hidden");
    CHECK(f.model->setStepText(step, QStringLiteral("connector"), QStringLiteral("pegs")));
    f.model->waitForCalculation();
    CHECK(groupOf("pegDiameter") == "size");
}
