// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Hole patterns and grip grooves from the interface (AP-4.7b, c): one undo step each, the dice,
// the one-click ways out, what the panel shows, and the grips.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QStringList>
#include <QVariantMap>

#include <memory>
#include <string>

#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/selection_controller.h"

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

struct DecorWorld {
    explicit DecorWorld(const char* shape) {
        application();
        fission::geo::occt::KernelOptions options;
        options.fontFiles = {std::string(FISSION_APP_FONTS_DIR) + "/IBMPlexSans-Regular.ttf"};
        kernel = fission::geo::occt::makeKernel(options);
        model = std::make_unique<DocumentModel>(kernel, nullptr, nullptr,
                                                fission::geo::mesh::makeMeshKernel());
        REQUIRE(model->addShape(QString::fromLatin1(shape), false) == 0);
        model->waitForCalculation();
        body = model->bodyOfStep(0);
    }

    // The number of the face whose name ends in `suffix`.
    int face(const char* suffix) const {
        for (const auto& [id, made] : model->result()->bodies) {
            for (const auto& named : made.faces) {
                if (id.value == body.toStdString() && named.name.ends_with(suffix)) {
                    return static_cast<int>(named.faceId);
                }
            }
        }
        FAIL("no face " << suffix);
        return 0;
    }

    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }

    QVariantMap value(const char* name) const {
        for (const QVariant& entry : model->stepValues()) {
            if (entry.toMap().value("name").toString() == QLatin1String(name)) {
                return entry.toMap();
            }
        }
        return {};
    }

    QStringList grips() const {
        QStringList names;
        for (const QVariant& grip : model->stepHandles()) {
            names += grip.toMap().value("parameter").toString();
        }
        return names;
    }

    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    QString body;
};

} // namespace

TEST_CASE("hole pattern ui: one step, a dice, and thin bars are put right with one click",
          "[ui][facedecor]") {
    DecorWorld f("box");
    CHECK(f.model->perforateFace(f.body, 0, "voronoi").isEmpty());
    const int before = f.model->historyPosition();
    REQUIRE_FALSE(f.model->perforateFace(f.body, f.face("/box/top"), "voronoi").isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("type").toString() == "perforate");
    f.model->selectStep(1);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("web").value("value").toDouble() == Approx(1.6));
    CHECK(f.value("seed").value("group").toString() == "size");
    CHECK(f.value("depth").value("group").toString() == "hidden");
    CHECK(f.value("minWeb").value("group").toString() == "hidden");
    CHECK(f.grips() == QStringList{"cellSize"});

    const double seed = f.value("seed").value("value").toDouble();
    REQUIRE(f.model->rollSeed(1));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 2);
    CHECK(f.value("seed").value("value").toDouble() != seed);
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.value("seed").value("value").toDouble() == seed);

    REQUIRE(f.model->setStepValue(1, "web", "0,3"));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("problem").toMap().value("field").toString() == "web");
    REQUIRE(f.model->useMinimum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("web").value("value").toDouble() == Approx(0.8));
    CHECK_FALSE(f.model->useMinimum(1));

    REQUIRE(f.model->setStepText(1, "cutThrough", "depth"));
    REQUIRE(f.model->setStepText(1, "pattern", "honeycomb"));
    f.model->waitForCalculation();
    CHECK(f.value("seed").value("group").toString() == "hidden");
    CHECK(f.value("depth").value("group").toString() == "size");
    CHECK(f.grips() == QStringList{"cellSize", "depth"});
}

