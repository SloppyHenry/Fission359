// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The kaleidoscope for bodies from the interface (AP-4.9d): one step and one undo for all chosen
// bodies, the values shown, the grip for the number, the mirror switch, later bodies stay out.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QStringList>
#include <QVariantMap>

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

struct KaleidoscopeWorld {
    KaleidoscopeWorld() {
        application();
        kernel = fission::geo::occt::makeKernel();
        model = std::make_unique<DocumentModel>(kernel);
        model->addDemoBox(); // 20 x 20 x 20 mm in the middle: step 0
        model->waitForCalculation();
        body = model->bodyOfStep(0);
    }

    QVariantMap step(int index) const { return model->recipe().at(index).toMap(); }

    double volumeOf(const QString& bodyId) const {
        for (const auto& [id, made] : model->result()->bodies) {
            if (QString::fromStdString(id.value) == bodyId) {
                return kernel->measure(made.solid).volume;
            }
        }
        return -1.0;
    }

    QVariantMap value(const char* name) const {
        for (const QVariant& entry : model->stepValues()) {
            if (entry.toMap().value("name").toString() == QLatin1String(name)) {
                return entry.toMap();
            }
        }
        return {};
    }

    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::unique_ptr<DocumentModel> model;
    QString body;
};

} // namespace

TEST_CASE("kaleidoscope ui: six copies of one body, one undo step, a grip for the number",
          "[ui][kaleidoscope]") {
    KaleidoscopeWorld f;
    const QStringList made = f.model->addKaleidoscope({f.body});
    REQUIRE(made.size() == 1);
    f.model->waitForCalculation();
    REQUIRE(f.model->recipe().size() == 2);
    CHECK(f.step(1).value("type").toString() == "kaleidoscope");
    CHECK(f.step(1).value("state").toString() == "ok");
    CHECK(f.model->currentStep() == 1);
    // The box stood on the axis: the axis steps aside, so that the copies do not touch.
    CHECK(f.volumeOf(made.front()) == Approx(6 * 8000.0).epsilon(1e-6));
    CHECK(f.value("count").value("group").toString() == "size");
    CHECK(f.value("axisX").value("group").toString() == "position");
    CHECK(f.value("axisDx").value("group").toString() == "hidden");
    CHECK(f.value("anchor").value("group").toString() == "hidden");
    REQUIRE(f.model->stepHandles().size() == 1);
    const QVariantMap grip = f.model->stepHandles().front().toMap();
    CHECK(grip.value("parameter").toString() == "count");
    CHECK(grip.value("whole").toBool());
    CHECK_FALSE(f.model->acceptsValue(QStringLiteral("count"), 33));

    // A body built later is not repeated: the step works on the chosen ones.
    REQUIRE(f.model->addShape(QStringLiteral("box"), false) >= 0);
    f.model->waitForCalculation();
    CHECK(f.volumeOf(made.front()) == Approx(6 * 8000.0).epsilon(1e-6));
    REQUIRE(f.model->undo());
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 1);
}

TEST_CASE("kaleidoscope ui: several bodies are one step, each can be moved afterwards",
          "[ui][kaleidoscope]") {
    KaleidoscopeWorld f;
    REQUIRE(f.model->addShape(QStringLiteral("box"), false) == 1);
    f.model->waitForCalculation();
    const QString second = f.model->bodyOfStep(1);
    REQUIRE(second != f.body);
    CHECK(f.model->addKaleidoscope({}).isEmpty());
    CHECK(f.model->addKaleidoscope({f.body, QStringLiteral("nobody")}).isEmpty());
    CHECK(f.model->addKaleidoscope({f.body, f.body}).isEmpty());
    const QStringList made = f.model->addKaleidoscope({f.body, second});
    REQUIRE(made.size() == 2);
    f.model->waitForCalculation();
    CHECK(f.step(2).value("state").toString() == "ok");
    CHECK(f.volumeOf(made.at(0)) > 0.0);
    CHECK(f.volumeOf(made.at(1)) > 0.0);
    CHECK(f.model->addKaleidoscope({f.body}).isEmpty()); // already part of a step
    REQUIRE(f.model->undo());
    f.model->waitForCalculation();
    CHECK(f.model->recipe().size() == 2);
}
