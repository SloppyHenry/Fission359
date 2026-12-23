// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The person's own building blocks (AP-5.3d): from the card to the library and into another
// project, files that are given away and taken in, and what is said when it does not work.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

#include <memory>
#include <string>

#include "fission/core/commands.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/io/part_file.h"
#include "fission/ui/document_model.h"
#include "fission/ui/own_parts_controller.h"
#include "fission/ui/part_controller.h"
#include "fission/ui/viewport_3d.h"

using Catch::Approx;
using fission::services::PartStore;
using fission::ui::DocumentModel;
using fission::ui::OwnPartsController;
using fission::ui::PartController;
using fission::ui::Viewport3D;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct OwnWorld {
    OwnWorld() {
        application();
        REQUIRE(folder.isValid());
        model = std::make_unique<DocumentModel>(fission::geo::occt::makeKernel(), nullptr, nullptr,
                                                fission::geo::mesh::makeMeshKernel());
        viewport.setProperty("animated", false);
        viewport.setWidth(1000.0);
        viewport.setHeight(600.0);
        viewport.setCamera(0.0, 90.0, 300.0);
        library = std::make_unique<PartController>(model.get());
        library->attach(&viewport);
        library->setLanguage(QStringLiteral("de"));
        start();
    }
    // As when the program starts.
    void start() {
        own.reset();
        own = std::make_unique<OwnPartsController>(model.get(), library.get(), PartStore(parts()));
        own->setLanguage(QStringLiteral("de"));
        QObject::connect(own.get(), &OwnPartsController::finished, own.get(),
                         [this](const QString& what, const QString& which, int, const QStringList&,
                                const QStringList& without) {
                             code = what;
                             key = which;
                             dropped = without;
                             ++ends;
                         });
        QObject::connect(own.get(), &OwnPartsController::problem, own.get(),
                         [this](const QString& what, const QString&) { fileProblem = what; });
    }
    QString parts() const { return folder.filePath(QStringLiteral("parts")); }
    QUrl file(const char* name) const {
        return QUrl::fromLocalFile(folder.filePath(QString::fromLatin1(name)));
    }
    void settle() {
        model->waitForCalculation();
        viewport.setScene(model->scene());
    }
    void set(int step, const char* name, const char* text) {
        model->setStepValue(step, QString::fromLatin1(name), QString::fromLatin1(text));
        settle();
    }
    QString box() {
        const int index = model->addShape(QStringLiteral("box"), false);
        settle();
        for (const char* place : {"x", "y"}) {
            set(index, place, "0");
        }
        return model->bodyIdAt(index);
    }
    // The ids of what the card would let go, with a name each.
    QVariantMap chosen() const {
        QVariantMap names;
        for (const QVariant& entry : own->draft().value("sizes").toList()) {
            const QVariantMap size = entry.toMap();
            if (size.value("chosen").toBool()) {
                const QString measure = size.value("measure").toString();
                names[size.value("id").toString()] =
                    measure.isEmpty() ? size.value("value").toString() + QStringLiteral(" x")
                                      : measure;
            }
        }
        return names;
    }
    QString save(const QString& body, const char* name, const char* use = "merge") {
        code = QStringLiteral("nothing");
        key.clear();
        REQUIRE(own->begin(body));
        REQUIRE(own->draft().value("problem").toString().isEmpty());
        REQUIRE(own->save(QString::fromUtf8(name), {}, QString::fromLatin1(use), chosen()));
        own->waitIdle();
        INFO(code.toStdString());
        CHECK(code.isEmpty());
        return key;
    }
    QString nameOf(const QString& which) const {
        for (const QVariant& entry : library->own()) {
            if (entry.toMap().value("key").toString() == which) {
                return entry.toMap().value("name").toString();
            }
        }
        return {};
    }

    QTemporaryDir folder;
    std::unique_ptr<DocumentModel> model;
    Viewport3D viewport;
    std::unique_ptr<PartController> library;
    std::unique_ptr<OwnPartsController> own;
    QString code;
    QString key;
    QStringList dropped;
    QString fileProblem;
    int ends = 0;
};

} // namespace

