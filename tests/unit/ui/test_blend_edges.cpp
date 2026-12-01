// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Rounding and bevelling from the interface (AP-2.5): the edges that are taken along, one undo
// step per rounding, a fresh box keeps being a box, and a size that is too large shows its
// number and place so that the message can offer the largest value (AP-2.14).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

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

struct Blend {
    Blend() {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel);
        model->addDemoBox(); // 20 × 20 × 20 mm: step 0
        model->waitForCalculation();
        body = model->bodyOfStep(0);
    }

    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }
    double value(int index, const char* name) {
        model->selectStep(index);
        for (const QVariant& entry : model->stepValues()) {
            if (entry.toMap()["name"].toString() == QLatin1String(name)) {
                return entry.toMap()["value"].toDouble();
            }
        }
        return -1.0;
    }

    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    QString body;
};

} // namespace

TEST_CASE("blend edges: vertical edges and the edges of a face are found", "[ui][blend]") {
    Blend f;
    CHECK(f.model->edgesOf(f.body, QStringLiteral("vertical"), 0).size() == 4);
    CHECK(f.model->edgesOf(f.body, QStringLiteral("face"), 1).size() == 4);
    CHECK(f.model->edgesOf(f.body, QStringLiteral("face"), 999).isEmpty());
    CHECK(f.model->edgesOf(QStringLiteral("nobody"), QStringLiteral("vertical"), 0).isEmpty());
    const QVariantList vertical = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    CHECK(f.model->edgesOf(f.body, QStringLiteral("chain"), vertical.first().toInt()).size() == 1);
}

TEST_CASE("blend edges: one rounding is one step and one undo", "[ui][blend]") {
    Blend f;
    const int before = f.model->historyPosition();
    const QVariantList edges = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    const QString made = f.model->blendEdges(f.body, edges, QStringLiteral("fillet"));
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("type").toString() == "fillet");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value(1, "radius") == Approx(2.0)); // 0.3 of 20 mm is more than 2: the upper limit

    // The result is the body now; the box itself is part of it.
    CHECK(f.model->blendEdges(f.body, edges, QStringLiteral("fillet")).isEmpty());

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("blend edges: a bad request is refused and changes nothing", "[ui][blend]") {
    Blend f;
    const int before = f.model->historyPosition();
    const QVariantList edges = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    CHECK(f.model->blendEdges(f.body, {}, QStringLiteral("fillet")).isEmpty());
    CHECK(f.model->blendEdges(f.body, edges, QStringLiteral("melt")).isEmpty());
    CHECK(f.model->blendEdges(QStringLiteral("nobody"), edges, QStringLiteral("fillet")).isEmpty());
    CHECK(f.model->blendEdges(f.body, QVariantList{4242}, QStringLiteral("chamfer")).isEmpty());
    CHECK(f.model->historyPosition() == before);
}

TEST_CASE("blend edges: a fresh box keeps being a box when its vertical edges are rounded",
          "[ui][blend]") {
    Blend f;
    const int before = f.model->historyPosition();
    CHECK(f.model->roundVerticalEdges(f.body) == f.body);
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.model->recipe().size() == 1); // no new step: the box has a corner radius now
    CHECK(f.value(0, "cornerRadius") == Approx(4.0)); // a fifth of 20 mm

    // With rounded corners it is no fresh box any more: the edges get a rounding step.
    const QString again = f.model->roundVerticalEdges(f.body);
    f.model->waitForCalculation();
    CHECK_FALSE(again.isEmpty());
    CHECK(f.step(1).value("type").toString() == "fillet");

    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.value(0, "cornerRadius") == Approx(4.0));
}

TEST_CASE("blend edges: a size that is too large shows the number, the place and the edge",
          "[ui][blend]") {
    Blend f;
    const QVariantList edges = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    REQUIRE_FALSE(f.model->blendEdges(f.body, edges, QStringLiteral("fillet")).isEmpty());
    f.model->waitForCalculation();
    REQUIRE(f.model->setStepValue(1, QStringLiteral("radius"), QStringLiteral("60")));
    f.model->waitForCalculation();

    const QVariantMap step = f.step(1);
    CHECK(step.value("state").toString() == "fails");
    const QVariantMap problem = step.value("problem").toMap();
    CHECK(problem.value("field").toString() == "radius");
    CHECK(problem.value("numbers").toMap().value("given").toDouble() == Approx(60.0));
    CHECK(problem.value("numbers").toMap().value("maxValue").toDouble() > 0.0);
    CHECK(problem.value("where").toMap().contains(QStringLiteral("x")));
    CHECK(problem.value("elements").toStringList().size() == 4);

    // "Use the largest value" works and is one undo step.
    const int before = f.model->historyPosition();
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("state").toString() == "ok");
}