TEST_CASE("grip grooves ui: the outside of a cylinder, nothing else", "[ui][facedecor]") {
    DecorWorld f("cylinder");
    CHECK(f.model->knurlFace(f.body, f.face("/cylinder/top"), "straight").isEmpty());
    CHECK(f.model->perforateFace(f.body, f.face("/cylinder/side"), "circles").isEmpty());
    REQUIRE_FALSE(f.model->knurlFace(f.body, f.face("/cylinder/side"), "straight").isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    f.model->selectStep(1);
    CHECK(f.value("count").value("value").toDouble() >= 8.0);
    CHECK(f.grips() == QStringList{"depth"});
    REQUIRE(f.model->setStepValue(1, "depth", "9"));
    f.model->waitForCalculation();
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
}

TEST_CASE("hole pattern ui: the preview tiles show the real pattern", "[ui][facedecor]") {
    const QString first = DocumentModel::openingsPreview("voronoi", 1, 64, 40);
    CHECK(first.startsWith('M'));
    CHECK(first == DocumentModel::openingsPreview("voronoi", 1, 64, 40));
    CHECK(first != DocumentModel::openingsPreview("voronoi", 2, 64, 40));
    for (const char* word : {"honeycomb", "circles", "diamonds"}) {
        CHECK(DocumentModel::openingsPreview(QString::fromLatin1(word), 1, 64, 40).count('Z') > 4);
    }
    CHECK(DocumentModel::openingsPreview("circles", 1, 0, 40).isEmpty());
}

TEST_CASE("surface structure ui: a free-form body, the dice, and a way out of a thin wall",
          "[ui][facedecor][texture]") {
    DecorWorld f("box");
    CHECK(f.model->takesTexture(f.body, f.face("/box/top")));
    CHECK_FALSE(f.model->takesTexture(f.body, 0));
    CHECK(f.model->textureFace(f.body, f.face("/box/top"), "velvet").isEmpty());
    const int before = f.model->historyPosition();
    const QString made = f.model->textureFace(f.body, f.face("/box/top"), "wood");
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    f.model->selectStep(1);
    CHECK(f.step(1).value("type").toString() == "texture");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK_FALSE(f.model->takesTexture(made, 1)); // free-form: no exact face any more
    CHECK(f.value("direction").value("group").toString() == "size");
    CHECK(f.value("seed").value("group").toString() == "size");
    CHECK(f.grips() == QStringList{"structureSize", "depth"});

    const double seed = f.value("seed").value("value").toDouble();
    REQUIRE(f.model->rollSeed(1));
    f.model->waitForCalculation();
    CHECK(f.value("seed").value("value").toDouble() != seed);
    REQUIRE(f.model->setStepText(1, "textureStyle", "waves"));
    CHECK(f.value("seed").value("group").toString() == "hidden");
    REQUIRE(f.model->setStepText(1, "textureStyle", "leather"));
    CHECK(f.value("direction").value("group").toString() == "hidden");

    // Half of the 20 mm is the most: one click puts it right.
    REQUIRE(f.model->setStepValue(1, "depth", "15"));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("problem").toMap().value("field").toString() == "depth");
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("depth").value("value").toDouble() == Approx(10.0).margin(0.011));

    // Finer than the points can show: again one click.
    REQUIRE(f.model->setStepValue(1, "depth", "0,3"));
    REQUIRE(f.model->setStepValue(1, "structureSize", "0,2"));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("problem").toMap().value("field").toString() == "structureSize");
    REQUIRE(f.model->useMinimum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
}

TEST_CASE("surface structure ui: round faces, and those that would distort it",
          "[ui][facedecor][texture]") {
    DecorWorld pin("cylinder");
    REQUIRE_FALSE(
        pin.model->textureFace(pin.body, pin.face("/cylinder/side"), "hammered").isEmpty());
    pin.model->waitForCalculation();
    pin.model->selectStep(1);
    CHECK(pin.step(1).value("state").toString() == "ok");
    CHECK(pin.grips() == QStringList{"structureSize", "depth"});

    DecorWorld ball("sphere");
    CHECK_FALSE(ball.model->takesTexture(ball.body, 1));
    CHECK(ball.model->textureFace(ball.body, 1, "wood").isEmpty());
}

TEST_CASE("surface structure ui: every structure has a picture", "[ui][facedecor][texture]") {
    for (const char* word : {"wood", "leather", "hammered", "waves"}) {
        CAPTURE(word);
        const QString path = DocumentModel::texturePreview(QString::fromLatin1(word), 1, 64, 40);
        CHECK(path.startsWith('M'));
        CHECK(path.count('M') > 100);
        CHECK(path == DocumentModel::texturePreview(QString::fromLatin1(word), 1, 64, 40));
    }
    CHECK(DocumentModel::texturePreview("velvet", 1, 64, 40).isEmpty());
    CHECK(DocumentModel::texturePreview("wood", 1, 0, 40).isEmpty());
}

