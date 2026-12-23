// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/trace.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <utility>

namespace fission::io {

namespace {

using core::SketchElementKind;
using core::SketchPoint;
using Polygon = std::vector<SketchPoint>;

constexpr double kPi = std::numbers::pi;

double dist(const SketchPoint& a, const SketchPoint& b) {
    return std::hypot(a.u - b.u, a.v - b.v);
}

// --- grey values ----------------------------------------------------------------------------

std::vector<double> boxBlur(const std::vector<double>& in, int w, int h, int radius) {
    std::vector<double> sum(static_cast<std::size_t>(w + 1) * static_cast<std::size_t>(h + 1), 0.0);
    const auto at = [&](int x, int y) -> double& {
        return sum[static_cast<std::size_t>(y) * static_cast<std::size_t>(w + 1) +
                   static_cast<std::size_t>(x)];
    };
    for (int y = 0; y < h; ++y) {
        double row = 0.0;
        for (int x = 0; x < w; ++x) {
            row += in[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                      static_cast<std::size_t>(x)];
            at(x + 1, y + 1) = at(x + 1, y) + row;
        }
    }
    std::vector<double> out(in.size());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - radius);
            const int x1 = std::min(w, x + radius + 1);
            const int y0 = std::max(0, y - radius);
            const int y1 = std::min(h, y + radius + 1);
            const double total = at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0);
            out[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                static_cast<std::size_t>(x)] = total / ((x1 - x0) * (y1 - y0));
        }
    }
    return out;
}

// The paper: the lightest value nearby (a grey maximum), then smoothed.
std::vector<double> estimateBackground(const GrayImage& image) {
    const int w = image.width;
    const int h = image.height;
    const int radius = std::max(2, std::max(w, h) / 20);
    std::vector<double> value(image.pixels.begin(), image.pixels.end());
    // Separable maximum filter.
    std::vector<double> tmp(value.size());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double best = 0.0;
            for (int k = std::max(0, x - radius); k <= std::min(w - 1, x + radius); ++k) {
                best = std::max(best, value[static_cast<std::size_t>(y * w + k)]);
            }
            tmp[static_cast<std::size_t>(y * w + x)] = best;
        }
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double best = 0.0;
            for (int k = std::max(0, y - radius); k <= std::min(h - 1, y + radius); ++k) {
                best = std::max(best, tmp[static_cast<std::size_t>(k * w + x)]);
            }
            value[static_cast<std::size_t>(y * w + x)] = best;
        }
    }
    return boxBlur(boxBlur(value, w, h, radius), w, h, radius);
}

std::vector<double> prepared(const GrayImage& image, const TraceOptions& options) {
    std::vector<double> value(image.pixels.begin(), image.pixels.end());
    if (options.evenOut) {
        const std::vector<double> paper = estimateBackground(image);
        for (std::size_t i = 0; i < value.size(); ++i) {
            value[i] = std::min(255.0, value[i] * 255.0 / std::max(paper[i], 1.0));
        }
    }
    if (options.lightInk) {
        for (double& v : value) {
            v = 255.0 - v;
        }
    }
    return value;
}

// --- specks ---------------------------------------------------------------------------------

// Removes ink blobs and background holes under `minArea` pixels by flipping them in `field`
// (> 0 = ink). Returns how many were removed.
int removeSpecks(std::vector<double>& field, int w, int h, int minArea) {
    std::vector<int> label(field.size(), -1);
    int removed = 0;
    std::vector<std::size_t> stack;
    for (std::size_t start = 0; start < field.size(); ++start) {
        if (label[start] >= 0) {
            continue;
        }
        const bool ink = field[start] > 0.0;
        std::vector<std::size_t> members;
        bool touchesBorder = false;
        stack.assign(1, start);
        label[start] = 1;
        while (!stack.empty()) {
            const std::size_t at = stack.back();
            stack.pop_back();
            members.push_back(at);
            const int x = static_cast<int>(at % static_cast<std::size_t>(w));
            const int y = static_cast<int>(at / static_cast<std::size_t>(w));
            touchesBorder = touchesBorder || x == 0 || y == 0 || x == w - 1 || y == h - 1;
            const int nx[4] = {x - 1, x + 1, x, x};
            const int ny[4] = {y, y, y - 1, y + 1};
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) {
                    continue;
                }
                const std::size_t next =
                    static_cast<std::size_t>(ny[k]) * static_cast<std::size_t>(w) +
                    static_cast<std::size_t>(nx[k]);
                if (label[next] < 0 && (field[next] > 0.0) == ink) {
                    label[next] = 1;
                    stack.push_back(next);
                }
            }
        }
        // Ink blobs under the size go; holes inside ink (not at the border) under it are filled.
        if (static_cast<int>(members.size()) < minArea && (ink || !touchesBorder)) {
            for (const std::size_t m : members) {
                field[m] = ink ? -1.0 : 1.0;
            }
            ++removed;
        }
    }
    return removed;
}