TEST_CASE("own parts: a body is saved, listed, and put on a face of another project",
          "[ui][parts][ownpart]") {
    OwnWorld f;
    const QString body = f.box();
    f.set(0, "width", "12");
    f.set(0, "depth", "8");
    f.set(0, "height", "5");
    CHECK(f.library->own().isEmpty());
    const int position = f.model->historyPosition();
    REQUIRE(f.own->begin(body));
    CHECK(f.own->isOpen());
    CHECK_FALSE(f.own->draft().value("waiting").toBool());
    CHECK_FALSE(f.own->draft().value("hole").toBool());
    CHECK(f.own->draft().value("underside").toBool());
    CHECK(f.chosen().size() == 3);
    const QString key = f.save(body, "Mein Klotz");
    REQUIRE(PartStore::validKey(key.toStdString()));
    CHECK_FALSE(f.own->isOpen());
    CHECK(f.dropped.isEmpty());
    CHECK(f.model->historyPosition() == position); // nothing was done to the project
    REQUIRE(f.library->own().size() == 1);
    CHECK(f.nameOf(key) == QStringLiteral("Mein Klotz"));
    CHECK(f.library->own().first().toMap().value("picture").toString().size() > 200);
    CHECK(f.library->parts().size() == 13);
    CHECK(f.library->all().size() == 14);
    // Nothing is known about whom it comes from.
    CHECK(f.library->part(key)->info.author.empty());
    CHECK(f.library->part(key)->info.license.empty());
    CHECK(f.library->part(key)->info.measures.size() == 3);
    CHECK(f.library->part(key)->info.measures.front().name == "width_x");

    // It is still there next time, and the search finds it.
    f.start();
    REQUIRE(f.library->own().size() == 1);
    f.library->setSearch(QStringLiteral("klotz"));
    CHECK(f.library->own().size() == 1);
    CHECK(f.library->parts().isEmpty());
    f.library->setSearch({});

    // Dragged onto the top of a plate.
    f.model->replaceDocument(fission::core::Document(3));
    const QString plate = f.box();
    f.set(0, "width", "60");
    f.set(0, "depth", "60");
    f.set(0, "height", "10");
    const QPointF at = f.viewport.project(0, 0, 10);
    REQUIRE(f.library->dragTo(key, at.x(), at.y()));
    CHECK(f.library->target() == "face");
    CHECK_FALSE(f.library->drop().isEmpty());
    f.settle();
    REQUIRE(f.model->scene()->bodies.size() == 1);
    double top = 0;
    for (const auto& p : f.model->scene()->bodies.front().geometry().positions) {
        top = std::max(top, static_cast<double>(p.z));
    }
    CHECK(top == Approx(15));
}

TEST_CASE("own parts: what is in the way is said, and another side can be chosen",
          "[ui][parts][ownpart]") {
    OwnWorld f;
    CHECK_FALSE(f.own->begin(QStringLiteral("nobody")));
    const QString body = f.box();
    REQUIRE(f.own->begin(body));
    CHECK_FALSE(f.own->save(QStringLiteral("  "), {}, QStringLiteral("merge"), {}));
    CHECK_FALSE(f.own->chooseSide(QStringLiteral("nobody"), 1));
    CHECK_FALSE(f.own->chooseSide(body, 99));
    int others = 0;
    for (int face = 1; face <= 6; ++face) {
        REQUIRE(f.own->chooseSide(body, face));
        CHECK(f.own->draft().value("side").toInt() == face);
        others += f.own->draft().value("underside").toBool() ? 0 : 1;
    }
    CHECK(others == 5);
    f.own->useUnderside();
    CHECK(f.own->draft().value("underside").toBool());

    // The card follows the project.
    f.set(0, "width", "33");
    CHECK(f.own->draft().value("sizes").toList().first().toMap().value("now").toDouble() ==
          Approx(33));
    f.set(0, "width", "0");
    CHECK(f.own->draft().value("problem").toString() == "partBroken");
    CHECK(f.own->draft().value("stepNumber").toInt() == 1);
    CHECK_FALSE(f.own->save(QStringLiteral("Klotz"), {}, QStringLiteral("merge"), {}));
    f.model->undo();
    f.settle();
    CHECK(f.own->draft().value("problem").toString().isEmpty());
    // Stopped, nothing is kept.
    REQUIRE(f.own->save(QStringLiteral("Klotz"), {}, QStringLiteral("merge"), f.chosen()));
    CHECK(f.own->busy());
    f.own->cancel();
    CHECK(f.code == "cancelled");
    f.own->waitIdle();
    CHECK(f.ends == 1);
    CHECK(f.library->own().isEmpty());
    CHECK(f.own->isOpen());
    f.model->undo();
    while (f.model->canUndo()) {
        f.model->undo();
    }
    f.settle();
    CHECK_FALSE(f.own->isOpen()); // the body is gone
}

