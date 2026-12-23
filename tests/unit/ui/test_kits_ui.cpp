// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The bar of the kits (AP-5.8): what it shows, one undo for every choice, the question before
// something of the person's own is replaced, and going on in a file that was saved.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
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
        options.fontFiles = {std::string(FISSION_APP_FONTS_DIR) + "/IBMPlexSans-Regular.ttf"};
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
