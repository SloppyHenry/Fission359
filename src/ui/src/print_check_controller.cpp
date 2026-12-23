// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/print_check_controller.h"

#include <QColor>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QVariantMap>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <map>
#include <utility>

#include "fission/geo/error.h"
#include "fission/io/export.h"
#include "fission/render/camera.h"
#include "fission/services/printer_profiles.h"
#include "fission/ui/document_model.h"
#include "fission/ui/viewport_3d.h"

namespace fission::ui {

namespace {

const char* codeName(analysis::FindingCode code) {
    using analysis::FindingCode;
    switch (code) {
    case FindingCode::openMesh:
        return "openMesh";
    case FindingCode::nonManifold:
        return "nonManifold";
    case FindingCode::selfIntersect:
        return "selfIntersect";
    case FindingCode::thinWall:
        return "thinWall";
    case FindingCode::thinSpike:
        return "thinSpike";
    case FindingCode::tooSmallDetail:
        return "tooSmallDetail";
    case FindingCode::overhang:
        return "overhang";
    case FindingCode::bridge:
        return "bridge";
    case FindingCode::floating:
        return "floating";
    case FindingCode::tooLargeForBed:
        return "tooLargeForBed";
    case FindingCode::belowBed:
        return "belowBed";
    case FindingCode::startsInAir:
        return "startsInAir";
    }
    return "";
}

const char* severityName(analysis::Severity severity) {
    return severity == analysis::Severity::error     ? "error"
           : severity == analysis::Severity::warning ? "warning"
                                                     : "note";
}

int severityRank(const std::string& severity) {
    return severity == "error" ? 0 : severity == "warning" ? 1 : 2;
}

// The classes of the heat map; the order of `heatColors`.
enum HeatClass : std::size_t { heatBad, heatThin, heatGood, heatThick, heatNone, heatClasses };

HeatClass wallHeat(float thickness, const analysis::PrintLimits& limits) {
    switch (analysis::wallClass(thickness, limits)) {
    case analysis::WallClass::tooThin:
        return heatBad;
    case analysis::WallClass::thin:
        return heatThin;
    case analysis::WallClass::good:
        return heatGood;
    case analysis::WallClass::thick:
        return heatThick;
    case analysis::WallClass::none:
        break;
    }
    return heatNone;
}

HeatClass overhangHeat(analysis::OverhangClass hanging) {
    switch (hanging) {
    case analysis::OverhangClass::overhang:
        return heatThin;
    case analysis::OverhangClass::bridge:
        return heatGood;
    case analysis::OverhangClass::none:
        return heatThick;
    case analysis::OverhangClass::bedContact:
        break;
    }
    return heatNone;
}

double areaOf(const geo::TriangleMesh& mesh, std::size_t triangle) {
    const auto corner = [&](std::size_t k) {
        const geo::Point3f& p = mesh.positions[mesh.indices[3 * triangle + k]];
        return QVector3D(p.x, p.y, p.z);
    };
    return 0.5 * QVector3D::crossProduct(corner(1) - corner(0), corner(2) - corner(0)).length();
}

} // namespace

PrintCheckController::PrintCheckController(DocumentModel* model,
                                           std::shared_ptr<const geo::GeometryKernel> kernel,
                                           QObject* parent)
    : QObject(parent), m_model(model), m_kernel(std::move(kernel)) {
    m_pool.setMaxThreadCount(1);
    if (m_model != nullptr) {
        connect(m_model, &DocumentModel::documentReplaced, this, [this] {
            m_cancel.request_stop();
            ++m_generation;
            m_running = false;
            m_hasResult = false;
            m_outdated = false;
            m_findings.clear();
            m_result.reset();
            m_traffic = QStringLiteral("green");
            showFinding(-1);
            showHeat();
            emit resultChanged();
            emit stateChanged();
            if (m_enabled) {
                run();
            }
        });
        connect(m_model, &DocumentModel::sceneReady, this, [this] {
            if (!m_enabled || (!m_hasResult && !m_running)) {
                return;
            }
            // The numbers on screen belong to the old model.
            if (!m_outdated) {
                m_outdated = true;
                showHeat();
                emit stateChanged();
            }
            // A check that is running measures the old shape: its result must never pass for that
            // of the new one, so it starts over.
            if (m_automatic || m_running || m_checkAfterSolving) {
                run();
            }
        });
        // Scenes come while the model is still calculated too, with the old shape.
        connect(m_model, &DocumentModel::calculatingChanged, this, [this] {
            if (!m_model->calculating()) {
                m_checkAfterSolving = false;
            }
        });
        connect(m_model, &DocumentModel::printerChanged, this, [this] {
            if (!m_enabled) {
                return;
            }
            if (m_hasResult && !m_outdated) { // judged by the limits of another printer
                m_outdated = true;
                showHeat();
                emit stateChanged();
            }
            if (m_automatic || m_running) {
                run();
            }
        });
    }
}

PrintCheckController::~PrintCheckController() {
    m_cancel.request_stop();
    m_pool.waitForDone();
}

QString PrintCheckController::state() const {
    return m_running     ? QStringLiteral("checking")
           : m_hasResult ? QStringLiteral("done")
                         : QStringLiteral("idle");
}

void PrintCheckController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    if (enabled) {
        m_outdated = m_hasResult; // the model may have changed since
        run();
    } else {
        m_cancel.request_stop();
        ++m_generation;
        m_running = false;
        showFinding(-1);
        setHeat(QStringLiteral("off"));
        emit stateChanged();
    }
    emit enabledChanged();
}

