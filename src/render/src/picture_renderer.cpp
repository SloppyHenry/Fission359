// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/render/picture_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace fission::render {

PictureRenderer::~PictureRenderer() {
    if (m_busy) {
        m_rhi->finish(); // the answer is written into this object
    }
}

QSize PictureRenderer::possibleSize(const QSize& wanted) const {
    const int limit = m_rhi->resourceLimit(QRhi::TextureSizeMax);
    const int longer = std::max(wanted.width(), wanted.height());
    if (longer <= limit) {
        return wanted;
    }
    const double factor = static_cast<double>(limit) / longer;
    return {std::max(1, static_cast<int>(wanted.width() * factor)),
            std::max(1, static_cast<int>(wanted.height() * factor))};
}

bool PictureRenderer::prepareTarget(const QSize& size) {
    if (m_target && m_size == size) {
        return true;
    }
    constexpr int kSamples = 4;
    m_target.reset();
    m_texture.reset(
        m_rhi->newTexture(QRhiTexture::RGBA8, size, 1,
                          QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    m_samples.reset(
        m_rhi->newRenderBuffer(QRhiRenderBuffer::Color, size, kSamples, {}, QRhiTexture::RGBA8));
    m_depth.reset(m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, kSamples));
    if (!m_texture->create() || !m_samples->create() || !m_depth->create()) {
        return false;
    }
    QRhiColorAttachment color(m_samples.get());
    color.setResolveTexture(m_texture.get());
    QRhiTextureRenderTargetDescription description(color);
    description.setDepthStencilBuffer(m_depth.get());
    std::unique_ptr<QRhiTextureRenderTarget> target(m_rhi->newTextureRenderTarget(description));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
    target->setRenderPassDescriptor(pass.get());
    if (!target->create()) {
        return false;
    }
    if (!m_renderer) {
        m_renderer = std::make_unique<SceneRenderer>(m_rhi);
    }
    m_renderer->createPipelines(pass.get(), kSamples);
    m_target = std::move(target);
    m_pass = std::move(pass);
    m_size = size;
    return true;
}

bool PictureRenderer::draw(QRhiCommandBuffer* cb, const RenderScene& scene,
                           std::uint64_t sceneVersion, const std::optional<ClipPlane>& clip,
                           const std::shared_ptr<const CapSet>& caps,
                           const SceneRenderer::Frame& frame, const QSize& size, Done done) {
    if (m_busy || size.isEmpty() || !prepareTarget(size)) {
        return false;
    }
    m_renderer->setClipPlane(clip);
    m_renderer->setCaps(caps);
    if (m_sceneVersion != sceneVersion || !m_renderer->hasGeometry()) {
        m_renderer->upload(cb, scene, frame.palette);
        m_sceneVersion = sceneVersion;
    }
    m_renderer->draw(cb, m_target.get(), frame);

    m_busy = true;
    const bool upsideDown = m_rhi->isYUpInFramebuffer();
    m_result = {};
    m_result.completed = [this, upsideDown, done = std::move(done)] {
        m_busy = false;
        const QSize got = m_result.pixelSize;
        QImage picture;
        if (!got.isEmpty() && m_result.data.size() >= qsizetype{4} * got.width() * got.height()) {
            picture = QImage(got, QImage::Format_RGBA8888_Premultiplied);
            const auto row = static_cast<std::size_t>(4 * got.width());
            for (int y = 0; y < got.height() && !picture.isNull(); ++y) {
                const int from = upsideDown ? got.height() - 1 - y : y;
                std::memcpy(picture.scanLine(y),
                            m_result.data.constData() + static_cast<std::size_t>(from) * row, row);
            }
        }
        m_result.data.clear();
        done(std::move(picture));
    };
    QRhiResourceUpdateBatch* updates = m_rhi->nextResourceUpdateBatch();
    updates->readBackTexture({m_texture.get()}, &m_result);
    cb->resourceUpdate(updates);
    return true;
}

} // namespace fission::render
