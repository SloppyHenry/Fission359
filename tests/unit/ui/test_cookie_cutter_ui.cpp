// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The cookie cutter through the model of the interface (AP-4.5d): made from an area, and the two
// ways out when a cut in the drawing is too narrow.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/sketch/planegcs_solver.h"
#include "fission/ui/document_model.h"

using Catch::Approx;
namespace core = fission::core;
using fission::ui::DocumentModel;

namespace {

void application() {
    static int argc = 1;
    static char name[] = "tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
}

struct Bench {
    DocumentModel model;
    QString sketch;

    Bench()
        : model(
              std::shared_ptr<const fission::geo::GeometryKernel>(fission::geo::occt::makeKernel()),
              nullptr,
              std::shared_ptr<const fission::geo::SketchSolver>(
                  fission::geo::sketch::makePlaneGcsSolver()),
              std::shared_ptr<const fission::geo::MeshKernel>(
                  fission::geo::mesh::makeMeshKernel())) {
        // A square of 40 mm with a slot 1.5 mm wide.
        const std::vector<core::SketchPoint> corners = {
            {0, 0}, {40, 0}, {40, 40}, {20.75, 40}, {20.75, 25}, {19.25, 25}, {19.25, 40}, {0, 40}};
        core::FeatureRegistry registry;
        fission::features::registerBuiltinFeatures(registry);
        core::FeatureDraft draft = core::defaultDraft(*registry.find("sketch"));
        for (std::size_t i = 0; i < corners.size(); ++i) {
            draft.sketch->elements.push_back({"L" + std::to_string(i + 1),
                                              core::SketchElementKind::line,
                                              {corners[i], corners[(i + 1) % corners.size()]}});
        }
        draft.sketch->lastNumber[static_cast<std::size_t>(core::SketchElementKind::line)] = 8;
        core::Document document;
        sketch = QString::fromStdString(document.addFeature(std::move(draft))->value);
        model.replaceDocument(std::move(document));
        model.waitForCalculation();
    }

    QVariantMap step(int index) { return model.recipe().at(index).toMap(); }
    double value(const QString& name) {
        for (const QVariant& entry : model.stepValues()) {
            if (entry.toMap()["name"].toString() == name) {
                return entry.toMap()["value"].toDouble();
            }
        }
        return NAN;
    }
};

} // namespace

TEST_CASE("cutter: too narrow a cut has two ways out, each one step", "[ui][cutter]") {
    application();
    Bench bench;
    DocumentModel& model = bench.model;
    REQUIRE_FALSE(model.addCookieCutter(bench.sketch, "L1+L2+L3+L4+L5+L6+L7+L8").isEmpty());
    model.waitForCalculation();
    model.selectStep(1);
    CHECK(bench.value("blade") == Approx(1.0));
    QStringList switches;
    for (const QVariant& entry : model.stepValues()) {
        const QVariantMap one = entry.toMap();
        if (one["group"].toString() == "switch") {
            switches << one["name"].toString();
        }
        CHECK((one["name"].toString() != "nozzle" || one["group"].toString() == "hidden"));
    }
    CHECK(switches.size() == 2);
    const QVariantMap hint = bench.step(1)["hint"].toMap();
    CHECK(hint["code"].toString() == "cutterNarrow");
    CHECK(hint["where"].toMap()["x"].toDouble() == Approx(20).margin(0.01));

    REQUIRE(model.fixCookieCutter(1, "thinner"));
    model.waitForCalculation();
    CHECK_FALSE(bench.step(1).contains("hint"));
    CHECK(bench.value("blade") < 0.75);
    CHECK_FALSE(model.fixCookieCutter(1, "thinner")); // nothing to do any more
    REQUIRE(model.undo());
    model.waitForCalculation();

    REQUIRE(model.fixCookieCutter(1, "larger"));
    model.waitForCalculation();
    CHECK_FALSE(bench.step(1).contains("hint"));
    CHECK(bench.value("blade") == Approx(1.0));
    const auto& line = model.document().features().front().sketch->elements.front();
    CHECK(line.points[1].u - line.points[0].u > 40 * 2.0 / 1.5);
    CHECK(0.5 * (line.points[1].u + line.points[0].u) == Approx(20)); // it stays where it is
    REQUIRE(model.undo());
    CHECK(model.document().features().front().sketch->elements.front().points[1].u == Approx(40));
}

TEST_CASE("cutter: a drawing with a measure grows with it", "[ui][cutter]") {
    application();
    Bench bench;
    DocumentModel& model = bench.model;
    REQUIRE(model.addSketchMeasure(bench.sketch, "length", {"L1"}, "40"));
    REQUIRE_FALSE(model.addCookieCutter(bench.sketch, "L1+L2+L3+L4+L5+L6+L7+L8").isEmpty());
    model.waitForCalculation();
    REQUIRE(model.fixCookieCutter(1, "larger"));
    model.waitForCalculation();
    CHECK_FALSE(bench.step(1).contains("hint"));
    CHECK_FALSE(bench.step(0).contains("problem"));
}
