// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>

#include "fission/ui/command_search.h"
#include "fission/ui/part_controller.h"

using namespace fission::ui;

namespace {

QVariantMap command(const QString& id, const QString& name, const QStringList& words) {
    return {{"id", id}, {"name", name}, {"words", words}};
}

// A small catalogue like the real one: German and English words together.
QVariantList catalogue() {
    return {
        command("move", "Verschieben", {"bewegen", "schieben", "move", "shift", "position"}),
        command("size", "Größe",
                {"maße", "breite", "höhe", "skalieren", "size", "resize", "scale"}),
        command("rotate", "Drehen", {"rotieren", "kippen", "rotate", "turn", "spin"}),
        command("fillet", "Abrunden",
                {"runde ecken", "rundung", "kanten verrunden", "fillet", "round corners"}),
        command("hole", "Bohrung", {"bohren", "loch", "drill", "hole", "bore"}),
        command("shell", "Aushöhlen", {"hohl", "höhlen", "wand", "shell", "hollow out"}),
        command("text", "Text", {"namen", "name", "schrift", "beschriften", "lettering", "write"}),
        command("sphere", "Kugel", {"ball", "murmel", "sphere", "globe"}),
        command("cylinder", "Zylinder", {"rolle", "dose", "can", "rod", "cylinder"}),
    };
}

QString first(const QString& query) {
    const QStringList ids = CommandSearch().search(query, catalogue());
    return ids.isEmpty() ? QString() : ids.first();
}

} // namespace

TEST_CASE("the search finds what everyday words mean", "[command-search]") {
    CHECK(first("runde ecken") == "fillet");
    CHECK(first("bohren") == "hole");
    CHECK(first("hohl") == "shell");
    CHECK(first("namen") == "text");
}

TEST_CASE("typos, umlauts and capitals do not matter", "[command-search]") {
    CHECK(first("verschiben") == "move"); // a letter missing
    CHECK(first("VERSCHIEBEN") == "move");
    CHECK(first("grosse") == "size");      // "Größe" with ss
    CHECK(first("groesse") == "size");     // "oe" for ö is one letter off: found as a typo
    CHECK(first("hohlen") == "shell");     // ö typed as o
    CHECK(first("zylindr") == "cylinder"); // a letter missing at the end
}

TEST_CASE("English words find the commands in a German interface too", "[command-search]") {
    CHECK(first("hollow") == "shell");
    CHECK(first("drill") == "hole");
    CHECK(first("rotate") == "rotate");
    CHECK(first("round corners") == "fillet");
    CHECK(first("ball") == "sphere");
}

TEST_CASE("the beginning of a word is enough; all words must fit", "[command-search]") {
    CHECK(first("verschi") == "move");
    CHECK(first("kug") == "sphere");
    CHECK(CommandSearch().search("runde banane", catalogue()).isEmpty());
    CHECK(CommandSearch().search("xyzzy", catalogue()).isEmpty());
}

TEST_CASE("an empty text lists everything in the order of the catalogue", "[command-search]") {
    const QStringList all = CommandSearch().search("", catalogue());
    REQUIRE(all.size() == 9);
    CHECK(all.first() == "move");
    CHECK(all.last() == "cylinder");
}

TEST_CASE("the name counts more than a synonym", "[command-search]") {
    const QVariantList list{command("a", "Kugel", {"ball"}), command("b", "Ballon", {"kugel"})};
    // "kugel" is the name of a and only a synonym of b: a comes first.
    CHECK(CommandSearch().search("kugel", list).first() == "a");
}

TEST_CASE("the form of a text for comparing", "[command-search]") {
    CHECK(searchForm("  Größe, MASSE! ") == "grosse masse");
    CHECK(searchForm("Ähnlich ÖL Über") == "ahnlich ol uber");
    CHECK(searchForm("a-b_c") == "a b c");
}

