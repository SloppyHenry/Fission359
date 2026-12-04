// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

#include "fission/io/svg_import.h"

using Catch::Approx;
using fission::core::SketchElementKind;
using fission::io::importSvg;
using fission::io::SvgSketch;

namespace {
std::vector<std::uint8_t> bytesOf(const std::string& text) {
    return {text.begin(), text.end()};
}
} // namespace

TEST_CASE("an SVG circle of 50 mm becomes a sketch circle of radius 25", "[io][svg]") {
    SvgSketch out;
    REQUIRE(importSvg(bytesOf("<svg xmlns='http://www.w3.org/2000/svg' width='50mm' height='50mm' "
                              "viewBox='0 0 50 50'><circle cx='25' cy='25' r='25'/></svg>"),
                      0.0, out));
    REQUIRE(out.sketch.elements.size() == 1);
    const auto& circle = out.sketch.elements.front();
    REQUIRE(circle.kind == SketchElementKind::circle);
    const double r = std::hypot(circle.points[1].u - circle.points[0].u,
                                circle.points[1].v - circle.points[0].v);
    CHECK(r == Approx(25.0).margin(0.02));
    CHECK(circle.points[0].u == Approx(0.0).margin(0.01));
    CHECK(out.widthMm == Approx(50.0).margin(0.05));
    CHECK(out.sketch.consistent());
}

TEST_CASE("the target width scales the drawing and keeps the aspect ratio", "[io][svg]") {
    SvgSketch out;
    REQUIRE(importSvg(bytesOf("<svg xmlns='http://www.w3.org/2000/svg' width='40mm' height='20mm' "
                              "viewBox='0 0 40 20'><path d='M0 0 L40 0 L40 20 L0 20 Z'/></svg>"),
                      80.0, out));
    CHECK(out.widthMm == Approx(80.0).margin(0.01));
    CHECK(out.heightMm == Approx(40.0).margin(0.01));
    CHECK(out.naturalWidthMm == Approx(40.0).margin(0.05));
    REQUIRE(out.sketch.elements.size() == 4);
    for (const auto& e : out.sketch.elements) {
        CHECK(e.kind == SketchElementKind::line);
    }
}

TEST_CASE("a wavy path becomes a spline, a quarter circle an arc", "[io][svg]") {
    SvgSketch out;
    REQUIRE(importSvg(bytesOf("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100' "
                              "width='100mm' height='100mm'><path d='M0 50 C20 0 40 0 50 50 "
                              "S80 100 100 50' fill='none' stroke='black'/>"
                              "<path d='M0 100 A30 30 0 0 1 30 70' fill='none' stroke='black'/>"
                              "</svg>"),
                      0.0, out));
    int splines = 0;
    int arcs = 0;
    for (const auto& e : out.sketch.elements) {
        splines += e.kind == SketchElementKind::spline ? 1 : 0;
        arcs += e.kind == SketchElementKind::arc ? 1 : 0;
    }
    CHECK(splines == 1);
    CHECK(arcs == 1);
    CHECK(out.sketch.consistent());
}

TEST_CASE("something that is not an SVG is refused", "[io][svg]") {
    SvgSketch out;
    CHECK_FALSE(importSvg(bytesOf("hello"), 0.0, out));
    CHECK_FALSE(importSvg({}, 0.0, out));
    CHECK_FALSE(importSvg(bytesOf("<svg xmlns='http://www.w3.org/2000/svg'></svg>"), 0.0, out));
}
