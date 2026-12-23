// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/share_controller.h"

#include <QBuffer>
#include <QMetaObject>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>
#include <numbers>
#include <utility>

#include "fission/io/gif.h"
#include "fission/ui/viewport_3d.h"

namespace fission::ui {

namespace {

constexpr int kLongestEdge = 8192;
constexpr double kMostPixels = 16.0e6; // about 500 MB on the graphics card while it is drawn
constexpr std::array kTurntableEdges = {540, 432, 324, 240};
constexpr double kDrawingShare = 0.6; // of the progress; the rest is for making the file
constexpr float kMargin = 1.06F;
const QColor kNeutral{0xEC, 0xEE, 0xF1}; // the same in the light and the dark design

// The points of the parts that matter for how far away the camera has to be: for each height and
// direction the one farthest from the axis of the turn.
std::vector<QVector3D> outerPoints(const render::RenderScene& parts, const QVector3D& low,
                                   const QVector3D& high) {
    constexpr int kLevels = 64;
    constexpr int kDirections = 120;
    const QVector3D middle = 0.5F * (low + high);
    const float height = std::max(high.z() - low.z(), 1e-3F);
    std::vector<float> reach(static_cast<std::size_t>(kLevels) * kDirections, -1.0F);
    std::vector<QVector3D> points(reach.size());
    for (const render::RenderBody& body : parts.bodies) {
        for (const geo::Point3f& p : body.geometry().positions) {
            const QVector3D from(p.x - middle.x(), p.y - middle.y(), 0.0F);
            const float turn = std::atan2(from.y(), from.x()) / (2.0F * std::numbers::pi_v<float>);
            const int level =
                std::clamp(static_cast<int>((p.z - low.z()) / height * static_cast<float>(kLevels)),
                           0, kLevels - 1);
            const int direction =
                std::clamp(static_cast<int>((turn + 0.5F) * kDirections), 0, kDirections - 1);
            const auto at = static_cast<std::size_t>(level * kDirections + direction);
            if (from.lengthSquared() > reach[at]) {
                reach[at] = from.lengthSquared();
                points[at] = {p.x, p.y, p.z};
            }
        }
    }
    std::vector<QVector3D> found;
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (reach[i] >= 0.0F) {
            found.push_back(points[i]);
        }
    }
    return found;
}

QSize sizeOfWidth(const Viewport3D& view, int width) {
    return ShareController::pictureSizeFor({view.width(), view.height()},
                                           std::max(1, width) / std::max(1.0, view.width()));
}

std::optional<std::vector<std::uint8_t>> pngOf(const QImage& picture) {
    QByteArray data;
    QBuffer buffer(&data);
    if (!buffer.open(QIODevice::WriteOnly) || !picture.save(&buffer, "PNG")) {
        return std::nullopt;
    }
    return std::vector<std::uint8_t>(data.begin(), data.end());
}

} // namespace

ShareController::ShareController(QObject* parent)
    : QObject(parent), m_cancel(std::make_shared<std::atomic<bool>>(false)) {
    m_pool.setMaxThreadCount(1);
}

ShareController::~ShareController() {
    m_cancel->store(true);
    m_pool.waitForDone();
}

void ShareController::attach(Viewport3D* viewport) {
    m_viewport = viewport;
}

QSize ShareController::pictureSizeFor(const QSizeF& view, double factor) {
    const double wide = std::max(1.0, view.width()) * factor;
    const double high = std::max(1.0, view.height()) * factor;
    const double shrink = std::min(
        {1.0, kLongestEdge / std::max(wide, high), std::sqrt(kMostPixels / (wide * high))});
    return {std::max(1, static_cast<int>(std::lround(wide * shrink))),
            std::max(1, static_cast<int>(std::lround(high * shrink)))};
}

QVariantMap ShareController::pictureSize(int factor) const {
    const QSize size =
        m_viewport ? pictureSizeFor({m_viewport->width(), m_viewport->height()}, factor) : QSize();
    return {{QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()}};
}

std::shared_ptr<const render::RenderScene>
ShareController::partsOf(const std::shared_ptr<const render::RenderScene>& shown) {
    auto parts = std::make_shared<render::RenderScene>();
    if (!shown) {
        return parts;
    }
    parts->bed = shown->bed;
    for (const render::RenderBody& body : shown->bodies) {
        if (body.tool || body.geometry().positions.empty()) {
            continue;
        }
        parts->bodies.push_back(body);
        parts->bodies.back().color.setAlpha(255);
        parts->bodies.back().net.reset(); // the triangles of an export are a sign of the view
    }
    return parts;
}

