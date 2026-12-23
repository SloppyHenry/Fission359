// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Contrast test of the design tokens (docs/08-gestaltung.md §2 and §8): every combination of
// text token and surface that appears in the interface reaches WCAG AA (4.5 : 1), in the dark
// and in the light design, also for derived accent colours.

#include <catch2/catch_test_macros.hpp>

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "fission/ui/theme_tokens.h"

using namespace fission::ui;

namespace {

struct Surface {
    const char* name;
    QColor color;
};

struct Text {
    const char* name;
    QColor color;
};

// Surfaces that carry text in the side panels, bars, fields and cards.
std::vector<Surface> interfaceSurfaces(const ThemeTokens& t) {
    return {{"chrome", t.chrome}, {"bar", t.bar},       {"panel", t.panel},
            {"field", t.field},   {"field2", t.field2}, {"raise", t.raise}};
}

// Text that also appears over the 3D view and the print bed (labels, hints) uses only the
// three stronger text colours; fg-4 is for panels (see the closing note of AP-0.8).
std::vector<Surface> viewSurfaces(const ThemeTokens& t) {
    return {{"view", t.view}, {"view2", t.view2}, {"bed", t.bed}};
}

void checkAccentTokens(const ThemeTokens& t, const QString& what) {
    INFO(what.toStdString());
    CHECK(contrastRatio(t.accentFg, t.accent) >= 4.5);
    CHECK(contrastRatio(t.accentFg, t.accentHover) >= 4.5);
    const QColor soft = t.accentSoft;
    for (const QColor& surface : {t.panel, t.field, t.chrome, t.view, soft}) {
        CHECK(contrastRatio(t.accentText, surface) >= 4.5);
    }
}

} // namespace

TEST_CASE("all text tokens reach 4.5:1 on the interface surfaces", "[theme][contrast]") {
    for (const bool dark : {true, false}) {
        const ThemeTokens t = makeTokens(dark);
        const std::vector<Text> texts{{"fg", t.fg},
                                      {"fg2", t.fg2},
                                      {"fg3", t.fg3},
                                      {"fg4", t.fg4},
                                      {"accentText", t.accentText},
                                      {"amber", t.amber},
                                      {"ok", t.ok},
                                      {"bad", t.bad}};
        for (const Surface& surface : interfaceSurfaces(t)) {
            for (const Text& text : texts) {
                INFO((dark ? "dark " : "light ") << text.name << " on " << surface.name);
                CHECK(contrastRatio(text.color, surface.color) >= 4.5);
            }
        }
    }
}

TEST_CASE("the colours of the heat map differ for every kind of eye", "[theme][heat]") {
    // Red-green blindness after Machado et al. (2009), in linear light; the distance is that of
    // CIE Lab, where 2 to 3 is just visible.
    using Matrix = std::array<std::array<double, 3>, 3>;
    const Matrix all{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    const Matrix noRed{{{0.152286, 1.052583, -0.204868},
                        {0.114503, 0.786281, 0.099216},
                        {-0.003882, -0.048116, 1.051998}}};
    const Matrix noGreen{{{0.367322, 0.860646, -0.227968},
                          {0.280085, 0.672501, 0.047413},
                          {-0.011820, 0.042940, 0.968881}}};
    const auto lab = [](const QColor& color, const Matrix& eye) {
        const auto linear = [](double c) {
            return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        };
        const std::array<double, 3> in{linear(color.redF()), linear(color.greenF()),
                                       linear(color.blueF())};
        std::array<double, 3> c{};
        for (std::size_t i = 0; i < 3; ++i) {
            c[i] = std::clamp(eye[i][0] * in[0] + eye[i][1] * in[1] + eye[i][2] * in[2], 0.0, 1.0);
        }
        const auto f = [](double t) {
            return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0;
        };
        const double x = f((0.4124 * c[0] + 0.3576 * c[1] + 0.1805 * c[2]) / 0.9505);
        const double y = f(0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]);
        const double z = f((0.0193 * c[0] + 0.1192 * c[1] + 0.9505 * c[2]) / 1.089);
        return std::array<double, 3>{116.0 * y - 16.0, 500.0 * (x - y), 200.0 * (y - z)};
    };
    for (const bool dark : {true, false}) {
        const ThemeTokens t = makeTokens(dark);
        const std::vector<QColor> colors{t.heatBad, t.heatThin, t.heatGood, t.heatThick,
                                         t.heatNone};
        for (const Matrix& eye : {all, noRed, noGreen}) {
            for (std::size_t a = 0; a < colors.size(); ++a) {
                for (std::size_t b = a + 1; b < colors.size(); ++b) {
                    const auto p = lab(colors[a], eye);
                    const auto q = lab(colors[b], eye);
                    INFO(colors[a].name().toStdString()
                         << " and " << colors[b].name().toStdString());
                    CHECK(std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) > 25.0);
                }
            }
        }
    }
}

