// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/services/printer_profiles.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

#include "fission/services/browser_files.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

namespace fission::services {

namespace {

using Json = nlohmann::json;

struct Failure {
    std::string text;
};

const Json& need(const Json& object, const char* key) {
    const auto found = object.find(key);
    if (found == object.end()) {
        throw Failure{std::string("missing field ") + key};
    }
    return *found;
}

double number(const Json& object, const char* key, double low, double high) {
    const Json& value = need(object, key);
    if (!value.is_number()) {
        throw Failure{std::string("field ") + key + " is not a number"};
    }
    const double v = value.get<double>();
    if (!std::isfinite(v) || v < low || v > high) {
        throw Failure{std::string("field ") + key + " is out of range"};
    }
    return v;
}

std::string text(const Json& object, const char* key) {
    const Json& value = need(object, key);
    if (!value.is_string()) {
        throw Failure{std::string("field ") + key + " is not a text"};
    }
    return value.get<std::string>();
}

bool slicerKnown(const std::string& slicer) {
    return slicer == "bambu" || slicer == "orca" || slicer == "prusa" || slicer == "cura";
}

PrinterProfile builtInGeneric() {
    PrinterProfile profile;
    profile.id = "generic";
    return profile;
}

bool lessInList(const PrinterProfile& a, const PrinterProfile& b) {
    // The generic printer first, shipped ones by name, own ones last (by id, which counts up).
    const auto rank = [](const PrinterProfile& p) {
        return p.id == "generic" ? 0 : (p.custom ? 2 : 1);
    };
    if (rank(a) != rank(b)) {
        return rank(a) < rank(b);
    }
    if (a.custom) {
        return a.id.size() != b.id.size() ? a.id.size() < b.id.size() : a.id < b.id;
    }
    return a.name() < b.name();
}

} // namespace

std::string PrinterProfile::name() const {
    if (brand.empty()) {
        return model;
    }
    return model.empty() ? brand : brand + " " + model;
}

bool validProfileId(std::string_view id) {
    if (id.empty() || id.size() > 64) {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

std::optional<PrinterProfile> parsePrinterProfile(std::string_view content, std::string* problem) {
    try {
        const Json root = Json::parse(content, nullptr, /*allow_exceptions=*/true);
        if (!root.is_object()) {
            throw Failure{"not an object"};
        }
        PrinterProfile p;
        p.id = text(root, "id");
        if (!validProfileId(p.id)) {
            throw Failure{"field id is not usable"};
        }
        p.brand = text(root, "brand");
        p.model = text(root, "model");
        const Json& bed = need(root, "bed");
        if (!bed.is_object()) {
            throw Failure{"field bed is not an object"};
        }
        p.bedX = number(bed, "x", 20.0, 2000.0);
        p.bedY = number(bed, "y", 20.0, 2000.0);
        p.bedZ = number(bed, "z", 20.0, 2000.0);
        p.nozzle = number(root, "nozzle", 0.1, 2.0);
        p.layerHeight = number(root, "layerHeight", 0.04, 1.5);
        p.minWall = number(root, "minWall", 0.1, 10.0);
        p.holeCorrection = number(root, "holeCorrection", 0.0, 1.0);
        p.clearance = number(root, "clearance", 0.0, 2.0);
        p.colours = static_cast<int>(number(root, "colours", 1.0, 16.0));
        p.slicer = text(root, "slicer");
        if (!slicerKnown(p.slicer)) {
            throw Failure{"field slicer is not known"};
        }
        p.source = text(root, "source");
        return p;
    } catch (const Failure& failure) {
        if (problem != nullptr) {
            *problem = failure.text;
        }
    } catch (const std::exception&) {
        if (problem != nullptr) {
            *problem = "not readable as JSON";
        }
    }
    return std::nullopt;
}

std::string printerProfileJson(const PrinterProfile& p) {
    const Json root = {{"id", p.id},
                       {"brand", p.brand},
                       {"model", p.model},
                       {"bed", {{"x", p.bedX}, {"y", p.bedY}, {"z", p.bedZ}}},
                       {"nozzle", p.nozzle},
                       {"layerHeight", p.layerHeight},
                       {"minWall", p.minWall},
                       {"holeCorrection", p.holeCorrection},
                       {"clearance", p.clearance},
                       {"colours", p.colours},
                       {"slicer", p.slicer},
                       {"source", p.source}};
    return root.dump(2) + "\n";
}

PrinterProfiles::PrinterProfiles(const QString& userFolder, const QString& shippedFolder)
    : userFolder_(userFolder), shippedFolder_(shippedFolder) {
    reload();
}

QString PrinterProfiles::defaultUserFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           QStringLiteral("/printers");
}

QString PrinterProfiles::pathOf(std::string_view id) const {
    return userFolder_ + QLatin1Char('/') +
           QString::fromUtf8(id.data(), static_cast<int>(id.size())) + QStringLiteral(".json");
}

void PrinterProfiles::reload() {
    profiles_.clear();
    problems_.clear();
    const auto readFolder = [&](const QString& folder, bool custom) {
        if (folder.isEmpty()) {
            return;
        }
        const QStringList files =
            QDir(folder).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
        for (const QString& fileName : files) {
            if (fileName == QLatin1String("schema.json")) {
                continue;
            }
            QFile file(folder + QLatin1Char('/') + fileName);
            std::string problem;
            std::optional<PrinterProfile> profile;
            if (file.open(QIODevice::ReadOnly)) {
                const QByteArray bytes = file.readAll();
                profile = parsePrinterProfile(
                    {bytes.constData(), static_cast<size_t>(bytes.size())}, &problem);
            } else {
                problem = "cannot be opened";
            }
            if (profile && fileName.toStdString() != profile->id + ".json") {
                profile.reset();
                problem = "id differs from the file name";
            }
            if (profile && find(profile->id) != nullptr) {
                profile.reset();
                problem = "id is used twice";
            }
            if (!profile) {
                problems_.push_back(fileName.toStdString() + ": " + problem);
                spdlog::warn("Printer profile {} left out: {}", fileName.toStdString(), problem);
                continue;
            }
            profile->custom = custom;
            profiles_.push_back(std::move(*profile));
        }
    };
    readFolder(shippedFolder_, false);
    readFolder(userFolder_, true);
    if (find("generic") == nullptr) {
        profiles_.push_back(builtInGeneric());
    }
    std::stable_sort(profiles_.begin(), profiles_.end(), lessInList);
}

const PrinterProfile* PrinterProfiles::find(std::string_view id) const {
    for (const PrinterProfile& profile : profiles_) {
        if (profile.id == id) {
            return &profile;
        }
    }
    return nullptr;
}

const PrinterProfile& PrinterProfiles::generic() const {
    return profiles_.front(); // the generic printer sorts first and is always present
}

std::string PrinterProfiles::duplicate(std::string_view id, const std::string& model) {
    if (userFolder_.isEmpty() || !QDir().mkpath(userFolder_)) {
        return {};
    }
    const PrinterProfile* from = find(id);
    PrinterProfile copy = from != nullptr ? *from : generic();
    int number = 1;
    while (find("custom-" + std::to_string(number)) != nullptr ||
           QFile::exists(pathOf("custom-" + std::to_string(number)))) {
        ++number;
    }
    copy.id = "custom-" + std::to_string(number);
    copy.brand.clear();
    copy.model = model;
    copy.source.clear();
    copy.custom = true;
    if (!save(copy)) {
        return {};
    }
    return copy.id;
}

bool PrinterProfiles::save(const PrinterProfile& profile) {
    if (userFolder_.isEmpty() || !profile.custom) {
        return false;
    }
    // Same checks as for a file: what is written must be readable again.
    const std::string content = printerProfileJson(profile);
    if (!parsePrinterProfile(content)) {
        return false;
    }
    const PrinterProfile* existing = find(profile.id);
    if (existing != nullptr && !existing->custom) {
        return false;
    }
    if (!QDir().mkpath(userFolder_)) {
        return false;
    }
    QSaveFile file(pathOf(profile.id));
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(content.data(), static_cast<qint64>(content.size())) < 0 || !file.commit()) {
        return false;
    }
    keepBrowserStorage(); // browser: write the folder to the browser's storage; desktop: nothing
    reload();
    return true;
}

bool PrinterProfiles::remove(std::string_view id) {
    const PrinterProfile* existing = find(id);
    if (existing == nullptr || !existing->custom || userFolder_.isEmpty()) {
        return false;
    }
    const bool gone = QFile::remove(pathOf(id));
    keepBrowserStorage();
    reload();
    return gone;
}

} // namespace fission::services
