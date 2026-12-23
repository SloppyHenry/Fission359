// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "fission/io/svg_logo.h"

using Catch::Approx;
using fission::geo::LogoSegment;
using fission::io::readSvgLogo;
using fission::io::SvgLogo;
using fission::io::SvgLogoError;

namespace {

SvgLogoError read(const std::string& inside, SvgLogo& out) {
    const std::string text =
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>" + inside + "</svg>";
    return readSvgLogo({text.begin(), text.end()}, out);
}

} // namespace

TEST_CASE("svg logo: filled shapes keep their order, colour and fill rule", "[io][svg]") {
    SvgLogo logo;
    REQUIRE(read("<rect width='100' height='50'/>"
                 "<circle cx='50' cy='25' r='10' fill='white'/>"
                 "<path fill='#c00' fill-rule='evenodd' d='M5 5 H15 V15 H5 Z M7 7 H13 V13 H7 Z'/>",
                 logo) == SvgLogoError::none);
    REQUIRE(logo.drawing.shapes.size() == 3);
    CHECK(logo.drawing.shapes[0].ink);
    CHECK_FALSE(logo.drawing.shapes[0].evenOdd);
    CHECK_FALSE(logo.drawing.shapes[1].ink);
    CHECK(logo.drawing.shapes[2].evenOdd);
    CHECK(logo.drawing.shapes[2].loops.size() == 2);
    CHECK(logo.closed + logo.lines + logo.crossed + logo.leftOut == 0);

    // Centred, 100 wide, every corner one point.
    for (const auto& shape : logo.drawing.shapes) {
        for (const auto& loop : shape.loops) {
            for (std::size_t i = 0; i < loop.size(); ++i) {
                const auto& next = loop[(i + 1) % loop.size()];
                CHECK(loop[i].end().x == next.start().x);
                CHECK(loop[i].end().y == next.start().y);
            }
        }
    }
    REQUIRE(logo.drawing.shapes[0].loops[0].size() == 4);
    CHECK(std::abs(logo.drawing.shapes[0].loops[0][0].start().x) == Approx(50.0));
    CHECK(std::abs(logo.drawing.shapes[0].loops[0][0].start().y) == Approx(25.0));
    for (const LogoSegment& segment : logo.drawing.shapes[1].loops[0]) {
        CHECK(segment.kind == LogoSegment::Kind::arc);
    }
}

TEST_CASE("svg logo: a drawing in white only is all ink", "[io][svg]") {
    SvgLogo logo;
    REQUIRE(read("<rect width='10' height='10' fill='#fff'/>", logo) == SvgLogoError::none);
    CHECK(logo.drawing.shapes.at(0).ink);
}

TEST_CASE("svg logo: what was changed or left out is counted", "[io][svg]") {
    SvgLogo logo;
    REQUIRE(read("<path d='M0 0 H40 V40'/>"                             // open, filled
                 "<path d='M50 0 H90' fill='none' stroke='black'/>"     // a line
                 "<path d='M50 5 H60 V15' fill='none' stroke='black'/>" // an open one
                 "<rect x='50' y='50' width='20' height='20' fill='none' stroke='black'/>"
                 "<path d='M0 60 L20 80 L20 60 L0 80 Z'/>" // a bow tie
                 "<text x='1' y='1'>Hi</text>"
                 "<rect width='100' height='100' fill='none'/>", // nobody sees it
                 logo) == SvgLogoError::none);
    CHECK(logo.closed == 1);
    CHECK(logo.lines == 1);
    CHECK(logo.crossed == 1);
    CHECK(logo.leftOut == 3);
    CHECK(logo.drawing.shapes.size() == 3);
}

TEST_CASE("svg logo: files without a logo are refused with the reason", "[io][svg]") {
    SvgLogo logo;
    const std::string word = "no picture";
    CHECK(readSvgLogo({word.begin(), word.end()}, logo) == SvgLogoError::unreadable);
    CHECK(readSvgLogo({}, logo) == SvgLogoError::unreadable);
    CHECK(read("<path d='M0 0 H40' fill='none' stroke='black'/>", logo) ==
          SvgLogoError::nothingFilled);
    CHECK(logo.leftOut == 1);
    CHECK(read("", logo) == SvgLogoError::nothingFilled);
    std::string many = "<path d='M0 0";
    for (int i = 0; i < 4000; ++i) {
        many += " L" + std::to_string(i % 100) + " " + std::to_string(i / 50);
    }
    CHECK(read(many + " Z'/>", logo) == SvgLogoError::tooDetailed);
}

// How long a drawing near the limit takes (it is read again with every change of a value).
TEST_CASE("svg logo: how long a drawing with nearly 3000 curves takes", "[.benchmark]") {
    const auto circles = [](int count) {
        std::string text = "<svg xmlns='http://www.w3.org/2000/svg'>";
        for (int i = 0; i < count; ++i) {
            text += "<circle cx='" + std::to_string(10 * (i % 30)) + "' cy='" +
                    std::to_string(10 * (i / 30)) + "' r='4'/>";
        }
        text += "</svg>";
        return std::vector<std::uint8_t>(text.begin(), text.end());
    };
    fission::io::SvgLogo logo;
    int count = 750; // the most that are still taken
    while (count > 100 &&
           fission::io::readSvgLogo(circles(count), logo) != fission::io::SvgLogoError::none) {
        count -= 10;
    }
    const std::vector<std::uint8_t> bytes = circles(count);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        REQUIRE(fission::io::readSvgLogo(bytes, logo) == fission::io::SvgLogoError::none);
    }
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    WARN("one reading of " << count << " circles: " << took.count() / 10.0 << " ms");
}
