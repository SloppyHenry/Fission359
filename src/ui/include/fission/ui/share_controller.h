// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "fission/render/camera.h"
#include "fission/render/scene.h"

namespace fission::ui {

class Viewport3D;

/// Pictures and a turntable of the visible bodies for sharing (AP-5.5): saved as a file, nothing
/// is sent anywhere. They show the parts as the camera stands, without bed, handles and holes,
/// filling the picture. The graphics card draws one picture per frame of the view and the files
/// are made in the background; `progress` follows and `cancel` stops it (rule 9).
class ShareController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) ///< 0 to 1

public:
    static constexpr int kTurntablePictures = 30;
    static constexpr int kTurntableDelay = 10; ///< 1/100 s per picture: one turn in 3 s
    static constexpr qsizetype kTurntableMaxBytes = 5'000'000;

    explicit ShareController(QObject* parent = nullptr);
    ~ShareController() override;

    void attach(Viewport3D* viewport);

    bool busy() const noexcept { return m_busy; }
    double progress() const noexcept { return m_progress; }

    /// The size of a picture `factor` times as large as the view, as { width, height } in pixels.
    /// Very large ones are made smaller with the same proportions.
    Q_INVOKABLE QVariantMap pictureSize(int factor) const;
    /// Saves a PNG picture. False when it did not start; `finished` then says why.
    Q_INVOKABLE bool savePicture(const QUrl& file, int factor, bool transparent);
    /// The same with the width in pixels instead (AP-3.8); the height follows from the view.
    Q_INVOKABLE QVariantMap pictureSizeOfWidth(int width) const;
    Q_INVOKABLE bool savePictureOfWidth(const QUrl& file, int width, bool transparent);
    /// Saves an animated GIF of one turn, at most 5 MB (made smaller until it fits).
    Q_INVOKABLE bool saveTurntable(const QUrl& file);
    Q_INVOKABLE void cancel();

    // --- parts of the work, for the tests ---
    static QSize pictureSizeFor(const QSizeF& view, double factor);
    /// The parts only: no holes and previews, and solid even while a sketch makes them pale.
    static std::shared_ptr<const render::RenderScene>
    partsOf(const std::shared_ptr<const render::RenderScene>& shown);
    /// Cameras round the parts, `count` of them on one full turn, starting where `now` stands and
    /// so far away that every part is inside the picture in all of them. A single one is also
    /// moved sideways until the parts are in the middle of the picture.
    static std::vector<render::OrbitCamera> camerasRound(const render::RenderScene& parts,
                                                         const render::OrbitCamera& now,
                                                         const QSize& size, int count);
    /// The turntable as a file; `edges` are the sizes to try. Nothing when `progress` cancels.
    static std::optional<std::vector<std::uint8_t>>
    turntableFile(const std::vector<QImage>& pictures, qsizetype maxBytes, QSize* size,
                  const std::function<bool(double)>& progress);

signals:
    void busyChanged();
    void progressChanged();
    /// `code`: "" (saved) | "cancelled" | "nothing" (no visible body) | "cannotDraw" (the graphics
    /// card has not enough memory) | "cannotWrite".
    void finished(const QString& code, const QString& path, int width, int height, double bytes);

private:
    bool start(const QUrl& file, const QString& ending, int count, const QSize& size,
               std::optional<QColor> background);
    void take(int index, const QImage& picture);
    void write();
    void end(const QString& code, const QSize& size = {}, double bytes = 0.0);
    void setProgress(double value);

    QPointer<Viewport3D> m_viewport;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::vector<QImage> m_pictures;
    int m_expected = 0;
    QString m_path;
    bool m_busy = false;
    double m_progress = 0.0;
};

} // namespace fission::ui
