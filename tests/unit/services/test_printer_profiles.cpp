// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <set>

#include "fission/services/printer_profiles.h"

#include <nlohmann/json.hpp>

using namespace fission::services;

namespace {

void writeFile(const QString& path, const QByteArray& content) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(content);
}

} // namespace

TEST_CASE("every shipped printer file is valid", "[services][printer]") {
    PrinterProfiles profiles;
    CHECK(profiles.problems().empty());
    // AP-3.1: at least 12 printers (14 plus the generic one).
    CHECK(profiles.all().size() >= 15);
    CHECK(profiles.all().front().id == "generic");

    std::set<std::string> ids;
    for (const PrinterProfile& p : profiles.all()) {
        CAPTURE(p.id);
        CHECK(ids.insert(p.id).second);
        CHECK_FALSE(p.custom);
        CHECK(p.bedX >= 100.0);
        CHECK(p.bedY >= 100.0);
        CHECK(p.bedZ >= 100.0);
        CHECK(p.minWall >= p.nozzle); // a wall at least as thick as one line
        if (p.id != "generic") {
            CHECK_FALSE(p.name().empty());
            CHECK(p.source.rfind("https://", 0) == 0); // every printer names its data sheet
        }
    }
    for (const char* id :
         {"bambu-a1", "bambu-a1-mini", "bambu-p1s", "bambu-x1c", "prusa-mk4", "prusa-core-one",
          "prusa-mini", "creality-ender3", "creality-k1", "voron-24-250", "voron-24-300",
          "voron-24-350", "anycubic-kobra3", "elegoo-neptune4"}) {
        CAPTURE(id);
        CHECK(profiles.find(id) != nullptr);
    }
    const PrinterProfile* core = profiles.find("prusa-core-one");
    REQUIRE(core != nullptr);
    CHECK(core->bedX == 250.0);
    CHECK(core->bedY == 220.0);
    CHECK(core->bedZ == 270.0);
    CHECK(core->name() == "Prusa Core One");
    CHECK(profiles.find("nobody") == nullptr);
    // The heights of the official Voron configuration (position_max of the Z axis).
    for (const auto& [id, height] :
         {std::pair{"voron-24-250", 210.0}, {"voron-24-300", 260.0}, {"voron-24-350", 310.0}}) {
        CAPTURE(id);
        REQUIRE(profiles.find(id) != nullptr);
        CHECK(profiles.find(id)->bedZ == height);
    }
}

TEST_CASE("the schema file names the fields the checker requires", "[services][printer]") {
    QFile file(QStringLiteral(":/fission/printers/schema.json"));
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto schema = nlohmann::json::parse(file.readAll().toStdString());
    std::set<std::string> required;
    for (const auto& name : schema.at("required")) {
        required.insert(name.get<std::string>());
    }
    const std::set<std::string> expected{"id",        "brand",       "model",   "bed",
                                         "nozzle",    "layerHeight", "minWall", "holeCorrection",
                                         "clearance", "colours",     "slicer",  "source"};
    CHECK(required == expected);
}

TEST_CASE("a profile survives write and read", "[services][printer]") {
    PrinterProfile p;
    p.id = "custom-7";
    p.model = "Mein Drucker";
    p.bedX = 310.5;
    p.nozzle = 0.6;
    p.minWall = 1.2;
    p.colours = 4;
    p.slicer = "prusa";
    const auto back = parsePrinterProfile(printerProfileJson(p));
    REQUIRE(back);
    CHECK(back->id == p.id);
    CHECK(back->model == p.model);
    CHECK(back->bedX == 310.5);
    CHECK(back->nozzle == 0.6);
    CHECK(back->colours == 4);
    CHECK(back->slicer == "prusa");
}

TEST_CASE("broken profiles are refused with a reason", "[services][printer]") {
    PrinterProfile good;
    good.id = "ok";
    auto edit = [&](auto change) {
        auto json = nlohmann::json::parse(printerProfileJson(good));
        change(json);
        return json.dump();
    };
    std::string why;
    CHECK_FALSE(parsePrinterProfile("{not json", &why));
    CHECK_FALSE(why.empty());
    CHECK_FALSE(parsePrinterProfile("[]"));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j.erase("bed"); })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["bed"]["x"] = -5; })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["bed"]["z"] = "tall"; })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["nozzle"] = 0; })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["colours"] = 99; })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["slicer"] = "cura2"; })));
    CHECK_FALSE(parsePrinterProfile(edit([](auto& j) { j["id"] = "Has Space"; })));
    CHECK(parsePrinterProfile(edit([](auto&) {})));
}

