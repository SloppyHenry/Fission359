// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Reading one motif (AP-5.9): what a good file gives, and that a bad one gives a reason and
// nothing else. The motifs the program brings along are in test_library_motifs.cpp.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

#include "fission/io/motif.h"

using Catch::Approx;
using fission::io::Motif;
using fission::io::MotifError;
using fission::io::MotifProblem;
using fission::io::readMotif;

namespace {

// 40 x 20 mm: a white plate with a hole, and a red square on it.
const std::string kGood = R"(<?xml version="1.0"?>
<svg xmlns="http://www.w3.org/2000/svg" width="40mm" height="20mm" viewBox="0 0 40 20">
<!-- SPDX-License-Identifier: CC-BY-4.0 -->
<title>Sign &amp; more</title>
<metadata>
<f:motif xmlns:f="urn:fission359:motif:1" id="sign" category="symbols" min-width="12.5" author="Somebody" source="own work" license="CC-BY-4.0">
<f:name de="Schild &amp; mehr" en="Sign"/>
<f:keywords de="Tafel, Platte ,, Tür" en="plate"/>
<f:layer id="plate" de="Platte" en="Plate"/>
<f:layer id="mark" de="Zeichen" en="Mark"/>
</f:motif>
</metadata>
<g id="plate" fill="#ffffff">
<path d="M0 0L40 0L40 20L0 20ZM30 5L30 15L35 15L35 5Z"/>
</g>
<g id="mark" fill="#C8323c">
<path d="M2 2L8 2L8 6L2 6Z"/>
</g>
</svg>
)";

MotifProblem read(const std::string& text, Motif& out) {
    return readMotif({text.begin(), text.end()}, out);
}

std::string with(const std::string& old, const std::string& text) {
    std::string changed = kGood;
    const std::size_t at = changed.find(old);
    REQUIRE(at != std::string::npos);
    return changed.replace(at, old.size(), text);
}

} // namespace

TEST_CASE("motif: names, license, layers and outlines in mm", "[io][motif]") {
    Motif motif;
    const MotifProblem problem = read(kGood, motif);
    INFO(problem.detail);
    REQUIRE(problem.error == MotifError::none);
    CHECK(motif.id == "sign");
    CHECK(motif.category == "symbols");
    CHECK(motif.name.de == "Schild & mehr");
    CHECK(motif.name.en == "Sign");
    CHECK(motif.keywordsDe == std::vector<std::string>{"Tafel", "Platte", "Tür"});
    CHECK(motif.keywordsEn == std::vector<std::string>{"plate"});
    CHECK(motif.author == "Somebody");
    CHECK(motif.source == "own work");
    CHECK(motif.license == "CC-BY-4.0");
    CHECK(motif.minWidth == 12.5);
    CHECK(motif.width == 40.0);
    CHECK(motif.height == 20.0);
    REQUIRE(motif.layers.size() == 2);
    CHECK(motif.layers[0].name.de == "Platte");
    CHECK(motif.layers[1].id == "mark");
    CHECK(motif.layers[1].color == fission::core::Color{0xc8, 0x32, 0x3c});
    // White is a colour of a motif, not the paper.
    CHECK(motif.layers[0].shape.ink);
    REQUIRE(motif.layers[0].shape.loops.size() == 2);
    REQUIRE(motif.layers[1].shape.loops.size() == 1);
    // y up, 0, 0 in the middle.
    CHECK(motif.layers[0].shape.loops[1][0].start().x == Approx(-20.0).margin(1e-4));
    CHECK(motif.layers[0].shape.loops[1][0].start().y == Approx(10.0).margin(1e-4));
    CHECK(motif.layers[1].shape.loops[0][0].start().x == Approx(-18.0).margin(1e-4));
    CHECK(motif.layers[1].shape.loops[0][0].start().y == Approx(8.0).margin(1e-4));
}

TEST_CASE("motif: a drawing that does not fill its frame keeps its place", "[io][motif]") {
    Motif motif;
    REQUIRE(read(with("M0 0L40 0L40 20L0 20Z", "M0 0L20 0L20 10L0 10Z"), motif).error ==
            MotifError::none);
    CHECK(motif.layers[0].shape.loops[1][0].start().x == Approx(-20.0).margin(1e-4));
    CHECK(motif.layers[0].shape.loops[1][0].start().y == Approx(10.0).margin(1e-4));
}

TEST_CASE("motif: a bad file gives a reason and no half motif", "[io][motif]") {
    const auto check = [](const std::string& text, MotifError expected) {
        Motif motif;
        motif.id = "old";
        const MotifProblem problem = read(text, motif);
        CAPTURE(text, problem.detail);
        CHECK(problem.error == expected);
        CHECK_FALSE(problem.detail.empty());
        CHECK(motif.id.empty());
        CHECK(motif.layers.empty());
    };
    for (const std::string& text :
         {std::string{}, std::string("hello"), std::string("<html></html>"),
          kGood.substr(0, kGood.size() / 2), kGood.substr(0, kGood.size() - 8),
          with("<title>", "<title"), with("</metadata>", ""),
          with("Schild &amp;", "Schild &nbsp;")}) {
        check(text, MotifError::unreadable);
    }
    for (const auto& [old, text] :
         {std::pair<std::string, std::string>{" license=\"CC-BY-4.0\"", ""},
          {"author=\"Somebody\"", "author=\" \""},
          {"urn:fission359:motif:1", "urn:fission359:motif:2"},
          {"min-width=\"12.5\"", "min-width=\"50\""},
          {" en=\"Sign\"", ""},
          {"<f:keywords de=\"Tafel, Platte ,, Tür\" en=\"plate\"/>", ""},
          {"f:motif xmlns", "f:other xmlns"}}) {
        check(old == "f:motif xmlns" ? with("</f:motif>", "</f:other>")
                                           .replace(kGood.find("f:motif xmlns"), 7, "f:other")
                                     : with(old, text),
              MotifError::notComplete);
    }
    for (const auto& [old, text] :
         {std::pair<std::string, std::string>{"min-width=\"12.5\"", "min-width=\"wide\""},
          {"width=\"40mm\"", "width=\"40\""},
          {"viewBox=\"0 0 40 20\"", "viewBox=\"0 0 80 40\""},
          {"viewBox=\"0 0 40 20\"", "viewBox=\"-5 0 40 20\""},
          {"#ffffff", "white"},
          {"#ffffff", "#fffffg"},
          {"<g id=\"mark\"", "<g id=\"other\""},
          {"<g id=\"mark\"", "<g transform=\"scale(2)\" id=\"mark\""},
          {"<path d=\"M2", "<path stroke=\"red\" d=\"M2"},
          {"<g id=\"plate\" fill=\"#ffffff\">", "<text>a</text><g id=\"plate\" fill=\"#ffffff\">"},
          {"M2 2L8 2L8 6L2 6Z", "M2 2L8 2L8 6L2 6"},
          {"M2 2L8 2L8 6L2 6Z", "M2 2L8 2Z"},
          {"M2 2L8 2L8 6L2 6Z", ""},
          {"M2 2L8 2L8 6L2 6Z", "M2 2L48 2L8 6L2 6Z"},
          {"<g id=\"mark\" fill=\"#C8323c\">\n<path d=\"M2 2L8 2L8 6L2 6Z\"/>\n</g>\n", ""}}) {
        check(with(old, text), MotifError::badDrawing);
    }
}
