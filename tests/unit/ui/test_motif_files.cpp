// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The motifs are in the program (AP-5.9): the index, and every file it names.

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "fission/io/motif.h"
#include "fission/ui/document_model.h" // links the library that holds the files

TEST_CASE("library motifs: the program brings them along", "[ui][motif]") {
    const fission::ui::DocumentModel model;
    const QString folder = QStringLiteral(":/fission/motifs/");
    QFile index(folder + QStringLiteral("index.json"));
    REQUIRE(index.open(QIODevice::ReadOnly));
    const QJsonArray motifs =
        QJsonDocument::fromJson(index.readAll()).object()[QStringLiteral("motifs")].toArray();
    CHECK(motifs.size() >= 150);
    for (const QJsonValue& entry : motifs) {
        QFile file(folder + entry[QStringLiteral("file")].toString());
        REQUIRE(file.open(QIODevice::ReadOnly));
        const QByteArray bytes = file.readAll();
        fission::io::Motif motif;
        REQUIRE(readMotif({bytes.begin(), bytes.end()}, motif).error ==
                fission::io::MotifError::none);
        CHECK(QString::fromStdString(motif.id) == entry[QStringLiteral("id")].toString());
        CHECK(motif.minWidth == entry[QStringLiteral("minWidth")].toDouble());
    }
}
