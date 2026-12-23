// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// A motif of the library (AP-5.9): an SVG file with named layers, and who made it and under which
// license. The format is described in docs/arbeitspakete/anleitungen/AP-5.9.md. It is strict: a
// drawing from anywhere else comes in as a logo (svg_logo.h).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/geo/logo.h"

namespace fission::io {

/// The same in both languages of the program.
struct MotifText {
    std::string de;
    std::string en;
};

struct MotifLayer {
    std::string id;
    MotifText name;
    core::Color color;
    /// In mm at the recommended size, y up, 0, 0 in the middle of the motif.
    geo::LogoShape shape;
};

struct Motif {
    std::string id;
    std::string category;
    MotifText name;
    std::vector<std::string> keywordsDe;
    std::vector<std::string> keywordsEn;
    std::string author;
    std::string source;
    std::string license;   ///< SPDX, e.g. "CC0-1.0".
    double minWidth = 0.0; ///< Narrower (mm) it cannot be printed any more.
    double width = 0.0;    ///< The recommended size (mm).
    double height = 0.0;
    /// The lowest first. Each piece of a layer lies wholly on a lower one or wholly beside it.
    std::vector<MotifLayer> layers;
};

enum class MotifError {
    none,
    unreadable,  ///< No SVG file, or a broken one.
    notComplete, ///< The metadata, or a part of them, are missing.
    badDrawing,  ///< Something else than layers of filled, closed outlines.
};

struct MotifProblem {
    MotifError error = MotifError::none;
    std::string detail; ///< For people who draw motifs: what is wrong, in English.
};

/// Reads a motif. When there is a problem, `out` is empty: there are no half motifs.
MotifProblem readMotif(const std::vector<std::uint8_t>& bytes, Motif& out);

} // namespace fission::io
