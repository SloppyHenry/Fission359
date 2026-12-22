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
#include "fission/io/trace.h"

namespace fission::ui {

class DocumentModel;

/// Imports STEP and IGES files (AP-2.13). The file is read in a background thread (rule 9); then
/// it is embedded in the project and each of its bodies becomes a step of the recipe, as one
/// step of the history. Nothing is changed when the file cannot be used.
class ImportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)
    /// The picture that was read last (`imageReady`), to show it.
    Q_PROPERTY(QUrl pictureUrl READ pictureUrl NOTIFY pictureUrlChanged)

public:
    ImportController(DocumentModel* model, std::shared_ptr<const geo::GeometryKernel> kernel,
                     QObject* parent = nullptr);
    ~ImportController() override;

    bool importing() const noexcept { return m_importing; }
    QUrl pictureUrl() const { return m_pictureUrl; }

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
    /// Picture (AP-4.5c): `importFrom` with a PNG, JPG, BMP, GIF or TIFF picture reads it, works
    /// out Otsu's threshold and says so with `imageReady`. `traceOutline` traces it with the given
    /// settings for the live preview: { ok, imageWidth, imageHeight, threshold, count, polylines }
    /// (each polyline a flat list x0, y0, x1, y1, ... in picture pixels). `importImage` adds the
    /// traced outlines as a sketch (ground plane, scaled to `widthMm`, 0 = one pixel one
    /// millimetre) as ONE step of the history; the picture file is kept as an asset.
    Q_INVOKABLE QVariantMap traceOutline(int threshold, bool lightInk, bool evenOut);
    Q_INVOKABLE bool importImage(double widthMm, int threshold, bool lightInk, bool evenOut);
    /// The picture read by `importFrom` as a relief or a lithophane (AP-4.6), see
    /// `DocumentModel::addPictureRelief`. The picture is prepared in a background thread (turned
    /// upright, made smaller when it is far finer than a printer can show); `finished` then
    /// carries { relief: true, body }.
    Q_INVOKABLE bool importRelief(const QString& use, const QString& shape, double size);
    /// Drops a prepared SVG, DXF or picture without importing it.
    Q_INVOKABLE void cancelSvg();
    /// "It was inches": reads the embedded file again with all lengths ×25.4.
    Q_INVOKABLE bool setInches(const QString& asset);

signals:
    void importingChanged();
    void pictureUrlChanged();
    /// An SVG file was read: its name and the size it asks for (mm).
    void svgReady(const QString& fileName, double widthMm, double heightMm);
    /// A picture was read: its name, size in pixels, the threshold Otsu picked and whether its
    /// lighting is so uneven that evening out the background is advised.
    void imageReady(const QString& fileName, int widthPx, int heightPx, int threshold,
                    bool unevenLight);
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
    io::GrayImage m_gray;        ///< The prepared picture (at most 800 px on the long side).
    io::GrayImage m_grayEvened;  ///< The same with the background evened out (made on demand).
    bool m_drawingIsDxf = false; ///< The prepared drawing is a DXF (else an SVG).
    QString m_svgName;
    QUrl m_pictureUrl;
    std::vector<std::uint8_t> m_svgBytes;
};

} // namespace fission::ui
