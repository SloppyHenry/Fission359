// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <vector>

#include "fission/services/slicers.h"

namespace fission::ui {

class DocumentModel;

/// "Open in slicer" (AP-3.5): knows which slicers are installed (found in the background when the
/// program starts), gives a temporary file name for the 3MF and starts the slicer with it. The
/// export itself is done by `ExportController`; the temporary files of earlier runs are removed
/// when the program starts. In the browser nothing is installed: the page downloads the file.
class SlicerController : public QObject {
    Q_OBJECT
    /// [{ id, name }] of the installed slicers, in the order they are offered.
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)
    /// The slicer of the printer profile (bambu | orca | prusa | cura).
    Q_PROPERTY(QString preferredId READ preferredId NOTIFY installedChanged)
    /// False in the browser: the card offers the download instead.
    Q_PROPERTY(bool canOpen READ canOpen CONSTANT)

public:
    explicit SlicerController(DocumentModel* model, QObject* parent = nullptr);
    /// For tests: the places to look, and the folder for the temporary files.
    SlicerController(DocumentModel* model, services::SlicerSearch search, QString tempFolder,
                     QObject* parent = nullptr);
    ~SlicerController() override;

    QVariantList installed() const;
    QString preferredId() const;
    bool canOpen() const;

    /// Looks again (the person installed a slicer meanwhile).
    Q_INVOKABLE void refresh();
    /// A path for the temporary 3MF named after `baseName`; its folder exists. Lives until the
    /// next start of the program.
    Q_INVOKABLE QUrl tempFile(const QString& baseName);
    /// Opens `file` in the slicer `id` ("" = the preferred one, else the first installed). "" when
    /// started, else "missing" (none installed; `missingInfo` says where to get it) or
    /// "cannotStart".
    Q_INVOKABLE QString open(const QString& id, const QUrl& file);
    /// { name, url } of the slicer `id` ("" = the preferred one) for the "not installed" card.
    Q_INVOKABLE QVariantMap missingInfo(const QString& id) const;

signals:
    void installedChanged();

private:
    void setInstalled(std::vector<services::InstalledSlicer> list);

    DocumentModel* m_model;
    services::SlicerSearch m_search;
    QString m_tempFolder;
    std::vector<services::InstalledSlicer> m_installed;
    int m_generation = 0;
};

} // namespace fission::ui
