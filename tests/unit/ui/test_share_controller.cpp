// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Pictures and the turntable for sharing (AP-5.5): everything but the graphics card, which the
// window test app_share covers.

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QImage>

#include <algorithm>
#include <cmath>
#include <memory>

#include "fission/geo/occt/kernel.h"
#include "fission/ui/document_model.h"
#include "fission/ui/share_controller.h"
#include "fission/ui/viewport_3d.h"

using fission::core::FilamentMaterial;
using fission::ui::DocumentModel;
using fission::ui::ShareController;
using fission::ui::Viewport3D;

namespace {

QCoreApplication& application() {
    static int argc = 1;
    static char name[] = "fission_unit_tests";
    static char* argv[] = {name, nullptr};
    static QCoreApplication app(argc, argv);
    return app;
}

struct World {
    std::shared_ptr<const fission::geo::GeometryKernel> kernel = fission::geo::occt::makeKernel();
    DocumentModel model{kernel};
    Viewport3D viewport;
    ShareController share;

    World() {
        application();
        model.addDemoBox(); // 20 x 20 x 20 mm
        model.waitForCalculation();
        viewport.setScene(model.scene());
        share.attach(&viewport);
    }
};

} // namespace

TEST_CASE("share: the size of a picture has its limits", "[share]") {
    CHECK(ShareController::pictureSizeFor({900, 600}, 2) == QSize(1800, 1200));
    CHECK(ShareController::pictureSizeFor({900, 600}, 4) == QSize(3600, 2400));
    const QSize large = ShareController::pictureSizeFor({2560, 1440}, 4);
    CHECK(double{1.0} * large.width() * large.height() < 16.1e6);
    CHECK(std::abs(static_cast<double>(large.width()) / large.height() - 16.0 / 9.0) < 0.01);
    CHECK(ShareController::pictureSizeFor({9000, 10}, 1).width() == 8192);
}

TEST_CASE("share: a picture of a typed width has the proportions of the view", "[share]") {
    World w;
    w.viewport.setSize({900, 600});
    const double view = w.viewport.height() / w.viewport.width();
    for (const int width : {64, 1000, 1920, 3001}) {
        const QVariantMap size = w.share.pictureSizeOfWidth(width);
        CHECK(size[QStringLiteral("width")].toInt() == width);
        CHECK(std::abs(size[QStringLiteral("height")].toInt() - width * view) <= 0.5);
    }
    // Too large for a graphics card: said before, by a smaller number.
    CHECK(w.share.pictureSizeOfWidth(8192)[QStringLiteral("width")].toInt() < 8192);
}

TEST_CASE("share: only parts are in the picture, and solid ones", "[share]") {
    World w;
    auto scene = std::make_shared<fission::render::RenderScene>(*w.model.scene());
    REQUIRE(scene->bodies.size() == 1);
    scene->bodies.push_back(scene->bodies[0]);
    scene->bodies[1].tool = true;
    scene->bodies[0].color.setAlpha(90);
    const auto parts = ShareController::partsOf(scene);
    REQUIRE(parts->bodies.size() == 1);
    CHECK(parts->bodies[0].color.alpha() == 255);
    CHECK(ShareController::partsOf(nullptr)->bodies.empty());
}

TEST_CASE("share: the parts fill the picture and never leave it", "[share]") {
    World w;
    const auto parts = ShareController::partsOf(w.model.scene());
    for (const bool orthographic : {false, true}) {
        for (const float pitch : {5.0F, 36.0F, 88.0F}) {
            fission::render::OrbitCamera now;
            now.setOrthographic(orthographic);
            now.setPose({{500.0F, 0.0F, 0.0F}, 900.0F, 25.0F, pitch});
            for (const int count : {1, 30}) {
                const QSize size = count == 1 ? QSize(1600, 900) : QSize(540, 540);
                const auto cameras = ShareController::camerasRound(*parts, now, size, count);
                REQUIRE(static_cast<int>(cameras.size()) == count);
                CHECK(std::abs(cameras[0].pose().yaw - 25.0F) < 0.01F); // from where one looks
                double reach = 0.0;
                QVector3D low(9.0F, 9.0F, 9.0F);
                QVector3D high(-9.0F, -9.0F, -9.0F);
                for (const auto& camera : cameras) {
                    CHECK(camera.pose().distance == cameras[0].pose().distance);
                    const QMatrix4x4 all = camera.projection(static_cast<float>(size.width()) /
                                                             static_cast<float>(size.height())) *
                                           camera.view();
                    for (const auto& p : parts->bodies[0].geometry().positions) {
                        const QVector3D at = all.map(QVector3D(p.x, p.y, p.z));
                        reach =
                            std::max({reach, double{std::abs(at.x())}, double{std::abs(at.y())}});
                        CHECK(std::abs(at.z()) <= 1.0F);
                        low = {std::min(low.x(), at.x()), std::min(low.y(), at.y()), 0.0F};
                        high = {std::max(high.x(), at.x()), std::max(high.y(), at.y()), 0.0F};
                    }
                }
                if (count == 1) { // in the middle
                    CHECK(std::abs(low.x() + high.x()) < 0.06F);
                    CHECK(std::abs(low.y() + high.y()) < 0.06F);
                }
                CHECK(reach < 0.99);
                CHECK(reach > 0.8);
            }
        }
    }
}