void PrintCheckController::setAutomatic(bool automatic) {
    if (automatic == m_automatic) {
        return;
    }
    m_automatic = automatic;
    emit automaticChanged();
    if (automatic && m_enabled && m_outdated) {
        run();
    }
}

void PrintCheckController::setHeat(const QString& heat) {
    const QString next = heat == QLatin1String("wall") || heat == QLatin1String("overhang")
                             ? heat
                             : QStringLiteral("off");
    if (next == m_heat) {
        return;
    }
    m_heat = next;
    showHeat();
    emit heatChanged();
}

void PrintCheckController::setHeatColors(const QVariantList& colors) {
    if (colors == m_heatColors) {
        return;
    }
    m_heatColors = colors;
    showHeat();
    emit heatChanged();
}

void PrintCheckController::showHeat() {
    const bool on = m_heat != QLatin1String("off");
    std::shared_ptr<render::HeatSet> set;
    if (on && m_result && !m_outdated && m_heatColors.size() == int(heatClasses)) {
        std::array<QRgb, heatClasses> colors{};
        for (std::size_t i = 0; i < heatClasses; ++i) {
            colors[i] = m_heatColors[static_cast<qsizetype>(i)].value<QColor>().rgb();
        }
        const bool wall = m_heat == QLatin1String("wall");
        std::array<double, heatClasses> areas{};
        set = std::make_shared<render::HeatSet>();
        for (const Checked& body : m_result->bodies) {
            render::HeatBody heat{body.body, body.shapeVersion, body.mesh, {}};
            heat.colors.reserve(body.wallThickness.size());
            for (std::size_t t = 0; t < body.wallThickness.size(); ++t) {
                const HeatClass is = wall ? wallHeat(body.wallThickness[t], m_result->limits)
                                          : overhangHeat(body.overhangClass[t]);
                heat.colors.push_back(colors[is]);
                areas[is] += areaOf(*body.mesh, t);
            }
            set->push_back(std::move(heat));
        }
        double all = 0.0;
        for (const double area : areas) {
            all += area;
        }
        static constexpr std::array<const char*, heatClasses> kWall{"tooThin", "thin", "good",
                                                                    "thick", "none"};
        static constexpr std::array<const char*, heatClasses> kOverhang{"", "overhang", "bridge",
                                                                        "fine", "bed"};
        m_legend.clear();
        for (std::size_t i = 0; i < heatClasses; ++i) {
            const QString key = QString::fromLatin1(wall ? kWall[i] : kOverhang[i]);
            if (!key.isEmpty()) {
                m_legend.push_back(QVariantMap{
                    {QStringLiteral("key"), key},
                    {QStringLiteral("color"), m_heatColors[static_cast<qsizetype>(i)]},
                    {QStringLiteral("share"), all > 0.0 ? 100.0 * areas[i] / all : 0.0}});
            }
        }
        emit legendChanged();
    } else if (!on || !m_result) {
        m_legend.clear(); // an outdated one stays, faded, until the new one is there
        emit legendChanged();
    }
    if (m_viewport != nullptr) {
        m_viewport->setHeatmap(on, std::move(set));
    }
}

