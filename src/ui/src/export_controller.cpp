// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/export_controller.h"

#include <QColor>
#include <QFileInfo>
#include <QMetaObject>

#include <algorithm>
#include <filesystem>
#include <map>
#include <utility>

#include "fission/geo/error.h"
#include "fission/geo/solid.h"
#include "fission/io/drawing.h"
#include "fission/io/export.h"
#include "fission/io/scene_export.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_net.h"

namespace fission::ui {

namespace {

io::ExportQuality qualityOf(const QString& text) {
    if (text == QLatin1String("coarse")) {
        return io::ExportQuality::coarse;
    }
    if (text == QLatin1String("fine")) {
        return io::ExportQuality::fine;
    }
    return io::ExportQuality::normal;
}

geo::TessellationParams paramsOf(const QString& quality, double chordMm, double angleDegrees) {
    if (quality == QLatin1String("custom")) {
        return io::customTessellation(chordMm, angleDegrees);
    }
    return io::exportTessellation(qualityOf(quality));
}

} // namespace

ExportController::ExportController(DocumentModel* model,
                                   std::shared_ptr<const geo::GeometryKernel> kernel,
                                   QObject* parent)
    : QObject(parent), m_model(model), m_kernel(std::move(kernel)) {
    m_pool.setMaxThreadCount(1);
    m_estimatePool.setMaxThreadCount(1);
}

ExportController::~ExportController() {
    m_cancel->store(true);
    m_estimateRun->fetch_add(1);
    m_pool.waitForDone();
    m_estimatePool.waitForDone();
}

int ExportController::exportableCount(const QStringList& onlyIds) const {
    return static_cast<int>(m_model->exportBodies(onlyIds).size());
}

QStringList ExportController::freeFormIds(const QStringList& onlyIds) const {
    QStringList ids;
    for (const DocumentModel::ExportBody& body : m_model->exportBodies(onlyIds)) {
        if (body.isFree()) {
            ids.push_back(QString::fromStdString(body.id.value));
        }
    }
    return ids;
}

void ExportController::setProgress(double value) {
    m_progress = value;
    emit progressChanged();
}

void ExportController::setEstimate(double triangles, double bytes, bool exact) {
    m_estimatedTriangles = triangles;
    m_estimatedBytes = bytes;
    m_estimateExact = exact;
    emit estimateChanged();
}

void ExportController::setShowNet(bool show) {
    if (m_showNet == show) {
        return;
    }
    m_showNet = show;
    if (!show) {
        m_netKey.clear();
        m_netTooLarge = false;
        m_model->setExportNets({});
    }
    emit showNetChanged();
}

void ExportController::stopEstimate() {
    m_estimateRun->fetch_add(1);
    m_runningKey.clear();
    m_estimateKey.clear();
    m_netKey.clear();
    m_netTooLarge = false;
    m_counted.clear();
    m_model->setExportNets({});
    if (m_estimating) {
        m_estimating = false;
        emit estimatingChanged();
    }
    setEstimate(-1.0, -1.0, false);
}

void ExportController::estimate(const QString& format, const QString& quality, double chordMm,
                                double angleDegrees, const QStringList& onlyIds) {
    if (format == QLatin1String("step") || format == QLatin1String("svg") ||
        format == QLatin1String("dxf")) {
        setEstimate(-1.0, -1.0, false);
        return;
    }
    std::vector<DocumentModel::ExportBody> bodies = m_model->exportBodies(onlyIds);
    if (bodies.empty() ||
        std::any_of(bodies.begin(), bodies.end(), [](const auto& body) { return body.stale; })) {
        stopEstimate();
        return;
    }
    const geo::TessellationParams params = paramsOf(quality, chordMm, angleDegrees);
    // The key says what was asked: the same values and shapes give the same triangles.
    QString meshKey = QString::number(params.chordTolerance, 'g', 9) + QLatin1Char('|') +
                      QString::number(params.angleTolerance, 'g', 9);
    for (const DocumentModel::ExportBody& body : bodies) {
        meshKey += QLatin1Char('|') + QString::fromStdString(body.id.value) + QLatin1Char('=') +
                   QString::number(body.shapeKey);
    }
    const QString key = format + QLatin1Char('|') + meshKey;
    const bool makeNet = m_showNet && m_netKey != meshKey;
    const QString runningKey = makeNet ? key + QLatin1String("|net") : key;
    if (m_estimating ? runningKey == m_runningKey : key == m_estimateKey && !makeNet) {
        return;
    }
    if (makeNet) {
        m_model->fadeExportNets(); // what is shown belongs to other values
    }
    const int run = m_estimateRun->fetch_add(1) + 1; // a newer call stops the older one
    m_runningKey = runningKey;
    if (!m_estimating) {
        m_estimating = true;
        emit estimatingChanged();
    }
    m_estimatePool.start([this, bodies = std::move(bodies), known = m_counted, params, format, key,
                          meshKey, makeNet, run, counter = m_estimateRun, kernel = m_kernel] {
        std::vector<Counted> counted;
        std::uint64_t triangles = 0;
        for (const DocumentModel::ExportBody& body : bodies) {
            if (counter->load() != run) {
                return; // replaced by a newer estimate, which reports itself
            }
            if (body.isFree()) {
                triangles += body.mesh.triangleCount();
                continue;
            }
            const auto same = std::find_if(known.begin(), known.end(), [&](const Counted& entry) {
                return entry.shape == body.shapeKey &&
                       entry.params.chordTolerance == params.chordTolerance &&
                       entry.params.angleTolerance == params.angleTolerance;
            });
            if (same != known.end()) {
                counted.push_back(*same);
            } else {
                try {
                    counted.push_back({body.shapeKey, params,
                                       std::make_shared<const geo::TriangleMesh>(
                                           body.triangles(*kernel, params))});
                } catch (const geo::GeometryError&) {
                    failEstimate(run);
                    return;
                }
            }
            triangles += counted.back().mesh->triangleCount();
        }
        std::map<core::BodyId, ExportNet> nets;
        const bool tooLarge = makeNet && triangles > kMostNetTriangles;
        auto next = counted.begin();
        for (const DocumentModel::ExportBody& body : bodies) {
            if (!makeNet || tooLarge) {
                break;
            }
            if (counter->load() != run) {
                return;
            }
            try {
                const std::shared_ptr<const geo::TriangleMesh> file =
                    body.isFree()
                        ? std::make_shared<const geo::TriangleMesh>(body.triangles(*kernel, params))
                        : (next++)->mesh;
                nets.emplace(body.id, exportNetOf(body.shapeKey, *file, body.shown.get()));
            } catch (const geo::GeometryError&) {
                failEstimate(run);
                return;
            }
        }
        const bool exact = format == QLatin1String("stl");
        const std::uint64_t bytes =
            exact                             ? io::stlFileSize(triangles)
            : format == QLatin1String("obj")  ? 60 * triangles
            : format == QLatin1String("glb")  ? io::estimateGlbSize(triangles)
            : format == QLatin1String("usdz") ? io::estimateUsdzSize(triangles)
                                              : io::estimate3mfSize(triangles);
        QMetaObject::invokeMethod(
            this,
            [this, run, key, meshKey, makeNet, tooLarge, counted = std::move(counted),
             nets = std::move(nets), triangles, bytes, exact]() mutable {
                if (m_estimateRun->load() != run) {
                    return;
                }
                m_estimateKey = key;
                m_counted = std::move(counted);
                if (makeNet && m_showNet) {
                    m_netKey = meshKey;
                    m_netTooLarge = tooLarge;
                    m_model->setExportNets(std::move(nets));
                }
                m_estimating = false;
                emit estimatingChanged();
                setEstimate(static_cast<double>(triangles), static_cast<double>(bytes), exact);
            },
            Qt::QueuedConnection);
    });
}

void ExportController::failEstimate(int run) {
    QMetaObject::invokeMethod(
        this,
        [this, run] {
            if (m_estimateRun->load() == run) {
                stopEstimate();
            }
        },
        Qt::QueuedConnection);
}

void ExportController::cancel() {
    m_cancel->store(true);
}

void ExportController::setFilaments(int count) {
    m_filaments = count;
}

void ExportController::setFilamentNames(const QVariantList& names) {
    m_filamentNames = names;
}

void ExportController::setPlateBed(double bedX, double bedY) {
    m_plateX = bedX;
    m_plateY = bedY;
}

bool ExportController::start(const QString& format, const QString& quality,
                             const QStringList& onlyIds, const QUrl& url, const QVariantMap& names,
                             double chordMm, double angleDegrees,
                             const QVariantList& colorChanges) {
    if (m_exporting) {
        return false;
    }
    QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    const QString kind = format == QLatin1String("stl")    ? QStringLiteral("stl")
                         : format == QLatin1String("obj")  ? QStringLiteral("obj")
                         : format == QLatin1String("step") ? QStringLiteral("step")
                         : format == QLatin1String("glb")  ? QStringLiteral("glb")
                         : format == QLatin1String("usdz") ? QStringLiteral("usdz")
                                                           : QStringLiteral("3mf");
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QLatin1Char('.') + kind;
    }

