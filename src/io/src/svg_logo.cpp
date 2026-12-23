// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/svg_logo.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <nanosvg.h>
#include <string>
#include <string_view>

#include "svg_curves.h"

namespace fission::io {

namespace {

using geo::LogoSegment;
using svg::Cubic;
using svg::SketchPoint;

constexpr double kWidth = 100.0; // of the drawing as it is handed on
constexpr double kJoined = 0.01; // ends nearer than this belong together
constexpr double kThin = 0.002;  // narrower is a line that was filled
constexpr double kPaper = 0.92;  // lighter than this is the paper, not the ink

struct Loop {
    std::vector<Cubic> cubics;
    std::size_t shape = 0;
    bool closed = false; // the file says so
    bool line = false;   // drawn as a line, not filled
};

struct Shape {
    bool evenOdd = false;
    bool ink = true;
};

// Whether a shape is as light as paper. A gradient always is ink.
bool isPaper(const NSVGpaint& paint) {
    if (paint.type != NSVG_PAINT_COLOR) {
        return false;
    }
    const auto part = [&](unsigned shift) { return ((paint.color >> shift) & 0xffU) / 255.0; };
    return std::min({part(0), part(8), part(16)}) > kPaper;
}

// How many elements of a kind that nanosvg does not read the file has.
int countOf(std::string_view text, std::string_view element) {
    int count = 0;
    for (std::size_t at = text.find('<'); at != std::string_view::npos;
         at = text.find('<', at + 1)) {
        std::string_view name = text.substr(at + 1, text.find_first_of(" \t\r\n/>", at) - at - 1);
        if (const std::size_t colon = name.find(':'); colon != std::string_view::npos) {
            name.remove_prefix(colon + 1);
        }
        count += name == element ? 1 : 0;
    }
    return count;
}

// Whether the loop goes there and back on one line, so that nothing lies inside it. Not its area:
// the two halves of a bow tie cancel each other.
bool isThin(const std::vector<Cubic>& cubics) {
    const SketchPoint start = cubics.front().p0;
    std::vector<SketchPoint> points;
    for (const Cubic& c : cubics) {
        for (int i = 1; i <= 8; ++i) {
            points.push_back(svg::at(c, i / 8.0));
        }
    }
    const SketchPoint far = *std::ranges::max_element(
        points, {}, [&](const SketchPoint& p) { return svg::dist(start, p); });
    return std::ranges::all_of(
        points, [&](const SketchPoint& p) { return svg::distToLine(p, start, far) < kThin; });
}

// The number of loops that cross themselves or another one: a sweep over short straight pieces.
int crossedLoops(const std::vector<Loop>& loops) {
    struct Piece {
        SketchPoint a;
        SketchPoint b;
        std::size_t loop;
        std::size_t number; // along all curves, with a gap between two of them
        double low;
        double high;
    };
    std::vector<Piece> pieces;
    std::size_t number = 0;
    for (std::size_t i = 0; i < loops.size(); ++i) {
        for (const Cubic& c : loops[i].cubics) {
            ++number;
            const int parts = svg::isLine(c, 1e-3) ? 1 : 16;
            // Each reaches a little into the next one, so that no crossing falls between two.
            for (int k = 0; k < parts; ++k) {
                const SketchPoint a = svg::at(c, std::max((k - 0.1) / parts, 0.0));
                const SketchPoint b = svg::at(c, std::min((k + 1.1) / parts, 1.0));
                pieces.push_back({a, b, i, number++, std::min(a.u, b.u), std::max(a.u, b.u)});
            }
        }
    }
    std::ranges::sort(pieces, {}, &Piece::low);
    // How far (mm) p lies left of the line of `on`.
    const auto beside = [](const Piece& on, const SketchPoint& p) {
        const double length = std::max(svg::dist(on.a, on.b), 1e-12);
        return ((on.b.u - on.a.u) * (p.v - on.a.v) - (on.b.v - on.a.v) * (p.u - on.a.u)) / length;
    };
    constexpr double kClear = 1e-3; // touching is not crossing
    const auto parted = [&](const Piece& on, const Piece& other) {
        const double a = beside(on, other.a);
        const double b = beside(on, other.b);
        return (a > kClear && b < -kClear) || (a < -kClear && b > kClear);
    };
    std::vector<bool> crossed(loops.size(), false);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        for (std::size_t k = i + 1; k < pieces.size() && pieces[k].low <= pieces[i].high; ++k) {
            const bool neighbours = std::max(pieces[i].number, pieces[k].number) -
                                        std::min(pieces[i].number, pieces[k].number) ==
                                    1;
            if (!neighbours && (!crossed[pieces[i].loop] || !crossed[pieces[k].loop]) &&
                parted(pieces[i], pieces[k]) && parted(pieces[k], pieces[i])) {
                crossed[pieces[i].loop] = crossed[pieces[k].loop] = true;
            }
        }
    }
    return static_cast<int>(std::ranges::count(crossed, true));
}

LogoSegment segmentOf(const Cubic& c) {
    const auto point = [](const SketchPoint& p) { return geo::Point2d{p.u, p.v}; };
    const double tolerance = std::max(0.002, 0.0005 * svg::dist(c.p0, c.p3));
    LogoSegment segment;
    if (svg::isLine(c, tolerance)) {
        segment.kind = LogoSegment::Kind::line;
        segment.points = {point(c.p0), point(c.p3)};
    } else if (svg::asArc(c, tolerance)) {
        segment.kind = LogoSegment::Kind::arc;
        segment.points = {point(c.p0), point(svg::at(c, 0.5)), point(c.p3)};
    } else {
        segment.kind = LogoSegment::Kind::cubic;
        segment.points = {point(c.p0), point(c.p1), point(c.p2), point(c.p3)};
    }
    return segment;
}

} // namespace

