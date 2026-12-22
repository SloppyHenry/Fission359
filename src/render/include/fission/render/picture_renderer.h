// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QImage>
#include <QSize>

#include <functional>
#include <memory>

#include "fission/render/scene_renderer.h"

#include <rhi/qrhi.h>

namespace fission::render {

/// Draws a scene into a picture of any size that is not on the screen (AP-5.5): the pictures and
/// the turntable for sharing. Has its own renderer, so the view itself is not touched.
class PictureRenderer {
public:
    explicit PictureRenderer(QRhi* rhi) : m_rhi(rhi) {}
    ~PictureRenderer();
    PictureRenderer(const PictureRenderer&) = delete;
    PictureRenderer& operator=(const PictureRenderer&) = delete;

    /// The largest size with these proportions that this graphics card draws.
    QSize possibleSize(const QSize& wanted) const;

    using Done = std::function<void(QImage picture)>;
    /// Draws the picture; `done` gets it once the graphics card has finished, at the end of this
    /// frame or of a later one. The background is transparent if the frame says so. Returns false
    /// (and never calls `done`) while the last picture is on its way or when there is not enough
    /// memory. `sceneVersion` tells whether the scene must be sent again.
    bool draw(QRhiCommandBuffer* cb, const RenderScene& scene, std::uint64_t sceneVersion,
              const std::optional<ClipPlane>& clip, const std::shared_ptr<const CapSet>& caps,
              const SceneRenderer::Frame& frame, const QSize& size, Done done);
    bool busy() const { return m_busy; }

private:
    bool prepareTarget(const QSize& size);

    QRhi* m_rhi;
    std::unique_ptr<QRhiTexture> m_texture;
    std::unique_ptr<QRhiRenderBuffer> m_samples;
    std::unique_ptr<QRhiRenderBuffer> m_depth;
    std::unique_ptr<QRhiTextureRenderTarget> m_target;
    std::unique_ptr<QRhiRenderPassDescriptor> m_pass;
    std::unique_ptr<SceneRenderer> m_renderer;
    std::uint64_t m_sceneVersion = 0;
    QSize m_size;
    QRhiReadbackResult m_result;
    bool m_busy = false;
};

} // namespace fission::render
