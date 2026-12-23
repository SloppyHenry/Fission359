// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/text_layout.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fission::geo {

namespace {

constexpr double kDegree = std::numbers::pi / 180.0;

// The middle of a letter on its straight line, from the start of the line.
struct Spot {
    double middle = 0.0;
    double half = 0.0; // half its width
};

struct Line {
    std::vector<Spot> letters;
    double width = 0.0; // without the spacing behind the last letter
};

std::optional<std::vector<Line>> linesOf(const std::vector<std::vector<double>>& advances,
                                         const TextLayoutSpec& spec) {
    if (!std::isfinite(spec.letterSpacing) || !std::isfinite(spec.lineHeight) ||
        !std::isfinite(spec.bend)) {
        return std::nullopt;
    }
    std::vector<Line> lines;
    for (const std::vector<double>& widths : advances) {
        Line& line = lines.emplace_back();
        double x = 0.0;
        for (const double width : widths) {
            if (!std::isfinite(width)) {
                return std::nullopt;
            }
            line.letters.push_back({x + width / 2.0, width / 2.0});
            line.width = x + width;
            x += width + spec.letterSpacing;
        }
    }
    return lines;
}

// What part of the free room is left of a line.
double shareBefore(TextAlign align) {
    return align == TextAlign::left ? 0.0 : align == TextAlign::centre ? 0.5 : 1.0;
}

GlyphPlace place(std::size_t line, std::size_t column, Point2d middle, double half, double angle) {
    return {line,
            column,
            {middle.x - half * std::cos(angle), middle.y - half * std::sin(angle)},
            angle / kDegree};
}

// A chain of lines that can be asked for the point at a length along it.
class Way {
public:
    explicit Way(const std::vector<Point2d>& points) {
        for (const Point2d& p : points) {
            const double step =
                points_.empty() ? 0.0 : std::hypot(p.x - points_.back().x, p.y - points_.back().y);
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || (!points_.empty() && step <= 0.0)) {
                continue;
            }
            length_.push_back(points_.empty() ? 0.0 : length_.back() + step);
            points_.push_back(p);
        }
    }
    double length() const { return length_.empty() ? 0.0 : length_.back(); }

    Point2d at(double s) const {
        s = std::clamp(s, 0.0, length());
        const auto next = std::upper_bound(length_.begin() + 1, length_.end() - 1, s);
        const auto i = static_cast<std::size_t>(next - length_.begin());
        const double t = (s - length_[i - 1]) / (length_[i] - length_[i - 1]);
        return {points_[i - 1].x + t * (points_[i].x - points_[i - 1].x),
                points_[i - 1].y + t * (points_[i].y - points_[i - 1].y)};
    }

private:
    std::vector<Point2d> points_;
    std::vector<double> length_;
};

} // namespace

std::optional<TextAlign> parseTextAlign(const std::string& word) {
    if (word == "left") {
        return TextAlign::left;
    }
    if (word == "centre") {
        return TextAlign::centre;
    }
    if (word == "right") {
        return TextAlign::right;
    }
    return std::nullopt;
}

std::optional<std::vector<GlyphPlace>> layOutText(const std::vector<std::vector<double>>& advances,
                                                  const TextLayoutSpec& spec) {
    const auto lines = linesOf(advances, spec);
    if (!lines || std::abs(spec.bend) > kMostTextBend) {
        return std::nullopt;
    }
    double widest = 0.0;
    for (const Line& line : *lines) {
        widest = std::max(widest, line.width);
    }
    const double bend = spec.bend * kDegree;
    const bool straight = std::abs(bend) < 1e-9 || !(widest > 0.0);
    const double radius = straight ? 0.0 : widest / std::abs(bend);
    const double side = bend > 0.0 ? 1.0 : -1.0; // +1: the middle of the circle lies below

    std::vector<GlyphPlace> places;
    for (std::size_t i = 0; i < lines->size(); ++i) {
        const Line& line = (*lines)[i];
        const double start = -widest / 2.0 + shareBefore(spec.align) * (widest - line.width);
        const double down = static_cast<double>(i) * spec.lineHeight;
        const double own = radius - side * down; // the circle this line runs on
        if (!straight && !line.letters.empty() &&
            (!(own > 0.0) || std::max(-start, start + line.width) > own * std::numbers::pi)) {
            return std::nullopt;
        }
        for (std::size_t k = 0; k < line.letters.size(); ++k) {
            const double s = start + line.letters[k].middle;
            const double half = line.letters[k].half;
            if (straight) {
                places.push_back(place(i, k, {s, -down}, half, 0.0));
            } else {
                const double angle = s / own;
                places.push_back(
                    place(i, k, {own * std::sin(angle), side * (own * std::cos(angle) - radius)},
                          half, -side * angle));
            }
        }
    }
    return places;
}

std::optional<std::vector<GlyphPlace>>
layOutTextOnPath(const std::vector<std::vector<double>>& advances, const TextLayoutSpec& spec,
                 const std::vector<Point2d>& path) {
    const auto lines = linesOf(advances, spec);
    const Way way(path);
    if (!lines || !(way.length() > 0.0)) {
        return std::nullopt;
    }
    std::vector<GlyphPlace> places;
    for (std::size_t i = 0; i < lines->size(); ++i) {
        const Line& line = (*lines)[i];
        const double room = way.length() - line.width;
        if (room < -1e-9) {
            return std::nullopt;
        }
        const double start = shareBefore(spec.align) * std::max(room, 0.0);
        const double down = static_cast<double>(i) * spec.lineHeight;
        for (std::size_t k = 0; k < line.letters.size(); ++k) {
            const double s = start + line.letters[k].middle;
            // The letter stands on the chord under it, so it does not wobble with the short lines.
            const double half = std::max(line.letters[k].half, 1e-3);
            const Point2d from = way.at(s - half);
            const Point2d to = way.at(s + half);
            const double angle = std::atan2(to.y - from.y, to.x - from.x);
            const Point2d on = way.at(s);
            places.push_back(place(i, k,
                                   {on.x + down * std::sin(angle), on.y - down * std::cos(angle)},
                                   line.letters[k].half, angle));
        }
    }
    return places;
}

} // namespace fission::geo