// --- marching squares -----------------------------------------------------------------------

// Edges of a cell: 0 top (a-b), 1 right (b-c), 2 bottom (d-c), 3 left (a-d).
struct Segment {
    int from;
    int to;
};

int cellSegments(int mask, bool centreInside, Segment out[2]) {
    // bits: a = 1 (top-left), b = 2 (top-right), c = 4 (bottom-right), d = 8 (bottom-left).
    // Direction: the ink is on the right-hand side of the travel direction (screen coordinates).
    switch (mask) {
    case 1:
        out[0] = {0, 3};
        return 1;
    case 2:
        out[0] = {1, 0};
        return 1;
    case 4:
        out[0] = {2, 1};
        return 1;
    case 8:
        out[0] = {3, 2};
        return 1;
    case 3:
        out[0] = {1, 3};
        return 1;
    case 12:
        out[0] = {3, 1};
        return 1;
    case 9:
        out[0] = {0, 2};
        return 1;
    case 6:
        out[0] = {2, 0};
        return 1;
    case 14:
        out[0] = {3, 0};
        return 1;
    case 13:
        out[0] = {0, 1};
        return 1;
    case 11:
        out[0] = {1, 2};
        return 1;
    case 7:
        out[0] = {2, 3};
        return 1;
    case 5: // a and c inside
        if (centreInside) {
            out[0] = {1, 0};
            out[1] = {3, 2};
        } else {
            out[0] = {0, 3};
            out[1] = {2, 1};
        }
        return 2;
    case 10: // b and d inside
        if (centreInside) {
            out[0] = {3, 0};
            out[1] = {1, 2};
        } else {
            out[0] = {1, 0};
            out[1] = {3, 2};
        }
        return 2;
    default:
        return 0;
    }
}

std::vector<Polygon> contours(const std::vector<double>& field, int w, int h) {
    // A border of one background pixel all around closes every contour.
    const int W = w + 2;
    const int H = h + 2;
    const auto value = [&](int x, int y) {
        if (x < 1 || y < 1 || x > w || y > h) {
            return -1.0;
        }
        return field[static_cast<std::size_t>(y - 1) * static_cast<std::size_t>(w) +
                     static_cast<std::size_t>(x - 1)];
    };
    // An edge is identified by (x, y, horizontal?) of its first corner; the crossing is
    // interpolated where the value changes sign.
    const auto key = [&](int x, int y, bool horizontal) {
        return (static_cast<long long>(y) * W + x) * 2 + (horizontal ? 0 : 1);
    };
    std::map<long long, SketchPoint> point;
    std::map<long long, long long> next;
    const auto crossing = [&](int x0, int y0, int x1, int y1) {
        const double a = value(x0, y0);
        const double b = value(x1, y1);
        const double t = a / (a - b);
        return SketchPoint{x0 + (x1 - x0) * t, y0 + (y1 - y0) * t};
    };
    for (int y = 0; y + 1 < H; ++y) {
        for (int x = 0; x + 1 < W; ++x) {
            const double a = value(x, y);
            const double b = value(x + 1, y);
            const double c = value(x + 1, y + 1);
            const double d = value(x, y + 1);
            const int mask = (a > 0 ? 1 : 0) | (b > 0 ? 2 : 0) | (c > 0 ? 4 : 0) | (d > 0 ? 8 : 0);
            Segment segments[2];
            const int count = cellSegments(mask, (a + b + c + d) > 0.0, segments);
            const long long ids[4] = {key(x, y, true), key(x + 1, y, false), key(x, y + 1, true),
                                      key(x, y, false)};
            const auto place = [&](int edge) {
                switch (edge) {
                case 0:
                    return crossing(x, y, x + 1, y);
                case 1:
                    return crossing(x + 1, y, x + 1, y + 1);
                case 2:
                    return crossing(x, y + 1, x + 1, y + 1);
                default:
                    return crossing(x, y, x, y + 1);
                }
            };
            for (int s = 0; s < count; ++s) {
                point[ids[segments[s].from]] = place(segments[s].from);
                point[ids[segments[s].to]] = place(segments[s].to);
                next[ids[segments[s].from]] = ids[segments[s].to];
            }
        }
    }
    std::vector<Polygon> loops;
    std::map<long long, bool> used;
    for (const auto& [start, unused] : next) {
        if (used[start]) {
            continue;
        }
        Polygon loop;
        long long at = start;
        while (!used[at]) {
            used[at] = true;
            const SketchPoint p = point[at];
            loop.push_back({p.u - 1.0, p.v - 1.0}); // back to image pixel coordinates
            const auto found = next.find(at);
            if (found == next.end()) {
                break;
            }
            at = found->second;
        }
        if (loop.size() >= 3 && at == start) {
            loops.push_back(std::move(loop));
        }
    }
    return loops;
}

