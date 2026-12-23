// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The bar of the kits (AP-5.8): what it shows, one undo for every choice, the question before
// something of the person's own is replaced, and going on in a file that was saved.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <QVariantMap>

#include <memory>
#include <string>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/kit_controller.h"
#include "fission/ui/part_controller.h"

#include "../kit_world.h"

using fission::ui::DocumentModel;
using fission::ui::KitController;
using fission::ui::PartController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct KitsWorld {
    KitsWorld() {
        application();
        fission::geo::occt::KernelOptions options;
        for (const char* file : {"IBMPlexSans-Regular", "IBMPlexSans-Bold", "IBMPlexSans-Italic",
                                 "IBMPlexMono-Bold"}) {
            options.fontFiles.push_back(std::string(FISSION_APP_FONTS_DIR) + "/" + file + ".ttf");
        }
        model = std::make_unique<DocumentModel>(fission::geo::occt::makeKernel(options), nullptr,
                                                nullptr);
        parts = std::make_unique<PartController>(model.get());
        kits = std::make_unique<KitController>(model.get(), parts.get());
        kits->setLanguage(QStringLiteral("de"));
        REQUIRE(kits->addKit(QByteArray::fromStdString(fission::testing::textOfFile(
            std::filesystem::path(FISSION_TEST_FIXTURES_DIR) / "kits" / "tag.json"))));
    }
    QStringList recipe() const {
        QStringList types;
        for (const QVariant& step : model->recipe()) {
            types << step.toMap().value(QStringLiteral("type")).toString();
        }
        return types;
    }
    QVariantMap option(int choice, int number) const {
        return kits->choices()
            .at(choice)
            .toMap()
            .value(QStringLiteral("options"))
            .toList()
            .at(number)
            .toMap();
    }

    std::unique_ptr<DocumentModel> model;
    std::unique_ptr<PartController> parts;
    std::unique_ptr<KitController> kits;
};

const QStringList kPlain{"box", "cylinder", "combine", "place"};

} // namespace

TEST_CASE("kits ui: the kits that are shipped and one from a file", "[ui][kits]") {
    KitsWorld w;
    QStringList keys;
    for (const QVariant& kit : w.kits->all()) {
        keys << kit.toMap().value("key").toString();
    }
    CHECK(keys.contains("nameSign"));
    CHECK(keys.contains("tag")); // no line of code knows it
    CHECK_FALSE(w.kits->addKit("{}"));
    CHECK_FALSE(w.kits->start("nothing"));
    CHECK_FALSE(w.kits->isOpen());
}

TEST_CASE("kits ui: every choice is one undo, and the bar follows", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    CHECK(w.kits->isOpen());
    CHECK(w.kits->name() == "Marke");
    CHECK(w.recipe() == kPlain);
    CHECK(w.model->nextUndo().value("key").toString() == "startKit");
    CHECK(w.kits->measures() == QStringList{QStringLiteral("Größe")});
    CHECK(w.option(0, 0).value("chosen").toBool());

    w.kits->choose("base", "disc");
    CHECK(w.recipe().first() == "cylinder");
    CHECK(w.option(0, 2).value("chosen").toBool());
    CHECK(w.model->nextUndo().value("name").toString() == "Grund");
    CHECK(w.model->nextUndo().value("value").toString() == "Scheibe");
    w.kits->setStep(1);
    CHECK(w.kits->measures() == QStringList{"Bohrung"});
    w.kits->choose("hole", "none");
    CHECK(w.recipe() == QStringList{"cylinder", "place"});
    CHECK(w.kits->measures().isEmpty()); // nothing it could change
    CHECK(w.model->undo());
    CHECK(w.option(0, 0).value("chosen").toBool());
    CHECK(w.model->undo());
    CHECK(w.recipe() == kPlain);
    CHECK(w.model->redo());
    CHECK(w.recipe().first() == "cylinder");
    CHECK(w.model->undo());
    CHECK(w.model->undo()); // the kit itself
    CHECK(w.recipe().isEmpty());
    CHECK_FALSE(w.kits->isOpen());
}

TEST_CASE("kits ui: it asks before it replaces what the person changed", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    REQUIRE(w.model->setStepValue(0, "cornerRadius", "2"));
    CHECK(w.kits->steps().at(0).toMap().value("changed").toBool());
    CHECK_FALSE(w.kits->steps().at(1).toMap().value("changed").toBool());
    CHECK(w.option(0, 0).value("changed").toBool());

    w.kits->choose("base", "disc");
    CHECK(w.kits->question().value("name").toString() == "Scheibe");
    CHECK(w.recipe() == kPlain);
    w.kits->keepMine();
    CHECK(w.kits->question().isEmpty());
    CHECK(w.recipe() == kPlain);
    CHECK(w.model->nextUndo().value("key").toString() == "setValue");

    w.kits->choose("base", "disc");
    w.kits->takeOver();
    CHECK(w.kits->question().isEmpty());
    CHECK(w.recipe().first() == "cylinder");
    CHECK_FALSE(w.kits->steps().at(0).toMap().value("changed").toBool());
    CHECK(w.model->undo());
    CHECK(w.recipe() == kPlain);
    CHECK(w.kits->steps().at(0).toMap().value("changed").toBool());
}