TEST_CASE("text on a face ui: one step, what the panel shows, and the grips",
          "[ui][facedecor][emboss]") {
    DecorWorld f("box");
    CHECK(f.model->embossFace(f.body, 0, "emboss").isEmpty());
    const int before = f.model->historyPosition();
    const QString made = f.model->embossFace(f.body, f.face("/box/top"), "emboss");
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    f.model->selectStep(1);
    CHECK(f.step(1).value("type").toString() == "emboss");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("height").value("value").toDouble() == Approx(0.8));
    CHECK(f.value("size").value("value").toDouble() > 4.0);
    CHECK(f.value("nozzle").value("group").toString() == "hidden");
    CHECK(f.value("anchorX").value("group").toString() == "hidden");
    CHECK(f.value("textBend").value("group").toString() == "size");
    CHECK(f.grips() == QStringList{"height", "size", "u", "v", "angle"});
}

TEST_CASE("text on a face ui: upright on a wall whichever edge is the longest",
          "[ui][facedecor][emboss]") {
    for (const char* height : {"10", "60"}) {
        CAPTURE(height);
        DecorWorld f("box");
        REQUIRE(f.model->setStepValue(0, "height", height));
        f.model->waitForCalculation();
        REQUIRE_FALSE(f.model->embossFace(f.body, f.face("/box/front"), "engrave").isEmpty());
        f.model->waitForCalculation();
        f.model->selectStep(1);
        CHECK(f.step(1).value("state").toString() == "ok");
        CHECK(f.value("height").value("value").toDouble() == Approx(0.4));
        const QVariantMap size = f.model->stepHandles().at(1).toMap(); // along the letters
        CHECK(size.value("dz").toDouble() == Approx(1.0));
    }
}

TEST_CASE("text on a face ui: pulled through the face, raised and engraved change places",
          "[ui][facedecor][emboss]") {
    DecorWorld f("box");
    REQUIRE_FALSE(f.model->embossFace(f.body, f.face("/box/top"), "emboss").isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    const auto mode = [&] { return f.step(1).value("texts").toMap().value("mode").toString(); };
    const int before = f.model->historyPosition();
    f.model->beginChange("height");
    CHECK(f.model->acceptsValue("height", -0.5));
    CHECK_FALSE(f.model->acceptsValue("height", 0.0));
    for (const char* value : {"0.3", "-0.2", "-0.5"}) { // further down stays engraved
        REQUIRE(f.model->setStepValue(1, "height", value));
    }
    f.model->commitChange();
    f.model->waitForCalculation();
    CHECK(mode() == "engrave");
    CHECK(f.value("height").value("value").toDouble() == Approx(0.5));
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->historyPosition() == before + 1);
    // Out again, and back on the same drag.
    f.model->beginChange("height");
    REQUIRE(f.model->setStepValue(1, "height", "-0.4"));
    CHECK(mode() == "emboss");
    REQUIRE(f.model->setStepValue(1, "height", "0.4"));
    CHECK(mode() == "engrave");
    f.model->commitChange();
    // Typed: a plain number keeps the way, a negative one turns it round.
    REQUIRE(f.model->setStepValue(1, "height", "0,6"));
    CHECK(mode() == "engrave");
    REQUIRE(f.model->setStepValue(1, "height", "-0,7"));
    CHECK(mode() == "emboss");
    f.model->waitForCalculation();
    CHECK(f.value("height").value("value").toDouble() == Approx(0.7));
    REQUIRE(f.model->undo());
    CHECK(mode() == "engrave");
}