// --- simplify and fit -----------------------------------------------------------------------

double distToSegment(const SketchPoint& p, const SketchPoint& a, const SketchPoint& b) {
    const double dx = b.u - a.u;
    const double dy = b.v - a.v;
    const double len2 = dx * dx + dy * dy;
    double t = len2 > 0.0 ? ((p.u - a.u) * dx + (p.v - a.v) * dy) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return dist(p, {a.u + t * dx, a.v + t * dy});
}

// Douglas-Peucker on points[first..last] (inclusive); marks the points to keep.
void simplifyRun(const Polygon& points, std::size_t first, std::size_t last, double tolerance,
                 std::vector<bool>& keep) {
    if (last <= first + 1) {
        return;
    }
    double worst = 0.0;
    std::size_t at = first;
    for (std::size_t i = first + 1; i < last; ++i) {
        const double d = distToSegment(points[i], points[first], points[last]);
        if (d > worst) {
            worst = d;
            at = i;
        }
    }
    if (worst > tolerance) {
        keep[at] = true;
        simplifyRun(points, first, at, tolerance, keep);
        simplifyRun(points, at, last, tolerance, keep);
    }
}

// The points of a closed contour that stay after simplifying (it starts at the two points that are
// farthest apart so that the start is no accident).
Polygon simplifyClosed(const Polygon& loop, double tolerance) {
    std::size_t a = 0;
    for (std::size_t i = 1; i < loop.size(); ++i) {
        if (dist(loop[i], loop[0]) > dist(loop[a], loop[0])) {
            a = i;
        }
    }
    std::size_t b = 0;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        if (dist(loop[i], loop[a]) > dist(loop[b], loop[a])) {
            b = i;
        }
    }
    if (a > b) {
        std::swap(a, b);
    }
    Polygon rotated;
    for (std::size_t i = a; i < loop.size(); ++i) {
        rotated.push_back(loop[i]);
    }
    for (std::size_t i = 0; i < a; ++i) {
        rotated.push_back(loop[i]);
    }
    rotated.push_back(rotated.front());
    const std::size_t split = b - a;
    std::vector<bool> keep(rotated.size(), false);
    keep.front() = keep.back() = keep[split] = true;
    simplifyRun(rotated, 0, split, tolerance, keep);
    simplifyRun(rotated, split, rotated.size() - 1, tolerance, keep);
    Polygon out;
    for (std::size_t i = 0; i + 1 < rotated.size(); ++i) {
        if (keep[i]) {
            out.push_back(rotated[i]);
        }
    }
    return out;
}

struct CircleFit {
    SketchPoint centre;
    double radius = 0.0;
    double worst = 0.0; ///< largest distance of a point from the circle
};

std::optional<CircleFit> fitCircle(const Polygon& points) {
    // Algebraic fit (Kåsa): solves for the centre in the least-squares sense.
    const double n = static_cast<double>(points.size());
    double mu = 0, mv = 0;
    for (const SketchPoint& p : points) {
        mu += p.u / n;
        mv += p.v / n;
    }
    double suu = 0, svv = 0, suv = 0, suuu = 0, svvv = 0, suvv = 0, svuu = 0;
    for (const SketchPoint& p : points) {
        const double u = p.u - mu;
        const double v = p.v - mv;
        suu += u * u;
        svv += v * v;
        suv += u * v;
        suuu += u * u * u;
        svvv += v * v * v;
        suvv += u * v * v;
        svuu += v * u * u;
    }
    const double det = suu * svv - suv * suv;
    if (std::abs(det) < 1e-12) {
        return std::nullopt;
    }
    const double r1 = 0.5 * (suuu + suvv);
    const double r2 = 0.5 * (svvv + svuu);
    const double uc = (r1 * svv - r2 * suv) / det;
    const double vc = (r2 * suu - r1 * suv) / det;
    CircleFit fit;
    fit.centre = {uc + mu, vc + mv};
    double sum = 0.0;
    for (const SketchPoint& p : points) {
        sum += dist(p, fit.centre) / n;
    }
    fit.radius = sum;
    for (const SketchPoint& p : points) {
        fit.worst = std::max(fit.worst, std::abs(dist(p, fit.centre) - fit.radius));
    }
    return fit;
}

