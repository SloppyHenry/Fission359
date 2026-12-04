// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

#include "fission/io/dxf_import.h"

using Catch::Approx;
using fission::core::SketchElementKind;
using fission::io::importDxf;
using fission::io::SvgSketch;

namespace {

std::vector<std::uint8_t> dxf(const std::string& entities, int unit = 4) {
    const std::string text = "0\nSECTION\n2\nHEADER\n9\n$INSUNITS\n70\n" + std::to_string(unit) +
                             "\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n" + entities +
                             "0\nENDSEC\n0\nEOF\n";
    return {text.begin(), text.end()};
}

std::string line(double x0, double y0, double x1, double y1) {
    return "0\nLINE\n8\n0\n10\n" + std::to_string(x0) + "\n20\n" + std::to_string(y0) + "\n11\n" +
           std::to_string(x1) + "\n21\n" + std::to_string(y1) + "\n";
}

} // namespace

TEST_CASE("a DXF rectangle of four lines keeps its size", "[io][dxf]") {
    SvgSketch out;
    REQUIRE(importDxf(
        dxf(line(0, 0, 40, 0) + line(40, 0, 40, 20) + line(40, 20, 0, 20) + line(0, 20, 0, 0)), 0.0,
        out));
    REQUIRE(out.sketch.elements.size() == 4);
    CHECK(out.widthMm == Approx(40.0));
    CHECK(out.heightMm == Approx(20.0));
    CHECK(out.sketch.elements[0].points[0].u == Approx(-20.0));
    CHECK(out.sketch.consistent());
}

TEST_CASE("DXF units and the target width", "[io][dxf]") {
    SvgSketch out;
    REQUIRE(importDxf(dxf(line(0, 0, 2, 0) + line(2, 0, 2, 1), 1), 0.0, out));
    CHECK(out.widthMm == Approx(50.8)); // inches
    REQUIRE(importDxf(dxf(line(0, 0, 2, 0) + line(2, 0, 2, 1), 1), 100.0, out));
    CHECK(out.widthMm == Approx(100.0));
    CHECK(out.heightMm == Approx(50.0));
}

TEST_CASE("a DXF circle and arc stay a circle and an arc", "[io][dxf]") {
    SvgSketch out;
    REQUIRE(importDxf(dxf("0\nCIRCLE\n10\n5\n20\n5\n40\n25\n"
                          "0\nARC\n10\n100\n20\n0\n40\n10\n50\n0\n51\n90\n"),
                      0.0, out));
    REQUIRE(out.sketch.elements.size() == 2);
    const auto& circle = out.sketch.elements[0];
    CHECK(circle.kind == SketchElementKind::circle);
    CHECK(std::hypot(circle.points[1].u - circle.points[0].u,
                     circle.points[1].v - circle.points[0].v) == Approx(25.0));
    const auto& arc = out.sketch.elements[1];
    CHECK(arc.kind == SketchElementKind::arc);
    CHECK(std::hypot(arc.points[1].u - arc.points[0].u, arc.points[1].v - arc.points[0].v) ==
          Approx(10.0));
}

TEST_CASE("a closed polyline with a bulge gets a rounded side", "[io][dxf]") {
    SvgSketch out;
    // A square of 10 whose right side is a half circle (bulge 1, counter-clockwise).
    REQUIRE(importDxf(dxf("0\nLWPOLYLINE\n90\n4\n70\n1\n10\n0\n20\n0\n10\n10\n20\n0\n42\n1\n"
                          "10\n10\n20\n10\n10\n0\n20\n10\n"),
                      0.0, out));
    int lines = 0;
    int arcs = 0;
    for (const auto& e : out.sketch.elements) {
        lines += e.kind == SketchElementKind::line ? 1 : 0;
        arcs += e.kind == SketchElementKind::arc ? 1 : 0;
    }
    CHECK(lines == 3);
    CHECK(arcs == 1);
    CHECK(out.sketch.consistent());
}

TEST_CASE("a DXF spline from control points becomes a spline", "[io][dxf]") {
    SvgSketch out;
    REQUIRE(importDxf(dxf("0\nSPLINE\n70\n8\n71\n3\n72\n8\n73\n4\n"
                          "40\n0\n40\n0\n40\n0\n40\n0\n40\n1\n40\n1\n40\n1\n40\n1\n"
                          "10\n0\n20\n0\n10\n10\n20\n20\n10\n20\n20\n20\n10\n30\n20\n0\n"),
                      0.0, out));
    REQUIRE(out.sketch.elements.size() == 1);
    CHECK(out.sketch.elements[0].kind == SketchElementKind::spline);
    CHECK(out.sketch.elements[0].points.size() >= 4);
    CHECK(out.widthMm == Approx(30.0).margin(0.01));
}

TEST_CASE("text that is not a DXF, or has nothing to draw, is refused", "[io][dxf]") {
    SvgSketch out;
    CHECK_FALSE(importDxf({}, 0.0, out));
    const std::string junk = "hello world\nnot dxf\n";
    CHECK_FALSE(importDxf({junk.begin(), junk.end()}, 0.0, out));
    CHECK_FALSE(importDxf(dxf(""), 0.0, out));
    CHECK_FALSE(importDxf(dxf("0\nTEXT\n1\nhi\n"), 0.0, out));
}
