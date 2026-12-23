// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Missions (AP-5.1): the read model on a real document, starting, going on, closing and saving,
// and every mission that ships with the program.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/services/settings.h"
#include "fission/ui/document_model.h"
#include "fission/ui/file_controller.h"
#include "fission/ui/mission_controller.h"
#include "fission/ui/preferences.h"
#include "fission/ui/selection_controller.h"

using Catch::Approx;
using namespace fission::ui;
using fission::core::Condition;
using fission::core::ConditionError;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

const char* const kBoxMission = R"({
  "id": "plate", "number": 1,
  "title": {"de": "Platte", "en": "Plate"}, "description": {"de": "x", "en": "x"},
  "finished": {"de": "Geschafft", "en": "Done"},
  "steps": [
    {"title": {"de": "Quader", "en": "Box"}, "text": {"de": "Zieh", "en": "Drag"},
     "highlight": ["group_shapes", {"step": "box", "at": "top"}],
     "condition": "step(box).exists", "stays": true, "reward": {"de": "Super!", "en": "Great!"}},
    {"title": {"de": "Breite", "en": "Width"}, "text": {"de": "50", "en": "50"},
     "condition": "abs(step(box).width - 50) < 0.1",
     "wrongWay": [{"when": "step(box).width == 40",
                   "text": {"de": "40 statt 50", "en": "40, not 50"}}]},
    {"title": {"de": "Loch", "en": "Hole"}, "text": {"de": "l", "en": "h"},
     "condition": "step(cylinder).hole"}
  ]})";

struct World {
    World() {
        application();
        QDir(folder.path()).mkdir(QStringLiteral("missions"));
        write("plate.json", kBoxMission);
        model = std::make_unique<DocumentModel>(fission::geo::occt::makeKernel());
        selection = std::make_unique<SelectionController>(model.get());
        files = std::make_unique<FileController>(model.get(), nullptr);
        settings = std::make_unique<fission::services::Settings>(
            folder.filePath(QStringLiteral("settings.ini")));
        preferences = std::make_unique<Preferences>(settings.get(), nullptr, nullptr);
    }

    void write(const char* name, const QByteArray& text) const {
        QFile file(folder.filePath(QStringLiteral("missions/") + QString::fromLatin1(name)));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(text);
    }

    std::unique_ptr<MissionController> controller() const {
        return std::make_unique<MissionController>(
            model.get(), selection.get(), files.get(), settings.get(), preferences.get(),
            QStringList{folder.filePath(QStringLiteral("missions"))});
    }

    int add(const char* type, bool hole = false) const {
        const int step = model->addShape(QString::fromLatin1(type), hole);
        model->waitForCalculation();
        return step;
    }

    void set(int step, const char* name, const char* text) const {
        REQUIRE(model->setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(text)));
        model->waitForCalculation();
    }

    QTemporaryDir folder;
    std::unique_ptr<DocumentModel> model;
    std::unique_ptr<SelectionController> selection;
    std::unique_ptr<FileController> files;
    std::unique_ptr<fission::services::Settings> settings;
    std::unique_ptr<Preferences> preferences;
};

/// Whether the condition holds; a mistake in it fails the test.
bool holds(const MissionContext& context, const std::string& text) {
    INFO(text);
    const auto parsed = Condition::parse(text);
    REQUIRE(std::holds_alternative<Condition>(parsed));
    const auto result = std::get<Condition>(parsed).evaluate(context.lookup());
    if (const auto* error = std::get_if<ConditionError>(&result)) {
        FAIL(error->message);
    }
    return std::get<bool>(result);
}

bool broken(const MissionContext& context, const std::string& text) {
    const auto parsed = Condition::parse(text);
    return std::holds_alternative<ConditionError>(parsed) ||
           std::holds_alternative<ConditionError>(
               std::get<Condition>(parsed).evaluate(context.lookup()));
}

} // namespace