TEST_CASE("text over the 3D view uses fg, fg2, fg3", "[theme][contrast]") {
    for (const bool dark : {true, false}) {
        const ThemeTokens t = makeTokens(dark);
        for (const Surface& surface : viewSurfaces(t)) {
            for (const Text& text : {Text{"fg", t.fg}, Text{"fg2", t.fg2}, Text{"fg3", t.fg3}}) {
                INFO((dark ? "dark " : "light ") << text.name << " on " << surface.name);
                CHECK(contrastRatio(text.color, surface.color) >= 4.5);
            }
        }
    }
}

TEST_CASE("state colours stay readable on their soft backgrounds", "[theme][contrast]") {
    for (const bool dark : {true, false}) {
        const ThemeTokens t = makeTokens(dark);
        INFO((dark ? "dark" : "light"));
        CHECK(contrastRatio(t.amber, composite(t.amberSoft, t.panel)) >= 4.5);
        CHECK(contrastRatio(t.ok, composite(t.okSoft, t.panel)) >= 4.5);
        CHECK(contrastRatio(t.bad, composite(t.badSoft, t.panel)) >= 4.5);
        CHECK(contrastRatio(t.amberFg, t.amber) >= 4.5);
        CHECK(contrastRatio(t.fg, t.accentSoft) >= 4.5);
        CHECK(contrastRatio(t.fg, t.field2) >= 4.5);
    }
}

TEST_CASE("the default accent keeps the values of the design table", "[theme]") {
    const ThemeTokens dark = makeTokens(true);
    CHECK(dark.accent == QColor("#2563D9"));
    CHECK(dark.accentText == QColor("#7FB0FF"));
    CHECK(dark.accentLine == QColor("#5B97FF"));
    CHECK(dark.accentSoft == QColor("#22314F"));
    const ThemeTokens light = makeTokens(false);
    CHECK(light.accentText == QColor("#1F57C2"));
    CHECK(light.accentSoft == QColor("#DCE8FF"));
    checkAccentTokens(dark, "default dark");
    checkAccentTokens(light, "default light");
}

TEST_CASE("derived accent colours keep AA, also at the extremes", "[theme][contrast]") {
    std::vector<QColor> colours;
    for (const auto& [name, colour] : accentSuggestions()) {
        colours.push_back(colour);
    }
    for (const char* extreme : {"#FFFFFF", "#000000", "#FFE600", "#B6FF6A", "#FF0000", "#00FF00"}) {
        colours.emplace_back(extreme);
    }
    for (const QColor& colour : colours) {
        for (const bool dark : {true, false}) {
            checkAccentTokens(makeTokens(dark, colour),
                              colour.name() + (dark ? " dark" : " light"));
        }
    }
}

TEST_CASE("colours that already carry a meaning get a hint", "[theme]") {
    CHECK(accentClash(QColor("#E53935")) == QStringLiteral("fails"));
    CHECK(accentClash(QColor("#F0C020")) == QStringLiteral("needs help"));
    CHECK(accentClash(QColor("#2EA043")) == QStringLiteral("fits"));
    CHECK(accentClash(QColor("#2563D9")).isEmpty());
    CHECK(accentClash(QColor("#808080")).isEmpty());
}

TEST_CASE("every filament colour is told apart from both 3D views", "[theme][contrast]") {
    const auto palette = filamentPalette();
    CHECK(palette.size() == 10);
    for (const bool dark : {true, false}) {
        const ThemeTokens tokens = makeTokens(dark);
        for (const auto& [name, colour] : palette) {
            INFO(name.toStdString() << (dark ? " dark" : " light"));
            // Black filament on the dark view and white on the light one are as dark or as bright
            // as the view itself, as in real life: shading and the edge lines show the shape.
            const bool blends = (dark && name == QLatin1String("black")) ||
                                (!dark && name == QLatin1String("white"));
            const double least = blends ? 1.0 : 1.1;
            CHECK(contrastRatio(colour, tokens.view) >= least);
            CHECK(contrastRatio(colour, tokens.view2) >= least);
        }
    }
}

TEST_CASE("the filament colours differ from each other", "[theme]") {
    const auto palette = filamentPalette();
    for (int a = 0; a < palette.size(); ++a) {
        for (int b = a + 1; b < palette.size(); ++b) {
            INFO(palette[a].first.toStdString() << " / " << palette[b].first.toStdString());
            CHECK(palette[a].second != palette[b].second);
        }
    }
}

TEST_CASE("a colour gets a plain word", "[theme]") {
    CHECK(colourNameKey(QColor("#000000")) == "black");
    CHECK(colourNameKey(QColor("#FFFFFF")) == "white");
    CHECK(colourNameKey(QColor("#888888")) == "grey");
    CHECK(colourNameKey(QColor("#FF0000")) == "red");
    CHECK(colourNameKey(QColor("#FF8800")) == "orange");
    CHECK(colourNameKey(QColor("#FFDD00")) == "yellow");
    CHECK(colourNameKey(QColor("#22AA44")) == "green");
    CHECK(colourNameKey(QColor("#00CCCC")) == "turquoise");
    CHECK(colourNameKey(QColor("#2255DD")) == "blue");
    CHECK(colourNameKey(QColor("#8844CC")) == "violet");
    CHECK(colourNameKey(QColor("#EE3388")) == "pink");
    CHECK(colourNameKey(QColor("#6B4423")) == "brown");
}