    // On the interface thread: what is to be exported is decided from what the person sees now.
    std::vector<DocumentModel::ExportBody> bodies = m_model->exportBodies(onlyIds);
    if (bodies.empty()) {
        emit finished(QStringLiteral("nothing"), path, 0);
        return false;
    }
    if (std::any_of(bodies.begin(), bodies.end(),
                    [](const DocumentModel::ExportBody& body) { return body.stale; })) {
        emit finished(QStringLiteral("needsHelp"), path, 0);
        return false;
    }

    if (kind == QLatin1String("step")) {
        // STEP is for exact shapes. The page has said which bodies are left out (`freeFormIds`).
        std::erase_if(bodies, [](const auto& body) { return body.isFree(); });
        if (bodies.empty()) {
            emit finished(QStringLiteral("onlyFreeForm"), path, 0);
            return false;
        }
    }

    m_cancel->store(false);
    m_exporting = true;
    emit exportingChanged();
    setProgress(0.0);

    std::vector<std::string> labels;
    labels.reserve(bodies.size());
    int number = 0;
    for (const DocumentModel::ExportBody& body : bodies) {
        const QString name = names.value(QString::fromStdString(body.id.value)).toString();
        labels.push_back(name.isEmpty() ? "Body " + std::to_string(++number) : name.toStdString());
    }
    std::vector<io::ColorChange> changes;
    for (const QVariant& entry : colorChanges) {
        const QVariantMap map = entry.toMap();
        const QColor color(map.value(QStringLiteral("color")).toString());
        const double height = map.value(QStringLiteral("height")).toDouble();
        if (color.isValid() && height > 0.0) {
            changes.push_back(
                {height,
                 {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
                  static_cast<std::uint8_t>(color.blue())}});
        }
    }
    std::sort(
        changes.begin(), changes.end(),
        [](const io::ColorChange& a, const io::ColorChange& b) { return a.heightMm < b.heightMm; });
    const geo::TessellationParams params = paramsOf(quality, chordMm, angleDegrees);
    const double plateX = m_plateX;
    const double plateY = m_plateY;
    m_plateX = m_plateY = 0.0; // asked for once
    // A printer with several colours (an AMS: 4) has that many filaments; one with a single
    // nozzle has no limit (the colours are then changed by hand, or at heights).
    const std::size_t maxFilaments = m_filaments > 1 ? static_cast<std::size_t>(m_filaments) : 0;
    std::vector<io::FilamentSlot> known;
    std::vector<io::SceneFilament> looks; // the same for GLB and USDZ
    for (const QVariant& entry : m_model->palette()) {
        const QVariantMap map = entry.toMap();
        const QColor color(map.value(QStringLiteral("color")).toString());
        QString name = map.value(QStringLiteral("name")).toString();
        for (const QVariant& shown : std::as_const(m_filamentNames)) {
            const QVariantMap pair = shown.toMap();
            if (QColor(pair.value(QStringLiteral("color")).toString()) == color) {
                name = pair.value(QStringLiteral("name")).toString();
                break;
            }
        }
        const auto material =
            core::materialFromKey(map.value(QStringLiteral("material")).toString().toStdString());
        known.push_back(
            {name.toStdString(),
             {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
              static_cast<std::uint8_t>(color.blue())},
             io::plasticOf(material.value_or(core::FilamentMaterial::plaMatte))});
        looks.push_back({known.back().name, known.back().color,
                         io::roughnessOf(material.value_or(core::FilamentMaterial::plaMatte))});
    }
    m_filamentNames.clear();
    m_pool.start([this, bodies = std::move(bodies), known = std::move(known),
                  looks = std::move(looks), labels = std::move(labels), params, changes, kind, path,
                  cancel = m_cancel, kernel = m_kernel, plateX, plateY, maxFilaments] {
        const auto finish = [this, path](const QString& code, int count) {
            QMetaObject::invokeMethod(
                this,
                [this, code, path, count] {
                    m_exporting = false;
                    emit exportingChanged();
                    setProgress(code.isEmpty() ? 1.0 : 0.0);
                    emit finished(code, path, count);
                },
                Qt::QueuedConnection);
        };
        const std::filesystem::path target(path.toStdString());
        if (kind == QLatin1String("step")) { // exact bodies, no mesh
            std::vector<geo::ExportBody> exact;
            for (std::size_t i = 0; i < bodies.size(); ++i) {
                const core::Color& color = bodies[i].color;
                exact.push_back({bodies[i].solid, labels[i],
                                 geo::FileColor{color.red, color.green, color.blue}});
            }
            std::string text;
            try {
                text = kernel->exportStep(exact);
            } catch (const geo::GeometryError&) {
                finish(QStringLiteral("needsHelp"), 0);
                return;
            }
            if (cancel->load()) {
                finish(QStringLiteral("cancelled"), 0);
                return;
            }
            const bool ok = io::writeTextFile(text, target);
            finish(ok ? QString() : QStringLiteral("cannotWrite"),
                   ok ? static_cast<int>(exact.size()) : 0);
            return;
        }
        std::vector<io::MeshForExport> meshes;
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            if (cancel->load()) {
                finish(QStringLiteral("cancelled"), 0);
                return;
            }
            try {
                meshes.push_back({labels[i], bodies[i].color, bodies[i].triangles(*kernel, params),
                                  bodies[i].faceColors});
            } catch (const geo::GeometryError&) {
                finish(QStringLiteral("needsHelp"), 0); // no kernel text reaches the person
                return;
            }
            QMetaObject::invokeMethod(
                this,
                [this, done = static_cast<double>(i + 1),
                 total = static_cast<double>(bodies.size())] {
                    setProgress(0.9 * done / total); // the writing is the last tenth
                },
                Qt::QueuedConnection);
        }
        if (cancel->load()) {
            finish(QStringLiteral("cancelled"), 0);
            return;
        }
        if (plateX > 0.0 && plateY > 0.0) {
            io::arrangeOnPlates(meshes, plateX, plateY);
        }
        const auto stop = [&cancel] { return cancel->load(); };
        if (kind == QLatin1String("glb") || kind == QLatin1String("usdz")) {
            const bool ok = kind == QLatin1String("glb")
                                ? io::exportGlb(meshes, target, looks, stop)
                                : io::exportUsdz(meshes, target, looks, stop);
            finish(ok       ? QString()
                   : stop() ? QStringLiteral("cancelled")
                            : QStringLiteral("cannotWrite"),
                   ok ? static_cast<int>(meshes.size()) : 0);
            return;
        }
        const bool ok = kind == QLatin1String("stl") ? io::exportStl(meshes, target)
                        : kind == QLatin1String("obj")
                            ? io::exportObj(meshes, target)
                            : io::export3mf(meshes, target, changes, maxFilaments, known);
        finish(ok ? QString() : QStringLiteral("cannotWrite"),
               ok ? static_cast<int>(meshes.size()) : 0);
    });
    return true;
}

