// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"

namespace fission::ui {

class DocumentModel;

/// Export to 3MF, STL, OBJ and STEP (AP-1.10e, AP-2.13), GLB and USDZ (AP-3.9), and the outline of
/// a flat face as SVG or DXF. The bodies are meshed and written in a background thread; `progress`
/// follows and `cancel` stops it (rule 9). Holes, bodies that are part of another body and hidden
/// bodies are not exported, and neither is a body whose step has an error (rule 6: never quietly
/// write something that is not what the person sees).
class ExportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)
    /// 0 to 1 while exporting.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    /// True while the numbers for the export page (triangles, file size) are being worked out.
    Q_PROPERTY(bool estimating READ estimating NOTIFY estimatingChanged)
    /// What the last `estimate` found: triangles in all bodies, and the size of the file in bytes
    /// (-1 = not known yet or for a format without a mesh, "step").
    Q_PROPERTY(double estimatedTriangles READ estimatedTriangles NOTIFY estimateChanged)
    Q_PROPERTY(double estimatedBytes READ estimatedBytes NOTIFY estimateChanged)
    /// The view shows the triangles that would be written (AP-3.8): those the estimate has counted,
    /// not worked out a second time. Set it before `estimate`, which brings them in the
    /// background; while other values are being worked out the old ones are pale.
    Q_PROPERTY(bool showNet READ showNet WRITE setShowNet NOTIFY showNetChanged)
    /// True when there are too many of them to show (`kMostNetTriangles`).
    Q_PROPERTY(bool netTooLarge READ netTooLarge NOTIFY estimateChanged)
    /// True when `estimatedBytes` is exact (STL), false when it is only about right (the others).
    Q_PROPERTY(bool estimateExact READ estimateExact NOTIFY estimateChanged)

public:
    static constexpr std::uint64_t kMostNetTriangles = 1'500'000; ///< about 400 MB while shown

    ExportController(DocumentModel* model, std::shared_ptr<const geo::GeometryKernel> kernel,
                     QObject* parent = nullptr);
    ~ExportController() override;

    bool exporting() const noexcept { return m_exporting; }
    double progress() const noexcept { return m_progress; }
    bool estimating() const noexcept { return m_estimating; }
    double estimatedTriangles() const noexcept { return m_estimatedTriangles; }
    double estimatedBytes() const noexcept { return m_estimatedBytes; }
    bool estimateExact() const noexcept { return m_estimateExact; }
    bool showNet() const noexcept { return m_showNet; }
    void setShowNet(bool show);
    bool netTooLarge() const noexcept { return m_netTooLarge; }

    /// Counts the triangles an export with these values would have and works out the file size, in
    /// the background (cancelled by a newer call). The same values twice do not mesh again: the
    /// answer of the last run is kept. `quality`: "coarse" | "normal" | "fine" | "custom" (then
    /// `chordMm` in mm and `angleDegrees` are used). Does nothing for "step".
    Q_INVOKABLE void estimate(const QString& format, const QString& quality, double chordMm,
                              double angleDegrees, const QStringList& onlyIds);
    /// The page is closed: a running estimate stops and its triangles are let go.
    Q_INVOKABLE void stopEstimate();

    /// How many bodies an export of these would hold (all of them when `onlyIds` is empty).
    Q_INVOKABLE int exportableCount(const QStringList& onlyIds) const;
    /// The free-form bodies among them, in the order of the list: STEP cannot hold them, so an
    /// export as STEP leaves them out and the page says so before (AP-4.1d).
    Q_INVOKABLE QStringList freeFormIds(const QStringList& onlyIds) const;
    /// Lays the bodies of the next mesh export out on plates of this size (AP-3.7, see
    /// `io::arrangeOnPlates`); 0 for either size switches it off. Reset after each `start`.
    Q_INVOKABLE void setPlateBed(double bedX, double bedY);
    /// How many filaments the printer has (AP-3.4b): with more than one, the 3MF file carries no
    /// more filaments than that (further colours go to the nearest one). 1 = no limit.
    Q_INVOKABLE void setFilaments(int count);
    /// What the person sees as the names of the filaments ([{ color, name }], AP-3.4); a 3MF file
    /// carries them. Without this the names typed for them are used. Reset after each `start`.
    Q_INVOKABLE void setFilamentNames(const QVariantList& names);
    /// Starts the export. `format`: "3mf" | "stl" | "obj" | "step" | "glb" | "usdz"; `quality` (not
    /// used by "step"): "coarse" | "normal" | "fine" | "custom"
    /// (`chordMm`, `angleDegrees`); `colorChanges` (3MF only):
    /// [{ height (mm), color ("#rrggbb") }] changes of filament at heights (AP-3.4d); `names`: body
    /// id to the name the person sees (used for the objects of a 3MF). False when it did not start;
    /// `finished` then says why ("nothing", "needsHelp", "onlyFreeForm").
    Q_INVOKABLE bool start(const QString& format, const QString& quality,
                           const QStringList& onlyIds, const QUrl& url, const QVariantMap& names,
                           double chordMm = 0.01, double angleDegrees = 5.0,
                           const QVariantList& colorChanges = {});
    /// Writes the outline of one flat face of a body as a drawing for a laser cutter: `format`
    /// "svg" | "dxf", `bodyId` and `faceNumber` as in the choice (`Selection.items`). False when
    /// it did not start; `finished` then says why ("nothing", "needsHelp", "notFlat",
    /// "freeForm").
    Q_INVOKABLE bool startOutline(const QString& format, const QString& bodyId, int faceNumber,
                                  const QUrl& url);
    Q_INVOKABLE void cancel();