TEST_CASE("text on a face ui: one click puts a text right that has no room",
          "[ui][facedecor][emboss]") {
    DecorWorld f("box");
    REQUIRE_FALSE(f.model->embossFace(f.body, f.face("/box/top"), "engrave").isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    const auto field = [&] { return f.step(1).value("problem").toMap().value("field").toString(); };
    REQUIRE(f.model->setStepText(1, "text", "Werkzeug"));
    f.model->waitForCalculation();
    CHECK(field() == "size");
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");

    REQUIRE(f.model->setStepValue(1, "u", "40"));
    f.model->waitForCalculation();
    CHECK(field() == "outside");
    CHECK(f.grips().contains("u")); // can be pulled back
    const int before = f.model->historyPosition();
    REQUIRE(f.model->fitText(1));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("u").value("value").toDouble() == 0.0);

    REQUIRE(f.model->setStepValue(1, "height", "25"));
    f.model->waitForCalculation();
    CHECK(field() == "height");
    REQUIRE(f.model->useMaximum(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("height").value("value").toDouble() == Approx(19.6).margin(0.011));

    REQUIRE(f.model->setStepText(1, "text", QString(200, 'W')));
    f.model->waitForCalculation();
    CHECK_FALSE(f.model->fitText(1));
}

TEST_CASE("text on a face ui: round a cylinder, in front or where it was clicked",
          "[ui][facedecor][emboss]") {
    DecorWorld f("cylinder");
    const int side = f.face("/cylinder/side");
    REQUIRE_FALSE(f.model->embossFace(f.body, side, "emboss").isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.value("around").value("group").toString() == "hidden");
    CHECK(f.value("angle").value("value").toDouble() == 0.0);
    CHECK(f.grips() == QStringList{"height", "size", "u", "v", "angle"});
    const auto grip = [&](int i) { return f.model->stepHandles().at(i).toMap(); };
    CHECK(grip(0).value("dy").toDouble() == Approx(-1.0).margin(1e-6)); // out, to the front
    CHECK(grip(1).value("dz").toDouble() == Approx(1.0));               // the letters stand upright
    // A quarter round: the grips go along.
    const double around = 0.25 * 2.0 * 3.14159265358979 * 10.0;
    REQUIRE(f.model->setStepValue(1, "u", QString::number(around, 'f', 6)));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(grip(0).value("dx").toDouble() == Approx(1.0).margin(1e-5));

    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    // Clicked on the left side; a click that lies elsewhere by now does not count.
    REQUIRE_FALSE(f.model->embossFace(f.body, side, "emboss", {-10.0, 0.0, 5.0}).isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    CHECK(grip(0).value("dx").toDouble() == Approx(-1.0).margin(1e-5));
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    REQUIRE_FALSE(f.model->embossFace(f.body, side, "emboss", {-30.0, 0.0, 5.0}).isEmpty());
    f.model->waitForCalculation();
    f.model->selectStep(1);
    CHECK(grip(0).value("dy").toDouble() == Approx(-1.0).margin(1e-5));
}

TEST_CASE("text on a face ui: a new text is upright at 0 degrees", "[ui][facedecor][emboss]") {
    const auto check = [](const char* shape, const char* face) {
        CAPTURE(shape, face);
        DecorWorld f(shape);
        REQUIRE_FALSE(f.model->embossFace(f.body, f.face(face), "engrave").isEmpty());
        f.model->waitForCalculation();
        f.model->selectStep(1);
        CHECK(f.step(1).value("state").toString() == "ok");
        CHECK(f.value("angle").value("value").toDouble() == 0.0);
        CHECK(f.value("upright").value("group").toString() == "hidden");
        for (const QVariant& entry : f.model->stepHandles()) {
            const QVariantMap grip = entry.toMap();
            if (grip.value("parameter").toString() == "size") { // the way the letters stand
                CHECK(grip.value("dz").toDouble() + grip.value("dy").toDouble() ==
                      Approx(1.0).margin(1e-6));
            }
        }
    };
    check("box", "/box/top");
    check("box", "/box/front");
    check("box", "/box/left");
    check("cylinder", "/cylinder/side");
    check("tube", "/tube/outer");
    check("tube", "/tube/inner");
}

TEST_CASE("text on a face ui: a hole in the middle of the face", "[ui][facedecor][emboss]") {
    {
        DecorWorld f("tube");
        REQUIRE(f.model->setStepValue(0, "radius", "30"));
        REQUIRE(f.model->setStepValue(0, "wall", "12"));
        f.model->waitForCalculation();
        REQUIRE_FALSE(f.model->embossFace(f.body, f.face("/tube/top"), "engrave").isEmpty());
        f.model->waitForCalculation();
        f.model->selectStep(1);
        CHECK(f.step(1).value("state").toString() == "ok");
    }
}

TEST_CASE("text on a face ui: on a ball and on a free-form body, at the place that was clicked",
          "[ui][facedecor][emboss]") {
    DecorWorld f("sphere");
    CHECK_FALSE(f.model->textStaysExact(f.body, f.face("/sphere/surface")));
    DecorWorld pin("cylinder");
    CHECK(pin.model->textStaysExact(pin.body, pin.face("/cylinder/side")));
    const int before = f.model->historyPosition();
    const QString onBall =
        f.model->embossFace(f.body, f.face("/sphere/surface"), "engrave", {3.0, -9.0, 12.0});
    REQUIRE_FALSE(onBall.isEmpty());
    CHECK(f.model->historyPosition() == before + 1);
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.step(1).value("onCurve").toBool());
    CHECK(f.model->isFreeForm(onBall));
    f.model->selectStep(1);
    CHECK(f.grips().contains("size"));
    CHECK(f.value("spotX").value("group").toString() == "hidden");

    // Too large: it says so, and one click puts it right.
    REQUIRE(f.model->setStepValue(1, "size", "60"));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("problem").toMap().value("field").toString() == "size");
    REQUIRE(f.model->fitText(1));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "ok");

    // Another text on the free-form body that came out, on the other side.
    const QString second = f.model->embossFace(onBall, 1, "emboss", {0.0, 10.0, 12.0});
    REQUIRE_FALSE(second.isEmpty());
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "ok");
}

