// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "fission/services/kit_combinations.h"

using namespace fission::services;

TEST_CASE("combinations: kept, renamed, deleted and brought back", "[services][kits]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString place = folder.path() + QStringLiteral("/combinations");
    KitCombinations kept(place);
    CHECK(kept.all().empty());
    const KitCombination first{{}, "Tür „rund“", "nameSign", {{"shape", "round"}}, "7K3QX2"};
    const std::string id = kept.add(first);
    const std::string other = kept.add({{}, "B", "nameSign", {}, ""});
    REQUIRE_FALSE(id.empty());
    CHECK(id != other);

    KitCombinations again(place); // from the files
    REQUIRE(again.all().size() == 2);
    CHECK(again.find(id)->name == first.name);
    CHECK(again.find(id)->choices == first.choices);
    CHECK(again.find(id)->seed == "7K3QX2");

    CHECK(again.rename(id, "A"));
    CHECK_FALSE(again.rename("combination-99", "A"));
    CHECK_FALSE(again.rename("../combination-1", "A"));
    CHECK_FALSE(again.rename(id, "")); // a name is needed
    CHECK(again.find(id)->name == "A");
    const auto gone = again.remove(id);
    REQUIRE(gone);
    CHECK(KitCombinations(place).all().size() == 1);
    CHECK(again.restore(*gone));
    CHECK_FALSE(again.restore(*gone)); // there already
    CHECK(KitCombinations(place).all().front() == *gone);
}

TEST_CASE("combinations: files that cannot be read are left alone", "[services][kits]") {
    const QTemporaryDir folder;
    const auto write = [&](const char* name, const QByteArray& text) {
        QFile file(folder.path() + QLatin1Char('/') + QLatin1String(name));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(text);
    };
    write("combination-1.json", "{ cut off");
    write("combination-2.json",
          R"({"format":2,"id":"combination-2","name":"x","kit":"k","seed":"","choices":{}})");
    write("combination-3.json",
          R"({"format":1,"id":"combination-4","name":"x","kit":"k","seed":"","choices":{}})");
    write("combination-5.json",
          R"({"format":1,"id":"combination-5","name":"x","kit":"k","seed":"","choices":{"a":1}})");
    KitCombinations kept(folder.path());
    CHECK(kept.all().empty());
    CHECK(kept.add({{}, "new", "k", {}, ""}) == "combination-4");
    CHECK(QDir(folder.path()).entryList({QStringLiteral("*.json")}).size() == 5);
    CHECK(KitCombinations(QString()).add({{}, "new", "k", {}, ""}).empty());
}