std::vector<render::OrbitCamera> ShareController::camerasRound(const render::RenderScene& parts,
                                                               const render::OrbitCamera& now,
                                                               const QSize& size, int count) {
    constexpr float kFar = std::numeric_limits<float>::max();
    QVector3D low(kFar, kFar, kFar);
    QVector3D high(-kFar, -kFar, -kFar);
    for (const render::RenderBody& body : parts.bodies) {
        for (const geo::Point3f& p : body.geometry().positions) {
            low = {std::min(low.x(), p.x), std::min(low.y(), p.y), std::min(low.z(), p.z)};
            high = {std::max(high.x(), p.x), std::max(high.y(), p.y), std::max(high.z(), p.z)};
        }
    }
    if (low.x() > high.x()) {
        return {};
    }
    const std::vector<QVector3D> points = outerPoints(parts, low, high);
    render::OrbitCamera camera = now;
    camera.setViewportSize(size);
    camera.frame(low, high); // the middle, and how deep the picture has to be
    const float tanHigh =
        std::tan(render::OrbitCamera::kFieldOfViewDegrees * std::numbers::pi_v<float> / 360.0F);
    const float tanWide =
        tanHigh * static_cast<float>(size.width()) / static_cast<float>(size.height());

    std::vector<render::OrbitCamera> cameras;
    float distance = 1.0F;
    if (count == 1) {
        // The middle of the box is not the middle of what is seen: near parts look larger. A few
        // rounds are enough, each one starts from a better place.
        for (int round = 0; round < 6; ++round) {
            const QMatrix4x4 view = camera.view();
            const float middleDepth = camera.pose().distance;
            QVector3D lowest(kFar, kFar, 0.0F);
            QVector3D highest(-kFar, -kFar, 0.0F);
            for (const QVector3D& point : points) {
                const QVector3D seen = view.map(point);
                const float scale =
                    camera.orthographic() ? 1.0F : middleDepth / std::max(-seen.z(), 1e-3F);
                lowest = {std::min(lowest.x(), seen.x() * scale),
                          std::min(lowest.y(), seen.y() * scale), 0.0F};
                highest = {std::max(highest.x(), seen.x() * scale),
                           std::max(highest.y(), seen.y() * scale), 0.0F};
            }
            render::CameraPose pose = camera.pose();
            pose.target += view.inverted().mapVector(0.5F * (lowest + highest));
            camera.setPose(pose);
        }
    }
    for (int i = 0; i < count; ++i) {
        render::CameraPose pose = camera.pose();
        pose.yaw = now.pose().yaw + 360.0F * static_cast<float>(i) / static_cast<float>(count);
        if (count > 1) { // from above or below a turn shows little
            pose.pitch = std::clamp(pose.pitch, 12.0F, 50.0F);
        }
        camera.setPose(pose);
        cameras.push_back(camera);
        const QMatrix4x4 view = camera.view();
        for (const QVector3D& point : points) {
            const QVector3D seen = view.map(point);
            const float needed =
                std::max(std::abs(seen.x()) / tanWide, std::abs(seen.y()) / tanHigh);
            // What is nearer than the middle looks larger, but not without perspective.
            const float nearer = camera.orthographic() ? 0.0F : seen.z() + pose.distance;
            distance = std::max(distance, needed * kMargin + nearer);
        }
    }
    for (render::OrbitCamera& each : cameras) {
        render::CameraPose pose = each.pose();
        pose.distance = distance;
        each.setPose(pose);
    }
    return cameras;
}

bool ShareController::savePicture(const QUrl& file, int factor, bool transparent) {
    const QSize size =
        m_viewport ? pictureSizeFor({m_viewport->width(), m_viewport->height()}, factor) : QSize();
    return start(file, QStringLiteral(".png"), 1, size,
                 transparent ? std::nullopt : std::optional(kNeutral));
}

QVariantMap ShareController::pictureSizeOfWidth(int width) const {
    const QSize size = m_viewport ? sizeOfWidth(*m_viewport, width) : QSize();
    return {{QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()}};
}

bool ShareController::savePictureOfWidth(const QUrl& file, int width, bool transparent) {
    return start(file, QStringLiteral(".png"), 1,
                 m_viewport ? sizeOfWidth(*m_viewport, width) : QSize(),
                 transparent ? std::nullopt : std::optional(kNeutral));
}

bool ShareController::saveTurntable(const QUrl& file) {
    return start(file, QStringLiteral(".gif"), kTurntablePictures,
                 {kTurntableEdges.front(), kTurntableEdges.front()}, kNeutral);
}

