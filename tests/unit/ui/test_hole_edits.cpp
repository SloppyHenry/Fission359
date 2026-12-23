// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A hole stays a hole, whatever tool is used on it (rule 13): one in the air as well as one that
// cuts a body already, which then goes on cutting exactly once.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <functional>
#include <memory>

#include "fission/core/body_edit.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"

using Catch::Approx;
using fission::ui::DocumentModel;
namespace core = fission::core;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

constexpr double kPlate = 40.0 * 40.0 * 10.0;

struct Fixture {
    Fixture() {
        application();
        kernel = fission::geo::occt::makeKernel();
        meshes = fission::geo::mesh::makeMeshKernel();
        fission::features::registerBuiltinFeatures(registry);
        model = std::make_unique<DocumentModel>(kernel, nullptr, nullptr, meshes);
        plate = shape("box", {{"width", "40"}, {"depth", "40"}, {"height", "10"}, {"x", "0"}});
    }

    core::BodyId shape(const char* type,
                       std::initializer_list<std::pair<const char*, const char*>> values,
                       bool asHole = false) {
        const int step = model->addShape(QLatin1String(type), asHole);
        REQUIRE(step >= 0);
        for (const auto& [name, value] : values) {
            REQUIRE(model->setStepValue(step, QLatin1String(name), QLatin1String(value)));
        }
        model->waitForCalculation();
        return core::BodyId{model->bodyOfStep(step).toStdString()};
    }

    // A box as a hole, 10 wide and deep, from 5 mm under the plate to 5 mm above it.
    core::BodyId hole(const char* x, const char* height = "20", const char* z = "-5") {
        const core::BodyId id = shape(
            "box",
            {{"width", "10"}, {"depth", "10"}, {"height", height}, {"x", x}, {"y", "0"}, {"z", z}},
            true);
        REQUIRE(body(id).hole);
        return id;
    }

    static QString q(const core::BodyId& id) { return QString::fromStdString(id.value); }

    std::vector<const core::Feature*> cuts() const {
        std::vector<const core::Feature*> found;
        for (const core::Feature& step : model->document().features()) {
            if (core::isAutoCut(step)) {
                found.push_back(&step);
            }
        }
        return found;
    }

    core::RecomputeResult result() const {
        core::RecomputeCache cache;
        auto made =
            core::recompute(model->document(), registry, *kernel, cache, {}, nullptr, meshes.get());
        REQUIRE(made.has_value());
        for (const core::FeatureState& state : made->features) {
            INFO(state.id.value);
            CHECK(state.status != core::FeatureStatus::error);
        }
        return std::move(*made);
    }

    double volume(const core::RecomputeResult& made, const core::BodyId& id) const {
        const core::BodyResult& body = made.bodies.at(id);
        return body.isFree() ? meshes->report(body.mesh).volume
                             : kernel->measure(body.solid).volume;
    }

    // What is left of the plate.
    double left() const {
        core::BodyId now = plate;
        for (const core::Feature& step : model->document().features()) {
            if (!step.suppressed && !step.inputs.empty() && step.inputs.front() == now) {
                now = step.outputs.front();
            }
        }
        return volume(result(), now);
    }

    const core::Body& body(const core::BodyId& id) const {
        const core::Body* found = model->document().findBody(id);
        REQUIRE(found != nullptr);
        return *found;
    }

    core::FeatureRegistry registry;
    std::shared_ptr<const fission::geo::GeometryKernel> kernel;
    std::shared_ptr<const fission::geo::MeshKernel> meshes;
    std::unique_ptr<DocumentModel> model;
    core::BodyId plate;
};

// The four upright edges, as a step of its own (the command for a box changes a value of the box).
QString roundWalls(DocumentModel& model, const QString& id) {
    return model.blendEdges(id, model.edgesOf(id, QStringLiteral("vertical"), 0),
                            QStringLiteral("fillet"));
}

struct Tool {
    const char* name;
    std::function<bool(DocumentModel&, const QString&)> use;
};

