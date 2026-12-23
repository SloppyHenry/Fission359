// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "vessel_outline.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace fission::features {

using geo::Point2d;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kTurn = 2.0 * kPi;
constexpr int kSamples = 4; ///< places looked at on every side

Point2d onRay(double angle, double radius) {
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

Point2d between(const Point2d& a, const Point2d& b, double part) {
    return {a.x + part * (b.x - a.x), a.y + part * (b.y - a.y)};
}

// The same rays once each, in order from 0 to a full turn.
std::vector<double> inOrder(std::vector<double> angles) {
    for (double& angle : angles) {
        angle = std::fmod(angle, kTurn);
        if (angle < 0.0) {
            angle += kTurn;
        }
        if (angle > kTurn - 1e-9) {
            angle = 0.0;
        }
    }
    std::sort(angles.begin(), angles.end());
    angles.erase(
        std::unique(angles.begin(), angles.end(), [](double a, double b) { return b - a < 1e-9; }),
        angles.end());
    return angles;
}

} // namespace

RayShape::RayShape(int corners, double fluting) : corners_(corners) {
    if (round()) {
        return;
    }
    half_ = kPi / corners_;
    const double c = std::cos(half_);
    const double s = std::sin(half_);
    const double deepest = std::max(0.0, 1.0 - 1.0 / (c * (c + s)));
    const double depth = std::clamp(fluting, 0.0, 1.0) * deepest;
    fluted_ = depth > 1e-4;
    const double notch = c * (1.0 - (fluted_ ? depth : 0.0));
    notchX_ = notch * c;
    notchY_ = notch * s;
}

double RayShape::radiusAt(double angle) const {
    if (round()) {
        return 1.0;
    }
    // From the corner before, and mirrored in the middle of the side.
    double from = std::fmod(angle + kPi / 2.0 + half_, 2.0 * half_);
    if (from < 0.0) {
        from += 2.0 * half_;
    }
    from = std::min(from, 2.0 * half_ - from);
    // The line from the corner (1, 0) to the middle of the side.
    return notchY_ / (notchY_ * std::cos(from) + (1.0 - notchX_) * std::sin(from));
}

std::vector<double> RayShape::cornerAngles() const {
    std::vector<double> angles;
    for (int i = 0; i < corners_ && !round(); ++i) {
        const double corner = 2.0 * half_ * i - kPi / 2.0 - half_;
        angles.push_back(corner);
        if (fluted_) {
            angles.push_back(corner + half_);
        }
    }
    return angles;
}

double farthestApart(const RayShape& a, const RayShape& b) {
    double far = 0.0;
    for (const RayShape* shape : {&a, &b}) {
        for (const double angle : shape->cornerAngles()) {
            far = std::max(far, std::abs(a.radiusAt(angle) - b.radiusAt(angle)));
        }
    }
    if (a.round() != b.round()) { // a circle is farthest from the middle of a side
        const RayShape& angular = a.round() ? b : a;
        for (const double corner : angular.cornerAngles()) {
            const double half = kPi / static_cast<double>(angular.cornerAngles().size());
            far = std::max(far, 1.0 - angular.radiusAt(corner + half));
        }
    }
    return far;
}

VesselOutline::VesselOutline(const RayShape& foot, const RayShape& top, int waves, double depth,
                             double waveStart)
    : round_(foot.round() && top.round()), waves_(waves), depth_(waves > 0 ? depth : 0.0),
      waveStart_(waveStart) {
    std::vector<double> angles = foot.cornerAngles();
    const std::vector<double> more = top.cornerAngles();
    angles.insert(angles.end(), more.begin(), more.end());
    // A wave turns from out to in here; between two of these places it is one parabola.
    for (int i = 0; i < 2 * waves; ++i) {
        angles.push_back((2 * i + 1) * kPi / (2.0 * waves) - kPi / 2.0);
    }
    angles_ = inOrder(std::move(angles));
    for (std::size_t i = 0; i < angles_.size(); ++i) {
        const double next = i + 1 < angles_.size() ? angles_[i + 1] : angles_.front() + kTurn;
        const double half = (next - angles_[i]) / 2.0;
        weights_.push_back(std::cos(half));
        for (const auto& [shape, level] : {std::pair{&foot, &foot_}, std::pair{&top, &top_}}) {
            level->corners.push_back(onRay(angles_[i], shape->radiusAt(angles_[i])));
            const double middle = angles_[i] + half;
            level->bends.push_back(
                onRay(middle, shape->round() ? 1.0 / std::cos(half) : shape->radiusAt(middle)));
        }
    }
}