bool ShareController::start(const QUrl& file, const QString& ending, int count, const QSize& size,
                            std::optional<QColor> background) {
    if (m_busy) {
        return false;
    }
    m_path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    if (!m_path.endsWith(ending, Qt::CaseInsensitive)) {
        m_path += ending;
    }
    const auto parts = partsOf(m_viewport ? m_viewport->shownScene() : nullptr);
    if (parts->bodies.empty()) {
        emit finished(QStringLiteral("nothing"), m_path, 0, 0, 0.0);
        return false;
    }
    Viewport3D::PictureJob job;
    job.scene = parts;
    for (const render::OrbitCamera& camera :
         camerasRound(*parts, m_viewport->camera(), size, count)) {
        job.shots.push_back({camera.view(), camera.projection(static_cast<float>(size.width()) /
                                                              static_cast<float>(size.height()))});
    }
    job.size = size;
    job.background = background;
    job.clip = m_viewport->clipPlane();
    job.caps = m_viewport->caps();
    job.done = [self = QPointer(this)](int index, const QImage& picture) {
        if (self) {
            self->take(index, picture);
        }
    };
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_pictures.clear();
    m_expected = count;
    m_busy = true;
    setProgress(0.0);
    emit busyChanged();
    m_viewport->startPictures(std::move(job));
    return true;
}

void ShareController::take(int index, const QImage& picture) {
    if (!m_busy || index != static_cast<int>(m_pictures.size())) {
        return;
    }
    if (picture.isNull()) {
        end(QStringLiteral("cannotDraw"));
        return;
    }
    m_pictures.push_back(picture);
    setProgress(kDrawingShare * static_cast<double>(m_pictures.size()) / m_expected);
    if (static_cast<int>(m_pictures.size()) == m_expected) {
        write();
    }
}

void ShareController::write() {
    m_pool.start([this, pictures = std::exchange(m_pictures, {}), path = m_path,
                  cancelled = m_cancel] {
        const auto report = [this, cancelled](double part) {
            QMetaObject::invokeMethod(
                this,
                [this, cancelled, part] {
                    if (cancelled == m_cancel && !cancelled->load()) {
                        setProgress(kDrawingShare + (1.0 - kDrawingShare) * part);
                    }
                },
                Qt::QueuedConnection);
            return !cancelled->load();
        };
        QSize size = pictures.front().size();
        const auto bytes = pictures.size() == 1
                               ? pngOf(pictures.front())
                               : turntableFile(pictures, kTurntableMaxBytes, &size, report);
        const bool written = bytes && !cancelled->load() &&
                             io::writeBytes(std::filesystem::path(path.toStdU16String()), *bytes);
        const double length = bytes ? static_cast<double>(bytes->size()) : 0.0;
        QMetaObject::invokeMethod(
            this,
            [this, cancelled, written, size, length] {
                if (cancelled == m_cancel && m_busy) { // else it was cancelled and has ended
                    end(written ? QString() : QStringLiteral("cannotWrite"), size, length);
                }
            },
            Qt::QueuedConnection);
    });
}

std::optional<std::vector<std::uint8_t>>
ShareController::turntableFile(const std::vector<QImage>& pictures, qsizetype maxBytes, QSize* size,
                               const std::function<bool(double)>& progress) {
    std::optional<std::vector<std::uint8_t>> file;
    for (const int edge : kTurntableEdges) {
        std::vector<io::RgbPicture> small;
        QSize now;
        for (const QImage& picture : pictures) {
            QImage image =
                picture.width() > edge || picture.height() > edge
                    ? picture.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                    : picture;
            image = image.convertToFormat(QImage::Format_RGB888);
            now = image.size();
            io::RgbPicture pixels;
            pixels.reserve(static_cast<std::size_t>(3 * now.width() * now.height()));
            for (int y = 0; y < now.height(); ++y) {
                const uchar* line = image.constScanLine(y);
                pixels.insert(pixels.end(), line, line + 3 * now.width());
            }
            small.push_back(std::move(pixels));
        }
        file = io::encodeGif(small, now.width(), now.height(), kTurntableDelay, progress);
        if (size != nullptr) {
            *size = now;
        }
        if (!file || static_cast<qsizetype>(file->size()) <= maxBytes) {
            break;
        }
    }
    return file; // the smallest size is kept even if it is a little too large
}

void ShareController::cancel() {
    if (!m_busy) {
        return;
    }
    m_cancel->store(true);
    if (m_viewport) {
        m_viewport->cancelPictures();
    }
    end(QStringLiteral("cancelled"));
}

void ShareController::end(const QString& code, const QSize& size, double bytes) {
    m_pictures.clear();
    m_busy = false;
    emit busyChanged();
    emit finished(code, m_path, size.width(), size.height(), bytes);
}

void ShareController::setProgress(double value) {
    if (m_progress != value) {
        m_progress = value;
        emit progressChanged();
    }
}

} // namespace fission::ui