bool PrintCheckController::exceeds(const Box& box, const analysis::PrintLimits& limits) {
    const geo::Bounds& b = box.bounds;
    return b.max.x - b.min.x > limits.bedX + 1e-6 || b.max.y - b.min.y > limits.bedY + 1e-6 ||
           b.max.z - b.min.z > limits.bedZ + 1e-6;
}

QVariantMap PrintCheckController::solutionFor(const Row& row, const Result& result) const {
    const auto offer = [](const char* solution, const std::string& body) {
        return QVariantMap{{QStringLiteral("solution"), QString::fromLatin1(solution)},
                           {QStringLiteral("body"), QString::fromStdString(body)}};
    };
    const analysis::PrintLimits& limits = result.limits;
    if (row.code == "thinWall") {
        const double safe = std::max(limits.minWall, limits.nozzle);
        const auto wall =
            m_model->shellWallAt(QString::fromStdString(row.body), row.faces, row.value);
        if (!wall || wall->thickness >= safe) {
            return {};
        }
        QVariantMap way = offer("shellThickness", row.body);
        way.insert(QStringLiteral("step"), wall->step);
        way.insert(QStringLiteral("parameter"), wall->parameter);
        way.insert(QStringLiteral("target"), safe);
        return way;
    }
    if (row.code == "overhang") {
        return offer("orient", row.body);
    }
    if (row.code == "tooLargeForBed") {
        // Only a body that is too large by itself: several that stand far apart need no cut.
        for (const Box& box : result.boxes) {
            if (exceeds(box, limits) && !m_model->isFreeForm(QString::fromStdString(box.body))) {
                return offer("split", box.body);
            }
        }
        return {};
    }
    if (row.code != "floating" && row.code != "belowBed") {
        return {};
    }
    // The lowest point of the finding has to be that of its whole body: a loose piece above the
    // rest of its body does not reach the bed by moving the body.
    constexpr double kNear = 0.05;
    const double lowest = row.code == "floating" ? row.value : -row.value;
    const Box* moved = nullptr;
    for (const Box& box : result.boxes) {
        if ((row.body.empty() || row.body == box.body) &&
            std::abs(box.bounds.min.z - lowest) <= kNear) {
            moved = &box;
            break;
        }
    }
    if (moved == nullptr || !m_model->canDropToBed(QString::fromStdString(moved->body))) {
        return {};
    }
    // Neither into another body nor away from one that touches it.
    const geo::Bounds& b = moved->bounds;
    const double low = std::min(b.min.z, 0.0) - kNear;
    const double high = std::max(b.max.z, b.max.z - b.min.z) + kNear;
    for (const Box& other : result.boxes) {
        const geo::Bounds& o = other.bounds;
        if (&other != moved && o.min.x < b.max.x + kNear && o.max.x > b.min.x - kNear &&
            o.min.y < b.max.y + kNear && o.max.y > b.min.y - kNear && o.min.z < high &&
            o.max.z > low) {
            return {};
        }
    }
    return offer("dropToBed", moved->body);
}