SvgLogoError readSvgLogo(const std::vector<std::uint8_t>& bytes, SvgLogo& out) {
    out = {};
    std::string text(bytes.begin(), bytes.end()); // nanosvg edits the text
    if (text.find("<svg") == std::string::npos && text.find(":svg") == std::string::npos) {
        return SvgLogoError::unreadable;
    }
    for (const char* element : {"text", "image", "use"}) {
        out.leftOut += countOf(text, element);
    }
    NSVGimage* image = nsvgParse(text.data(), "px", 96.0F);
    if (image == nullptr) {
        return SvgLogoError::unreadable;
    }
    struct Free {
        NSVGimage* image;
        ~Free() { nsvgDelete(image); }
    } const guard{image};

    // 1. What is filled, as it stands in the file (y down), and the box of it.
    std::vector<Shape> shapes;
    std::vector<Loop> loops;
    constexpr double kFar = std::numeric_limits<double>::max();
    SketchPoint low{kFar, kFar};
    SketchPoint high{-kFar, -kFar};
    std::size_t segments = 0;
    for (const NSVGshape* shape = image->shapes; shape != nullptr; shape = shape->next) {
        const bool filled = shape->fill.type != NSVG_PAINT_NONE;
        const bool drawn = shape->stroke.type != NSVG_PAINT_NONE && shape->strokeWidth > 0.0F;
        if ((shape->flags & NSVG_FLAGS_VISIBLE) == 0 || shape->opacity <= 0.0F ||
            (!filled && !drawn)) {
            continue; // nobody sees it
        }
        shapes.push_back({!filled || shape->fillRule == NSVG_FILLRULE_EVENODD,
                          !isPaper(filled ? shape->fill : shape->stroke)});
        for (const NSVGpath* path = shape->paths; path != nullptr; path = path->next) {
            Loop loop;
            loop.shape = shapes.size() - 1;
            loop.closed = path->closed != 0;
            loop.line = !filled;
            const auto point = [&](int k) {
                return SketchPoint{static_cast<double>(path->pts[2 * k]),
                                   -static_cast<double>(path->pts[2 * k + 1])};
            };
            for (int k = 0; k + 3 < path->npts; k += 3) {
                loop.cubics.push_back({point(k), point(k + 1), point(k + 2), point(k + 3)});
            }
            segments += loop.cubics.size();
            for (const Cubic& c : loop.cubics) {
                for (int i = 0; i <= 16; ++i) {
                    const SketchPoint p = svg::at(c, i / 16.0);
                    low = {std::min(low.u, p.u), std::min(low.v, p.v)};
                    high = {std::max(high.u, p.u), std::max(high.v, p.v)};
                }
            }
            loops.push_back(std::move(loop));
        }
    }
    if (segments > kLogoMaxSegments) {
        return SvgLogoError::tooDetailed;
    }
    const double wide = std::max(high.u - low.u, high.v - low.v);
    if (loops.empty() || !(wide > 1e-9)) {
        return SvgLogoError::nothingFilled;
    }

    // 2. Closed loops in the middle of the plane, each corner one point.
    const double scale = kWidth / wide;
    out.middle = {(low.u + high.u) / 2.0, (low.v + high.v) / 2.0};
    out.perPixel = scale;
    std::vector<Loop> kept;
    for (Loop& loop : loops) {
        std::vector<Cubic> cubics;
        for (Cubic c : loop.cubics) {
            for (SketchPoint* p : {&c.p0, &c.p1, &c.p2, &c.p3}) {
                *p = {(p->u - (low.u + high.u) / 2.0) * scale,
                      (p->v - (low.v + high.v) / 2.0) * scale};
            }
            if (std::max({svg::dist(c.p0, c.p1), svg::dist(c.p0, c.p2), svg::dist(c.p0, c.p3)}) >
                1e-3) {
                if (!cubics.empty()) {
                    c.p0 = cubics.back().p3;
                }
                cubics.push_back(c);
            }
        }
        bool wasOpen = false;
        if (!cubics.empty()) {
            const SketchPoint a = cubics.back().p3;
            const SketchPoint b = cubics.front().p0;
            if (svg::dist(a, b) <= kJoined) {
                cubics.back().p3 = b;
            } else {
                wasOpen = !loop.closed; // a closed one only leaves out its last straight piece
                cubics.push_back({a, a, b, b});
            }
        }
        if (cubics.empty() || (wasOpen && loop.line) || isThin(cubics)) {
            ++out.leftOut;
            continue;
        }
        out.closed += wasOpen ? 1 : 0;
        out.lines += loop.line ? 1 : 0;
        loop.cubics = std::move(cubics);
        kept.push_back(std::move(loop));
    }
    if (kept.empty()) {
        return SvgLogoError::nothingFilled;
    }
    out.crossed = crossedLoops(kept);

    // 3. A drawing in white only is meant for a dark ground: then all of it is ink.
    const bool anyInk =
        std::ranges::any_of(kept, [&](const Loop& loop) { return shapes[loop.shape].ink; });
    low = {kFar, kFar};
    high = {-kFar, -kFar};
    std::size_t last = shapes.size();
    for (const Loop& loop : kept) {
        if (loop.shape != last) {
            last = loop.shape;
            out.drawing.shapes.push_back({{}, shapes[last].evenOdd, !anyInk || shapes[last].ink});
        }
        std::vector<LogoSegment>& made = out.drawing.shapes.back().loops.emplace_back();
        for (const Cubic& c : loop.cubics) {
            made.push_back(segmentOf(c));
            for (int i = 0; i <= 16 && out.drawing.shapes.back().ink; ++i) {
                const SketchPoint p = svg::at(c, i / 16.0);
                low = {std::min(low.u, p.u), std::min(low.v, p.v)};
                high = {std::max(high.u, p.u), std::max(high.v, p.v)};
            }
        }
    }
    out.ratio = (high.v - low.v) / std::max(high.u - low.u, 1e-3);
    return SvgLogoError::none;
}

} // namespace fission::io
