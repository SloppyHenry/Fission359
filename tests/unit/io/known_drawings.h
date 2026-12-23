// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Drawings whose ink area is known exactly, for the tracer (AP-4.5c) and for what is made from
// traced outlines (AP-4.5d).

#pragma once

#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/io/trace.h"

namespace fission::tests {

// A picture of `size` x `size` pixels: `ink(x, y)` true = black on white, with a soft edge of
// about one pixel (4x4 supersampling), as a scanner makes it.
inline io::GrayImage draw(int size, const std::function<bool(double, double)>& ink) {
    io::GrayImage image;
    image.width = size;
    image.height = size;
    image.pixels.resize(static_cast<std::size_t>(size) * static_cast<std::size_t>(size));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy) {
                for (int sx = 0; sx < 4; ++sx) {
                    hits += ink(x + (sx + 0.5) / 4.0, y + (sy + 0.5) / 4.0) ? 1 : 0;
                }
            }
            image.pixels[static_cast<std::size_t>(y * size + x)] =
                static_cast<std::uint8_t>(255 - hits * 255 / 16);
        }
    }
    return image;
}

inline double shoelace(const std::vector<core::SketchPoint>& p) {
    double sum = 0.0;
    for (std::size_t i = 0; i < p.size(); ++i) {
        const auto& a = p[i];
        const auto& b = p[(i + 1) % p.size()];
        sum += a.u * b.v - b.u * a.v;
    }
    return std::abs(sum) / 2.0;
}

struct Known {
    const char* name;
    std::function<bool(double, double)> ink;
    double area; ///< exact ink area in pixels
};

inline bool inPolygon(const std::vector<core::SketchPoint>& poly, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if (((poly[i].v > y) != (poly[j].v > y)) &&
            (x < (poly[j].u - poly[i].u) * (y - poly[i].v) / (poly[j].v - poly[i].v) + poly[i].u)) {
            in = !in;
        }
    }
    return in;
}

inline Known polygon(const char* name, std::vector<core::SketchPoint> poly) {
    const double area = shoelace(poly);
    return {name, [poly](double x, double y) { return inPolygon(poly, x, y); }, area};
}

/// Ten drawings of 400 x 400 pixels.
inline std::vector<Known> knownDrawings() {
    std::vector<core::SketchPoint> heart;
    for (int i = 0; i < 720; ++i) {
        const double t = 2.0 * M_PI * i / 720.0;
        heart.push_back({200 + 8.0 * 16.0 * std::pow(std::sin(t), 3),
                         190 - 8.0 * (13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) -
                                      std::cos(4 * t))});
    }
    std::vector<core::SketchPoint> star;
    for (int i = 0; i < 10; ++i) {
        const double r = i % 2 == 0 ? 150.0 : 62.0;
        const double a = -M_PI / 2 + i * M_PI / 5;
        star.push_back({200 + r * std::cos(a), 200 + r * std::sin(a)});
    }
    std::vector<core::SketchPoint> ell;
    for (int i = 0; i < 720; ++i) {
        const double t = 2.0 * M_PI * i / 720.0;
        ell.push_back({200 + 150.0 * std::cos(t), 200 + 80.0 * std::sin(t)});
    }
    return {
        {"circle", [](double x, double y) { return std::hypot(x - 200, y - 200) <= 140; },
         M_PI * 140 * 140},
        polygon("ellipse", ell),
        polygon("square", {{80, 80}, {320, 80}, {320, 320}, {80, 320}}),
        polygon("tilted rectangle", {{120, 80}, {330, 140}, {290, 300}, {80, 240}}),
        polygon("star", star),
        polygon("heart", heart),
        {"ring",
         [](double x, double y) {
             const double d = std::hypot(x - 200, y - 200);
             return d <= 150 && d >= 90;
         },
         M_PI * (150.0 * 150.0 - 90.0 * 90.0)},
        polygon("letter L", {{100, 60}, {170, 60}, {170, 270}, {320, 270}, {320, 340}, {100, 340}}),
        {"two dots and a bar",
         [](double x, double y) {
             return std::hypot(x - 110, y - 120) <= 50 || std::hypot(x - 290, y - 120) <= 50 ||
                    (x >= 90 && x <= 310 && y >= 270 && y <= 320);
         },
         2 * M_PI * 50 * 50 + 220.0 * 50.0},
        {"half-moon",
         [](double x, double y) {
             return std::hypot(x - 200, y - 200) <= 140 && std::hypot(x - 250, y - 200) > 110;
         },
         0.0 /* measured below */},
    };
}

} // namespace fission::tests