bool ExportController::startOutline(const QString& format, const QString& bodyId, int faceNumber,
                                    const QUrl& url) {
    if (m_exporting) {
        return false;
    }
    const bool dxf = format == QLatin1String("dxf");
    QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (QFileInfo(path).suffix().isEmpty()) {
        path += dxf ? QStringLiteral(".dxf") : QStringLiteral(".svg");
    }
    std::vector<DocumentModel::ExportBody> bodies = m_model->exportBodies({bodyId});
    if (bodies.empty() || faceNumber < 1) {
        emit finished(QStringLiteral("nothing"), path, 0);
        return false;
    }
    if (bodies.front().stale) {
        emit finished(QStringLiteral("needsHelp"), path, 0);
        return false;
    }
    if (bodies.front().isFree()) { // no exact face, so no outline
        emit finished(QStringLiteral("freeForm"), path, 0);
        return false;
    }
    // A drawing is quick to make, but it goes through the same steps as the other exports.
    m_cancel->store(false);
    m_exporting = true;
    emit exportingChanged();
    setProgress(0.0);
    m_pool.start([this, solid = bodies.front().solid, faceNumber, dxf, path, kernel = m_kernel] {
        const auto finish = [this, path](const QString& code, int count) {
            QMetaObject::invokeMethod(
                this,
                [this, code, path, count] {
                    m_exporting = false;
                    emit exportingChanged();
                    setProgress(code.isEmpty() ? 1.0 : 0.0);
                    emit finished(code, path, count);
                },
                Qt::QueuedConnection);
        };
        geo::Outline outline;
        try {
            outline = kernel->faceOutline(solid, static_cast<std::uint32_t>(faceNumber));
        } catch (const geo::GeometryError& error) {
            finish(error.code() == geo::GeometryErrorCode::invalidInput
                       ? QStringLiteral("notFlat")
                       : QStringLiteral("needsHelp"),
                   0);
            return;
        }
        const std::filesystem::path target(path.toStdString());
        const bool ok = dxf ? io::exportDxf(outline, target) : io::exportSvg(outline, target);
        finish(ok ? QString() : QStringLiteral("cannotWrite"), ok ? 1 : 0);
    });
    return true;
}

} // namespace fission::ui