signals:
    void exportingChanged();
    void progressChanged();
    void estimatingChanged();
    void estimateChanged();
    void showNetChanged();
    /// `code`: "" (done) | "cancelled" | "nothing" (no body to export) | "needsHelp" (a body has a
    /// problem in its recipe) | "notFlat" (the chosen face is not flat) | "freeForm" (an
    /// outline of a free-form body) | "onlyFreeForm" (STEP without an exact body) | "cannotWrite".
    void finished(const QString& code, const QString& path, int bodies);

private:
    void setProgress(double value);
    void setEstimate(double triangles, double bytes, bool exact);
    void failEstimate(int run); ///< a body could not be meshed (called by the background thread)

    DocumentModel* m_model;
    std::shared_ptr<const geo::GeometryKernel> m_kernel;
    QThreadPool m_pool;
    double m_plateX = 0.0;
    int m_filaments = 1;
    QVariantList m_filamentNames;
    double m_plateY = 0.0;
    std::shared_ptr<std::atomic<bool>> m_cancel = std::make_shared<std::atomic<bool>>(false);
    bool m_exporting = false;
    double m_progress = 0.0;
    QThreadPool m_estimatePool;
    std::shared_ptr<std::atomic<int>> m_estimateRun = std::make_shared<std::atomic<int>>(0);
    bool m_estimating = false;
    double m_estimatedTriangles = -1.0;
    double m_estimatedBytes = -1.0;
    bool m_estimateExact = false;
    QString m_estimateKey; ///< values of the last finished estimate
    QString m_runningKey;  ///< ... of the one that runs
    /// The triangles of exact bodies it counted. Another format, fewer bodies or the net in the
    /// view need no new ones.
    struct Counted {
        std::uint64_t shape = 0; ///< DocumentModel::ExportBody::shapeKey
        geo::TessellationParams params;
        std::shared_ptr<const geo::TriangleMesh> mesh;
    };
    std::vector<Counted> m_counted;
    bool m_showNet = false;
    bool m_netTooLarge = false;
    QString m_netKey; ///< values and shapes of the net in the view
};

} // namespace fission::ui
