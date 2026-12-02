// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

namespace fission::services {

/// Files in the browser (AP-6.7c, ADR-0014). The browser version has no folders of the person:
/// opening asks the browser for a file and copies it into the program's own file system,
/// saving and exporting write there and then hand the file to the browser as a download. On the
/// desktop nothing of this is used (`available` is false) and every call does nothing.
class BrowserFiles : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit BrowserFiles(QObject* parent = nullptr);

    bool available() const noexcept;

    /// Asks the browser for one file. `accept` lists the endings (".fission,.step"); `purpose`
    /// is handed back with the answer ("open", "import"). When the person chose a file,
    /// `picked` follows with a local file URL in the program's file system.
    Q_INVOKABLE void pick(const QString& accept, const QString& purpose);

    /// A path in the program's file system to write a file to before it is downloaded.
    Q_INVOKABLE QUrl scratchFile(const QString& fileName) const;

    /// Offers the file at `file` (a local URL in the program's file system) to the person as a
    /// download named `fileName`. False when the file cannot be read.
    Q_INVOKABLE bool download(const QUrl& file, const QString& fileName);

signals:
    void picked(const QUrl& file, const QString& purpose);

private:
    void poll();

    QTimer m_poll;
    QString m_purpose;
};

/// The folder in which the browser version keeps settings, autosave and recovery files: it lives
/// in the browser's storage (IndexedDB) and survives closing the tab. Empty on the desktop.
QString browserDataFolder();

/// Browser only: connects the data folder with the browser's storage and starts loading what
/// was kept there. `browserStorageReady` turns true when it is loaded. Desktop: does nothing.
void startLoadingBrowserStorage();
bool browserStorageReady();

/// Browser only: writes the data folder to the browser's storage (after an autosave; a call
/// while one is still running is skipped, the next one catches up). Desktop: does nothing.
void keepBrowserStorage();

} // namespace fission::services
