// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/services/part_store.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

#include "fission/services/browser_files.h"

namespace fission::services {

namespace {

const QString kEnding = QStringLiteral(".fissionpart");

} // namespace

PartStore::PartStore(QString folder) : folder_(std::move(folder)) {}

QString PartStore::defaultFolder() {
    const QString browser = browserDataFolder();
    const QString base = browser.isEmpty()
                             ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                             : browser;
    return base.isEmpty() ? QString() : base + QStringLiteral("/parts");
}

bool PartStore::validKey(std::string_view key) {
    return !key.empty() && key.size() <= 64 && std::ranges::all_of(key, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

QStringList PartStore::files() const {
    QStringList found;
    if (folder_.isEmpty()) {
        return found;
    }
    const QDir folder(folder_);
    for (const QString& name :
         folder.entryList({QLatin1Char('*') + kEnding}, QDir::Files, QDir::Name)) {
        if (validKey(name.chopped(kEnding.size()).toStdString())) {
            found << folder.filePath(name);
        }
    }
    return found;
}

QString PartStore::pathOf(const QString& key) const {
    return folder_.isEmpty() || !validKey(key.toStdString())
               ? QString()
               : folder_ + QLatin1Char('/') + key + kEnding;
}

bool PartStore::has(const QString& key) const {
    const QString path = pathOf(key);
    return !path.isEmpty() && QFile::exists(path);
}

bool PartStore::add(const QString& key, const std::function<bool(const QString&)>& write) {
    return !has(key) && replace(key, write);
}

bool PartStore::replace(const QString& key, const std::function<bool(const QString&)>& write) {
    const QString path = pathOf(key);
    if (path.isEmpty() || !QDir().mkpath(folder_) || !write(path)) {
        return false;
    }
    keepBrowserStorage(); // desktop: nothing
    return true;
}

std::optional<QByteArray> PartStore::remove(const QString& key) {
    QFile file(pathOf(key));
    if (!has(key) || !file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QByteArray content = file.readAll();
    const bool whole = file.error() == QFileDevice::NoError && content.size() == file.size();
    file.close();
    if (!whole || !file.remove()) {
        return std::nullopt;
    }
    keepBrowserStorage();
    return content;
}

bool PartStore::restore(const QString& key, const QByteArray& content) {
    return add(key, [&](const QString& path) {
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() &&
               file.commit();
    });
}

} // namespace fission::services