TEST_CASE("blend edges: the step has a grip at its edge that changes the size", "[ui][blend]") {
    Blend f;
    const QVariantList edges = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    REQUIRE_FALSE(f.model->blendEdges(f.body, edges, QStringLiteral("chamfer")).isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);

    const QVariantList handles = f.model->stepHandles();
    REQUIRE(handles.size() == 1);
    const QVariantMap grip = handles.first().toMap();
    CHECK(grip.value("parameter").toString() == "distance");
    CHECK(grip.value("role").toString() == "rounding");
    CHECK(grip.value("value").toDouble() == Approx(2.0));
    // It points into the body: the edge is at a corner of the cube, so every part of the way
    // is towards the middle (x and y both grow or both shrink, z stays).
    CHECK(std::abs(grip.value("dz").toDouble()) < 1e-6);
    CHECK(std::hypot(grip.value("dx").toDouble(), grip.value("dy").toDouble()) == Approx(1.0));

    // The anchor values are not shown in the panel's values.
    for (const QVariant& entry : f.model->stepValues()) {
        const QVariantMap value = entry.toMap();
        if (value.value("name").toString().startsWith(QLatin1String("anchor"))) {
            CHECK(value.value("group").toString() == "hidden");
        }
    }
}

TEST_CASE("blend edges: the grip over an edge says where it stands", "[ui][blend]") {
    Blend f;
    const QVariantList edges = f.model->edgesOf(f.body, QStringLiteral("vertical"), 0);
    const QVariantMap anchor = f.model->edgeAnchor(f.body, edges.first().toInt());
    CHECK(anchor.value("valid").toBool());
    CHECK(std::abs(anchor.value("dz").toDouble()) < 1e-6);
    CHECK(std::hypot(anchor.value("dx").toDouble(), anchor.value("dy").toDouble()) == Approx(1.0));
    CHECK_FALSE(f.model->edgeAnchor(f.body, 0).value("valid").toBool());
    CHECK_FALSE(f.model->edgeAnchor(f.body, 9999).value("valid").toBool());
    CHECK_FALSE(f.model->edgeAnchor(QStringLiteral("nobody"), 1).value("valid").toBool());
}

