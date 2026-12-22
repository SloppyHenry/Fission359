// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/deform.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace fission::geo {

namespace {

constexpr double kRadians = std::numbers::pi / 180.0;

Point3d add(const Point3d& a, const Point3d& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Point3d sub(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point3d scaled(const Point3d& a, double f) {
    return {a.x * f, a.y * f, a.z * f};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double lengthOf(const Point3d& a) {
    return std::hypot(a.x, a.y, a.z);
}

// A point split into the way along the axis and the rest across it.
struct Parted {
    double along;
    Point3d across;
};
Parted part(const DeformFrame& frame, const Point3d& p) {
    const Point3d from = sub(p, frame.point);
    const double along = dot(from, frame.axis);
    return {along, sub(from, scaled(frame.axis, along))};
}
Point3d joined(const DeformFrame& frame, double along, const Point3d& across) {
    return add(add(frame.point, scaled(frame.axis, along)), across);
}

// A place in the plane of a bend.
struct Flat {
    double x;
    double y;
};

// Smooth noise after Perlin: whole-number mixing only, so every computer makes the same bumps.
std::uint32_t mixed(std::int64_t x, std::int64_t y, std::int64_t z, std::uint32_t seed) {
    std::uint64_t h = seed * 0x9E3779B97F4A7C15U + 0x632BE59BD9B4E019U;
    for (const std::int64_t part : {x, y, z}) {
        h ^= static_cast<std::uint64_t>(part) * 0xFF51AFD7ED558CCDU;
        h = (h ^ (h >> 33U)) * 0xC4CEB9FE1A85EC53U;
        h ^= h >> 29U;
    }
    return static_cast<std::uint32_t>(h >> 32U);
}

double slope(std::uint32_t hash, double x, double y, double z) {
    // The twelve directions to the middles of the edges of a cube.
    const double u = (hash & 1U) != 0 ? 1.0 : -1.0;
    const double v = (hash & 2U) != 0 ? 1.0 : -1.0;
    switch ((hash >> 2U) % 3U) {
    case 0:
        return u * x + v * y;
    case 1:
        return u * x + v * z;
    default:
        return u * y + v * z;
    }
}

double noiseAt(double x, double y, double z, std::uint32_t seed) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const double fz = std::floor(z);
    const auto ix = static_cast<std::int64_t>(fx);
    const auto iy = static_cast<std::int64_t>(fy);
    const auto iz = static_cast<std::int64_t>(fz);
    const double dx = x - fx;
    const double dy = y - fy;
    const double dz = z - fz;
    const auto soft = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
    const double wx = soft(dx);
    const double wy = soft(dy);
    const double wz = soft(dz);
    double sum = 0.0;
    for (int corner = 0; corner < 8; ++corner) {
        const int cx = corner & 1;
        const int cy = (corner >> 1) & 1;
        const int cz = (corner >> 2) & 1;
        const double weight =
            (cx != 0 ? wx : 1.0 - wx) * (cy != 0 ? wy : 1.0 - wy) * (cz != 0 ? wz : 1.0 - wz);
        sum += weight * slope(mixed(ix + cx, iy + cy, iz + cz, seed), dx - cx, dy - cy, dz - cz);
    }
    return sum;
}

} // namespace

DeformFrame deformFrame(const TriangleSoup& soup, const Point3d& point, const Point3d& axis,
                        const Point3d& side) {
    DeformFrame frame;
    frame.point = point;
    const double length = lengthOf(axis);
    frame.axis = length > 0.0 ? scaled(axis, 1.0 / length) : Point3d{0, 0, 1};
    Point3d across = sub(side, scaled(frame.axis, dot(side, frame.axis)));
    if (!(lengthOf(across) > 1e-9)) {
        across =
            cross(frame.axis, std::abs(frame.axis.x) < 0.9 ? Point3d{1, 0, 0} : Point3d{0, 1, 0});
    }
    frame.side = scaled(across, 1.0 / lengthOf(across));
    constexpr double kFar = std::numeric_limits<double>::infinity();
    frame.low = kFar;
    frame.high = -kFar;
    frame.boxMin = {kFar, kFar, kFar};
    frame.boxMax = {-kFar, -kFar, -kFar};
    for (const Point3d& p : soup.positions) {
        const Parted parted = part(frame, p);
        frame.low = std::min(frame.low, parted.along);
        frame.high = std::max(frame.high, parted.along);
        frame.reach = std::max(frame.reach, lengthOf(parted.across));
        const double aside = dot(parted.across, frame.side);
        frame.sideReach = std::max(frame.sideReach, aside);
        frame.sideBehind = std::max(frame.sideBehind, -aside);
        frame.boxMin = {std::min(frame.boxMin.x, p.x), std::min(frame.boxMin.y, p.y),
                        std::min(frame.boxMin.z, p.z)};
        frame.boxMax = {std::max(frame.boxMax.x, p.x), std::max(frame.boxMax.y, p.y),
                        std::max(frame.boxMax.z, p.z)};
    }
    if (soup.positions.empty()) {
        frame.low = frame.high = 0.0;
        frame.boxMin = frame.boxMax = point;
    }
    return frame;
}

PointMap twistMap(const DeformFrame& frame, double degrees) {
    const double height = frame.high - frame.low;
    const double rate = height > 0.0 ? degrees * kRadians / height : 0.0;
    return [frame, rate](const Point3d& p) {
        const Parted parted = part(frame, p);
        const double angle = rate * (parted.along - frame.low);
        const double c = std::cos(angle);
        const double s = std::sin(angle);
        return joined(frame, parted.along,
                      add(scaled(parted.across, c), scaled(cross(frame.axis, parted.across), s)));
    };
}

PointMap bendMap(const DeformFrame& frame, double degrees, double from, double to, double fixed) {
    const double height = frame.high - frame.low;
    const double start = frame.low + from * height;
    const double end = frame.low + to * height;
    const double angle = degrees * kRadians;
    if (!(end > start) || angle == 0.0) {
        return [](const Point3d& p) { return p; };
    }
    const double radius = (end - start) / angle; // negative: to the other side
    const Point3d third = cross(frame.axis, frame.side);
    // Along the axis from `start`, with `start` itself staying.
    const auto bent = [=](double along, double aside) {
        const double inside = std::clamp(along, start, end);
        const double turn = (inside - start) / radius;
        const double beyond = along - inside;
        const double c = std::cos(turn);
        const double s = std::sin(turn);
        return Flat{start + (radius - aside) * s + beyond * c,
                    radius - (radius - aside) * c + beyond * s};
    };
    // Then moved and turned back, so that the place `fixed` is where and how it was.
    const double place = frame.low + fixed * height;
    const double turned = (std::clamp(place, start, end) - start) / radius;
    const Flat at = bent(place, 0.0);
    const double c = std::cos(-turned);
    const double s = std::sin(-turned);
    return [=](const Point3d& p) {
        const Parted parted = part(frame, p);
        const double aside = dot(parted.across, frame.side);
        const Flat b = bent(parted.along, aside);
        const double dx = b.x - at.x;
        const double dy = b.y - at.y;
        const double along = place + dx * c - dy * s;
        const double newAside = dx * s + dy * c;
        return joined(frame, along,
                      add(scaled(frame.side, newAside), scaled(third, dot(parted.across, third))));
    };
}

double largestBend(const DeformFrame& frame, double from, double to, bool towardsSide) {
    const double inner = towardsSide ? frame.sideReach : frame.sideBehind;
    const double length = (to - from) * (frame.high - frame.low);
    return inner > 0.0 ? length / inner / kRadians : std::numeric_limits<double>::infinity();
}

PointMap taperMap(const DeformFrame& frame, double factor) {
    const double height = frame.high - frame.low;
    const double grows = height > 0.0 ? (factor - 1.0) / height : 0.0;
    return [frame, grows](const Point3d& p) {
        const Parted parted = part(frame, p);
        return joined(frame, parted.along,
                      scaled(parted.across, 1.0 + grows * (parted.along - frame.low)));
    };
}

PointMap waveMap(const DeformFrame& frame, double height, double length) {
    const double share = frame.reach > 0.0 ? height / frame.reach : 0.0;
    const double rate = 2.0 * std::numbers::pi / length;
    return [frame, share, rate](const Point3d& p) {
        const Parted parted = part(frame, p);
        return joined(
            frame, parted.along,
            scaled(parted.across, 1.0 + share * std::sin(rate * (parted.along - frame.low))));
    };
}

PointMap noiseMap(const DeformFrame& frame, double height, double length, std::uint32_t seed) {
    const Point3d middle = scaled(add(frame.boxMin, frame.boxMax), 0.5);
    return [=](const Point3d& p) {
        // Off the grid points, where this noise is always 0.
        const double x = (p.x - middle.x) / length + 0.37;
        const double y = (p.y - middle.y) / length + 0.37;
        const double z = (p.z - middle.z) / length + 0.37;
        return Point3d{p.x + height * noiseAt(x, y, z, seed * 3U),
                       p.y + height * noiseAt(x, y, z, seed * 3U + 1U),
                       p.z + height * noiseAt(x, y, z, seed * 3U + 2U)};
    };
}

PointMap spherizeMap(const DeformFrame& frame, double amount) {
    const Point3d middle = scaled(add(frame.boxMin, frame.boxMax), 0.5);
    const Point3d size = sub(frame.boxMax, frame.boxMin);
    const double radius = (size.x + size.y + size.z) / 6.0;
    // Never quite all the way: inner and outer walls would fall together.
    const double part = std::clamp(amount, 0.0, 0.995);
    return [=](const Point3d& p) {
        const Point3d from = sub(p, middle);
        const double now = lengthOf(from);
        if (!(now > 1e-12)) {
            return p;
        }
        return add(middle, scaled(from, (1.0 - part) + part * radius / now));
    };
}

PointMap distortMap(const Point3d& fixed, const Point3d& factors) {
    return [=](const Point3d& p) {
        return Point3d{fixed.x + (p.x - fixed.x) * factors.x, fixed.y + (p.y - fixed.y) * factors.y,
                       fixed.z + (p.z - fixed.z) * factors.z};
    };
}

double largestWay(const TriangleSoup& soup, const PointMap& map) {
    double way = 0.0;
    for (const Point3d& p : soup.positions) {
        way = std::max(way, lengthOf(sub(map(p), p)));
    }
    return way;
}

RefinedMesh deformMesh(TriangleSoup soup, const RefineSpec& spec, const StopAsked& stop) {
    RefinedMesh result = refineMesh(std::move(soup), spec, stop);
    for (Point3d& p : result.soup.positions) {
        p = spec.map(p);
    }
    return result;
}

} // namespace fission::geo
