// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/svg_import.h"

#include <algorithm>
#include <cmath>
#include <nanosvg.h>
#include <numbers>
#include <optional>

namespace fission::io {

namespace {

using core::SketchElement;
using core::SketchElementKind;
using core::SketchPoint;

constexpr double kPxToMm = 25.4 / 96.0;
constexpr double kPi = std::numbers::pi;

struct Cubic {
    SketchPoint p0, p1, p2, p3;
};

SketchPoint at(const Cubic& c, double t) {
    const double s = 1.0 - t;
    const double a = s * s * s;
    const double b = 3 * s * s * t;
    const double d = 3 * s * t * t;
    const double e = t * t * t;
    return {a * c.p0.u + b * c.p1.u + d * c.p2.u + e * c.p3.u,
            a * c.p0.v + b * c.p1.v + d * c.p2.v + e * c.p3.v};
}

double dist(const SketchPoint& a, const SketchPoint& b) {
    return std::hypot(a.u - b.u, a.v - b.v);
}

double distToLine(const SketchPoint& p, const SketchPoint& a, const SketchPoint& b) {
    const double length = dist(a, b);
    if (length < 1e-12) {
        return dist(p, a);
    }
    return std::abs((b.u - a.u) * (a.v - p.v) - (a.u - p.u) * (b.v - a.v)) / length;
}

struct Arc {
    SketchPoint centre;
    double radius = 0.0;
    bool ccw = true;
    double sweep = 0.0; ///< radians, positive
};

// Does this cubic follow a circle (within `tol`)? Circle through start, middle and end, then the
// other samples are checked against it.
std::optional<Arc> asArc(const Cubic& c, double tol) {
    const SketchPoint m = at(c, 0.5);
    const double ax = c.p3.u - c.p0.u;
    const double ay = c.p3.v - c.p0.v;
    const double bx = m.u - c.p0.u;
    const double by = m.v - c.p0.v;
    const double cross = ax * by - ay * bx;
    if (std::abs(cross) < 1e-9) {
        return std::nullopt;
    }
    const double a2 = ax * ax + ay * ay;
    const double b2 = bx * bx + by * by;
    const double d = 2.0 * cross;
    Arc arc;
    arc.centre = {c.p0.u + (by * a2 - ay * b2) / d, c.p0.v + (ax * b2 - bx * a2) / d};
    arc.radius = dist(arc.centre, c.p0);
    tol = std::max(tol, 0.001 * arc.radius); // a Bézier circle is off by 0.03 % of the radius
    if (arc.radius > 1e5 || std::abs(dist(arc.centre, c.p3) - arc.radius) > tol) {
        return std::nullopt;
    }
    for (const double t : {0.125, 0.25, 0.5, 0.75, 0.875}) {
        if (std::abs(dist(arc.centre, at(c, t)) - arc.radius) > tol) {
            return std::nullopt;
        }
    }
    arc.ccw = (c.p0.u - arc.centre.u) * (m.v - arc.centre.v) -
                  (c.p0.v - arc.centre.v) * (m.u - arc.centre.u) >
              0.0;
    const double a0 = std::atan2(c.p0.v - arc.centre.v, c.p0.u - arc.centre.u);
    const double a1 = std::atan2(c.p3.v - arc.centre.v, c.p3.u - arc.centre.u);
    double sweep = arc.ccw ? a1 - a0 : a0 - a1;
    while (sweep <= 0.0) {
        sweep += 2.0 * kPi;
    }
    while (sweep > 2.0 * kPi) {
        sweep -= 2.0 * kPi;
    }
    arc.sweep = sweep;
    return arc;
}

bool isLine(const Cubic& c, double tol) {
    return distToLine(c.p1, c.p0, c.p3) <= tol && distToLine(c.p2, c.p0, c.p3) <= tol;
}

// Direction at the start (end = false) or end of a cubic, as an angle.
double tangent(const Cubic& c, bool end) {
    const SketchPoint& a = end ? c.p2 : c.p0;
    const SketchPoint& b = end ? c.p3 : c.p1;
    SketchPoint from = a;
    SketchPoint to = b;
    if (dist(from, to) < 1e-9) { // degenerate control point: use the other one
        from = end ? c.p1 : c.p0;
        to = end ? c.p3 : c.p2;
    }
    return std::atan2(to.v - from.v, to.u - from.u);
}

bool smoothBetween(const Cubic& a, const Cubic& b) {
    double d = std::abs(tangent(a, true) - tangent(b, false));
    d = std::min(d, 2.0 * kPi - d);
    return d < 5.0 * kPi / 180.0;
}

enum class Class { line, arc, curve };

struct Seg {
    Cubic cubic;
    Class kind = Class::curve;
    Arc arc;
};

void emitPath(const std::vector<Seg>& segs, bool closed, double tol, core::SketchData& data) {
    if (segs.empty()) {
        return;
    }
    const auto add = [&](SketchElementKind kind, std::vector<SketchPoint> points) {
        data.elements.emplace_back(data.allocateId(kind), kind, std::move(points));
    };
    std::size_t i = 0;
    while (i < segs.size()) {
        const Seg& seg = segs[i];
        if (seg.kind == Class::line) {
            add(SketchElementKind::line, {seg.cubic.p0, seg.cubic.p3});
            ++i;
        } else if (seg.kind == Class::arc) {
            // Merge following arcs of the same circle.
            std::size_t j = i + 1;
            double sweep = seg.arc.sweep;
            while (j < segs.size() && segs[j].kind == Class::arc &&
                   segs[j].arc.ccw == seg.arc.ccw &&
                   dist(segs[j].arc.centre, seg.arc.centre) <= tol &&
                   std::abs(segs[j].arc.radius - seg.arc.radius) <= tol) {
                sweep += segs[j].arc.sweep;
                ++j;
            }
            SketchPoint centre{0, 0};
            for (std::size_t k = i; k < j; ++k) {
                centre.u += segs[k].arc.centre.u / static_cast<double>(j - i);
                centre.v += segs[k].arc.centre.v / static_cast<double>(j - i);
            }
            double radius = 0.0;
            for (std::size_t k = i; k < j; ++k) {
                radius += (dist(centre, segs[k].cubic.p0) + dist(centre, segs[k].cubic.p3)) / 2.0 /
                          static_cast<double>(j - i);
            }
            const SketchPoint start = segs[i].cubic.p0;
            const SketchPoint end = segs[j - 1].cubic.p3;
            const bool wholeCircle =
                j - i >= 2 && std::abs(sweep - 2.0 * kPi) < 0.02 && dist(start, end) <= tol;
            const auto onCircle = [&](const SketchPoint& p) {
                const double d = dist(centre, p);
                return d < 1e-12 ? p
                                 : SketchPoint{centre.u + (p.u - centre.u) / d * radius,
                                               centre.v + (p.v - centre.v) / d * radius};
            };
            if (wholeCircle) {
                add(SketchElementKind::circle, {centre, onCircle(start)});
            } else if (seg.arc.ccw) {
                add(SketchElementKind::arc, {centre, onCircle(start), onCircle(end)});
            } else {
                add(SketchElementKind::arc, {centre, onCircle(end), onCircle(start)});
            }
            i = j;
        } else {
            // A run of curves that run on smoothly: one spline through points on them.
            std::size_t j = i + 1;
            while (j < segs.size() && segs[j].kind == Class::curve &&
                   smoothBetween(segs[j - 1].cubic, segs[j].cubic)) {
                ++j;
            }
            std::vector<SketchPoint> through;
            for (std::size_t k = i; k < j; ++k) {
                for (const double t : {0.0, 1.0 / 3.0, 2.0 / 3.0}) {
                    through.push_back(t == 0.0 ? segs[k].cubic.p0 : at(segs[k].cubic, t));
                }
            }
            through.push_back(segs[j - 1].cubic.p3);
            if (closed && i == 0 && j == segs.size()) {
                through.back() = through.front(); // closed spline: last equals first
            }
            add(SketchElementKind::spline, std::move(through));
            i = j;
        }
    }
}

} // namespace

bool importSvg(const std::vector<std::uint8_t>& bytes, double widthMm, SvgSketch& out) {
    out = {};
    if (bytes.empty()) {
        return false;
    }
    std::string text(bytes.begin(), bytes.end()); // nanosvg edits the text and needs a final 0
    NSVGimage* image = nsvgParse(text.data(), "px", 96.0f);
    if (image == nullptr) {
        return false;
    }
    struct Free {
        NSVGimage* image;
        ~Free() { nsvgDelete(image); }
    } guard{image};

    // 1. Every path as cubics, y flipped (SVG runs down, the sketch up), in mm of the file.
    struct RawPath {
        std::vector<Cubic> cubics;
        bool closed = false;
    };
    std::vector<RawPath> paths;
    for (NSVGshape* shape = image->shapes; shape != nullptr; shape = shape->next) {
        if ((shape->flags & NSVG_FLAGS_VISIBLE) == 0) {
            continue;
        }
        for (NSVGpath* path = shape->paths; path != nullptr; path = path->next) {
            if (path->npts < 4) {
                ++out.skippedPaths;
                continue;
            }
            RawPath raw;
            raw.closed = path->closed != 0;
            const auto pt = [&](int k) {
                return SketchPoint{static_cast<double>(path->pts[2 * k]) * kPxToMm,
                                   -static_cast<double>(path->pts[2 * k + 1]) * kPxToMm};
            };
            for (int k = 0; k + 3 < path->npts; k += 3) {
                raw.cubics.push_back({pt(k), pt(k + 1), pt(k + 2), pt(k + 3)});
            }
            paths.push_back(std::move(raw));
        }
    }
    if (paths.empty()) {
        return false;
    }

    // 2. The box of the drawing (by sampling the curves), the scale and the centre.
    double minU = 1e300, maxU = -1e300, minV = 1e300, maxV = -1e300;
    for (const RawPath& path : paths) {
        for (const Cubic& c : path.cubics) {
            for (int s = 0; s <= 16; ++s) {
                const SketchPoint p = at(c, s / 16.0);
                minU = std::min(minU, p.u);
                maxU = std::max(maxU, p.u);
                minV = std::min(minV, p.v);
                maxV = std::max(maxV, p.v);
            }
        }
    }
    const double naturalW = maxU - minU;
    const double naturalH = maxV - minV;
    if (!(naturalW > 1e-9) && !(naturalH > 1e-9)) {
        return false;
    }
    out.naturalWidthMm = naturalW;
    out.naturalHeightMm = naturalH;
    // A drawing that is only a vertical line has no width: it keeps its size.
    const double scale = (widthMm > 0.0 && naturalW > 1e-9) ? widthMm / naturalW : 1.0;
    const double centreU = (minU + maxU) / 2.0;
    const double centreV = (minV + maxV) / 2.0;
    out.widthMm = naturalW * scale;
    out.heightMm = naturalH * scale;

    // 3. Classify and write the elements.
    for (RawPath& path : paths) {
        for (Cubic& c : path.cubics) {
            for (SketchPoint* p : {&c.p0, &c.p1, &c.p2, &c.p3}) {
                *p = {(p->u - centreU) * scale, (p->v - centreV) * scale};
            }
        }
        std::vector<Seg> segs;
        for (const Cubic& c : path.cubics) {
            Seg seg;
            seg.cubic = c;
            const double size = std::max(dist(c.p0, c.p3), 1e-9);
            const double tol = std::max(0.01, 0.0005 * size);
            if (dist(c.p0, c.p3) < 1e-9 && dist(c.p0, c.p1) < 1e-9 && dist(c.p0, c.p2) < 1e-9) {
                continue; // a point
            }
            if (isLine(c, tol)) {
                seg.kind = Class::line;
            } else if (auto arc = asArc(c, tol)) {
                seg.kind = Class::arc;
                seg.arc = *arc;
            }
            segs.push_back(seg);
        }
        if (path.closed && !segs.empty() &&
            dist(segs.back().cubic.p3, segs.front().cubic.p0) > 1e-9) {
            // nanosvg leaves a closed path open by its last segment: close it with a line.
            const SketchPoint a = segs.back().cubic.p3;
            const SketchPoint b = segs.front().cubic.p0;
            Seg closing;
            closing.cubic = {a, a, b, b};
            closing.kind = Class::line;
            segs.push_back(closing);
        }
        emitPath(segs, path.closed, 0.01, out.sketch);
        if (out.sketch.elements.size() > kSvgMaxElements) {
            out.sketch.elements.resize(kSvgMaxElements);
            ++out.skippedPaths;
            break;
        }
    }
    return !out.sketch.elements.empty();
}

} // namespace fission::io
