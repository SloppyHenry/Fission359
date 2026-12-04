// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "fission/geo/kernel.h"

namespace fission::ui {

class DocumentModel;

/// Imports STEP and IGES files (AP-2.13). The file is read in a background thread (rule 9); then
/// it is embedded in the project and each of its bodies becomes a step of the recipe, as one
/// step of the history. Nothing is changed when the file cannot be used.
class ImportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)

public:
    ImportController(DocumentModel* model, std::shared_ptr<const geo::GeometryKernel> kernel,
                     QObject* parent = nullptr);
    ~ImportController() override;

    bool importing() const noexcept { return m_importing; }

    /// True for a file name this controller reads (STEP, IGES, SVG and DXF, by the ending).
    Q_INVOKABLE bool canImport(const QUrl& url) const;
    /// Starts reading the file. False when it did not start (another import runs, or the file
    /// type is not known: `finished` then says "unsupported").
    Q_INVOKABLE bool importFrom(const QUrl& url);
    /// SVG and DXF (AP-4.5a/b): `importFrom` with an SVG or DXF file reads it, finds the size it
    /// asks for and says so with `svgReady`; nothing is changed yet. `importSvg` then adds it as a
    /// sketch on the ground plane, scaled to `widthMm` (0 = the size in the file), as ONE step of
    /// the history.
    Q_INVOKABLE bool importSvg(double widthMm);
    /// Drops a prepared SVG without importing it.
    Q_INVOKABLE void cancelSvg();
    /// "It was inches": reads the embedded file again with all lengths ×25.4.
    Q_INVOKABLE bool setInches(const QString& asset);

signals:
    void importingChanged();
    /// An SVG file was read: its name and the size it asks for (mm).
    void svgReady(const QString& fileName, double widthMm, double heightMm);
    /// `code`: "" (done) | "unsupported" | "cannotRead" | "unreadable" (not a usable STEP/IGES
    /// file) | "empty" (no solid body in it). `notes` (only for ""): { asset, repaired, joined,
    /// skipped, assembly, unitAssumed }.
    void finished(const QString& code, const QString& fileName, int bodies,
                  const QVariantMap& notes);

private:
    DocumentModel* m_model;
    std::shared_ptr<const geo::GeometryKernel> m_kernel;
    QThreadPool m_pool;
    bool m_importing = false;
    bool m_drawingIsDxf = false; ///< The prepared drawing is a DXF (else an SVG).
    QString m_svgName;
    std::vector<std::uint8_t> m_svgBytes;
};

} // namespace fission::ui