TEST_CASE("share: the turntable gets smaller until it fits", "[share][gif]") {
    // Noise does not compress: the worst case for the size of the file.
    std::vector<QImage> pictures;
    unsigned random = 3;
    for (int p = 0; p < 2; ++p) {
        QImage picture(540, 540, QImage::Format_RGBA8888_Premultiplied);
        for (int y = 0; y < picture.height(); ++y) {
            for (int x = 0; x < picture.width(); ++x) {
                random = random * 1103515245U + 12345U;
                const int grey = static_cast<int>((random >> 16) % 256);
                picture.setPixelColor(x, y, QColor(grey, grey, grey));
            }
        }
        pictures.push_back(picture);
    }
    QSize size;
    double progress = 0.0;
    const auto watch = [&progress](double part) {
        progress = part;
        return true;
    };
    const auto whole = ShareController::turntableFile(pictures, 100'000'000, &size, watch);
    REQUIRE(whole);
    CHECK(size == QSize(540, 540));
    CHECK(progress == 1.0);
    const auto limit = static_cast<qsizetype>(whole->size() / 2);
    const auto smaller = ShareController::turntableFile(pictures, limit, &size, watch);
    REQUIRE(smaller);
    CHECK(static_cast<qsizetype>(smaller->size()) <= limit);
    CHECK(size.width() < 540);
    CHECK_FALSE(
        ShareController::turntableFile(pictures, limit, &size, [](double) { return false; }));
}

TEST_CASE("share: nothing to show, starting twice and cancelling", "[share]") {
    World w;
    QStringList codes;
    QObject::connect(&w.share, &ShareController::finished, &w.share,
                     [&codes](const QString& code) { codes << code; });
    const QUrl file = QUrl::fromLocalFile(QStringLiteral("/no/such/folder/turn"));
    REQUIRE(w.share.saveTurntable(file));
    CHECK(w.share.busy());
    CHECK_FALSE(w.share.savePicture(file, 2, true)); // one at a time
    w.share.cancel();
    CHECK_FALSE(w.share.busy());
    CHECK(codes == QStringList{QStringLiteral("cancelled")});
    w.share.cancel(); // nothing runs: nothing happens
    CHECK(codes.size() == 1);

    w.viewport.setScene(std::make_shared<fission::render::RenderScene>());
    CHECK_FALSE(w.share.savePicture(file, 2, true));
    CHECK(codes.last() == QStringLiteral("nothing"));
}

TEST_CASE("materials: a body looks like the filament of its colour", "[share][filament]") {
    World w;
    const QString color = w.model.palette().at(3).toMap()[QStringLiteral("color")].toString();
    CHECK(w.model.scene()->bodies[0].material == FilamentMaterial::plaMatte);
    REQUIRE(w.model.setFilamentMaterial(3, QStringLiteral("silk")));
    CHECK(w.model.scene()->bodies[0].material == FilamentMaterial::plaMatte); // another colour
    REQUIRE(w.model.setBodiesColor({0}, color));
    w.model.waitForCalculation();
    CHECK(w.model.scene()->bodies[0].material == FilamentMaterial::silk);
    // Changing the filament shows at once, without a step in the recipe.
    const int steps = static_cast<int>(w.model.recipe().size());
    REQUIRE(w.model.setFilamentMaterial(3, QStringLiteral("marble")));
    CHECK(w.model.scene()->bodies[0].material == FilamentMaterial::marble);
    CHECK(static_cast<int>(w.model.recipe().size()) == steps);
}