namespace {

struct Spot {
    int number = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// The upright edges of `body`, with where they are.
std::vector<Spot> upright(const Blend& f, const QString& body) {
    std::vector<Spot> spots;
    for (const QVariant& number : f.model->edgesOf(body, QStringLiteral("vertical"), 0)) {
        const QVariantMap at = f.model->edgeAnchor(body, number.toInt());
        spots.push_back(
            {number.toInt(), at["x"].toDouble(), at["y"].toDouble(), at["z"].toDouble()});
    }
    return spots;
}

// The upright edges that are still sharp corners of the 20 mm box, and the ones beside a
// rounding (they are on one side of the box only).
std::vector<Spot> edgesWith(const Blend& f, const QString& body, int extremes) {
    const std::vector<Spot> all = upright(f, body);
    double minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
    for (const Spot& s : all) {
        minX = std::min(minX, s.x);
        maxX = std::max(maxX, s.x);
        minY = std::min(minY, s.y);
        maxY = std::max(maxY, s.y);
    }
    std::vector<Spot> found;
    for (const Spot& s : all) {
        const int sides = (std::abs(s.x - minX) < 1e-6 || std::abs(s.x - maxX) < 1e-6 ? 1 : 0) +
                          (std::abs(s.y - minY) < 1e-6 || std::abs(s.y - maxY) < 1e-6 ? 1 : 0);
        if (sides == extremes) {
            found.push_back(s);
        }
    }
    return found;
}

struct Rounded : Blend {
    Rounded() {
        const QVariantList edges = model->edgesOf(body, QStringLiteral("vertical"), 0);
        round = model->blendEdges(body, {edges.first()}, QStringLiteral("fillet"));
        model->waitForCalculation();
        model->selectStep(1);
    }
    QString edit(int number, const char* kind = "edge") {
        const QString outcome = model->editBlendEdges(round, QString::fromLatin1(kind), number);
        model->waitForCalculation();
        UNSCOPED_INFO("clicked " << kind << " " << number << ": " << outcome.toStdString());
        return outcome;
    }
    QString round;
};

} // namespace

TEST_CASE("blend edges: Shift+click takes an edge in and a rounding out, one undo step each",
          "[ui][blend]") {
    Rounded f;
    REQUIRE_FALSE(f.round.isEmpty());
    REQUIRE(edgesWith(f, f.round, 2).size() == 3);
    const int start = f.model->historyPosition();

    // The only edge of the step stays.
    const std::vector<Spot> beside = edgesWith(f, f.round, 1);
    REQUIRE(beside.size() == 2);
    CHECK(f.edit(beside.front().number) == "last");
    CHECK(f.model->historyPosition() == start);

    CHECK(f.edit(edgesWith(f, f.round, 2).front().number) == "added");
    CHECK(f.model->historyPosition() == start + 1);
    CHECK(f.model->currentStep() == 1);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(edgesWith(f, f.round, 2).size() == 2);
    CHECK(edgesWith(f, f.round, 1).size() == 4);

    CHECK(f.edit(edgesWith(f, f.round, 1).front().number) == "removed");
    CHECK(f.model->historyPosition() == start + 2);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(edgesWith(f, f.round, 2).size() == 3);

    f.model->undo();
    f.model->waitForCalculation();
    CHECK(edgesWith(f, f.round, 2).size() == 2);
    f.model->undo();
    f.model->waitForCalculation();
    CHECK(edgesWith(f, f.round, 2).size() == 3);
    CHECK(f.model->historyPosition() == start);
}

TEST_CASE("blend edges: other clicks are left alone", "[ui][blend]") {
    Rounded f;
    const std::vector<Spot> corners = edgesWith(f, f.round, 2);
    REQUIRE_FALSE(corners.empty());
    const int start = f.model->historyPosition();
    CHECK(f.edit(99999) == "");
    CHECK(f.model->editBlendEdges(QStringLiteral("nobody"), QStringLiteral("edge"), 1) == "");
    CHECK(f.model->editBlendEdges(f.round, QStringLiteral("vertex"), 1) == "");
    // Another step, or none, chosen in the recipe: Shift+click chooses as usual.
    f.model->selectStep(0);
    CHECK(f.edit(corners.front().number) == "");
    f.model->selectStep(-1);
    CHECK(f.edit(corners.front().number) == "");
    CHECK(f.model->historyPosition() == start);
}

TEST_CASE("blend edges: the grip follows its edge when the body changes", "[ui][blend]") {
    Rounded f;
    REQUIRE(f.model->stepHandles().size() == 1);
    const double before = f.model->stepHandles().first().toMap()["z"].toDouble();
    const double stored = f.value(1, "anchorZ");

    f.model->selectStep(0);
    f.model->setStepValue(0, QStringLiteral("height"), QStringLiteral("50"));
    f.model->waitForCalculation();
    f.model->selectStep(1);
    REQUIRE(f.model->stepHandles().size() == 1);
    // The middle of an upright edge is half way up: 15 mm higher than before.
    CHECK(f.model->stepHandles().first().toMap()["z"].toDouble() == Approx(before + 15.0));
    // Only the showing follows: the values of the step are as they were.
    CHECK(f.value(1, "anchorZ") == Approx(stored));
}

TEST_CASE("blend edges: Shift+click on the strip of a rounding takes it out", "[ui][blend]") {
    Rounded f;
    REQUIRE(f.edit(edgesWith(f, f.round, 2).front().number) == "added");
    // Of the eight faces only the two strips are about the step; one of them is enough here.
    int removed = 0;
    for (int face = 1; face <= 8 && removed == 0; ++face) {
        const QString outcome = f.edit(face, "face");
        const bool expected = outcome.isEmpty() || outcome == "removed";
        CHECK(expected);
        removed += outcome == "removed" ? 1 : 0;
    }
    CHECK(removed == 1);
    CHECK(edgesWith(f, f.round, 2).size() == 3);
}
