// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QThreadPool>
#include <QVariantList>

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fission/analysis/printcheck.h"
#include "fission/core/cancel.h"
#include "fission/geo/kernel.h"

namespace fission::ui {

class DocumentModel;
class Viewport3D;

/// The print check in the interface (AP-3.2b): checks all visible bodies against the printer of
/// the document, away from the interface thread (rule 9). It is a view of the model, never part
/// of the document. Turning it on checks at once; while it is on, every change of the bodies
/// checks again when `automatic` is set (an older run is stopped). Only the newest run counts.
class PrintCheckController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// Check again after every change (default on).
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY automaticChanged)
    /// "idle" (nothing checked yet), "checking" or "done".
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    /// The result on screen is older than the model (a new check is due or running).
    Q_PROPERTY(bool outdated READ outdated NOTIFY stateChanged)
    /// "green", "yellow" or "red".
    Q_PROPERTY(QString traffic READ traffic NOTIFY resultChanged)
    /// One map per finding: code, severity ("error" | "warning" | "note"), value, limit, count,
    /// x, y, z (mm), body (id, "" for the whole model). Worst first.
    Q_PROPERTY(QVariantList findings READ findings NOTIFY resultChanged)
    /// The finding the view points at (-1: none): the camera went there, a ring marks it.
    Q_PROPERTY(int shown READ shown NOTIFY shownChanged)
    Q_PROPERTY(QVariantMap shownSpot READ shownSpot NOTIFY shownChanged)
    /// The heat map in the view (AP-3.2b): "off", "wall" (thickness) or "overhang". Off again when
    /// the check is turned off.
    Q_PROPERTY(QString heat READ heat WRITE setHeat NOTIFY heatChanged)
    /// The colours by class, from the design: too thin, thin, good, thick, not measured.
    Q_PROPERTY(QVariantList heatColors READ heatColors WRITE setHeatColors NOTIFY heatChanged)
    /// The legend of the heat map: [{ key, color, share }], `share` = percent of the surface.
    Q_PROPERTY(QVariantList legend READ legend NOTIFY legendChanged)
    /// The printer's numbers the texts quote.
    Q_PROPERTY(double nozzle READ nozzle NOTIFY resultChanged)
    Q_PROPERTY(double minWall READ minWall NOTIFY resultChanged)

public:
    PrintCheckController(DocumentModel* model, std::shared_ptr<const geo::GeometryKernel> kernel,
                         QObject* parent = nullptr);
    ~PrintCheckController() override;

    void attach(Viewport3D* viewport) { m_viewport = viewport; }

    bool enabled() const noexcept { return m_enabled; }
    void setEnabled(bool enabled);
    bool automatic() const noexcept { return m_automatic; }
    void setAutomatic(bool automatic);
    QString state() const;
    bool outdated() const noexcept { return m_outdated; }
    QString traffic() const { return m_traffic; }
    QVariantList findings() const { return m_findings; }
    int shown() const noexcept { return m_shown; }
    QVariantMap shownSpot() const;
    QString heat() const { return m_heat; }
    void setHeat(const QString& heat);
    QVariantList heatColors() const { return m_heatColors; }
    void setHeatColors(const QVariantList& colors);
    QVariantList legend() const { return m_legend; }
    double nozzle() const noexcept { return m_nozzle; }
    double minWall() const noexcept { return m_minWall; }

    /// Checks now (also when `automatic` is off).
    Q_INVOKABLE void run();
    /// Takes the camera to finding `index` and marks it. -1 clears the mark.
    Q_INVOKABLE void showFinding(int index);
    /// Applies the solution of a finding as one step that can be undone, and checks again. False if
    /// it has none, the result is outdated, or the interface has to start a tool for it ("orient",
    /// "split").
    Q_INVOKABLE bool solve(int index);
    /// For tests: waits for the running check, up to `milliseconds`.
    bool waitUntilIdle(int milliseconds);

signals:
    void enabledChanged();
    void automaticChanged();
    void stateChanged();
    void resultChanged();
    void shownChanged();
    void heatChanged();
    void legendChanged();
    /// The check was asked for, but no body is shown.
    void nothingToCheck();

private:
    struct Row {
        std::string code;
        std::string severity;
        double value = 0.0;
        double limit = 0.0;
        std::size_t count = 0;
        double x = 0.0, y = 0.0, z = 0.0;
        std::string body;
        std::set<std::uint32_t> faces; ///< a thin wall: the faces of the body it lies on
    };
    struct Box {
        std::string body;
        geo::Bounds bounds;
    };
    static bool exceeds(const Box& box, const analysis::PrintLimits& limits);
    /// What was measured on one body, per triangle of the mesh that was checked.
    struct Checked {
        std::string body;
        std::uint64_t shapeVersion = 0;
        std::shared_ptr<const geo::TriangleMesh> mesh;
        std::vector<float> wallThickness;
        std::vector<analysis::OverhangClass> overhangClass;
    };
    struct Result {
        std::vector<Checked> bodies;
        std::vector<Box> boxes; ///< of all bodies that were checked
        analysis::PrintLimits limits;
        std::string traffic;
        std::vector<Row> rows;
    };
    /// Hands the view the colours of the newest result, or none while it is outdated.
    void showHeat();
    /// The one way out that is offered for a finding: { solution, body, step, parameter, target },
    /// empty if none is sure to help. solution: "shellThickness", "dropToBed", "orient", "split".
    QVariantMap solutionFor(const Row& row, const Result& result) const;
    void finished(std::uint64_t generation, std::shared_ptr<const Result> result);

    QPointer<DocumentModel> m_model;
    QPointer<Viewport3D> m_viewport;
    std::shared_ptr<const geo::GeometryKernel> m_kernel;
    QThreadPool m_pool;
    core::CancelSource m_cancel;
    std::uint64_t m_generation = 0;
    bool m_running = false;
    bool m_enabled = false;
    bool m_automatic = true;
    bool m_hasResult = false;
    bool m_outdated = false;
    QString m_traffic = QStringLiteral("green");
    QVariantList m_findings;
    int m_shown = -1;
    bool m_checkAfterSolving = false;
    std::shared_ptr<const Result> m_result;
    QString m_heat = QStringLiteral("off");
    QVariantList m_heatColors;
    QVariantList m_legend;
    double m_nozzle = 0.4;
    double m_minWall = 0.8;
};

} // namespace fission::ui