bool PrintCheckController::solve(int index) {
    if (m_outdated || m_model == nullptr || m_model->calculating() || index < 0 ||
        index >= m_findings.size()) {
        return false;
    }
    const QVariantMap finding = m_findings[index].toMap();
    const QString solution = finding[QStringLiteral("solution")].toString();
    bool done = false;
    // Set before the change: the new shape may be there at once.
    m_checkAfterSolving = true;
    if (solution == QLatin1String("shellThickness")) {
        done = m_model->setStepValue(
            finding[QStringLiteral("step")].toInt(),
            finding[QStringLiteral("parameter")].toString(),
            QString::number(finding[QStringLiteral("target")].toDouble(), 'g', 6));
    } else if (solution == QLatin1String("dropToBed")) {
        done = m_model->dropToBed({finding[QStringLiteral("body")].toString()});
    }
    if (!done) {
        m_checkAfterSolving = false;
    }
    return done;
}

QVariantMap PrintCheckController::shownSpot() const {
    QVariantMap spot;
    if (m_shown >= 0 && m_shown < m_findings.size()) {
        const QVariantMap f = m_findings[m_shown].toMap();
        spot.insert(QStringLiteral("x"), f.value(QStringLiteral("x")));
        spot.insert(QStringLiteral("y"), f.value(QStringLiteral("y")));
        spot.insert(QStringLiteral("z"), f.value(QStringLiteral("z")));
    }
    return spot;
}

void PrintCheckController::showFinding(int index) {
    const int next = index >= 0 && index < m_findings.size() ? index : -1;
    if (next >= 0 && m_viewport != nullptr) {
        const QVariantMap f = m_findings[next].toMap();
        render::CameraPose pose = m_viewport->cameraPose();
        pose.target = QVector3D(f.value(QStringLiteral("x")).toFloat(),
                                f.value(QStringLiteral("y")).toFloat(),
                                f.value(QStringLiteral("z")).toFloat());
        m_viewport->goToPose(pose);
    }
    if (next != m_shown) {
        m_shown = next;
        emit shownChanged();
    }
}