TEST_CASE("text on a face ui: a free-form surface that changed asks, and one click helps",
          "[ui][facedecor][emboss]") {
    DecorWorld f("prism");
    const QString twisted = f.model->addDeform(f.body, "twist");
    f.model->waitForCalculation();
    const QString made = f.model->embossFace(twisted, 1, "emboss");
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    INFO(f.step(2).value("problem").toMap().value("field").toString().toStdString());
    REQUIRE(f.step(2).value("state").toString() == "ok");
    REQUIRE(f.model->setStepValue(1, "twist", "20"));
    f.model->waitForCalculation();
    const QVariantMap problem = f.step(2).value("problem").toMap();
    CHECK(problem.value("code").toString() == "referenceNeedsHelp");
    CHECK(problem.value("field").toString() == "place");
    const int before = f.model->historyPosition();
    REQUIRE(f.model->placeTextAnew(2));
    f.model->waitForCalculation();
    CHECK(f.model->historyPosition() == before + 1);
    CHECK(f.step(2).value("problem").toMap().value("code").toString() != "referenceNeedsHelp");
}

TEST_CASE("text ui: a text typed too big before its first result keeps the body chosen",
          "[ui][facedecor]") {
    DecorWorld f("box");
    fission::ui::SelectionController selection(f.model.get());
    const QString made = f.model->embossFace(f.body, f.face("/box/top"), "engrave");
    REQUIRE_FALSE(made.isEmpty());
    selection.chooseBodies({made});
    const int step = f.model->currentStep();
    REQUIRE(step == f.model->stepOfBody(made));
    // No earlier result of the step to fall back on.
    REQUIRE(f.model->setStepValue(step, "size", "500"));
    f.model->waitForCalculation();
    const fission::core::BodyId id{made.toStdString()};
    if (f.model->elementNames()->contains(id)) {
        WARN("the first result was quicker than the typing: the body shows it");
    }

    REQUIRE(selection.count() == 1);
    CHECK(f.model->currentStep() == step); // the panel keeps the field that helps
    REQUIRE(f.model->setStepValue(f.model->currentStep(), "size", "5"));
    f.model->waitForCalculation();
    CHECK(selection.count() == 1);
    CHECK(f.model->elementNames()->contains(id));
}
