// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Placing a motif (AP-5.9b): one step of the history, the colours of its layers, and that the 3MF
// file has them.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <tuple>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"

#include "../features/motif_sample.h"
#include <lib3mf_implicit.hpp>

using Catch::Approx;
using fission::ui::DocumentModel;
using fission::ui::ExportController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct Session {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};

    // A box of 60 x 40 x 10.
    Session() {
        application();
        REQUIRE(model.addShape(QStringLiteral("box"), false) == 0);
        for (const auto& [name, value] :
             {std::pair{"width", "60"}, std::pair{"depth", "40"}, std::pair{"height", "10"}}) {
            REQUIRE(model.setStepValue(0, QString::fromLatin1(name), QString::fromLatin1(value)));
        }
        model.waitForCalculation();
    }
    int face(const QString& body, const std::string& end) const {
        for (const auto& [id, made] : model.result()->bodies) {
            if (id.value == body.toStdString()) {
                for (const auto& named : made.faces) {
                    if (named.name.ends_with(end)) {
                        return static_cast<int>(named.faceId);
                    }
                }
            }
        }
        return 0;
    }
    QString put(const char* mode) {
        const QString box = model.bodyOfStep(0);
        const QString made = model.addMotif(QStringLiteral("steps.svg"), sampleMotif(),
                                            QString::fromLatin1(mode), box, face(box, "/top"));
        model.waitForCalculation();
        return made;
    }
    int steps() const { return static_cast<int>(model.document().features().size()); }
    QVariantMap last() const { return model.recipe().back().toMap(); }
};

} // namespace

TEST_CASE("placing a motif is one step back, colours and file included", "[ui][motif]") {
    Session session;
    const int position = session.model.historyPosition();
    const QString body = session.put("raised");
    REQUIRE_FALSE(body.isEmpty());
    CHECK(session.steps() == 2);
    CHECK(session.model.historyPosition() == position + 1);
    CHECK(session.last().value("state").toString() == "ok");
    CHECK(session.last().value("texts").toMap().value("nameDe").toString() == "Stufen");
    CHECK(session.model.document().assets().contains("steps.svg"));
    CHECK(session.model.faceColorOf(body, session.face(body, "layer1/top1")) == "#f4f2e8");
    CHECK(session.model.faceColorOf(body, session.face(body, "layer2/top1")) == "#2f74b5");
    CHECK(session.model.faceColorOf(body, session.face(body, "layer2/side1")) == "#2f74b5");
    CHECK(session.model.faceColorOf(body, session.face(body, "layer3/top1")) == "#d93f36");
    CHECK(session.model.faceColorOf(body, session.face(body, "/top")).isEmpty()); // the plate

    // Another size and another kind: the colours stay with their layers.
    REQUIRE(session.model.setStepValue(1, QStringLiteral("width"), QStringLiteral("25")));
    session.model.waitForCalculation();
    CHECK(session.model.faceColorOf(body, session.face(body, "layer3/top1")) == "#d93f36");

    // One face alone, and the whole layer back to the colour of the body.
    const int side = session.face(body, "layer2/side1");
    REQUIRE(session.model.setFaceColor(body, side, QStringLiteral("#00ff00")));
    CHECK(session.model.faceColorOf(body, side) == "#00ff00");
    CHECK(session.model.faceColorOf(body, session.face(body, "layer2/top1")) == "#2f74b5");
    REQUIRE(session.model.setFaceColor(body, side, {}));
    CHECK(session.model.faceColorOf(body, side) == "#2f74b5");
    REQUIRE(session.model.setFaceColor(body, side, {}));
    CHECK(session.model.faceColorOf(body, session.face(body, "layer2/top1")).isEmpty());

    while (session.model.historyPosition() > position) {
        REQUIRE(session.model.undo());
    }
    CHECK(session.steps() == 1);
    CHECK(session.model.document().assets().empty());
    REQUIRE(session.model.redo());
    session.model.waitForCalculation();
    CHECK(session.steps() == 2);
    CHECK(session.model.faceColorOf(body, session.face(body, "layer3/top1")) == "#d93f36");
}