TEST_CASE("kits ui: an open kit goes with its group", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    const QString group = w.kits->group();
    CHECK(w.model->groups().at(0).toMap().value("kit").toString() == "tag");
    w.kits->close();
    CHECK_FALSE(w.kits->isOpen());
    CHECK(w.recipe() == kPlain);
    REQUIRE(w.kits->reopen(group));
    CHECK(w.kits->step() == 0);
    REQUIRE(w.model->dissolveGroup(group));
    CHECK_FALSE(w.kits->isOpen());
    CHECK(w.recipe() == kPlain);
    CHECK_FALSE(w.kits->reopen(group));
    // Its tools are not shown where the kit built them, away from the finished thing.
    w.model->undo();
    w.model->waitForCalculation();
    CHECK(w.model->scene()->bodies.size() == 1);
}

TEST_CASE("kits ui: a new name does not touch a letter size of the person's own", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("nameSign"));
    const int text = static_cast<int>(w.recipe().indexOf("text"));
    REQUIRE(text > 0);
    const auto size = [&] {
        const auto& step = w.model->document().features().at(static_cast<std::size_t>(text));
        return step.params.at("size").expression;
    };
    REQUIRE(w.model->setStepValue(text, "size", "8"));
    w.kits->setText("name", "Emma");
    CHECK(size() == "8");
    CHECK(w.kits->question().isEmpty());
    w.kits->setStep(2);
    CHECK(w.kits->texts().at(0).toMap().value("value").toString() == "Emma");
    CHECK(w.kits->steps().at(2).toMap().value("changed").toBool());
    CHECK(w.model->nextUndo().value("value").toString() == "Emma");
}

namespace {

QVariantMap pictureOf(const KitsWorld& w, const char* id) {
    return w.kits->pictures().value(id).toMap();
}

} // namespace

TEST_CASE("kits ui: every tile gets a picture of the person's own model", "[ui][kits]") {
    KitsWorld w;
    auto& previews = w.kits->previews();
    REQUIRE(w.kits->start("tag"));
    CHECK(pictureOf(w, "base/disc").value("waiting").toBool());
    w.model->waitForCalculation();
    REQUIRE(previews.waitUntilIdle(120000));
    CHECK(previews.count() == 8); // of the steps behind it too
    const QString square = pictureOf(w, "base/square").value("url").toString();
    const QString disc = pictureOf(w, "base/disc").value("url").toString();
    CHECK(square.startsWith("data:image/png;base64,"));
    CHECK(square != disc);
    CHECK_FALSE(pictureOf(w, "base/disc").value("waiting").toBool());
    CHECK(w.recipe() == kPlain); // on a copy
    CHECK_FALSE(w.model->canRedo());

    // Another model: the old picture stays until the new one is there; back again costs nothing.
    REQUIRE(w.model->setStepValue(0, "cornerRadius", "6"));
    w.model->waitForCalculation();
    REQUIRE(previews.waitUntilIdle(120000));
    CHECK(pictureOf(w, "base/square").value("url").toString() != square);
    REQUIRE(w.model->undo());
    CHECK_FALSE(pictureOf(w, "base/square").value("waiting").toBool());
    CHECK(pictureOf(w, "base/square").value("url").toString() == square);

    // The option that is chosen shows the model as it is: the same as its picture before.
    w.kits->choose("base", "disc");
    w.model->waitForCalculation();
    REQUIRE(previews.waitUntilIdle(120000));
    CHECK(pictureOf(w, "base/disc").value("url").toString() == disc);
    CHECK(pictureOf(w, "base/square").value("url").toString() == square);
    w.kits->close();
    CHECK(previews.count() == 0);
    CHECK_FALSE(previews.busy());
}

TEST_CASE("kits ui: a tile whose option cannot be calculated says why", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    REQUIRE(w.model->setStepValue(1, "height", "0"));
    w.model->waitForCalculation();
    REQUIRE(w.kits->previews().waitUntilIdle(120000));
    const QVariantMap disc = pictureOf(w, "base/disc");
    CHECK(disc.value("failed").toBool());
    CHECK(disc.value("url").toString().isEmpty());
    CHECK(disc.value("type").toString() == "cylinder");
    CHECK_FALSE(disc.value("problem").toMap().value("code").toString().isEmpty());
    w.kits->setStep(1);
    CHECK_FALSE(pictureOf(w, "hole/none").value("failed").toBool()); // without the drill it goes
}