const std::vector<Tool>& tools() {
    static const std::vector<Tool> list{
        {"round", [](DocumentModel& m, const QString& id) { return !roundWalls(m, id).isEmpty(); }},
        {"bevel", [](DocumentModel& m,
                     const QString& id) { return !m.blendEdges(id, {1}, "chamfer").isEmpty(); }},
        {"hollow out",
         [](DocumentModel& m, const QString& id) { return !m.shellBody(id, {}).isEmpty(); }},
        {"twist",
         [](DocumentModel& m, const QString& id) { return !m.addDeform(id, "twist").isEmpty(); }},
        {"pattern",
         [](DocumentModel& m, const QString& id) { return !m.addPattern(id, "linear").isEmpty(); }},
        {"mirror",
         [](DocumentModel& m, const QString& id) { return !m.addMirror(id, "copy").isEmpty(); }},
        {"kaleidoscope",
         [](DocumentModel& m, const QString& id) { return !m.addKaleidoscope({id}).isEmpty(); }},
        {"split", [](DocumentModel& m, const QString& id) { return m.splitBody(id) >= 0; }},
    };
    return list;
}

} // namespace

TEST_CASE("hole edits: a hole in the air stays one with every tool", "[ui][holes]") {
    for (const Tool& tool : tools()) {
        DYNAMIC_SECTION(tool.name) {
            Fixture f;
            const core::BodyId hole = f.hole("300");
            const int before = f.model->historyPosition();
            REQUIRE(tool.use(*f.model, Fixture::q(hole)));
            f.model->waitForCalculation();
            CHECK(f.model->historyPosition() == before + 1);
            const auto now = core::bodyNow(f.model->document(), hole);
            REQUIRE(now.front() != hole);
            for (const core::BodyId& id : now) {
                CHECK(f.body(id).hole);
            }
            f.result();
            REQUIRE(f.model->undo());
            CHECK(core::bodyNow(f.model->document(), hole) == std::vector{hole});
        }
    }
}

TEST_CASE("hole edits: a hole that cuts goes on cutting, once", "[ui][holes]") {
    for (const Tool& tool : tools()) {
        DYNAMIC_SECTION(tool.name) {
            Fixture f;
            const core::BodyId hole = f.hole("0");
            REQUIRE(f.cuts().size() == 1);
            REQUIRE(f.left() == Approx(kPlate - 1000.0));
            const int before = f.model->historyPosition();

            REQUIRE(tool.use(*f.model, Fixture::q(hole)));
            f.model->waitForCalculation();
            CHECK(f.model->historyPosition() == before + 1);
            const auto now = core::bodyNow(f.model->document(), hole);
            REQUIRE(now.front() != hole);
            REQUIRE(f.cuts().size() == 1);
            const auto& inputs = f.cuts().front()->inputs;
            CHECK(std::ranges::find(inputs, hole) == inputs.end());
            for (const core::BodyId& id : now) {
                CHECK(f.body(id).hole);
            }
            // What is missing in the plate is what the holes take up in it.
            const core::RecomputeResult made = f.result();
            double taken = 0.0;
            for (std::size_t i = 1; i < inputs.size(); ++i) {
                CHECK(std::ranges::find(now, inputs[i]) != now.end());
                const auto& body = made.bodies.at(inputs[i]);
                const auto& plate = made.bodies.at(inputs.front());
                const auto mesh = body.isFree()
                                      ? body.mesh
                                      : fission::geo::meshOfSolid(*f.kernel, *f.meshes, body.solid);
                taken +=
                    f.meshes
                        ->report(f.meshes->boolean(
                            fission::geo::BooleanOp::intersect,
                            fission::geo::meshOfSolid(*f.kernel, *f.meshes, plate.solid), mesh))
                        .volume;
            }
            CHECK(taken > 1.0);
            CHECK(f.left() == Approx(kPlate - taken).epsilon(1e-4));

            // Another change later does not bring the old hole back.
            REQUIRE(f.model->setStepValue(0, "width", "42"));
            f.model->waitForCalculation();
            CHECK(f.cuts().size() == 1);
            REQUIRE(f.model->undo());
            REQUIRE(f.model->undo());
            f.model->waitForCalculation();
            CHECK(f.cuts().front()->inputs.back() == hole);
            CHECK(f.left() == Approx(kPlate - 1000.0));
        }
    }
}

TEST_CASE("hole edits: a step switched off gives the cut back to the hole before", "[ui][holes]") {
    Fixture f;
    const core::BodyId hole = f.hole("0");
    REQUIRE_FALSE(roundWalls(*f.model, Fixture::q(hole)).isEmpty());
    f.model->waitForCalculation();
    const double rounded = f.left();
    CHECK(rounded > kPlate - 1000.0);
    int step = -1;
    const auto& features = f.model->document().features();
    for (std::size_t i = 0; i < features.size(); ++i) {
        step = features[i].type == "fillet" ? static_cast<int>(i) : step;
    }
    REQUIRE(f.model->setStepSuppressed(step, true));
    f.model->waitForCalculation();
    CHECK(f.cuts().size() == 1);
    CHECK(f.left() == Approx(kPlate - 1000.0));
    REQUIRE(f.model->setStepSuppressed(step, false));
    f.model->waitForCalculation();
    CHECK(f.cuts().size() == 1);
    CHECK(f.left() == Approx(rounded));
    REQUIRE(f.model->deleteSteps({step}));
    f.model->waitForCalculation();
    CHECK(f.cuts().size() == 1);
    CHECK(f.left() == Approx(kPlate - 1000.0));
}