TEST_CASE("the read model answers from the real document", "[mission][ui]") {
    const World world;
    MissionContext context(world.model.get(), world.selection.get());
    CHECK(holds(context, "bodies.count == 0 and steps.count == 0"));
    CHECK_FALSE(holds(context, "step(last).type == 'box'"));
    CHECK_FALSE(holds(context, "body(box).width == 20"));

    const int box = world.add("box");
    world.set(box, "width", "2 in"); // whatever is typed: the conditions count in millimetres
    world.set(box, "x", "0");
    CHECK(holds(context, "step(last).type == 'box' and step(box).exists"));
    CHECK(holds(context, "step(box).width == 50.8"));
    CHECK(holds(context, "abs(step(box).left + 25.4) < 0.001"));
    CHECK(holds(context, "bodies.count == 1 and bodies.holes == 0 and bodies.colours == 1"));

    // A hole in it: the cut the program adds itself is not "the last step".
    const int hole = world.add("cylinder", true);
    world.set(hole, "x", "0");
    world.set(hole, "y", "0");
    world.set(hole, "radius", "2.5");
    CHECK(holds(context, "step(last).type == 'cylinder' and step(cylinder).hole"));
    CHECK(holds(context, "bodies.count == 1 and bodies.holes == 1"));
    CHECK(holds(context, "steps(combine).count == 1 and steps.count == 2"));
    CHECK(holds(context, "abs(body(box).width - 50.8) < 0.001"));
    CHECK(holds(context, "body(box).volume > 10000 and body(box).volume < 50.8 * 20 * 20.1"));
    CHECK(holds(context, "step(chosen).type == 'cylinder'"));

    CHECK(holds(context, "tool == '' and not sketch.open"));
    context.setInterfaceState({{"tool", "move"}, {"sketchOpen", true}});
    CHECK(holds(context, "tool == 'move' and sketch.open"));

    for (const char* mistake :
         {"step(box).widht == 5", "step(bax).width == 5", "body(box).weight == 1", "bodies.size",
          "step(last).nonsense == 1", "steps(bax).count == 1", "step.width == 1", "colour"}) {
        INFO(mistake);
        CHECK(broken(context, mistake));
    }

    const auto top = context.place("box", "top");
    REQUIRE(top.has_value());
    CHECK(top->at.z == Approx(20.0));
    CHECK(top->size == Approx(50.8));
    CHECK_FALSE(context.place("sphere", "top").has_value());
}

TEST_CASE("a mission starts in a tab of its own and counts the real model", "[mission][ui]") {
    const World world;
    world.add("sphere"); // the work that is open
    const auto missions = world.controller();
    missions->setLanguage(QStringLiteral("de"));
    REQUIRE(missions->list().size() == 1);
    CHECK_FALSE(missions->active());
    CHECK_FALSE(missions->start(QStringLiteral("nonsense")));

    REQUIRE(missions->start(QStringLiteral("plate")));
    CHECK(world.files->tabs().size() == 2);
    CHECK(world.model->bodies().isEmpty());
    CHECK(missions->active());
    CHECK(missions->step() == 1);
    CHECK(missions->stepTitle() == QStringLiteral("Quader"));
    CHECK(missions->highlights().size() == 2);
    missions->look(0.0);
    CHECK(missions->step() == 1);

    const int box = world.add("box");
    missions->look(1.0);
    CHECK(missions->step() == 2);
    CHECK(missions->reward() == QStringLiteral("Super!"));

    world.set(box, "width", "40"); // the wrong way: a gentle word, nothing blocked
    missions->look(2.0);
    missions->look(4.0);
    CHECK(missions->adviceKind() == QStringLiteral("detour"));
    CHECK(missions->advice() == QStringLiteral("40 statt 50"));
    missions->setLanguage(QStringLiteral("en"));
    CHECK(missions->advice() == QStringLiteral("40, not 50"));

    // In another tab the guide is quiet.
    REQUIRE(world.files->switchTab(0));
    CHECK_FALSE(missions->active());
    REQUIRE(missions->start(QStringLiteral("plate"))); // shows its tab again
    CHECK(world.files->currentTab() == 1);
    CHECK(missions->step() == 2);

    world.set(box, "width", "50");
    missions->look(5.0);
    CHECK(missions->step() == 3);
    CHECK(missions->adviceKind().isEmpty());
    // Undo does not take the mission back.
    REQUIRE(world.model->undo());
    world.model->waitForCalculation();
    missions->look(6.0);
    CHECK(missions->step() == 3);

    // While a handle is pulled nothing is counted.
    missions->setInterfaceState({{"busy", true}});
    world.add("cylinder", true);
    missions->look(7.0);
    CHECK_FALSE(missions->finished());
    missions->setInterfaceState({{"busy", false}});
    missions->look(8.0);
    CHECK(missions->finished());
    CHECK(missions->text() == QStringLiteral("Done"));
    CHECK(missions->progressOf(QStringLiteral("plate")).value("done").toBool());

    // Closing the tab ends it; the badge stays, also in the next session.
    world.files->closeTab(world.files->currentTab());
    if (world.files->tabs().size() == 1) {
        CHECK_FALSE(missions->active());
    }
    const auto next = world.controller();
    CHECK(next->list().first().toMap().value("done").toBool());
}