TEST_CASE("kits ui: the pictures wait for the model and for the person", "[ui][kits]") {
    KitsWorld w;
    auto& previews = w.kits->previews();
    REQUIRE(w.kits->start("tag"));
    w.model->waitForCalculation();
    previews.setBlocked(true);
    CHECK_FALSE(previews.waitUntilIdle(300));
    const auto count = previews.count();
    CHECK_FALSE(previews.waitUntilIdle(300));
    CHECK(previews.count() == count);
    previews.setBlocked(false);
    previews.rest(); // a key: a moment of rest, then it goes on by itself
    REQUIRE(previews.waitUntilIdle(120000));
    CHECK(previews.count() == 8);
}

TEST_CASE("kits ui: pictures of the sign, how long they take", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("nameSign"));
    w.model->waitForCalculation();
    auto& previews = w.kits->previews();
    REQUIRE(previews.waitUntilIdle(240000));
    WARN("first picture after " << previews.firstMilliseconds() << " ms, all " << previews.count()
                                << " after " << previews.allMilliseconds() << " ms, begun after "
                                << previews.startedMilliseconds() << " ms, worked "
                                << previews.workedMilliseconds() << " ms, interface kept "
                                << previews.longestOnInterface() << " ms");
    CHECK(previews.count() == 23);
    for (int step = 0; step < 5; ++step) { // real pictures, not reasons why there is none
        w.kits->setStep(step);
        const QVariantMap pictures = w.kits->pictures();
        CHECK_FALSE(pictures.isEmpty());
        for (const QString& id : pictures.keys()) {
            INFO(id.toStdString());
            CHECK(pictures.value(id).toMap().value("url").toString().startsWith("data:image/png"));
        }
    }
    CHECK(previews.longestOnInterface() < 50.0);
    // The chosen option is not calculated a second time: there soon after the model itself.
    CHECK(previews.firstMilliseconds() - previews.startedMilliseconds() < 1000.0);
}

TEST_CASE("kits ui: pictures of the vases, how long they take", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("vases"));
    w.model->waitForCalculation();
    auto& previews = w.kits->previews();
    REQUIRE(previews.waitUntilIdle(240000));
    WARN("vases: first picture after "
         << previews.firstMilliseconds() << " ms, all " << previews.count() << " after "
         << previews.allMilliseconds() << " ms, worked " << previews.workedMilliseconds()
         << " ms, interface kept " << previews.longestOnInterface() << " ms");
    for (int step = 0; step < 6; ++step) {
        w.kits->setStep(step);
        const QVariantMap pictures = w.kits->pictures();
        CHECK_FALSE(pictures.isEmpty());
        for (const QString& id : pictures.keys()) {
            INFO(id.toStdString());
            CHECK(pictures.value(id).toMap().value("url").toString().startsWith("data:image/png"));
        }
    }
    CHECK(previews.longestOnInterface() < 50.0);
}

TEST_CASE("kits ui: whether a vase fits the vase mode", "[ui][kits]") {
    KitsWorld w;
    const auto fits = [&](bool wanted) {
        w.model->waitForCalculation();
        for (int i = 0; i < 500; ++i) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            const QVariantMap found = w.kits->vaseMode();
            if (!found.isEmpty() && found.value("fits").toBool() == wanted) {
                return found.value("step").toInt() == 5;
            }
            QThread::msleep(5);
        }
        return false;
    };
    REQUIRE(w.kits->start("vases"));
    CHECK(fits(false));
    CHECK(w.kits->vaseMode().value("problem").toString() == "inside");
    w.kits->choose("print", "vaseMode");
    CHECK(fits(true));
    // What must not be missed is there from the start.
    CHECK(w.kits->steps().front().toMap().value("note").toString().contains("LED-Teelicht"));
    w.kits->close();
    CHECK(w.kits->vaseMode().isEmpty());
    REQUIRE(w.kits->start("nameSign")); // it does not ask
    w.model->waitForCalculation();
    CHECK(w.kits->vaseMode().isEmpty());
}

