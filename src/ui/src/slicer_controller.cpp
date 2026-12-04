// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/slicer_controller.h"

#include <QDir>
#include <QMetaObject>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <utility>

#include "fission/services/platform.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

namespace {

QString defaultTempFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
           QStringLiteral("/fission359-slicer");
}

const services::SlicerInfo* infoOf(const std::string& id) {
    for (const services::SlicerInfo& info : services::knownSlicers()) {
        if (info.id == id) {
            return &info;
        }
    }
    return nullptr;
}

} // namespace

SlicerController::SlicerController(DocumentModel* model, QObject* parent)
    : SlicerController(model, services::SlicerSearch::standard(), defaultTempFolder(), parent) {}

SlicerController::SlicerController(DocumentModel* model, services::SlicerSearch search,
                                   QString tempFolder, QObject* parent)
    : QObject(parent), m_model(model), m_search(std::move(search)),
      m_tempFolder(std::move(tempFolder)) {
    // Files of earlier runs are not needed any more (the slicer had its time to read them).
    QDir(m_tempFolder).removeRecursively();
    refresh();
}

SlicerController::~SlicerController() {
    ++m_generation; // an answer that comes later is thrown away
}

bool SlicerController::canOpen() const {
    return !services::isBrowser();
}

QString SlicerController::preferredId() const {
    return QString::fromStdString(m_model->currentPrinter().slicer);
}

QVariantList SlicerController::installed() const {
    QVariantList list;
    for (const services::InstalledSlicer& slicer : m_installed) {
        const services::SlicerInfo* info = infoOf(slicer.id);
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), QString::fromStdString(slicer.id));
        entry.insert(QStringLiteral("name"),
                     info != nullptr ? QString::fromStdString(info->name) : QString());
        list.push_back(entry);
    }
    return list;
}

void SlicerController::refresh() {
    const int generation = ++m_generation;
    // The folders are looked at in the background: a slow disk must not hold up the start.
    QThreadPool::globalInstance()->start([this, generation, search = m_search] {
        std::vector<services::InstalledSlicer> found = services::findSlicers(search);
        QMetaObject::invokeMethod(
            this,
            [this, generation, found = std::move(found)]() mutable {
                if (generation == m_generation) {
                    setInstalled(std::move(found));
                }
            },
            Qt::QueuedConnection);
    });
}

void SlicerController::setInstalled(std::vector<services::InstalledSlicer> list) {
    m_installed = std::move(list);
    emit installedChanged();
}

QUrl SlicerController::tempFile(const QString& baseName) {
    QDir().mkpath(m_tempFolder);
    QString name = baseName;
    name.replace(QLatin1Char('/'), QLatin1Char('_'));
    if (name.isEmpty()) {
        name = QStringLiteral("Fission359");
    }
    return QUrl::fromLocalFile(m_tempFolder + QLatin1Char('/') + name + QStringLiteral(".3mf"));
}

QString SlicerController::open(const QString& id, const QUrl& file) {
    const std::string wanted = id.isEmpty() ? preferredId().toStdString() : id.toStdString();
    const services::InstalledSlicer* slicer = nullptr;
    if (id.isEmpty()) {
        slicer = services::chooseSlicer(m_installed, wanted);
    } else {
        const auto it = std::find_if(m_installed.begin(), m_installed.end(),
                                     [&](const auto& s) { return s.id == wanted; });
        slicer = it == m_installed.end() ? nullptr : &*it;
    }
    if (slicer == nullptr) {
        return QStringLiteral("missing");
    }
    const std::filesystem::path path(file.toLocalFile().toStdString());
    return services::startDetached(services::slicerCommand(*slicer, path))
               ? QString()
               : QStringLiteral("cannotStart");
}

QVariantMap SlicerController::missingInfo(const QString& id) const {
    const std::string wanted = id.isEmpty() ? preferredId().toStdString() : id.toStdString();
    const services::SlicerInfo* info = infoOf(wanted);
    if (info == nullptr) {
        info = &services::knownSlicers().front();
    }
    QVariantMap map;
    map.insert(QStringLiteral("name"), QString::fromStdString(info->name));
    map.insert(QStringLiteral("url"), QString::fromStdString(info->downloadUrl));
    return map;
}

} // namespace fission::ui
