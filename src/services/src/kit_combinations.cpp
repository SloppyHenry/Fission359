// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/services/kit_combinations.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

#include "fission/services/browser_files.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

namespace fission::services {

namespace {

using Json = nlohmann::json;

constexpr int kFormat = 1;
constexpr std::string_view kPrefix = "combination-";
constexpr qint64 kLargestFile = 64 * 1024;

/// The number of "combination-3"; 0 for anything else, so an id never leads out of the folder.
int numberOf(std::string_view id) {
    if (!id.starts_with(kPrefix)) {
        return 0;
    }
    const std::string_view digits = id.substr(kPrefix.size());
    if (digits.empty() || digits.size() > 8) {
        return 0;
    }
    int number = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            return 0;
        }
        number = number * 10 + (c - '0');
    }
    return number;
}

} // namespace

std::optional<KitCombination> parseKitCombination(std::string_view text, std::string* problem) {
    const auto fail = [&](const char* what) -> std::optional<KitCombination> {
        if (problem != nullptr) {
            *problem = what;
        }
        return std::nullopt;
    };
    const Json root = Json::parse(text.begin(), text.end(), nullptr, false);
    if (!root.is_object()) {
        return fail("not readable as JSON");
    }
    const auto format = root.find("format");
    if (format == root.end() || !format->is_number_integer() || format->get<int>() != kFormat) {
        return fail("not a format this version reads");
    }
    KitCombination read;
    for (const auto& [key, target] : {std::pair{"id", &read.id}, std::pair{"name", &read.name},
                                      std::pair{"kit", &read.kit}, std::pair{"seed", &read.seed}}) {
        const auto value = root.find(key);
        if (value == root.end() || !value->is_string()) {
            return fail("a text is missing");
        }
        *target = value->get<std::string>();
    }
    if (numberOf(read.id) == 0 || read.name.empty() || read.kit.empty()) {
        return fail("the id, the name or the kit is not usable");
    }
    const auto choices = root.find("choices");
    if (choices == root.end() || !choices->is_object()) {
        return fail("the choices are missing");
    }
    for (const auto& [choice, option] : choices->items()) {
        if (!option.is_string()) {
            return fail("a choice is not a text");
        }
        read.choices[choice] = option.get<std::string>();
    }
    return read;
}

std::string kitCombinationJson(const KitCombination& combination) {
    const Json root = {
        {"format", kFormat},      {"id", combination.id},           {"name", combination.name},
        {"kit", combination.kit}, {"choices", combination.choices}, {"seed", combination.seed}};
    return root.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

KitCombinations::KitCombinations(const QString& folder) : folder_(folder) {
    reload();
}

QString KitCombinations::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           QStringLiteral("/combinations");
}

QString KitCombinations::pathOf(std::string_view id) const {
    return folder_ + QLatin1Char('/') +
           QString::fromUtf8(id.data(), static_cast<qsizetype>(id.size())) +
           QStringLiteral(".json");
}

void KitCombinations::reload() {
    all_.clear();
    unreadable_.clear();
    if (folder_.isEmpty()) {
        return;
    }
    for (const QString& name :
         QDir(folder_).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QFile file(folder_ + QLatin1Char('/') + name);
        std::string problem = "cannot be opened";
        std::optional<KitCombination> read;
        if (file.size() <= kLargestFile && file.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = file.readAll();
            read = parseKitCombination({bytes.constData(), static_cast<std::size_t>(bytes.size())},
                                       &problem);
        }
        if (read && name.toStdString() != read->id + ".json") {
            read.reset();
            problem = "the id differs from the file name";
        }
        if (!read) {
            spdlog::warn("Combination {} left out: {}", name.toStdString(), problem);
            unreadable_.push_back(name.toStdString());
            continue;
        }
        all_.push_back(std::move(*read));
    }
    std::ranges::sort(all_, {}, [](const KitCombination& c) { return numberOf(c.id); });
}

const KitCombination* KitCombinations::find(std::string_view id) const {
    const auto found = std::ranges::find(all_, id, &KitCombination::id);
    return found == all_.end() ? nullptr : &*found;
}

bool KitCombinations::write(const KitCombination& combination) {
    const std::string content = kitCombinationJson(combination);
    if (folder_.isEmpty() || !parseKitCombination(content) || !QDir().mkpath(folder_)) {
        return false;
    }
    QSaveFile file(pathOf(combination.id));
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(content.data(), static_cast<qint64>(content.size())) < 0 || !file.commit()) {
        return false;
    }
    keepBrowserStorage(); // browser: write the folder to its storage; desktop: nothing
    reload();
    return true;
}

std::string KitCombinations::add(KitCombination combination) {
    int number = all_.empty() ? 1 : numberOf(all_.back().id) + 1;
    const auto idOf = [](int n) { return std::string(kPrefix) + std::to_string(n); };
    while (QFile::exists(pathOf(idOf(number)))) { // one that could not be read stays as it is
        ++number;
    }
    combination.id = idOf(number);
    return write(combination) ? combination.id : std::string();
}

bool KitCombinations::rename(std::string_view id, const std::string& name) {
    const KitCombination* known = find(id);
    if (known == nullptr) {
        return false;
    }
    KitCombination renamed = *known;
    renamed.name = name;
    return write(renamed);
}

std::optional<KitCombination> KitCombinations::remove(std::string_view id) {
    const KitCombination* known = find(id);
    if (known == nullptr) {
        return std::nullopt;
    }
    KitCombination gone = *known;
    if (!QFile::remove(pathOf(gone.id))) {
        return std::nullopt;
    }
    keepBrowserStorage();
    reload();
    return gone;
}

bool KitCombinations::restore(const KitCombination& combination) {
    return !QFile::exists(pathOf(combination.id)) && write(combination);
}

} // namespace fission::services
