// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/kaleidoscope.h"

#include <algorithm>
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

bool near(const SketchPoint& a, const SketchPoint& b) {
    return std::hypot(a.u - b.u, a.v - b.v) <= kaleidoscopeBorderReach;
}

// Two copies of one element (same kind, same number of points) in the same place.
bool sameCurve(const SketchElement& a, const SketchElement& b) {
    if (a.points.size() != b.points.size()) {
        return false;
    }
    if (a.kind == SketchElementKind::circle && a.points.size() == 2) {
        return near(a.points[0], b.points[0]); // copies have the same radius
    }
    if (std::ranges::equal(a.points, b.points, near)) {
        return true;
    }
    return (a.kind == SketchElementKind::line || a.kind == SketchElementKind::spline) &&
           std::equal(a.points.begin(), a.points.end(), b.points.rbegin(), near);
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
            copy.id = element.id + "@" + std::to_string(turn) + (mirrored ? "m" : "");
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
    std::vector<SketchElement> copies = kaleidoscopeCopies(sketch);
    const std::size_t count = sketch.elements.size();
    const std::size_t rounds = count > 0 ? copies.size() / count : 0;
    const bool mirror = sketch.kaleidoscope && sketch.kaleidoscope->mirror;
    // Copy i of element e lies at i * count + e; with `mirror` the even rounds are the mirrored
    // ones (round 0 is the mirror image of the original).
    const auto mirrored = [mirror](std::size_t round) { return mirror && round % 2 == 0; };
    std::vector<bool> doubled(copies.size(), false);
    for (std::size_t e = 0; e < count; ++e) {
        for (const bool pass : {false, true}) { // the turned copies first: they win
            for (std::size_t i = 0; i < rounds; ++i) {
                if (mirrored(i) != pass) {
                    continue;
                }
                const SketchElement& copy = copies[i * count + e];
                bool found = sameCurve(copy, sketch.elements[e]);
                for (std::size_t j = 0; j < rounds && !found; ++j) {
                    const bool before = mirrored(j) == pass ? j < i : !mirrored(j);
                    found =
                        before && !doubled[j * count + e] && sameCurve(copy, copies[j * count + e]);
                }
                doubled[i * count + e] = found;
            }
        }
    }
    all.reserve(all.size() + copies.size());
    for (std::size_t i = 0; i < copies.size(); ++i) {
        if (!doubled[i]) {
            all.push_back(std::move(copies[i]));
        }
    }
    return all;
}

double kaleidoscopeSegmentWidth(const SketchKaleidoscope& mode) noexcept {
    return 2.0 * kPi / mode.n / (mode.mirror ? 2.0 : 1.0);
}

SketchPoint kaleidoscopeFold(const SketchKaleidoscope& mode, const SketchPoint& point) {
    const double du = point.u - mode.centre.u;
    const double dv = point.v - mode.centre.v;
    const double radius = std::hypot(du, dv);
    if (!(radius > 0.0) || !kaleidoscopeUsable(mode)) {
        return point;
    }
    const double width = kaleidoscopeSegmentWidth(mode);
    for (const double border : {0.0, width}) {
        // on a border (or a rounding error beside it): it stays, else it would jump to the other
        const double along = du * std::cos(border) + dv * std::sin(border);
        const double across = dv * std::cos(border) - du * std::sin(border);
        if (along >= 0.0 && std::abs(across) <= kaleidoscopeBorderReach) {
            return point;
        }
    }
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