TEST_CASE("kits ui: options the printer does not suit are said, not refused", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    CHECK(w.option(0, 1).value("missing").toStringList() == QStringList{"bed"});
    CHECK(w.option(0, 1).value("advice").toString() == "Nimm die eckige.");
    CHECK(w.option(0, 0).value("missing").toStringList().isEmpty());
    w.kits->choose("base", "thick");
    CHECK(w.kits->doubt().value("name").toString() == "Dick");
    CHECK(w.option(0, 0).value("chosen").toBool());
    w.kits->ratherNot();
    CHECK(w.kits->doubt().isEmpty());
    w.kits->choose("base", "thick");
    w.kits->takeAnyway();
    CHECK(w.kits->doubt().isEmpty());
    CHECK(w.option(0, 1).value("chosen").toBool());

    // Larger than the bed: said as soon as it is calculated, gone when it fits again.
    w.model->waitForCalculation();
    CHECK(w.kits->tooLarge().isEmpty());
    REQUIRE(w.model->setStepValue(0, "width", "300"));
    w.model->waitForCalculation();
    CHECK(w.kits->tooLarge().value("x").toDouble() > 299.0);
    REQUIRE(w.model->undo());
    w.model->waitForCalculation();
    CHECK(w.kits->tooLarge().isEmpty());
}

TEST_CASE("kits ui: surprise me is one undo, with locks and a code", "[ui][kits]") {
    KitsWorld w;
    REQUIRE(w.kits->start("tag"));
    CHECK(w.kits->seed().isEmpty());
    REQUIRE(w.kits->surprise());
    const QString seed = w.kits->seed();
    CHECK(seed.size() == 6);
    CHECK(w.model->nextUndo().value("key").toString() == "kitThrow");
    const QStringList thrown = w.recipe();
    REQUIRE(w.model->undo());
    CHECK(w.recipe() == kPlain);
    CHECK(w.kits->seed().isEmpty());
    REQUIRE(w.kits->surpriseWith(seed.toLower()));
    CHECK(w.recipe() == thrown);
    REQUIRE(w.model->undo());

    QString said;
    QObject::connect(w.kits.get(), &KitController::notice, w.kits.get(),
                     [&](const QString& code) { said = code; });
    CHECK_FALSE(w.kits->surpriseWith("no code!"));
    CHECK(said == "badSeed");
    w.kits->setLocked("form", true);
    CHECK(w.kits->steps().at(0).toMap().value("locked").toBool());
    for (int i = 0; i < 10; ++i) {
        REQUIRE(w.kits->surprise());
        CHECK(w.option(0, 0).value("chosen").toBool());
        CHECK(w.kits->question().isEmpty());
    }
    w.kits->setLocked("more", true);
    CHECK_FALSE(w.kits->surprise());
    CHECK(said == "nothingToThrow");
}

TEST_CASE("kits ui: my combinations", "[ui][kits]") {
    const QTemporaryDir folder;
    KitsWorld w;
    w.kits->setCombinations(std::make_unique<fission::services::KitCombinations>(folder.path()));
    REQUIRE(w.kits->start("tag"));
    w.kits->setText("word", "Geheim");
    w.kits->choose("base", "disc");
    CHECK_FALSE(w.kits->keepCombination("  "));
    REQUIRE(w.kits->keepCombination("Rund"));
    const QString id = w.kits->combinations().at(0).toMap().value("id").toString();
    QFile file(folder.path() + "/" + id + ".json");
    REQUIRE(file.open(QIODevice::ReadOnly));
    CHECK_FALSE(file.readAll().contains("Geheim")); // words are not part of it
    file.close();

    w.kits->choose("base", "square");
    REQUIRE(w.kits->useCombination(id));
    CHECK(w.recipe().first() == "cylinder");
    CHECK(w.model->nextUndo().value("key").toString() == "kitCombination");
    CHECK(w.kits->renameCombination(id, "Scheibe"));
    CHECK(w.kits->removeCombination(id));
    CHECK(w.kits->combinations().isEmpty());
    CHECK(w.kits->removedCombination() == "Scheibe");
    CHECK(w.kits->bringBackCombination());
    CHECK(w.kits->combinations().at(0).toMap().value("name").toString() == "Scheibe");

    // One of an older version of the kit: the standard for what is gone, and it is said.
    fission::services::KitCombinations old(folder.path());
    const auto kept = old.add({{}, "Alt", "tag", {{"base", "oval"}, {"hole", "none"}}, ""});
    w.kits->setCombinations(std::make_unique<fission::services::KitCombinations>(folder.path()));
    QString said;
    QObject::connect(w.kits.get(), &KitController::notice, w.kits.get(),
                     [&](const QString& code, const QString& names) { said = code + names; });
    REQUIRE(w.kits->useCombination(QString::fromStdString(kept)));
    CHECK(said == "oldCombinationGrund");
    CHECK(w.recipe() == QStringList{"box", "place"});

    // It asks like an option does.
    REQUIRE(w.model->setStepValue(0, "cornerRadius", "2"));
    CHECK_FALSE(w.kits->useCombination(id));
    CHECK(w.kits->question().value("name").toString() == "Scheibe");
    w.kits->takeOver();
    CHECK(w.recipe().first() == "cylinder");
}
