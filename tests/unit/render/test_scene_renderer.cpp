// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The renderer keeps the buffers of every body and sends only what changed (AP-1.3b). The tests
// run on Qt's "null" graphics backend: nothing is drawn, but every upload is counted.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "fission/render/scene_renderer.h"

using namespace fission::render;

namespace {

std::shared_ptr<const fission::geo::TriangleMesh> triangle(float size) {
    auto mesh = std::make_shared<fission::geo::TriangleMesh>();
    mesh->positions = {{0, 0, 0}, {size, 0, 0}, {0, size, 0}};
    mesh->normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    mesh->indices = {0, 1, 2};
    mesh->faceIds = {1};
    return mesh;
}

RenderBody body(const std::string& id, std::uint64_t version, float size = 10.0F) {
    RenderBody result;
    result.id = id;
    result.meshVersion = version;
    result.mesh = triangle(size);
    return result;
}

struct Fixture {
    std::unique_ptr<QRhi> rhi;
    std::unique_ptr<SceneRenderer> renderer;

    Fixture() {
        QRhiNullInitParams params;
        rhi.reset(QRhi::create(QRhi::Null, &params));
        REQUIRE(rhi != nullptr);
        renderer = std::make_unique<SceneRenderer>(rhi.get());
    }

    SceneRenderer::UploadStats upload(const RenderScene& scene, const ViewPalette& palette = {}) {
        QRhiCommandBuffer* cb = nullptr;
        REQUIRE(rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
        renderer->upload(cb, scene, palette);
        rhi->endOffscreenFrame();
        return renderer->lastUploadStats();
    }
};

} // namespace

TEST_CASE("the net of an export is sent without sending its body again",
          "[render][scene-renderer][net]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1)};
    CHECK(f.upload(scene).netVertices == 0);
    scene.bodies[0].net = std::make_shared<const std::vector<fission::geo::Point3f>>(
        std::vector<fission::geo::Point3f>{{0, 0, 0}, {10, 0, 0}});
    CHECK(f.upload(scene).netVertices == 2);
    scene.bodies[0].netPale = true;
    CHECK(f.upload(scene).kept == 1);
    CHECK(f.upload(scene).netVertices == 2);
    // A body that is painted dark gets light lines, and dark ones again when it is light.
    CHECK(f.upload(scene).lightNets == 0);
    scene.bodies[0].color = QColor(20, 20, 24);
    CHECK(f.upload(scene).lightNets == 1);
    CHECK(f.upload(scene).netVertices == 2);
    scene.bodies[0].color = QColor(233, 234, 236);
    CHECK(f.upload(scene).lightNets == 0);
    scene.bodies[0].net.reset();
    CHECK(f.upload(scene).netVertices == 0);
    CHECK(f.upload(scene).uploaded == 0);
}

TEST_CASE("the frame of the build height shows only near it", "[render][scene-renderer][printer]") {
    Fixture f;
    RenderScene scene;
    scene.bed.sizeX = 200.0F;
    scene.bed.sizeY = 180.0F;
    scene.bed.height = 100.0F;
    const auto upTo = [&scene](float top, bool tool) {
        auto mesh = std::make_shared<fission::geo::TriangleMesh>(*triangle(10.0F));
        mesh->positions[2].z = top;
        RenderBody made = body("a", static_cast<std::uint64_t>(top) + 1);
        made.mesh = mesh;
        made.tool = tool;
        scene.bodies = {made};
    };
    CHECK_FALSE(f.upload(scene).heightFrame); // an empty bed
    upTo(80.0F, false);
    CHECK_FALSE(f.upload(scene).heightFrame);
    upTo(95.0F, false);
    CHECK(f.upload(scene).heightFrame); // close to it
    CHECK(f.upload(scene).heightFrame); // and also when nothing is sent anew
    upTo(130.0F, false);
    CHECK(f.upload(scene).heightFrame); // above it
    upTo(130.0F, true);
    CHECK_FALSE(f.upload(scene).heightFrame); // a hole may stick out
    upTo(20.0F, false);
    CHECK_FALSE(f.upload(scene).heightFrame); // gone again
    scene.bed.height = 0.0F;
    upTo(130.0F, false);
    CHECK_FALSE(f.upload(scene).heightFrame); // height not known
}

TEST_CASE("a heat map belongs to the very shape that was checked", "[render][heat]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 16), body("b", 32)};
    scene.bodies[0].shapeVersion = 1;
    scene.bodies[1].shapeVersion = 2;
    auto heat = std::make_shared<HeatSet>();
    heat->push_back({"a", 1, triangle(10.0F), {qRgb(179, 38, 30)}});
    CHECK(heatFits(*heat, scene));

    std::unique_ptr<QRhiTexture> picture(
        f.rhi->newTexture(QRhiTexture::RGBA8, QSize(64, 64), 1, QRhiTexture::RenderTarget));
    REQUIRE(picture->create());
    std::unique_ptr<QRhiRenderBuffer> depth(
        f.rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, QSize(64, 64)));
    REQUIRE(depth->create());
    QRhiTextureRenderTargetDescription description{QRhiColorAttachment(picture.get())};
    description.setDepthStencilBuffer(depth.get());
    std::unique_ptr<QRhiTextureRenderTarget> target(f.rhi->newTextureRenderTarget(description));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
    target->setRenderPassDescriptor(pass.get());
    REQUIRE(target->create());
    f.renderer->createPipelines(pass.get(), 1);
    f.upload(scene);
    const auto draw = [&](std::shared_ptr<const HeatSet> set) {
        QRhiCommandBuffer* cb = nullptr;
        REQUIRE(f.rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
        f.renderer->setHeat(std::move(set));
        SceneRenderer::Frame frame;
        frame.heatmap = true;
        f.renderer->draw(cb, target.get(), frame);
        f.rhi->endOffscreenFrame();
        return f.renderer->heatTriangleCount();
    };
    CHECK(draw(heat) == 1);
    // Colours that do not match the triangles are never drawn.
    auto wrong = std::make_shared<HeatSet>(*heat);
    wrong->front().colors.push_back(qRgb(0, 0, 0));
    CHECK(draw(wrong) == 0);
    CHECK(draw(nullptr) == 0);

    scene.bodies[0].shapeVersion = 3; // changed since
    CHECK_FALSE(heatFits(*heat, scene));
    scene.bodies.erase(scene.bodies.begin()); // hidden or gone
    CHECK_FALSE(heatFits(*heat, scene));
}

TEST_CASE("the frame of the build height has the size of the build volume", "[render][printer]") {
    BedSpec bed;
    bed.sizeX = 250.0F;
    bed.sizeY = 210.0F;
    bed.height = 220.0F;
    const std::vector<QVector3D> lines = buildHeightFrame(bed, 215.0F);
    REQUIRE_FALSE(lines.empty());
    REQUIRE(lines.size() % 2 == 0);
    QVector3D low = lines.front();
    QVector3D high = lines.front();
    for (const QVector3D& p : lines) {
        low = {std::min(low.x(), p.x()), std::min(low.y(), p.y()), std::min(low.z(), p.z())};
        high = {std::max(high.x(), p.x()), std::max(high.y(), p.y()), std::max(high.z(), p.z())};
        // Every point lies on an edge of the volume.
        const int onLimits = int(std::abs(std::abs(p.x()) - 125.0F) < 1e-3F) +
                             int(std::abs(std::abs(p.y()) - 105.0F) < 1e-3F) +
                             int(std::abs(p.z() - 220.0F) < 1e-3F);
        CHECK(onLimits >= 2);
    }
    CHECK((low - QVector3D(-125.0F, -105.0F, 0.0F)).length() < 1e-3F);
    CHECK((high - QVector3D(125.0F, 105.0F, 220.0F)).length() < 1e-3F);
    CHECK(buildHeightFrame(bed, 197.0F).empty()); // below nine tenths
}

TEST_CASE("only a changed body is sent again", "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1), body("b", 1), body("c", 1)};

    auto stats = f.upload(scene);
    CHECK(stats.uploaded == 3);
    CHECK(stats.kept == 0);
    CHECK(f.renderer->bodyTriangleCount() == 3);

    // the same scene again: nothing to send
    stats = f.upload(scene);
    CHECK(stats.uploaded == 0);
    CHECK(stats.kept == 3);

    // body "b" got a new tessellation
    scene.bodies[1] = body("b", 2, 20.0F);
    stats = f.upload(scene);
    CHECK(stats.uploaded == 1);
    CHECK(stats.kept == 2);
}

TEST_CASE("a new colour or a removed body is handled body by body", "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1), body("b", 1)};
    f.upload(scene);

    scene.bodies[0].color = QColor(200, 30, 30);
    auto stats = f.upload(scene);
    CHECK(stats.uploaded == 1);
    CHECK(stats.kept == 1);

    scene.bodies.pop_back();
    stats = f.upload(scene);
    CHECK(stats.uploaded == 0);
    CHECK(stats.kept == 1);
    CHECK(stats.removed == 1);
    CHECK(f.renderer->bodyTriangleCount() == 1);

    scene.bodies.clear();
    stats = f.upload(scene);
    CHECK(stats.removed == 1);
    CHECK(f.renderer->bodyTriangleCount() == 0);
}

TEST_CASE("a coloured face sends its body again, and only that one", "[render][facecolor]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1), body("b", 1)};
    f.upload(scene);
    CHECK(scene.bodies[0] == body("a", 1));
    scene.bodies[0].faceColors[1] = QColor(200, 30, 30);
    CHECK_FALSE(scene.bodies[0] == body("a", 1));
    auto stats = f.upload(scene);
    CHECK(stats.uploaded == 1);
    CHECK(stats.kept == 1);
    CHECK(f.upload(scene).uploaded == 0);
    scene.bodies[0].faceColors.clear();
    CHECK(f.upload(scene).uploaded == 1);
}

TEST_CASE("a new edge colour rebuilds the line buffers of all bodies", "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1), body("b", 1)};
    ViewPalette palette;
    f.upload(scene, palette);

    palette.edgeLine = QColor(255, 255, 255, 200);
    const auto stats = f.upload(scene, palette);
    CHECK(stats.uploaded == 2);
}

TEST_CASE("bodies without an id are told apart by their place", "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("", 1), body("", 1)};
    const auto stats = f.upload(scene);
    CHECK(stats.uploaded == 2);
    CHECK(f.renderer->bodyTriangleCount() == 2);
}

TEST_CASE("a frame with soft shadows runs through all passes and follows a resize",
          "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1)};
    scene.bodies[0].lithophane = true;

    for (const QSize size : {QSize(320, 200), QSize(640, 400)}) {
        std::unique_ptr<QRhiTexture> color(
            f.rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
        REQUIRE(color->create());
        std::unique_ptr<QRhiRenderBuffer> depth(
            f.rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
        REQUIRE(depth->create());
        QRhiTextureRenderTargetDescription description{QRhiColorAttachment(color.get())};
        description.setDepthStencilBuffer(depth.get());
        std::unique_ptr<QRhiTextureRenderTarget> target(f.rhi->newTextureRenderTarget(description));
        std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
        target->setRenderPassDescriptor(pass.get());
        REQUIRE(target->create());

        if (!f.renderer->hasPipelines()) {
            f.renderer->createPipelines(pass.get(), 1);
        }
        QRhiCommandBuffer* cb = nullptr;
        REQUIRE(f.rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
        f.renderer->upload(cb, scene, {});
        SceneRenderer::Frame frame;
        frame.projection.perspective(45.0F, float(size.width()) / float(size.height()), 1.0F,
                                     1000.0F);
        frame.view.lookAt({60, -80, 60}, {0, 0, 5}, {0, 0, 1});
        frame.ambientOcclusion = true;
        f.renderer->draw(cb, target.get(), frame);
        frame.againstLight = true; // the pass for lithophanes, with its own image of this size
        f.renderer->draw(cb, target.get(), frame);
        f.rhi->endOffscreenFrame();
    }
    SUCCEED();
}

TEST_CASE("a body that light shines through is sent again when that changes",
          "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1)};
    f.upload(scene);
    scene.bodies[0].lithophane = true;
    CHECK(f.upload(scene).uploaded == 1);
    CHECK(f.upload(scene).kept == 1);
}

TEST_CASE("handles are drawn twice: faint where a body hides them, full where they are seen",
          "[render][scene-renderer]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1)};
    const QSize size(320, 200);
    std::unique_ptr<QRhiTexture> color(
        f.rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
    REQUIRE(color->create());
    std::unique_ptr<QRhiRenderBuffer> depth(
        f.rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
    REQUIRE(depth->create());
    QRhiTextureRenderTargetDescription description{QRhiColorAttachment(color.get())};
    description.setDepthStencilBuffer(depth.get());
    std::unique_ptr<QRhiTextureRenderTarget> target(f.rhi->newTextureRenderTarget(description));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
    target->setRenderPassDescriptor(pass.get());
    REQUIRE(target->create());
    f.renderer->createPipelines(pass.get(), 1);

    SceneRenderer::Frame frame;
    frame.projection.perspective(45.0F, 1.6F, 1.0F, 1000.0F);
    frame.view.lookAt({60, -80, 60}, {0, 0, 5}, {0, 0, 1});
    const auto drawFrame = [&] {
        QRhiCommandBuffer* cb = nullptr;
        REQUIRE(f.rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
        f.renderer->upload(cb, scene, {});
        f.renderer->draw(cb, target.get(), frame);
        f.rhi->endOffscreenFrame();
    };
    drawFrame();
    CHECK(f.renderer->handleVertexCount() == 0); // no handles, nothing drawn for them

    frame.handles.lines.push_back({{0, 0, 0}, {10, 0, 0}, 1.5F, QColor(229, 83, 75)});
    frame.handles.dots.push_back({{5, 5, 0}, 7.0F, Qt::white, QColor(229, 83, 75), 2.0F, true});
    frame.handles.arrows.push_back({{5, 5, 0}, {1, 0, 0}, QColor(229, 83, 75), Qt::white});
    drawFrame();
    // One strip is two triangles; each half holds every shape once.
    CHECK(f.renderer->handleVertexCount() > 2 * 6);
    CHECK(f.renderer->handleVertexCount() % 2 == 0);
}

TEST_CASE("a frame with a section plane runs through all passes, on and off again",
          "[render][scene-renderer][section]") {
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1)};
    const QSize size(320, 200);
    std::unique_ptr<QRhiTexture> color(
        f.rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
    REQUIRE(color->create());
    std::unique_ptr<QRhiRenderBuffer> depth(
        f.rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1));
    REQUIRE(depth->create());
    QRhiTextureRenderTargetDescription description{QRhiColorAttachment(color.get())};
    description.setDepthStencilBuffer(depth.get());
    std::unique_ptr<QRhiTextureRenderTarget> target(f.rhi->newTextureRenderTarget(description));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
    target->setRenderPassDescriptor(pass.get());
    REQUIRE(target->create());
    f.renderer->createPipelines(pass.get(), 1);

    SceneRenderer::Frame frame;
    frame.projection.perspective(45.0F, 1.6F, 1.0F, 1000.0F);
    frame.view.lookAt({60, -80, 60}, {0, 0, 5}, {0, 0, 1});
    frame.ambientOcclusion = true;
    const auto drawFrame = [&] {
        QRhiCommandBuffer* cb = nullptr;
        REQUIRE(f.rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
        f.renderer->upload(cb, scene, {});
        f.renderer->draw(cb, target.get(), frame);
        f.rhi->endOffscreenFrame();
    };
    CHECK_FALSE(f.renderer->clipPlane().has_value());
    drawFrame();
    f.renderer->setClipPlane(ClipPlane{QVector3D(5, 0, 0), QVector3D(1, 0, 0)});
    CHECK(f.renderer->clipPlane().has_value());
    drawFrame();
    f.renderer->setClipPlane(ClipPlane{QVector3D(2, 0, 0), QVector3D(-1, 0, 0)});
    drawFrame();
    f.renderer->setClipPlane(std::nullopt);
    CHECK_FALSE(f.renderer->clipPlane().has_value());
    drawFrame();
}

TEST_CASE("a new material sends its body again, and only that one", "[render][filament]") {
    using fission::core::FilamentMaterial;
    Fixture f;
    RenderScene scene;
    scene.bodies = {body("a", 1), body("b", 1)};
    f.upload(scene);
    scene.bodies[1].material = FilamentMaterial::clear;
    CHECK(f.upload(scene).uploaded == 1);
    CHECK(f.upload(scene).uploaded == 0);
    // A face of the clear body printed with another filament.
    scene.bodies[1].faceColors[1] = QColor(1, 2, 3);
    CHECK(f.upload(scene).uploaded == 1);
    scene.bodies[1].faceMaterials[1] = FilamentMaterial::silk;
    CHECK(f.upload(scene).uploaded == 1);
    scene.bodies[0].material = FilamentMaterial::wood;
    CHECK(f.upload(scene).kept == 1);
}
