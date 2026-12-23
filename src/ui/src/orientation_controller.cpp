// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/orientation_controller.h"

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QImage>
#include <QLoggingCategory>
#include <QMetaObject>

#include <algorithm>
#include <exception>
#include <utility>

#include "fission/io/export.h"
#include "fission/ui/document_model.h"
#include "fission/ui/shape_previews.h"
#include "fission/ui/viewport_3d.h"

namespace fission::ui {

namespace {

const char* reasonName(analysis::OrientationReason reason) {
    switch (reason) {
    case analysis::OrientationReason::lessOverhang:
        return "lessOverhang";
    case analysis::OrientationReason::bigBase:
        return "bigBase";
    case analysis::OrientationReason::stronger:
        return "stronger";
    case analysis::OrientationReason::lower:
        return "lower";
    }
    return "";
}

// Small pictures: two pixels for one on the card (sharp on a dense screen).
constexpr QSize kPictureSize{176, 132};

QString asUrl(const QImage& picture) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

QVariantMap describe(const analysis::OrientationCandidate& c) {
    QVariantMap m;
    QVariantList reasons;
    for (const auto reason : c.reasons) {
        reasons.push_back(QString::fromLatin1(reasonName(reason)));
    }
    m.insert(QStringLiteral("reasons"), reasons);
    m.insert(QStringLiteral("overhang"), c.overhangShare * 100.0);
    m.insert(QStringLiteral("height"), c.height);
    m.insert(QStringLiteral("base"), c.baseArea);
    m.insert(QStringLiteral("loadAcross"), c.loadAcross);
    return m;
}

} // namespace

OrientationController::OrientationController(DocumentModel* model,
                                             std::shared_ptr<const geo::GeometryKernel> kernel,
                                             QObject* parent)
    : QObject(parent), m_model(model), m_kernel(std::move(kernel)) {
    m_pool.setMaxThreadCount(1);
    if (m_model != nullptr) {
        connect(m_model, &DocumentModel::documentReplaced, this, [this] {
            m_cancel.request_stop();
            ++m_generation;
            m_running = false;
            m_load.reset();
            m_chosen.clear();
            m_better.clear();
            m_suggestions.clear();
            m_current.clear();
            m_body.clear();
            emit loadChanged();
            emit resultChanged();
            emit stateChanged();
        });
        // Bodies changed (also by `apply`): look again so that the cards are true.
        connect(m_model, &DocumentModel::sceneReady, this, [this] {
            followLoad();
            if (m_enabled) {
                run(m_chosen);
            }
        });
    }
}

void OrientationController::attach(Viewport3D* viewport) {
    m_viewport = viewport;
}

OrientationController::~OrientationController() {
    m_cancel.request_stop();
    m_pool.waitForDone();
}

QString OrientationController::state() const {
    return m_running          ? QStringLiteral("checking")
           : m_body.isEmpty() ? QStringLiteral("idle")
                              : QStringLiteral("done");
}

void OrientationController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    if (enabled) {
        run(m_chosen);
    } else {
        m_cancel.request_stop();
    }
    emit enabledChanged();
}