TEST_CASE("hole edits: a hole that only goes through because it is made longer stays as it is",
          "[ui][holes]") {
    Fixture f;
    const core::BodyId hole = f.hole("0", "5", "8"); // stands 2 mm in the plate, cuts through it
    REQUIRE(f.left() == Approx(kPlate - 1000.0));
    const auto revision = f.model->historyPosition();
    QStringList refused;
    QObject::connect(f.model.get(), &DocumentModel::bodyEditRefused,
                     [&refused](const QString& code) { refused << code; });
    CHECK(roundWalls(*f.model, Fixture::q(hole)).isEmpty());
    f.model->waitForCalculation();
    REQUIRE(refused.size() == 1);
    CHECK(refused.front() == "holeGoesThrough");
    CHECK(f.model->historyPosition() == revision);
    CHECK(f.left() == Approx(kPlate - 1000.0));
}

TEST_CASE("hole edits: holes put together are a hole, a hole with material is not",
          "[ui][holes][combine]") {
    Fixture f;
    const core::BodyId a = f.hole("0");
    const core::BodyId b = f.hole("8");
    REQUIRE(f.left() == Approx(kPlate - 1800.0));
    SECTION("both cut") {
        const QString made = f.model->combineBodies({Fixture::q(a), Fixture::q(b)}, "merge");
        REQUIRE_FALSE(made.isEmpty());
        f.model->waitForCalculation();
        CHECK(f.body(core::BodyId{made.toStdString()}).hole);
        CHECK(f.cuts().size() == 1);
        CHECK(f.left() == Approx(kPlate - 1800.0));
    }
    SECTION("with material the hole could not cut any more") {
        const core::BodyId solid = f.shape("box", {{"x", "300"}});
        QStringList refused;
        QObject::connect(f.model.get(), &DocumentModel::bodyEditRefused,
                         [&refused](const QString& code) { refused << code; });
        CHECK(f.model->combineBodies({Fixture::q(solid), Fixture::q(a)}, "merge").isEmpty());
        CHECK(refused.size() == 1);
        f.model->waitForCalculation();
        CHECK(f.left() == Approx(kPlate - 1800.0));
    }
}

TEST_CASE("hole edits: all that was set on a body goes along", "[ui][holes]") {
    Fixture f;
    const core::BodyId hole = f.hole("0");
    const auto indexOf = [&](const core::BodyId& id) {
        const auto& bodies = f.model->document().bodies();
        return static_cast<int>(std::ranges::find(bodies, id, &core::Body::id) - bodies.begin());
    };
    SECTION("name, colour, coloured face, hidden") {
        const core::BodyId box = f.shape("box", {{"x", "300"}});
        f.model->setBodyName(indexOf(box), "Lid");
        REQUIRE(f.model->setFaceColor(Fixture::q(box), 1, "#c80a0a"));
        f.model->setBodyVisible(indexOf(box), false);
        const auto faces = f.body(box).faceColors;
        REQUIRE(faces.size() == 1);
        const QString made = roundWalls(*f.model, Fixture::q(box));
        REQUIRE_FALSE(made.isEmpty());
        const core::Body& now = f.body(core::BodyId{made.toStdString()});
        CHECK(now.name == "Lid");
        CHECK(now.faceColors == faces);
        CHECK_FALSE(now.visible);
        CHECK_FALSE(now.hole);
    }
    SECTION("what a hole leaves out stays left out when that body is worked on") {
        REQUIRE(f.model->setCutTarget(indexOf(hole), indexOf(f.plate), false));
        f.model->waitForCalculation();
        REQUIRE(f.cuts().empty());
        REQUIRE_FALSE(roundWalls(*f.model, Fixture::q(f.plate)).isEmpty());
        f.model->waitForCalculation();
        REQUIRE(f.model->setStepValue(0, "width", "42")); // looks at all holes again
        f.model->waitForCalculation();
        CHECK(f.cuts().empty());
    }
}
