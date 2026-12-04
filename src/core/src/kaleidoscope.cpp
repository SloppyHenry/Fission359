// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/kaleidoscope.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace fission::core {

namespace {

constexpr double kPi = std::numbers::pi;

// The turn by `angle` about the centre, after an optional mirror at the line through the centre
// along the u axis.
SketchPoint transformed(const SketchKaleidoscope& mode, const SketchPoint& point, double angle,
                        bool mirrored) {
    double du = point.u - mode.centre.u;
    double dv = point.v - mode.centre.v;
    if (mirrored) {
        dv = -dv;
    }
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {mode.centre.u + c * du - s * dv, mode.centre.v + s * du + c * dv};
}

} // namespace

std::vector<SketchElement> kaleidoscopeCopies(const SketchData& sketch) {
    std::vector<SketchElement> copies;
    if (!sketch.kaleidoscope || !kaleidoscopeUsable(*sketch.kaleidoscope) ||
        sketch.elements.empty()) {
        return copies;
    }
    const SketchKaleidoscope& mode = *sketch.kaleidoscope;
    const int steps = mode.mirror ? 2 * mode.n : mode.n;
    for (int index = 1; index < steps; ++index) {
        const bool mirrored = mode.mirror && (index % 2) == 1;
        const int turn = mode.mirror ? index / 2 : index;
        const double angle = 2.0 * kPi * turn / mode.n;
        for (const SketchElement& element : sketch.elements) {
            SketchElement copy;
            copy.id = element.id + "@" + std::to_string(index);
            copy.kind = element.kind;
            copy.construction = element.construction;
            for (const SketchPoint& point : element.points) {
                copy.points.push_back(transformed(mode, point, angle, mirrored));
            }
            // A mirror turns the sense round: a counter-clockwise arc must stay one.
            if (mirrored && copy.kind == SketchElementKind::arc && copy.points.size() == 3) {
                std::swap(copy.points[1], copy.points[2]);
            }
            copies.push_back(std::move(copy));
        }
    }
    return copies;
}

std::vector<SketchElement> kaleidoscopeElements(const SketchData& sketch) {
    std::vector<SketchElement> all = sketch.elements;
    for (SketchElement& copy : kaleidoscopeCopies(sketch)) {
        all.push_back(std::move(copy));
    }
    return all;
}

SketchPoint kaleidoscopeFold(const SketchKaleidoscope& mode, const SketchPoint& point) {
    const double du = point.u - mode.centre.u;
    const double dv = point.v - mode.centre.v;
    const double radius = std::hypot(du, dv);
    if (!(radius > 0.0) || !kaleidoscopeUsable(mode)) {
        return point;
    }
    const double width = 2.0 * kPi / mode.n / (mode.mirror ? 2.0 : 1.0); // one segment
    double angle = std::atan2(dv, du);
    if (angle < 0.0) {
        angle += 2.0 * kPi;
    }
    double within = std::fmod(angle, 2.0 * kPi / mode.n); // inside the turn that holds it
    if (mode.mirror && within > width) {
        within = 2.0 * width - within; // the second half of a turn is the mirror of the first
    }
    return {mode.centre.u + radius * std::cos(within), mode.centre.v + radius * std::sin(within)};
}

} // namespace fission::core
