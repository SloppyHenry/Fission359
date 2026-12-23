// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>
#include <string_view>

namespace fission::services {

/// The person's own building blocks (AP-5.3d): one `<key>.fissionpart` file each in a folder of the
/// program's data; in the browser it lives in the browser's storage. The store only knows files;
/// what is in them is the matter of the caller. A file that is there is never written over unless
/// it is asked for by `replace`, so one the program cannot read stays as it is.
class PartStore {
public:
    /// `folder` empty: nothing can be kept (tests).
    explicit PartStore(QString folder);

    /// AppDataLocation/parts.
    static QString defaultFolder();

    /// Keys are lower case letters, digits and dashes, 1 to 64 characters: safe as a file name.
    static bool validKey(std::string_view key);

    /// The files that are there, by name. Files with other names are left alone.
    QStringList files() const;
    QString pathOf(const QString& key) const;
    bool has(const QString& key) const;

    /// Writes a new file: `write` gets a path in the folder and puts the content there whole or
    /// not at all. False when a file of this key exists already, or when it fails.
    bool add(const QString& key, const std::function<bool(const QString&)>& write);
    /// The same over the file that is there.
    bool replace(const QString& key, const std::function<bool(const QString&)>& write);
    /// Takes a file away and hands back what was in it, for `restore`. nullopt when it is not
    /// there or stays.
    std::optional<QByteArray> remove(const QString& key);
    bool restore(const QString& key, const QByteArray& content);

private:
    QString folder_;
};

} // namespace fission::services