TEST_CASE("a broken file in the folder is left out, the rest stays", "[services][printer]") {
    QTemporaryDir shipped;
    QTemporaryDir own;
    REQUIRE(shipped.isValid());
    REQUIRE(own.isValid());
    PrinterProfile a;
    a.id = "generic";
    writeFile(shipped.filePath("generic.json"), QByteArray::fromStdString(printerProfileJson(a)));
    PrinterProfile b;
    b.id = "good";
    b.brand = "Maker";
    b.model = "One";
    writeFile(shipped.filePath("good.json"), QByteArray::fromStdString(printerProfileJson(b)));
    writeFile(shipped.filePath("broken.json"), "{\"id\": \"broken\"}");
    writeFile(shipped.filePath("wrongname.json"), QByteArray::fromStdString(printerProfileJson(b)));

    PrinterProfiles profiles(own.path(), shipped.path());
    CHECK(profiles.all().size() == 2);
    CHECK(profiles.find("good") != nullptr);
    CHECK(profiles.find("broken") == nullptr);
    CHECK(profiles.problems().size() == 2);
}

TEST_CASE("own printers: duplicate, edit, reload, delete", "[services][printer]") {
    QTemporaryDir own;
    REQUIRE(own.isValid());
    const QString folder = own.filePath("printers"); // does not exist yet
    PrinterProfiles profiles(folder);

    const std::string id = profiles.duplicate("prusa-mini", "Mein Drucker");
    REQUIRE(id == "custom-1");
    const PrinterProfile* mine = profiles.find(id);
    REQUIRE(mine != nullptr);
    CHECK(mine->custom);
    CHECK(mine->bedX == 180.0); // a copy of the chosen printer
    CHECK(mine->brand.empty());
    CHECK(mine->name() == "Mein Drucker");
    CHECK(profiles.all().back().id == id); // own printers come last

    PrinterProfile edited = *mine;
    edited.nozzle = 0.6;
    edited.bedX = 400.0;
    CHECK(profiles.save(edited));
    CHECK(profiles.find(id)->nozzle == 0.6);

    // A second program start reads it from the folder.
    PrinterProfiles again(folder);
    REQUIRE(again.find(id) != nullptr);
    CHECK(again.find(id)->bedX == 400.0);
    CHECK(again.problems().empty());

    // Out of range is refused, nothing changes.
    edited.bedX = 99999.0;
    CHECK_FALSE(profiles.save(edited));
    CHECK(profiles.find(id)->bedX == 400.0);

    CHECK(profiles.duplicate(id, "Zweiter") == "custom-2");
    CHECK(profiles.remove(id));
    CHECK(profiles.find(id) == nullptr);
    CHECK(profiles.find("custom-2") != nullptr);
}

TEST_CASE("a shipped printer cannot be edited or deleted", "[services][printer]") {
    QTemporaryDir own;
    PrinterProfiles profiles(own.path());
    PrinterProfile changed = *profiles.find("prusa-mk4");
    changed.bedX = 500.0;
    CHECK_FALSE(profiles.save(changed)); // not marked as own
    changed.custom = true;
    CHECK_FALSE(profiles.save(changed)); // the id is a shipped one
    CHECK_FALSE(profiles.remove("prusa-mk4"));
    CHECK(profiles.find("prusa-mk4")->bedX == 250.0);
}

TEST_CASE("without an own folder nothing can be made", "[services][printer]") {
    PrinterProfiles profiles;
    CHECK(profiles.duplicate("prusa-mk4", "x").empty());
}

TEST_CASE("an own file cannot take the id of a shipped printer", "[services][printer]") {
    QTemporaryDir own;
    PrinterProfile fake = *PrinterProfiles().find("prusa-mk4");
    writeFile(own.filePath("prusa-mk4.json"), QByteArray::fromStdString(printerProfileJson(fake)));
    PrinterProfiles profiles(own.path());
    CHECK(profiles.problems().size() == 1);
    CHECK_FALSE(profiles.find("prusa-mk4")->custom);
}
