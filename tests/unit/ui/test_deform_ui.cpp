// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Deforming from the interface (AP-4.3): one step and one undo, the numbers of the kind, the grips,
// the axis, and switching between the whole angle and degrees for each millimetre.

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

struct DeformWorld {
    DeformWorld() {
        application();
        model = std::make_unique<DocumentModel>(fission::geo::occt::makeKernel(), nullptr, nullptr,
                                                fission::geo::mesh::makeMeshKernel());
        model->addDemoBox(); // 20 x 20 x 20 mm in the middle: step 0
        model->waitForCalculation();
        body = model->bodyOfStep(0);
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
    QStringList shown() const {
        QStringList names;
        for (const QVariant& entry : model->stepValues()) {
            if (entry.toMap().value("group").toString() == QLatin1String("size")) {
                names << entry.toMap().value("name").toString();
            }
        }
        return names;
    }

    std::unique_ptr<DocumentModel> model;
    QString body;
};

} // namespace

TEST_CASE("deform ui: a twist is one step with a ring, and one undo", "[ui][deform]") {
    DeformWorld f;
    const QString made = f.model->addDeform(f.body, QStringLiteral("twist"));
    REQUIRE_FALSE(made.isEmpty());
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 2);
    CHECK(f.step(1).value("type").toString() == "deform");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->currentStep() == 1);
    CHECK(f.shown() == QStringList{"twist", "pointSpacing"});
    REQUIRE(f.model->stepHandles().size() == 1);
    const QVariantMap ring = f.model->stepHandles().front().toMap();
    CHECK(ring.value("parameter").toString() == "twist");
    CHECK(ring.value("kind").toString() == "angle");
    CHECK(ring.value("turns").toBool());
    CHECK(ring.value("z").toDouble() == Approx(20.0));
    // The body goes on under its name and is free-form now.
    const QVariantMap body = f.model->bodies().last().toMap();
    CHECK(body.value("type").toString() == "box");
    CHECK(body.value("freeForm").toBool());
    // The same body cannot be deformed twice side by side.
    CHECK(f.model->addDeform(f.body, QStringLiteral("bend")).isEmpty());
    CHECK(f.model->addDeform(made, QStringLiteral("melt")).isEmpty());

    f.model->undo();
    CHECK(f.model->recipe().size() == 1);
    f.model->redo();
    CHECK(f.model->recipe().size() == 2);
}

TEST_CASE("deform ui: degrees for each millimetre and back", "[ui][deform]") {
    DeformWorld f;
    f.model->addDeform(f.body, QStringLiteral("twist"));
    f.model->waitForCalculation();
    REQUIRE(f.model->setDeformWord(1, QStringLiteral("twistBy"), QStringLiteral("perLength")));
    f.model->waitForCalculation();
    CHECK(f.shown() == QStringList{"twistRate", "pointSpacing"});
    CHECK(f.value("twistRate").value("value").toDouble() == Approx(4.5)); // 90 degrees over 20 mm
    CHECK(f.model->stepHandles().front().toMap().value("perValue").toDouble() == Approx(20.0));
    REQUIRE(f.model->setStepValue(1, QStringLiteral("twistRate"), QStringLiteral("9")));
    f.model->waitForCalculation();
    REQUIRE(f.model->setDeformWord(1, QStringLiteral("twistBy"), QStringLiteral("total")));
    f.model->waitForCalculation();
    CHECK(f.value("twist").value("value").toDouble() == Approx(180.0));
    f.model->undo(); // the word and the number together
    f.model->waitForCalculation();
    CHECK(f.shown() == QStringList{"twistRate", "pointSpacing"});
}

TEST_CASE("deform ui: the axis is chosen and drawn", "[ui][deform]") {
    DeformWorld f;
    f.model->addDeform(f.body, QStringLiteral("bend"));
    f.model->waitForCalculation();
    CHECK(f.model->deformAxis(1) == "z");
    CHECK(f.model->deformAxes(1).size() == 3);
    QVariantMap line = f.model->deformAxisLine();
    CHECK(line.value("valid").toBool());
    CHECK(line.value("az").toDouble() < 0.0);
    CHECK(line.value("bz").toDouble() > 20.0);
    REQUIRE(f.model->setDeformWord(1, QStringLiteral("axis"), QStringLiteral("x")));
    f.model->waitForCalculation();
    CHECK(f.model->deformAxis(1) == "x");
    line = f.model->deformAxisLine();
    CHECK(line.value("bx").toDouble() > 10.0);
    CHECK(line.value("bz").toDouble() == Approx(10.0));
    CHECK_FALSE(f.model->setDeformWord(1, QStringLiteral("axis"), QStringLiteral("w")));

    // Bent too far: the arc stays, so that it can be pulled back.
    REQUIRE(f.model->setStepValue(1, QStringLiteral("bend"), QStringLiteral("170")));
    f.model->waitForCalculation();
    CHECK(f.step(1).value("state").toString() == "fails");
    CHECK(f.model->stepHandles().size() == 1);
}

TEST_CASE("deform ui: every kind has its numbers and grips", "[ui][deform]") {
    const auto check = [](const char* kind, const QStringList& numbers, int grips, bool axis) {
        CAPTURE(kind);
        DeformWorld f;
        REQUIRE_FALSE(f.model->addDeform(f.body, QString::fromLatin1(kind)).isEmpty());
        f.model->waitForCalculation();
        CHECK(f.step(1).value("state").toString() == "ok");
        CHECK(f.shown() == numbers);
        CHECK(f.model->stepHandles().size() == grips);
        CHECK(f.model->deformAxisLine().value("valid").toBool() == axis);
    };
    check("bend", {"bend", "bendWay", "bendFrom", "bendTo", "pointSpacing"}, 1, true);
    check("taper", {"taper", "pointSpacing"}, 1, true);
    check("waves", {"waveHeight", "waveLength", "pointSpacing"}, 1, true);
    check("bumps", {"bumpHeight", "bumpSize", "seed", "pointSpacing"}, 1, false);
    check("sphere", {"roundness", "pointSpacing"}, 1, false);
    check("lowPoly", {"facets"}, 1, false);
    check("distort", {"stretchX", "stretchY", "stretchZ"}, 3, false);
}