double turnAt(const Polygon& v, std::size_t i) {
    const SketchPoint& a = v[(i + v.size() - 1) % v.size()];
    const SketchPoint& b = v[i];
    const SketchPoint& c = v[(i + 1) % v.size()];
    const double a1 = std::atan2(b.v - a.v, b.u - a.u);
    const double a2 = std::atan2(c.v - b.v, c.u - b.u);
    double d = std::abs(a2 - a1);
    if (d > kPi) {
        d = 2.0 * kPi - d;
    }
    return d;
}

void add(core::SketchData& data, SketchElementKind kind, std::vector<SketchPoint> points) {
    data.elements.emplace_back(data.allocateId(kind), kind, std::move(points));
}

// One closed contour -> a circle, or lines and splines split at the corners.
void fitContour(const Polygon& raw, double tolerance, core::SketchData& data, Polygon& preview) {
    const Polygon poly = simplifyClosed(raw, tolerance);
    if (poly.size() < 3) {
        return;
    }
    preview = poly;
    // A round contour: all of its raw points lie on one circle.
    if (const auto circle = fitCircle(raw)) {
        if (circle->radius > 3.0 && circle->worst <= std::max(tolerance, 0.012 * circle->radius)) {
            add(data, SketchElementKind::circle,
                {circle->centre, {circle->centre.u + circle->radius, circle->centre.v}});
            return;
        }
    }
    // Corners of the simplified contour: a turn sharper than 40 degrees.
    const std::size_t n = poly.size();
    std::vector<std::size_t> corners;
    for (std::size_t i = 0; i < n; ++i) {
        if (turnAt(poly, i) > 40.0 * kPi / 180.0) {
            corners.push_back(i);
        }
    }
    if (corners.empty()) {
        Polygon through = poly;
        through.push_back(poly.front()); // closed spline: the last point equals the first
        add(data, SketchElementKind::spline, std::move(through));
        return;
    }
    for (std::size_t c = 0; c < corners.size(); ++c) {
        const std::size_t from = corners[c];
        const std::size_t to = corners[(c + 1) % corners.size()];
        Polygon run;
        for (std::size_t i = from;; i = (i + 1) % n) {
            run.push_back(poly[i]);
            if (i == to && run.size() > 1) {
                break;
            }
            if (run.size() > n + 1) {
                break;
            }
        }
        if (run.size() == 2) {
            add(data, SketchElementKind::line, {run.front(), run.back()});
        } else if (run.size() > 2) {
            add(data, SketchElementKind::spline, std::move(run));
        }
    }
}

} // namespace

GrayImage evenedOut(const GrayImage& image) {
    GrayImage out = image;
    if (image.width < 2 || image.height < 2) {
        return out;
    }
    const std::vector<double> paper = estimateBackground(image);
    for (std::size_t i = 0; i < out.pixels.size(); ++i) {
        const double v = std::min(255.0, image.pixels[i] * 255.0 / std::max(paper[i], 1.0));
        out.pixels[i] = static_cast<std::uint8_t>(std::lround(v));
    }
    return out;
}

int otsuThreshold(const GrayImage& image) {
    long long histogram[256] = {};
    for (const std::uint8_t v : image.pixels) {
        ++histogram[v];
    }
    const double total = static_cast<double>(image.pixels.size());
    if (total <= 0.0) {
        return 128;
    }
    double sumAll = 0.0;
    for (int i = 0; i < 256; ++i) {
        sumAll += i * static_cast<double>(histogram[i]);
    }
    double weightBack = 0.0;
    double sumBack = 0.0;
    double bestVariance = -1.0;
    int best = 128;
    for (int t = 0; t < 256; ++t) {
        weightBack += static_cast<double>(histogram[t]);
        if (weightBack <= 0.0) {
            continue;
        }
        const double weightFront = total - weightBack;
        if (weightFront <= 0.0) {
            break;
        }
        sumBack += t * static_cast<double>(histogram[t]);
        const double meanBack = sumBack / weightBack;
        const double meanFront = (sumAll - sumBack) / weightFront;
        const double variance =
            weightBack * weightFront * (meanBack - meanFront) * (meanBack - meanFront);
        if (variance > bestVariance) {
            bestVariance = variance;
            best = t;
        }
    }
    // Pixels <= t are the dark class; "below the threshold" means < t + 1.
    return std::clamp(best + 1, 1, 255);
}