namespace {

QString textOf(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return QString::fromUtf8(file.readAll());
}

// The commands of the program with what a person may type for each: from the catalogues, as they
// are written there, and from the kits.
QVariantList commandsOfTheProgram() {
    QVariantList list;
    const QRegularExpression entry(QStringLiteral("\\{\\s*(?:id|type):\\s*\"([^\"]+)\""));
    const QRegularExpression name(QStringLiteral("name: qsTr\\(\"([^\"]+)\""));
    const QRegularExpression synonyms(QStringLiteral("synonyms:\\s*\\{([^}]*)\\}"));
    const QRegularExpression quoted(QStringLiteral("\"([^\"]+)\""));
    const QDir folder(QStringLiteral(FISSION_APP_QML_DIR));
    for (const QString& file : folder.entryList({QStringLiteral("*Catalog.qml")})) {
        const QString text = textOf(folder.filePath(file));
        QList<QRegularExpressionMatch> starts;
        for (auto each = entry.globalMatch(text); each.hasNext();) {
            starts << each.next();
        }
        for (qsizetype i = 0; i < starts.size(); ++i) {
            const qsizetype from = starts[i].capturedStart();
            const qsizetype to =
                i + 1 < starts.size() ? starts[i + 1].capturedStart() : text.size();
            const QString block = text.mid(from, to - from);
            const auto words = synonyms.match(block);
            if (!words.hasMatch()) {
                continue;
            }
            QStringList all;
            for (auto each = quoted.globalMatch(words.captured(1)); each.hasNext();) {
                all << each.next().captured(1);
            }
            list << command(starts[i].captured(1), name.match(block).captured(1), all);
        }
    }
    const QDir kits(QStringLiteral(FISSION_KITS_DIR));
    for (const QString& file : kits.entryList({QStringLiteral("*.json")})) {
        const QJsonObject kit =
            QJsonDocument::fromJson(textOf(kits.filePath(file)).toUtf8()).object();
        const QJsonObject words = kit.value(QStringLiteral("keywords")).toObject();
        if (words.isEmpty()) {
            continue; // the schema
        }
        QStringList all;
        for (const QJsonValue& text : words) {
            all << text.toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        }
        list << command(QStringLiteral("kit.") + file,
                        kit.value(QStringLiteral("name")).toObject().value("de").toString(), all);
    }
    return list;
}

} // namespace

TEST_CASE("a building block does not push a tool or a kit from the first place",
          "[command-search][parts]") {
    const QVariantList commands = commandsOfTheProgram();
    REQUIRE(commands.size() > 100);
    for (const char* language : {"de", "en"}) {
        PartController library(nullptr);
        library.setLanguage(QString::fromLatin1(language));
        QVariantList parts;
        for (const QVariant& each : library.all()) {
            const QVariantMap part = each.toMap();
            const QString key = part.value("key").toString();
            if (!QStringList{"snapHook", "snapCatch", "gripRecess", "cornerBracket", "logoPlate"}
                     .contains(key)) {
                continue;
            }
            const QVariantMap words = part.value("synonyms").toMap();
            parts << command(key, part.value("name").toString(),
                             words.value("de").toStringList() + words.value("en").toStringList());
        }
        REQUIRE(parts.size() == 5);
        for (const QVariant& each : commands) {
            const QVariantMap entry = each.toMap();
            for (const QString& typed : entry.value("words").toStringList()) {
                QVariantList both{entry};
                for (const QVariant& part : parts) {
                    // A word of its own name is what a building block is called.
                    const QStringList own =
                        searchForm(part.toMap().value("name").toString()).split(QLatin1Char(' '));
                    if (!own.contains(searchForm(typed))) {
                        both << part;
                    }
                }
                INFO(language << ": " << typed.toStdString());
                CHECK(CommandSearch().search(typed, both).value(0) == entry.value("id").toString());
            }
        }
    }
    // Equal hits keep the order of the catalogue: there the building blocks come after the rest.
    const QString catalog = textOf(QStringLiteral(FISSION_APP_QML_DIR "/CommandCatalog.qml"));
    const qsizetype order = catalog.indexOf(QStringLiteral("var commands: toolCommands"));
    REQUIRE(order > 0);
    const qsizetype blocks = catalog.indexOf(QStringLiteral("partCommands"), order);
    CHECK(catalog.indexOf(QStringLiteral("kitCommands"), order) < blocks);
    CHECK(catalog.indexOf(QStringLiteral("menuCommands"), order) < blocks);
}