void OrientationController::run(const QString& bodyId) {
    if (m_model == nullptr || m_kernel == nullptr) {
        return;
    }
    m_chosen = bodyId;
    const auto bodies =
        m_model->exportBodies(bodyId.isEmpty() ? QStringList{} : QStringList{bodyId});
    if (bodies.empty()) {
        m_cancel.request_stop();
        ++m_generation;
        m_running = false;
        m_body.clear();
        m_better.clear();
        m_suggestions.clear();
        m_current.clear();
        emit resultChanged();
        emit stateChanged();
        emit nothingToTurn();
        return;
    }
    const DocumentModel::ExportBody& chosen = bodies.front();
    const QString id = QString::fromStdString(chosen.id.value);
    analysis::OrientationOptions options;
    if (m_load && m_load->body != id) { // it hangs on another body
        m_load.reset();
        emit loadChanged();
    }
    if (m_load) {
        options.load = m_load->out;
        options.loadAt = m_load->at;
    }

    m_cancel.request_stop();
    m_cancel = core::CancelSource();
    const core::CancelToken token = m_cancel.token();
    const std::uint64_t generation = ++m_generation;
    const bool wasRunning = m_running;
    m_running = true;
    m_body = id;
    if (!wasRunning) {
        emit stateChanged();
    }
    QPointer<OrientationController> self(this);
    auto kernel = m_kernel;
    m_pool.start([self, generation, token, kernel, options, body = chosen] {
        std::shared_ptr<Result> result = std::make_shared<Result>();
        try {
            const geo::TriangleMesh mesh =
                body.triangles(*kernel, io::exportTessellation(io::ExportQuality::normal));
            const auto all = analysis::suggestOrientations(mesh, options, token);
            if (!all) {
                return; // stopped: a newer run took over
            }
            for (const auto& c : *all) {
                if (c.isCurrent) {
                    result->current = c;
                }
            }
            result->any = !all->empty();
            for (const auto& c : *all) {
                if (!c.isCurrent && !c.reasons.empty() && c.score > result->current.score + 0.05 &&
                    result->better.size() < 3) {
                    result->better.push_back(c);
                }
            }
            const QColor color(body.color.red, body.color.green, body.color.blue);
            for (const auto& c : result->better) {
                if (token.stop_requested()) {
                    return;
                }
                result->pictures.push_back(
                    asUrl(drawOnBedPicture(mesh, c.rotation, color, kPictureSize)));
            }
        } catch (const std::exception& error) {
            qWarning("print orientation: %s", error.what());
        }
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

void OrientationController::finished(std::uint64_t generation,
                                     std::shared_ptr<const Result> result) {
    if (generation != m_generation) {
        return;
    }
    m_running = false;
    m_better = result->better;
    m_suggestions.clear();
    for (std::size_t i = 0; i < m_better.size(); ++i) {
        QVariantMap entry = describe(m_better[i]);
        entry.insert(QStringLiteral("picture"),
                     i < result->pictures.size() ? result->pictures[i] : QString());
        m_suggestions.push_back(entry);
    }
    m_current = result->any ? describe(result->current) : QVariantMap{};
    emit resultChanged();
    emit stateChanged();
}

bool OrientationController::apply(int index) {
    if (m_model == nullptr || index < 0 || index >= static_cast<int>(m_better.size())) {
        return false;
    }
    const auto& c = m_better[static_cast<std::size_t>(index)];
    const bool done = m_model->orientBody(m_body, c.rotation, c.down, c.lift);
    if (m_cannotTurn == done) {
        m_cannotTurn = !done;
        emit resultChanged();
    }
    return done;
}

QVariantMap OrientationController::load() const {
    QVariantMap arrow{{QStringLiteral("valid"), m_load.has_value()}};
    if (m_load) {
        const double way = m_load->inwards ? -1.0 : 1.0;
        arrow.insert(QStringLiteral("outwards"), !m_load->inwards);
        arrow.insert(QStringLiteral("x"), m_load->at[0]);
        arrow.insert(QStringLiteral("y"), m_load->at[1]);
        arrow.insert(QStringLiteral("z"), m_load->at[2]);
        arrow.insert(QStringLiteral("dx"), way * m_load->out[0]);
        arrow.insert(QStringLiteral("dy"), way * m_load->out[1]);
        arrow.insert(QStringLiteral("dz"), way * m_load->out[2]);
    }
    return arrow;
}

bool OrientationController::setLoadFromFace(const QString& bodyId, int face) {
    // Only a flat face has one direction.
    if (m_model == nullptr || m_model->isFreeForm(bodyId) || !m_model->faceIsFlat(bodyId, face)) {
        return false;
    }
    const QString name = m_model->faceNameOf(bodyId, face);
    if (name.isEmpty()) {
        return false;
    }
    m_load = Load{bodyId, name, false, {}, {}};
    followLoad();
    if (!m_load) {
        return false;
    }
    emit loadChanged();
    run(bodyId);
    return true;
}

void OrientationController::followLoad() {
    if (!m_load) {
        return;
    }
    const int face = m_model != nullptr ? m_model->faceNumberOf(m_load->body, m_load->face) : 0;
    const QVariantMap anchor = face > 0 && m_model->faceIsFlat(m_load->body, face)
                                   ? m_model->faceAnchor(m_load->body, face)
                                   : QVariantMap{};
    if (!anchor.value(QStringLiteral("valid")).toBool()) {
        m_load.reset();
        emit loadChanged();
        return;
    }
    const auto number = [&anchor](const char* name) {
        return anchor.value(QString::fromLatin1(name)).toDouble();
    };
    const std::array<double, 3> at{number("x"), number("y"), number("z")};
    const std::array<double, 3> out{number("dx"), number("dy"), number("dz")};
    if (at != m_load->at || out != m_load->out) {
        m_load->at = at;
        m_load->out = out;
        emit loadChanged();
    }
}

void OrientationController::flipLoad() {
    if (m_load) {
        m_load->inwards = !m_load->inwards;
        emit loadChanged();
    }
}

void OrientationController::clearLoad() {
    if (m_load) {
        m_load.reset();
        emit loadChanged();
        run(m_chosen);
    }
}

bool OrientationController::waitUntilIdle(int milliseconds) {
    const QDeadlineTimer deadline(milliseconds, Qt::PreciseTimer);
    while (m_running && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return !m_running;
}

} // namespace fission::ui