bool needsBackgroundFix(const GrayImage& image) {
    if (image.width < 16 || image.height < 16) {
        return false;
    }
    // A big filled drawing darkens the estimated paper, too, and evening it out would eat the
    // drawing. But it has next to nothing between ink and paper, and its dark parts are as dark as
    // ink; a shadow has many greys or is lighter than that.
    std::vector<std::uint8_t> values = image.pixels;
    std::sort(values.begin(), values.end());
    const double darkest = values[values.size() / 20];
    const double brightest = values[values.size() - 1 - values.size() / 20];
    const double quarter = (brightest - darkest) / 4.0;
    const auto between = std::count_if(values.begin(), values.end(), [&](std::uint8_t v) {
        return v > darkest + quarter && v < brightest - quarter;
    });
    if (darkest < 0.35 * brightest &&
        static_cast<double>(between) < 0.05 * static_cast<double>(values.size())) {
        return false;
    }
    const std::vector<double> paper = estimateBackground(image);
    std::vector<double> sorted = paper;
    std::sort(sorted.begin(), sorted.end());
    const double low = sorted[sorted.size() / 20];
    const double high = sorted[sorted.size() - 1 - sorted.size() / 20];
    return high - low > 40.0;
}

bool traceImage(const GrayImage& image, const TraceOptions& options, double widthMm,
                TraceResult& out) {
    out = {};
    const int w = image.width;
    const int h = image.height;
    if (w < 2 || h < 2 ||
        image.pixels.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {
        return false;
    }
    // The threshold is chosen on the prepared grey values, so that it fits what is traced.
    const std::vector<double> grey = prepared(image, options);
    GrayImage flat;
    flat.width = w;
    flat.height = h;
    flat.pixels.resize(grey.size());
    for (std::size_t i = 0; i < grey.size(); ++i) {
        flat.pixels[i] = static_cast<std::uint8_t>(std::lround(std::clamp(grey[i], 0.0, 255.0)));
    }
    out.threshold =
        options.threshold >= 0 ? std::clamp(options.threshold, 1, 255) : otsuThreshold(flat);
    // Positive = ink. The pixel is dark when its value is under the threshold.
    std::vector<double> field(grey.size());
    for (std::size_t i = 0; i < grey.size(); ++i) {
        field[i] = out.threshold - grey[i] - 0.5;
    }
    const int minArea = std::max(8, static_cast<int>(1.5e-4 * w * h));
    out.specks = removeSpecks(field, w, h, minArea);

    std::vector<Polygon> loops = contours(field, w, h);
    double minU = 1e300, maxU = -1e300, minV = 1e300, maxV = -1e300;
    std::vector<Polygon> previews;
    core::SketchData data;
    for (const Polygon& loop : loops) {
        Polygon preview;
        fitContour(loop, options.tolerancePx, data, preview);
        if (!preview.empty()) {
            previews.push_back(std::move(preview));
        }
        for (const SketchPoint& p : loop) {
            minU = std::min(minU, p.u);
            maxU = std::max(maxU, p.u);
            minV = std::min(minV, p.v);
            maxV = std::max(maxV, p.v);
        }
    }
    if (data.elements.empty() || !(maxU - minU > 1e-9)) {
        return false;
    }
    out.widthPx = maxU - minU;
    out.heightPx = maxV - minV;
    const double scale = widthMm > 0.0 ? widthMm / out.widthPx : 1.0;
    const double cu = (minU + maxU) / 2.0;
    const double cv = (minV + maxV) / 2.0;
    // Pixels run down, the sketch up: flip v. An arc or circle needs no further care (uniform
    // scaling and a mirror keep circles circles; no arcs are made here).
    for (core::SketchElement& e : data.elements) {
        for (SketchPoint& p : e.points) {
            p = {(p.u - cu) * scale, -(p.v - cv) * scale};
        }
    }
    out.outlines = std::move(previews);
    out.widthMm = out.widthPx * scale;
    out.heightMm = out.heightPx * scale;
    out.sketch = std::move(data);
    return true;
}

} // namespace fission::io
