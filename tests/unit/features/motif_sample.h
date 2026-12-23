// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A motif whose areas are known: a ground of 40 x 20, on it a square of 10 x 10, on that one of
// 4 x 4 (AP-5.9b).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

inline std::vector<std::uint8_t> sampleMotif() {
    const std::string svg =
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="40mm" height="20mm" viewBox="0 0 40 20">
<title>Steps</title>
<metadata>
<f:motif xmlns:f="urn:fission359:motif:1" id="patterns-steps" category="patterns" min-width="15" author="Fission359 contributors" source="own work" license="CC0-1.0">
<f:name de="Stufen" en="Steps"/>
<f:keywords de="Muster, Treppe" en="pattern, stairs"/>
<f:layer id="ground" de="Grund" en="Ground"/>
<f:layer id="middle" de="Mitte" en="Middle"/>
<f:layer id="tip" de="Spitze" en="Tip"/>
</f:motif>
</metadata>
<g id="ground" fill="#f4f2e8"><path d="M0 0L40 0L40 20L0 20Z"/></g>
<g id="middle" fill="#2f74b5"><path d="M5 5L15 5L15 15L5 15Z"/></g>
<g id="tip" fill="#d93f36"><path d="M8 8L12 8L12 12L8 12Z"/></g>
</svg>
)";
    return {svg.begin(), svg.end()};
}

/// What is seen of the layers at the width 40, in mm².
inline constexpr double kSampleGround = 700.0;
inline constexpr double kSampleMiddle = 84.0;
inline constexpr double kSampleTip = 16.0;