TEST_CASE("own parts: rename, delete with a way back, and files that stay untouched",
          "[ui][parts][ownpart]") {
    OwnWorld f;
    const QString body = f.box();
    const QString first = f.save(body, "Klotz");
    const QString second = f.save(body, "Klotz", "subtract");
    CHECK(f.nameOf(second) == QStringLiteral("Klotz 2"));
    CHECK(f.library->part(second)->info.use == fission::core::PartUse::subtract);

    CHECK_FALSE(f.own->rename(first, QStringLiteral(" ")));
    REQUIRE(f.own->rename(first, QStringLiteral("Würfel")));
    f.start();
    CHECK(f.nameOf(first) == QStringLiteral("Würfel"));

    REQUIRE(f.own->remove(first));
    CHECK(f.own->removedName() == QStringLiteral("Würfel"));
    CHECK(f.library->own().size() == 1);
    CHECK_FALSE(PartStore(f.parts()).has(first));
    REQUIRE(f.own->undoRemove());
    CHECK(f.nameOf(first) == QStringLiteral("Würfel"));
    CHECK_FALSE(f.own->undoRemove());

    // A file that cannot be read is left out and never written over.
    const QString broken = f.parts() + QStringLiteral("/broken.fissionpart");
    {
        QFile file(broken);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("not a building block");
    }
    f.start();
    CHECK(f.library->own().size() == 2);
    PartStore store(f.parts());
    CHECK_FALSE(store.add(QStringLiteral("broken"), [](const QString&) { return true; }));
    CHECK_FALSE(store.add(QStringLiteral("../out"), [](const QString&) { return true; }));
    CHECK_FALSE(store.remove(QStringLiteral("not-there")));
    // One that brings the same key gets another.
    auto stranger = *f.library->part(first);
    stranger.info.key = "broken";
    stranger.info.name = {{"de", "Fremd"}};
    REQUIRE(fission::io::savePart(stranger, f.folder.filePath("in.fissionpart").toStdString()).ok);
    const QString taken = f.own->openFile(f.file("in.fissionpart"));
    CHECK_FALSE(taken.isEmpty());
    CHECK(taken != "broken");
    QFile file(broken);
    REQUIRE(file.open(QIODevice::ReadOnly));
    CHECK(file.readAll() == "not a building block");
    CHECK_FALSE(PartStore({}).add(first, [](const QString&) { return true; }));
}

TEST_CASE("own parts: files from others", "[ui][parts][ownpart]") {
    OwnWorld f;
    const QString key = f.save(f.box(), "Klotz");
    REQUIRE(f.own->saveAs(key, f.file("give.fissionpart")));

    // The same once more is the same.
    CHECK(f.own->openFile(f.file("give.fissionpart")) == key);
    CHECK(f.library->own().size() == 1);
    // The same key with another content becomes a second one.
    auto opened = fission::io::openPart(
        std::filesystem::path(f.folder.filePath("give.fissionpart").toStdString()));
    REQUIRE(opened.part);
    opened.part->document.setFeatureValue(opened.part->document.features().front().id, "height",
                                          "7");
    REQUIRE(
        fission::io::savePart(*opened.part, f.folder.filePath("other.fissionpart").toStdString())
            .ok);
    const QString other = f.own->openFile(f.file("other.fissionpart"));
    CHECK(other != key);
    CHECK(f.nameOf(other) == QStringLiteral("Klotz 2"));
    CHECK(f.nameOf(key) == QStringLiteral("Klotz"));
    // A shipped one keeps its key; one that would stand for it gets another.
    opened.part->info.key = "eyelet";
    REQUIRE(
        fission::io::savePart(*opened.part, f.folder.filePath("eye.fissionpart").toStdString()).ok);
    f.own->openFile(f.file("eye.fissionpart"));
    CHECK(f.library->part("eyelet")->info.author == "Fission359");
    // A shipped one itself is not kept twice.
    const auto before = f.library->own().size();
    CHECK(f.own->openFile(QUrl::fromLocalFile(
              QStringLiteral(FISSION_PARTS_DIR "/eyelet.fissionpart"))) == "eyelet");
    CHECK(f.library->own().size() == before);
    // On a computer where nothing is known yet the key stays.
    REQUIRE(f.own->remove(key));
    CHECK(f.own->openFile(f.file("give.fissionpart")) == key);

    const auto count = f.library->own().size();
    CHECK(f.own->openFile(f.file("nowhere.fissionpart")).isEmpty());
    CHECK(f.fileProblem == "cannotRead");
    QFile junk(f.folder.filePath("junk.fissionpart"));
    REQUIRE(junk.open(QIODevice::WriteOnly));
    junk.write("junk");
    junk.close();
    CHECK(f.own->openFile(f.file("junk.fissionpart")).isEmpty());
    CHECK(f.fileProblem == "notAPart");
    REQUIRE(junk.resize(static_cast<qint64>(fission::io::kMaxPartFileBytes) + 1));
    CHECK(f.own->openFile(f.file("junk.fissionpart")).isEmpty());
    CHECK(f.fileProblem == "partTooLarge");
    CHECK(f.library->own().size() == count);
    CHECK_FALSE(f.own->saveAs(key, QUrl::fromLocalFile("/nowhere/at/all.fissionpart")));
    CHECK(f.fileProblem == "partNotSaved");
}