void PrintCheckController::run() {
    if (m_model == nullptr || m_kernel == nullptr) {
        return;
    }
    std::vector<DocumentModel::ExportBody> bodies = m_model->exportBodies({});
    if (bodies.empty()) {
        m_cancel.request_stop();
        ++m_generation;
        m_running = false;
        m_hasResult = false;
        m_outdated = false;
        m_findings.clear();
        m_result.reset();
        m_traffic = QStringLiteral("green");
        showFinding(-1);
        showHeat();
        emit resultChanged();
        emit stateChanged();
        emit nothingToCheck();
        return;
    }
    const services::PrinterProfile printer = m_model->currentPrinter();
    analysis::PrintLimits limits;
    limits.bedX = printer.bedX;
    limits.bedY = printer.bedY;
    limits.bedZ = printer.bedZ;
    limits.nozzle = printer.nozzle;
    limits.minWall = printer.minWall;
    // The shapes on screen now: the colours are for these only.
    std::map<std::string, std::uint64_t> shapes;
    if (const auto scene = m_model->scene()) {
        for (const render::RenderBody& drawn : scene->bodies) {
            shapes.emplace(drawn.id, drawn.shapeVersion);
        }
    }

    // An older run is stopped; its result is dropped.
    m_cancel.request_stop();
    m_cancel = core::CancelSource();
    const core::CancelToken token = m_cancel.token();
    const std::uint64_t generation = ++m_generation;
    const bool wasRunning = m_running;
    m_running = true;
    if (!wasRunning) {
        emit stateChanged();
    }

    QPointer<PrintCheckController> self(this);
    auto kernel = m_kernel;
    m_pool.start([self, generation, token, kernel, limits, bodies = std::move(bodies),
                  shapes = std::move(shapes)] {
        auto result = std::make_shared<Result>();
        result->limits = limits;
        const auto tess = io::exportTessellation(io::ExportQuality::normal);
        analysis::Traffic traffic = analysis::Traffic::green;
        geo::TriangleMesh all;
        std::vector<std::pair<std::size_t, std::string>> firstTriangle; // of each body in `all`
        auto add = [&](const analysis::Finding& f, const std::string& body,
                       const geo::TriangleMesh* mesh = nullptr) {
            Row row;
            row.code = codeName(f.code);
            row.severity = severityName(f.severity);
            row.value = f.value;
            row.limit = f.limit;
            row.count = f.count;
            row.x = f.where.x;
            row.y = f.where.y;
            row.z = f.where.z;
            row.body = body;
            if (mesh != nullptr && f.code == analysis::FindingCode::thinWall) {
                for (const std::uint32_t triangle : f.triangles) {
                    if (triangle < mesh->faceIds.size()) {
                        row.faces.insert(mesh->faceIds[triangle]);
                    }
                }
            }
            result->rows.push_back(std::move(row));
        };
        bool cancelled = false;
        for (const DocumentModel::ExportBody& body : bodies) {
            if (token.stop_requested()) {
                cancelled = true;
                break;
            }
            try {
                geo::TriangleMesh mesh = body.triangles(*kernel, tess);
                // Each body alone: they may overlap and lean on each other on purpose.
                analysis::PrintLimits alone = limits;
                alone.placementOnly = false;
                if (body.isFree()) {
                    // Its points are merged already: only the same place counts as one, or fine
                    // triangles would look like gaps.
                    alone.weldMm = 1e-6;
                }
                auto report = analysis::checkPrintability(mesh, alone, token);
                if (!report) {
                    cancelled = true;
                    break;
                }
                for (const auto& f : report->findings) {
                    // Where the whole model stands is judged on all bodies together, below.
                    if (f.code == analysis::FindingCode::floating ||
                        f.code == analysis::FindingCode::tooLargeForBed ||
                        f.code == analysis::FindingCode::belowBed ||
                        f.code == analysis::FindingCode::startsInAir) {
                        continue;
                    }
                    add(f, body.id.value, &mesh);
                    if (f.severity == analysis::Severity::error) {
                        traffic = analysis::Traffic::red;
                    } else if (f.severity == analysis::Severity::warning &&
                               traffic == analysis::Traffic::green) {
                        traffic = analysis::Traffic::yellow;
                    }
                }
                if (!mesh.positions.empty()) {
                    geo::Bounds box{{1e300, 1e300, 1e300}, {-1e300, -1e300, -1e300}};
                    for (const geo::Point3f& p : mesh.positions) {
                        box.min = {std::min<double>(box.min.x, p.x),
                                   std::min<double>(box.min.y, p.y),
                                   std::min<double>(box.min.z, p.z)};
                        box.max = {std::max<double>(box.max.x, p.x),
                                   std::max<double>(box.max.y, p.y),
                                   std::max<double>(box.max.z, p.z)};
                    }
                    result->boxes.push_back({body.id.value, box});
                }
                firstTriangle.emplace_back(all.indices.size() / 3, body.id.value);
                const auto base = static_cast<std::uint32_t>(all.positions.size());
                all.positions.insert(all.positions.end(), mesh.positions.begin(),
                                     mesh.positions.end());
                for (std::uint32_t i : mesh.indices) {
                    all.indices.push_back(base + i);
                }
                const auto shape = shapes.find(body.id.value);
                if (shape != shapes.end()) {
                    result->bodies.push_back(
                        {body.id.value, shape->second,
                         std::make_shared<const geo::TriangleMesh>(std::move(mesh)),
                         std::move(report->wallThickness), std::move(report->overhangClass)});
                }
            } catch (const std::exception& error) {
                qWarning("print check: body %s skipped: %s", body.id.value.c_str(), error.what());
            }
        }
        if (!cancelled) {
            analysis::PrintLimits placement = limits;
            placement.placementOnly = true;
            if (const auto report = analysis::checkPrintability(all, placement, token)) {
                for (const auto& f : report->findings) {
                    if (f.code != analysis::FindingCode::floating &&
                        f.code != analysis::FindingCode::tooLargeForBed &&
                        f.code != analysis::FindingCode::belowBed &&
                        f.code != analysis::FindingCode::startsInAir) {
                        continue;
                    }
                    std::string where;
                    if (f.code == analysis::FindingCode::floating && !f.triangles.empty()) {
                        for (const auto& [first, body] : firstTriangle) {
                            if (first <= f.triangles.front()) {
                                where = body;
                            }
                        }
                    }
                    // Every body fits by itself, only all of them side by side do not: they can be
                    // arranged when exporting (parts of a split body stay together in the model).
                    const bool together =
                        f.code == analysis::FindingCode::tooLargeForBed &&
                        std::none_of(result->boxes.begin(), result->boxes.end(),
                                     [&limits](const Box& box) { return exceeds(box, limits); });
                    add(f, where);
                    if (together) {
                        result->rows.back().code = "tooLargeTogether";
                        result->rows.back().severity = severityName(analysis::Severity::warning);
                    }
                    if (f.severity == analysis::Severity::error && !together) {
                        traffic = analysis::Traffic::red;
                    } else if ((together || f.severity == analysis::Severity::warning) &&
                               traffic == analysis::Traffic::green) {
                        traffic = analysis::Traffic::yellow;
                    }
                }
            } else {
                cancelled = true;
            }
        }
        if (cancelled) {
            return; // a newer run (or turning off) took over
        }
        result->traffic = traffic == analysis::Traffic::red      ? "red"
                          : traffic == analysis::Traffic::yellow ? "yellow"
                                                                 : "green";
        std::stable_sort(result->rows.begin(), result->rows.end(), [](const Row& a, const Row& b) {
            return severityRank(a.severity) < severityRank(b.severity);
        });
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, generation,
             result = std::shared_ptr<const Result>(std::move(result))]() mutable {
                if (self) {
                    self->finished(generation, std::move(result));
                }
            },
            Qt::QueuedConnection);
    });
}

