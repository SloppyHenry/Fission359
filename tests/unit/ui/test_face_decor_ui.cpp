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

#include "fission/geo/mesh/manifold_kernel.h"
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

struct DecorWorld {
    explicit DecorWorld(const char* shape) {
        application();
        kernel = fission::geo::occt::makeKernel();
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
