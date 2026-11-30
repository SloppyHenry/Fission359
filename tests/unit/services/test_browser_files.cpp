// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Files in the browser (AP-6.7c): outside the browser everything stays as it was. There is no
// browser storage, no chooser and no download, and a scratch file is a plain file name in a
// temporary folder (never a folder of a page or a path that leaves it).

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFileInfo>
#include <QUrl>

#include "fission/services/browser_files.h"

namespace services = fission::services;

TEST_CASE("browser files: outside the browser nothing changes", "[services][browser]") {
    CHECK(services::browserDataFolder().isEmpty());
    CHECK(services::browserStorageReady());
    services::BrowserFiles files;
    CHECK_FALSE(files.available());
    CHECK_FALSE(files.download(QUrl::fromLocalFile(QStringLiteral("/nowhere/x.fission")),
                               QStringLiteral("x.fission")));
}

TEST_CASE("browser files: a scratch file keeps only the file name", "[services][browser]") {
    services::BrowserFiles files;
    const QUrl plain = files.scratchFile(QStringLiteral("Bracket.fission"));
    CHECK(plain.isLocalFile());
    CHECK(QFileInfo(plain.toLocalFile()).fileName() == QStringLiteral("Bracket.fission"));
    const QUrl escaped = files.scratchFile(QStringLiteral("../../etc/passwd"));
    CHECK(QFileInfo(escaped.toLocalFile()).fileName() == QStringLiteral("passwd"));
    CHECK(QFileInfo(escaped.toLocalFile()).absolutePath() ==
          QFileInfo(plain.toLocalFile()).absolutePath());
    CHECK(QFileInfo(files.scratchFile(QString()).toLocalFile()).fileName() ==
          QStringLiteral("file"));
}
