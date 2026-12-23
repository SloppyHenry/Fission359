// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "fission/io/trace.h"

#include "known_drawings.h"

using Catch::Approx;
using fission::core::SketchElementKind;
using fission::io::GrayImage;
using fission::io::traceImage;
using fission::io::TraceOptions;
using fission::io::TraceResult;
using fission::tests::draw;
using fission::tests::Known;
using fission::tests::knownDrawings;
using fission::tests::shoelace;

TEST_CASE("a black circle on white becomes a circle with the right area", "[io][trace]") {
    const GrayImage image =
        draw(200, [](double x, double y) { return std::hypot(x - 100.0, y - 100.0) <= 60.0; });
    TraceResult out;
    REQUIRE(traceImage(image, {}, 0.0, out));
    REQUIRE(out.sketch.elements.size() == 1);
    const auto& circle = out.sketch.elements.front();
    REQUIRE(circle.kind == SketchElementKind::circle);
    const double r = std::hypot(circle.points[1].u - circle.points[0].u,
                                circle.points[1].v - circle.points[0].v);
    const double area = M_PI * r * r;
    CHECK(area == Approx(M_PI * 60.0 * 60.0).epsilon(0.01)); // within 1 %
    CHECK(out.widthMm == Approx(120.0).margin(0.5));
}

TEST_CASE("the target width scales the drawing", "[io][trace]") {
    const GrayImage image =
        draw(200, [](double x, double y) { return std::hypot(x - 100.0, y - 100.0) <= 60.0; });
    TraceResult out;
    REQUIRE(traceImage(image, {}, 80.0, out));
    CHECK(out.widthMm == Approx(80.0).margin(0.01));
    CHECK(out.heightMm == Approx(80.0).margin(0.5));
    const auto& circle = out.sketch.elements.front();
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(40.0).margin(0.3));
}

TEST_CASE("a square becomes four lines, a ring becomes two circles", "[io][trace]") {
    TraceResult out;
    REQUIRE(traceImage(
        draw(200, [](double x, double y) { return x > 40 && x < 160 && y > 50 && y < 150; }), {},
        0.0, out));
    int lines = 0;
    for (const auto& e : out.sketch.elements) {
        lines += e.kind == SketchElementKind::line ? 1 : 0;
    }
    CHECK(lines == 4);
    CHECK(out.sketch.elements.size() == 4);

    REQUIRE(traceImage(draw(240,
                            [](double x, double y) {
                                const double d = std::hypot(x - 120.0, y - 120.0);
                                return d <= 90.0 && d >= 50.0;
                            }),
                       {}, 0.0, out));
    int circles = 0;
    for (const auto& e : out.sketch.elements) {
        circles += e.kind == SketchElementKind::circle ? 1 : 0;
    }
    CHECK(circles == 2);
}

TEST_CASE("a star keeps its corners (area within 2 %)", "[io][trace]") {
    std::vector<fission::core::SketchPoint> star;
    for (int i = 0; i < 10; ++i) {
        const double r = i % 2 == 0 ? 80.0 : 35.0;
        const double a = -M_PI / 2 + i * M_PI / 5;
        star.push_back({100 + r * std::cos(a), 100 + r * std::sin(a)});
    }
    const auto inside = [&](double x, double y) {
        bool in = false;
        for (std::size_t i = 0, j = star.size() - 1; i < star.size(); j = i++) {
            if (((star[i].v > y) != (star[j].v > y)) &&
                (x <
                 (star[j].u - star[i].u) * (y - star[i].v) / (star[j].v - star[i].v) + star[i].u)) {
                in = !in;
            }
        }
        return in;
    };
    TraceResult out;
    REQUIRE(traceImage(draw(200, inside), {}, 0.0, out));
    REQUIRE(out.outlines.size() == 1);
    CHECK(out.outlines.front().size() <= 14); // ten corners, a few extra at most
    CHECK(shoelace(out.outlines.front()) == Approx(shoelace(star)).epsilon(0.02));
}

TEST_CASE("specks are left out, and Otsu finds the threshold", "[io][trace]") {
    GrayImage image =
        draw(200, [](double x, double y) { return std::hypot(x - 100.0, y - 100.0) <= 50.0; });
    std::mt19937 random(7);
    for (int k = 0; k < 40; ++k) { // single black pixels of dust
        const int x = static_cast<int>(random() % 30);
        const int y = static_cast<int>(random() % 190);
        image.pixels[static_cast<std::size_t>(y * 200 + x)] = 0;
    }
    TraceResult out;
    REQUIRE(traceImage(image, {}, 0.0, out));
    CHECK(out.sketch.elements.size() == 1);
    CHECK(out.specks >= 30);
    const int t = fission::io::otsuThreshold(image);
    CHECK(t > 1);
    CHECK(t < 255);
}

