// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QThreadPool>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "fission/analysis/orientation.h"
#include "fission/core/cancel.h"
#include "fission/geo/kernel.h"

namespace fission::ui {

class DocumentModel;
class Viewport3D;

/// "Print orientation" (AP-3.6b): suggests better ways to lay one body on the bed and turns it
/// when the person says so. The calculation runs away from the interface thread and is stopped
/// by a newer one (rule 9). Nothing changes until `apply`, which is one undo step. Optionally the
/// person points at a face that carries a load; the layers then should run along it.
class OrientationController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// "idle", "checking" or "done".
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    /// The body the suggestions are for ("" until the first run).
    Q_PROPERTY(QString body READ body NOTIFY resultChanged)
    /// Up to three maps, best first: reasons (codes), overhang (%), height, base (mm²),
    /// loadAcross (0..1 or -1), plus the same for the present position in `current`.
    Q_PROPERTY(QVariantList suggestions READ suggestions NOTIFY resultChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY resultChanged)
    /// A face was named as carrying a load.
    Q_PROPERTY(bool hasLoad READ hasLoad NOTIFY loadChanged)
    /// The arrow of the load: { valid, x, y, z (mm, on the face), dx, dy, dz (the way it
    /// points), outwards }.
    Q_PROPERTY(QVariantMap load READ load NOTIFY loadChanged)

public:
    OrientationController(DocumentModel* model, std::shared_ptr<const geo::GeometryKernel> kernel,
                          QObject* parent = nullptr);
    ~OrientationController() override;

    void attach(Viewport3D* viewport);

    bool enabled() const noexcept { return m_enabled; }
    void setEnabled(bool enabled);
    QString state() const;
    QString body() const { return m_body; }
    QVariantList suggestions() const { return m_suggestions; }
    QVariantMap current() const { return m_current; }
    bool hasLoad() const noexcept { return m_load.has_value(); }
    QVariantMap load() const;

    /// Looks for ways to lay `bodyId` ("" = the first shown body) on the bed.
    Q_INVOKABLE void run(const QString& bodyId);
    /// Puts the suggestion `index` into effect: the body turns and drops onto the bed. False when
    /// there is no such suggestion.
    Q_INVOKABLE bool apply(int index);
    /// The flat face carries a load: the layers should run along its direction. Looks again. The
    /// load stays with the face when the body is turned or changed, and goes when the face does.
    Q_INVOKABLE bool setLoadFromFace(const QString& bodyId, int face);
    Q_INVOKABLE void clearLoad();
    /// The arrow points the other way. Only the axis counts for the suggestions.
    Q_INVOKABLE void flipLoad();
    /// For tests: waits for the running calculation.
    bool waitUntilIdle(int milliseconds);

signals:
    void enabledChanged();
    void stateChanged();
    void resultChanged();
    void loadChanged();
    void nothingToTurn();

private:
    struct Result {
        std::vector<analysis::OrientationCandidate> better; ///< best first, at most three
        analysis::OrientationCandidate current;
        std::vector<QString> pictures; ///< one per suggestion, as a data URL
        bool any = false;
    };
    /// The body that `bodyId` is now: laying down may have added a step, undo takes it away again.
    QString presentBody(const QString& bodyId) const;
    /// Bodies changed: looks again, with the same body and load.
    void followBodies();
    /// Finds the face of the load again; without it there is no load.
    void followLoad();
    void finished(std::uint64_t generation, std::shared_ptr<const Result> result);

    QPointer<DocumentModel> m_model;
    QPointer<Viewport3D> m_viewport;
    std::shared_ptr<const geo::GeometryKernel> m_kernel;
    QThreadPool m_pool;
    core::CancelSource m_cancel;
    std::uint64_t m_generation = 0;
    bool m_running = false;
    bool m_enabled = false;
    bool m_applying = false;
    bool m_missed = false; ///< bodies changed while `apply` was at work
    std::vector<std::pair<QString, QString>> m_followers; ///< a body and the one it was turned to
    QString m_body;
    QString m_chosen; ///< what the person asked for ("" = first body)
    struct Load {
        QString body;
        QString face; ///< its name
        bool inwards = false;
        std::array<double, 3> at{};
        std::array<double, 3> out{}; ///< the way the face looks
    };
    std::optional<Load> m_load;
    std::vector<analysis::OrientationCandidate> m_better;
    QVariantList m_suggestions;
    QVariantMap m_current;
};

} // namespace fission::ui