void PrintCheckController::finished(std::uint64_t generation,
                                    std::shared_ptr<const Result> result) {
    if (generation != m_generation) {
        return;
    }
    m_running = false;
    m_hasResult = true;
    m_outdated = false;
    m_result = result;
    m_nozzle = result->limits.nozzle;
    m_minWall = result->limits.minWall;
    m_traffic = QString::fromStdString(result->traffic);
    m_findings.clear();
    for (const Row& row : result->rows) {
        QVariantMap f;
        f.insert(QStringLiteral("code"), QString::fromStdString(row.code));
        f.insert(QStringLiteral("severity"), QString::fromStdString(row.severity));
        f.insert(QStringLiteral("value"), row.value);
        f.insert(QStringLiteral("limit"), row.limit);
        f.insert(QStringLiteral("count"), static_cast<qulonglong>(row.count));
        f.insert(QStringLiteral("x"), row.x);
        f.insert(QStringLiteral("y"), row.y);
        f.insert(QStringLiteral("z"), row.z);
        f.insert(QStringLiteral("body"), QString::fromStdString(row.body));
        f.insert(solutionFor(row, *result));
        m_findings.push_back(f);
    }
    showFinding(-1);
    showHeat();
    emit resultChanged();
    emit stateChanged();
}

bool PrintCheckController::waitUntilIdle(int milliseconds) {
    const QDeadlineTimer deadline(milliseconds, Qt::PreciseTimer);
    while (m_running && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return !m_running;
}

} // namespace fission::ui