// 0 where a wave is farthest out, -2 where it is farthest in; `rise` for each radian.
double VesselOutline::waveAt(double angle, double& rise) const {
    const double quarter = kPi / (2.0 * waves_);
    double from = std::fmod(angle + kPi / 2.0 + quarter, 4.0 * quarter);
    if (from < 0.0) {
        from += 4.0 * quarter;
    }
    const bool out = from <= 2.0 * quarter;
    const double x = (from - (out ? 1.0 : 3.0) * quarter) / quarter; // -1 to 1
    rise = (out ? -2.0 : 2.0) * x / quarter;
    return out ? -x * x : x * x - 2.0;
}

VesselOutline::Level VesselOutline::at(double part) const {
    const std::size_t count = angles_.size();
    Level level;
    for (std::size_t i = 0; i < count; ++i) {
        level.corners.push_back(between(foot_.corners[i], top_.corners[i], part));
        level.bends.push_back(between(foot_.bends[i], top_.bends[i], part));
    }
    const double up = std::clamp((part - waveStart_) / (1.0 - waveStart_), 0.0, 1.0);
    const double depth = depth_ * up * up;
    if (depth <= 0.0) {
        return level;
    }
    // The waves move every point on its ray. On a circle the farthest point of a wave would lie a
    // hair outside: everything a hair smaller, and the rim is as wide as it says.
    double size = 1.0;
    if (round_) {
        const double quarter = kPi / (2.0 * waves_);
        const double side = 1.0 - depth;
        const double bend = side * side / (side - std::tan(quarter) * depth * 2.0 / quarter);
        size = (1.0 + std::cos(quarter)) / (side * std::cos(quarter) + bend);
    }
    const std::vector<Point2d> plain = level.corners;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t next = (i + 1) % count;
        const double gap = angles_[next] - angles_[i] + (next == 0 ? kTurn : 0.0);
        double rise = 0.0;
        // Just inside the side: at the corner itself the wave may bend.
        const double wave = waveAt(angles_[i] + 1e-9, rise);
        const double grown = 1.0 + depth * wave;
        level.corners[i] = {size * grown * plain[i].x, size * grown * plain[i].y};
        // How far a parabola goes to its bend: straight on for half the way.
        double reach = 1.0 + depth * (wave + rise * gap / 2.0);
        if (round_) {
            // A circle with waves has no corners: the bend is where the direction at the corner
            // meets the ray in the middle.
            const double steps = std::tan(gap / 2.0);
            reach = size * grown * grown / (grown - steps * depth * rise);
        }
        level.bends[i] = {reach * level.bends[i].x, reach * level.bends[i].y};
    }
    return level;
}

std::vector<VesselOutline::Sample> VesselOutline::samples(double part) const {
    const Level level = at(part);
    std::vector<Sample> all;
    for (std::size_t i = 0; i < level.corners.size(); ++i) {
        const Point2d& a = level.corners[i];
        const Point2d& c = level.bends[i];
        const Point2d& b = level.corners[(i + 1) % level.corners.size()];
        for (int k = 0; k <= kSamples; ++k) {
            const double u = static_cast<double>(k) / kSamples;
            const double wa = (1.0 - u) * (1.0 - u);
            const double wc = 2.0 * u * (1.0 - u) * weights_[i];
            const double wb = u * u;
            const double sum = wa + wc + wb;
            const Point2d at{(wa * a.x + wc * c.x + wb * b.x) / sum,
                             (wa * a.y + wc * c.y + wb * b.y) / sum};
            // The direction of a conic: from the point between a and c to the one between c and b.
            const double w = weights_[i];
            const Point2d first{((1.0 - u) * a.x + u * w * c.x) / (1.0 - u + u * w),
                                ((1.0 - u) * a.y + u * w * c.y) / (1.0 - u + u * w)};
            const Point2d last{((1.0 - u) * w * c.x + u * b.x) / ((1.0 - u) * w + u),
                               ((1.0 - u) * w * c.y + u * b.y) / ((1.0 - u) * w + u)};
            const Point2d along{last.x - first.x, last.y - first.y};
            const double length = std::hypot(along.x, along.y);
            all.push_back({at, {along.y / length, -along.x / length}});
        }
    }
    return all;
}

} // namespace fission::features