TEST_CASE("a motif without a body to stand on is one itself", "[ui][motif]") {
    Session session;
    const QString body = session.model.addMotif(QStringLiteral("steps.svg"), sampleMotif(),
                                                QStringLiteral("raised"), {}, 0, {100.0, 0.0, 0.0});
    REQUIRE_FALSE(body.isEmpty());
    session.model.waitForCalculation();
    CHECK(session.last().value("state").toString() == "ok");
    CHECK(session.last().value("texts").toMap().value("mode").toString() == "body");
    CHECK(session.model.faceColorOf(body, session.face(body, "layer2/top1")) == "#2f74b5");
    REQUIRE(session.model.undo());
    CHECK(session.steps() == 1);
    CHECK(session.model.document().assets().empty());

    CHECK(
        session.model
            .addMotif(QStringLiteral("no.svg"), {'<', 's', 'v', 'g'}, QStringLiteral("body"), {}, 0)
            .isEmpty());
    CHECK(session.steps() == 1);
}

TEST_CASE("the layers of a motif have their colours in the 3MF", "[ui][motif][export-ui]") {
    Session session;
    const QString body = session.put("raised");
    REQUIRE_FALSE(body.isEmpty());
    REQUIRE(session.model.setStepValue(1, QStringLiteral("width"), QStringLiteral("40")));
    session.model.waitForCalculation();
    REQUIRE(session.last().value("state").toString() == "ok");

    ExportController exporter{&session.model, session.kernel};
    QString code = QStringLiteral("none");
    QObject::connect(&exporter, &ExportController::finished, &exporter,
                     [&code](const QString& result, const QString&, int) { code = result; });
    const QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("motif.3mf"));
    REQUIRE(exporter.start(QStringLiteral("3mf"), QStringLiteral("normal"), {body},
                           QUrl::fromLocalFile(file), {}));
    QElapsedTimer clock;
    clock.start();
    while (code == QLatin1String("none") && clock.elapsed() < 20000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    REQUIRE(code.isEmpty());

    const auto wrapper = Lib3MF::CWrapper::loadLibrary();
    const auto model = wrapper->CreateModel();
    model->QueryReader("3mf")->ReadFromFile(file.toStdString());
    const auto objects = model->GetMeshObjects();
    REQUIRE(objects->MoveNext());
    const auto object = objects->GetCurrentMeshObject();
    std::map<std::tuple<int, int, int>, double> areas; // colour -> mm² in the file
    for (Lib3MF_uint32 i = 0; i < object->GetTriangleCount(); ++i) {
        const auto corners = object->GetTriangle(i);
        const auto a = object->GetVertex(corners.m_Indices[0]);
        const auto b = object->GetVertex(corners.m_Indices[1]);
        const auto c = object->GetVertex(corners.m_Indices[2]);
        const auto way = [&](const Lib3MF::sPosition& to, int axis) {
            return static_cast<double>(to.m_Coordinates[axis]) - a.m_Coordinates[axis];
        };
        const double area = 0.5 * std::hypot(way(b, 1) * way(c, 2) - way(b, 2) * way(c, 1),
                                             way(b, 2) * way(c, 0) - way(b, 0) * way(c, 2),
                                             way(b, 0) * way(c, 1) - way(b, 1) * way(c, 0));
        Lib3MF::sTriangleProperties properties{};
        object->GetTriangleProperties(i, properties);
        const auto color = model->GetBaseMaterialGroupByID(properties.m_ResourceID)
                               ->GetDisplayColor(properties.m_PropertyIDs[0]);
        areas[{color.m_Red, color.m_Green, color.m_Blue}] += area;
    }
    CHECK(areas.size() == 4); // and the body
    // What is seen of each layer from above, and its walls.
    CHECK(areas[{0xf4, 0xf2, 0xe8}] == Approx(kSampleGround + 120.0 * 0.6).epsilon(1e-4));
    CHECK(areas[{0x2f, 0x74, 0xb5}] == Approx(kSampleMiddle + 40.0 * 0.4).epsilon(1e-4));
    CHECK(areas[{0xd9, 0x3f, 0x36}] == Approx(kSampleTip + 16.0 * 0.4).epsilon(1e-4));
}
