// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "fission/geo/logo.h"
#include "fission/geo/outline.h"
#include "fission/geo/pattern2d.h"
#include "fission/geo/sketch_edge.h"

namespace fission::geo {

/// A drawing made of layers, each with a height of its own (motifs, AP-5.9b). Where layers lie on
/// each other the topmost one counts, so a layer may also be lower than the one below it.
struct ReliefSpec {
    /// The layers, the lowest first, in the unit of the drawing, with y up.
    std::vector<LogoShape> layers;
    /// How far each layer stands above the face (mm), or, all negative, how deep it lies in it.
    std::vector<double> heights;
    double width = 40.0;   ///< Of all layers together (mm). The proportions stay.
    bool mirrored = false; ///< Left and right changed.
    /// As `EmbossSpec::frame` and `round`.
    SketchFrame frame;
    double round = 0.0;
    Point2d at;                 ///< Where the middle of the drawing lies, in the frame.
    double degrees = 0.0;       ///< Anticlockwise.
    std::string prefix;         ///< Put before the names of the new faces.
    std::function<bool()> stop; ///< Asked now and then: true gives up (`kernelFailure`).
};

/// All that stands up at least `height` high (or is cut at least that deep: negative).
struct ReliefStep {
    double height = 0.0;
    std::vector<AreaLoops> areas; ///< In the plane of the frame; they do not touch.
};

/// How many layers lie below each one: 0 for a layer that lies on none, otherwise one more than the
/// highest layer it lies on. Layers side by side have the same number.
std::vector<int> layerLevels(const std::vector<LogoShape>& layers);

} // namespace fission::geo