TEST_CASE("a mission goes on in its saved project", "[mission][ui]") {
    const World world;
    const QString path = world.folder.filePath(QStringLiteral("plate.fission"));
    {
        const auto missions = world.controller();
        REQUIRE(missions->start(QStringLiteral("plate")));
        world.add("box");
        missions->look(0.0);
        CHECK(missions->step() == 2);
        CHECK(missions->list().first().toMap().value("resumable").toBool());
        REQUIRE(world.files->saveTo(QUrl::fromLocalFile(path)));
        world.files->waitForSave();
        QCoreApplication::processEvents();
    }
    // The next session: another window, the same settings.
    DocumentModel model(fission::geo::occt::makeKernel());
    SelectionController selection(&model);
    FileController files(&model, nullptr);
    MissionController missions(&model, &selection, &files, world.settings.get(),
                               world.preferences.get(),
                               {world.folder.filePath(QStringLiteral("missions"))});
    const QVariantMap entry = missions.list().first().toMap();
    CHECK(entry.value("resumable").toBool());
    CHECK(entry.value("step").toInt() == 1);
    REQUIRE(missions.start(QStringLiteral("plate")));
    model.waitForCalculation();
    CHECK(files.filePath() == path);
    CHECK(missions.step() == 2);
    REQUIRE(missions.restart(QStringLiteral("plate"))); // from the beginning: a new project
    CHECK(missions.step() == 1);
    CHECK(model.bodies().isEmpty());

    REQUIRE(QFile::remove(path)); // the project is gone: it is not offered any more
    missions.stop();
    CHECK_FALSE(missions.list().first().toMap().value("resumable").toBool());
}

TEST_CASE("a broken mission is left out or ends politely", "[mission][ui]") {
    const World world;
    world.write("a.json", "{ nonsense");
    world.write("twin.json", kBoxMission); // the same id again
    QByteArray typo = kBoxMission;
    typo.replace("\"plate\"", "\"typo\"");
    typo.replace("step(cylinder).hole", "step(cylinder).hoel");
    world.write("typo.json", typo);
    const auto missions = world.controller();
    REQUIRE(missions->list().size() == 2);

    QString told;
    QObject::connect(missions.get(), &MissionController::missionBroken, missions.get(),
                     [&told](const QString& title) { told = title; });
    REQUIRE(missions->start(QStringLiteral("typo")));
    world.model->waitForCalculation();
    missions->look(0.0);
    CHECK(told == QStringLiteral("Plate"));
    CHECK_FALSE(missions->active());
    CHECK(missions->start(QStringLiteral("plate"))); // the others still work
}

TEST_CASE("every mission of the program can be read and asks only what is known",
          "[mission][ui][shipped]") {
    const World world;
    const QStringList shipped =
        QDir(QStringLiteral(FISSION_APP_MISSIONS_DIR)).entryList({"*.json"}, QDir::Files);
    REQUIRE(shipped.size() >= 5);
    MissionController missions(world.model.get(), world.selection.get(), world.files.get(),
                               world.settings.get(), world.preferences.get(),
                               {QStringLiteral(FISSION_APP_MISSIONS_DIR)});
    REQUIRE(missions.missions().size() == static_cast<std::size_t>(shipped.size()));
    for (const fission::core::Mission& mission : missions.missions()) {
        INFO(mission.id);
        CHECK(shipped.contains(QString::fromStdString(mission.id) + QStringLiteral(".json")));
        for (std::size_t i = 0; i < mission.steps.size(); ++i) {
            INFO("step " << i + 1 << ": " << mission.steps[i].condition.source());
            // In an empty project no step may count as done already.
            CHECK_FALSE(holds(missions.context(), mission.steps[i].condition.source()));
            for (const auto& detour : mission.steps[i].detours) {
                CHECK_FALSE(holds(missions.context(), detour.when.source()));
            }
        }
    }
}
