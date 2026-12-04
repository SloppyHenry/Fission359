// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// "Open in slicer" from the interface (AP-3.5): found in the background, temporary file name,
// "missing" when nothing is installed. No slicer is started.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

#include <filesystem>
#include <fstream>
#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/slicer_controller.h"

using fission::ui::DocumentModel;
using fission::ui::SlicerController;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

} // namespace

TEST_CASE("slicer controller: finds fake slicers, names the 3MF, says missing when none",
          "[slicers][ui]") {
    application();
    QTemporaryDir apps;
    QTemporaryDir temp;
    REQUIRE(apps.isValid());
    REQUIRE(temp.isValid());
    auto kernel = fission::geo::occt::makeKernel();
    DocumentModel model{std::move(kernel)};

    fission::services::SlicerSearch none;
    SlicerController empty(&model, none, temp.path() + "/none");
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 300) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    CHECK(empty.installed().isEmpty());
    CHECK(empty.open({}, QUrl::fromLocalFile(temp.path() + "/x.3mf")) == QLatin1String("missing"));
    CHECK(empty.missingInfo({}).value("url").toString().startsWith("https://"));

    std::filesystem::create_directories(std::filesystem::path(apps.path().toStdString()) /
                                        "OrcaSlicer.app");
    fission::services::SlicerSearch search;
    search.appFolders = {std::filesystem::path(apps.path().toStdString())};
    SlicerController controller(&model, search, temp.path() + "/files");
    clock.restart();
    while (controller.installed().isEmpty() && clock.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
#ifndef __EMSCRIPTEN__
    REQUIRE(controller.installed().size() == 1);
    CHECK(controller.installed().front().toMap().value("id").toString() == QLatin1String("orca"));
    // Asking for a slicer that is not installed does not open another one quietly.
    CHECK(controller.open(QStringLiteral("cura"), QUrl::fromLocalFile(temp.path() + "/x.3mf")) ==
          QLatin1String("missing"));
#endif
    const QUrl file = controller.tempFile(QStringLiteral("Schluessel/anhaenger"));
    CHECK(file.toLocalFile().endsWith(QStringLiteral("/files/Schluessel_anhaenger.3mf")));
    CHECK(QFile::exists(temp.path() + "/files")); // the folder is there for the export
}