TEST_CASE("a shadow over the paper is evened out", "[io][trace]") {
    GrayImage image =
        draw(240, [](double x, double y) { return std::hypot(x - 120.0, y - 120.0) <= 40.0; });
    for (int y = 0; y < 240; ++y) { // light falls off to the right: 100 % .. 45 %
        for (int x = 0; x < 240; ++x) {
            auto& v = image.pixels[static_cast<std::size_t>(y * 240 + x)];
            v = static_cast<std::uint8_t>(v * (1.0 - 0.55 * x / 240.0));
        }
    }
    CHECK(fission::io::needsBackgroundFix(image));
    TraceOptions fixed;
    fixed.evenOut = true;
    TraceResult out;
    REQUIRE(traceImage(image, fixed, 0.0, out));
    REQUIRE(out.sketch.elements.size() == 1);
    const auto& circle = out.sketch.elements.front();
    CHECK(circle.kind == SketchElementKind::circle);
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(40.0).margin(1.5));
}

TEST_CASE("the threshold changes how much is ink; empty pictures are refused", "[io][trace]") {
    // A soft grey disc: a lower threshold gives a smaller contour.
    GrayImage image;
    image.width = image.height = 160;
    image.pixels.resize(160 * 160);
    for (int y = 0; y < 160; ++y) {
        for (int x = 0; x < 160; ++x) {
            const double d = std::hypot(x + 0.5 - 80.0, y + 0.5 - 80.0);
            image.pixels[static_cast<std::size_t>(y * 160 + x)] =
                static_cast<std::uint8_t>(std::clamp(255.0 * (d - 30.0) / 30.0, 0.0, 255.0));
        }
    }
    TraceOptions low;
    low.threshold = 60;
    TraceOptions high;
    high.threshold = 200;
    TraceResult small;
    TraceResult large;
    REQUIRE(traceImage(image, low, 0.0, small));
    REQUIRE(traceImage(image, high, 0.0, large));
    CHECK(small.widthPx < large.widthPx);

    GrayImage white;
    white.width = white.height = 50;
    white.pixels.assign(2500, 255);
    TraceResult none;
    CHECK_FALSE(traceImage(white, {}, 0.0, none));
}

// --- quality against known shapes (AP-4.5c, decision 1) --------------------------------------
// Ten drawings whose ink area is known exactly. The tracer must come within 2 % of it with few
// points. (The offline comparison with potrace uses the same shapes, see AP-4.5.md.)

TEST_CASE("ten known drawings are traced within 2 % of their area", "[io][trace][quality]") {
    const std::vector<Known> shapes = knownDrawings();
    for (const Known& shape : shapes) {
        INFO(shape.name);
        const GrayImage image = draw(400, shape.ink);
        TraceResult out;
        REQUIRE(traceImage(image, {}, 0.0, out));
        double traced = 0.0;
        std::size_t points = 0;
        for (const auto& outline : out.outlines) {
            // Ink is on the right of the travel direction: the signed area tells ink from hole.
            double signedArea = 0.0;
            for (std::size_t i = 0; i < outline.size(); ++i) {
                const auto& a = outline[i];
                const auto& b = outline[(i + 1) % outline.size()];
                signedArea += (a.u * b.v - b.u * a.v) / 2.0;
            }
            traced += signedArea;
            points += outline.size();
        }
        traced = std::abs(traced);
        double known = shape.area;
        if (known <= 0.0) { // measured by counting pixels at 4x4 supersampling
            long long hits = 0;
            for (int y = 0; y < 1600; ++y) {
                for (int x = 0; x < 1600; ++x) {
                    hits += shape.ink((x + 0.5) / 4.0, (y + 0.5) / 4.0) ? 1 : 0;
                }
            }
            known = static_cast<double>(hits) / 16.0;
        }
        if (std::getenv("FISSION_TRACE_REPORT") != nullptr) {
            std::printf("%-20s area deviation %+.2f %%, %zu points, %zu elements\n", shape.name,
                        (traced / known - 1.0) * 100.0, points, out.sketch.elements.size());
        }
        CHECK(traced == Approx(known).epsilon(0.02));
        CHECK(points < 400); // a clean outline, not a staircase
    }
}

TEST_CASE("a picture without soft edges keeps its round shapes", "[io][trace]") {
    // A paint program without smoothing: every pixel is ink or paper, nothing between.
    const auto heart = [](double x, double y) {
        return std::pow(x * x + y * y - 1.0, 3) - x * x * y * y * y < 0.0;
    };
    GrayImage image;
    image.width = image.height = 320;
    double known = 0.0;
    for (int row = 0; row < 320; ++row) {
        for (int column = 0; column < 320; ++column) {
            const bool ink = heart((column - 160) / 115.0, (160 - row) / 115.0 + 0.1);
            known += ink ? 1.0 : 0.0;
            image.pixels.push_back(ink ? 20 : 250);
        }
    }
    CHECK_FALSE(fission::io::needsBackgroundFix(image)); // filled with a felt pen, not a shadow
    TraceResult out;
    REQUIRE(traceImage(image, {}, 80.0, out));
    REQUIRE(out.outlines.size() == 1);
    INFO(out.outlines.front().size() << " points, " << out.sketch.elements.size() << " elements");
    CHECK(shoelace(out.outlines.front()) == Approx(known).epsilon(0.02));
    int splines = 0;
    for (const auto& element : out.sketch.elements) {
        splines += element.kind == SketchElementKind::spline ? 1 : 0;
    }
    CHECK(splines >= 1);
}
