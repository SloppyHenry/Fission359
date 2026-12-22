// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Tracing a picture (AP-4.5c): a black-and-white drawing, or a photo of one, becomes the outlines
// of a sketch. Grey values in, sketch elements out; no Qt, no kernel. Steps: even out the
// background (photos), threshold (Otsu or the person's value), remove specks, find the contour
// with marching squares on the grey values (sub-pixel), simplify it (Douglas-Peucker), and fit
// circles, lines and splines.

#pragma once

#include <cstdint>
#include <vector>

#include "fission/core/sketch.h"

namespace fission::io {

struct GrayImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; ///< width * height, row by row, 0 = black, 255 = white
};

/// The threshold Otsu's method picks for the picture (0..255).
int otsuThreshold(const GrayImage& image);

/// True when the lighting of the picture is so uneven (a shadow, a gradient) that evening out the
/// background helps.
bool needsBackgroundFix(const GrayImage& image);

/// The picture divided by its estimated background (the paper with its shadows), so that a photo
/// looks like a scan. Slow for big pictures: do it once and trace the result with `evenOut` off.
GrayImage evenedOut(const GrayImage& image);

struct TraceOptions {
    int threshold = -1;       ///< Grey values below it are ink; -1 = Otsu.
    bool lightInk = false;    ///< Light lines on a dark ground instead of dark on light.
    bool evenOut = false;     ///< Divide by the estimated background first (photos).
    double tolerancePx = 0.7; ///< How far the fitted shapes may be from the contour (pixels).
};

struct TraceResult {
    core::SketchData sketch;
    /// The contours as closed polygons in pixels (for the preview), after simplifying.
    std::vector<std::vector<core::SketchPoint>> outlines;
    int threshold = 0;    ///< The threshold that was used.
    double widthPx = 0.0; ///< Size of the traced drawing in pixels.
    double heightPx = 0.0;
    double widthMm = 0.0; ///< After scaling.
    double heightMm = 0.0;
    int specks = 0; ///< Specks and holes left out because they were tiny.
};

/// Traces the picture. `widthMm` is the wanted width of the traced drawing, 0 or less = one pixel
/// is one millimetre. Returns false when nothing is left (all white, or all black).
bool traceImage(const GrayImage& image, const TraceOptions& options, double widthMm,
                TraceResult& out);

} // namespace fission::io
