// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

namespace fission::features {

/// The standard play of a printed fit in mm, per side (AP-3.3, decision 1). It is the value the
/// printer profile will later overwrite (AP-3.1); the step "fit" carries it as its own number.
inline constexpr double kFitClearance = 0.2;

/// How a pair of parts sits together (the glossary words: loose, snap fit, press fit, turn fit).
struct FitKind {
    std::string_view word; ///< the word stored in the step: "loose", "snap", "press", "turn"
    double factor;         ///< multiple of the play s that the receiving part gets: air per side
};

/// loose = 2 s (a sliding lid), snap = s (holds, can be pulled apart), press = -s/4 (the receiving
/// part gets 0.05 mm too narrow: holds by force), turn = 1.5 s (an axle that turns freely).
inline constexpr FitKind kFitKinds[] = {
    {"loose", 2.0}, {"snap", 1.0}, {"press", -0.25}, {"turn", 1.5}};

/// The kind with this word, or nullptr when there is none.
inline const FitKind* findFitKind(std::string_view word) {
    for (const FitKind& kind : kFitKinds) {
        if (kind.word == word) {
            return &kind;
        }
    }
    return nullptr;
}

/// The steps of the calibration part, in mm of play per side (acceptance AP-3.3).
inline constexpr double kCalibrationSteps[] = {0.10, 0.15, 0.20, 0.25, 0.30};

} // namespace fission::features
