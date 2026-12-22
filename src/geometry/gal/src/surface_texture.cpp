// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The height functions of the surface structures. Every one is made of layers: grids whose cells
// get numbers from a hash of their place, so there is no state and no order that could matter.

#include "fission/geo/surface_texture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace fission::geo {

namespace {

std::uint32_t mixed(std::int64_t x, std::int64_t y, std::uint32_t seed) {
    std::uint64_t h = (seed + 1ULL) * 0x9E3779B97F4A7C15ULL;
    for (const std::int64_t part : {x, y}) {
        h ^= static_cast<std::uint64_t>(part) * 0xFF51AFD7ED558CCDULL;
        h = (h ^ (h >> 33U)) * 0xC4CEB9FE1A85EC53ULL;
        h ^= h >> 29U;
    }
    return static_cast<std::uint32_t>(h >> 32U);
}

double share(std::uint32_t hash) { // 0 to 1
    return static_cast<double>(hash) / 4294967295.0;
}

double soft(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// A grid over the unrolled face: `along` mm by `across` mm to a cell, turned with the structure.
// Round a cylinder the grid fits a whole number of times (`stepsP`, `stepsQ` cells on the way
// round), and cells that are the same place get the same numbers.
class Grid {
public:
    Grid(const TextureSpec& spec, double along, double across, std::uint32_t salt)
        : seed_(spec.seed * 31U + salt) {
        const double turn = spec.degrees * std::numbers::pi / 180.0;
        const double c = std::cos(turn);
        const double s = std::sin(turn);
        px_ = c / along;
        py_ = s / along;
        qx_ = -s / across;
        qy_ = c / across;
        if (spec.around > 0.0) {
            stepsP_ = std::llround(py_ * spec.around);
            stepsQ_ = std::llround(qy_ * spec.around);
            py_ = static_cast<double>(stepsP_) / spec.around;
            qy_ = static_cast<double>(stepsQ_) / spec.around;
        }
    }

    // The place in cells.
    Point2d place(const Point2d& at) const {
        return {at.x * px_ + at.y * py_, at.x * qx_ + at.y * qy_};
    }

    std::uint32_t number(std::int64_t p, std::int64_t q, std::uint32_t salt = 0) const {
        // (Both 0: the way round is so short that nothing changes on it.)
        if (stepsQ_ != 0) {
            reduce(q, stepsQ_, p, stepsP_);
        } else if (stepsP_ != 0) {
            reduce(p, stepsP_, q, stepsQ_);
        }
        return mixed(p, q, seed_ + salt * 7919U);
    }

    // Smooth random hills, -1 to 1 (after Perlin).
    double noise(const Point2d& at) const {
        const Point2d here = place(at);
        const double fp = std::floor(here.x);
        const double fq = std::floor(here.y);
        const auto p = static_cast<std::int64_t>(fp);
        const auto q = static_cast<std::int64_t>(fq);
        const double x = here.x - fp;
        const double y = here.y - fq;
        const auto fall = [](double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); };
        const auto corner = [&](int i, int j) {
            const std::uint32_t hash = number(p + i, q + j);
            const double dx = x - i;
            const double dy = y - j;
            // Eight ways: along the grid and across its corners.
            constexpr double kSlant = 0.70710678118654752;
            const double u = (hash & 1U) != 0 ? 1.0 : -1.0;
            const double v = (hash & 2U) != 0 ? 1.0 : -1.0;
            switch ((hash >> 2U) & 3U) {
            case 0:
                return u * dx;
            case 1:
                return u * dy;
            default:
                return kSlant * (u * dx + v * dy);
            }
        };
        const double wx = fall(x);
        const double wy = fall(y);
        const double low = corner(0, 0) + wx * (corner(1, 0) - corner(0, 0));
        const double high = corner(0, 1) + wx * (corner(1, 1) - corner(0, 1));
        return std::clamp(1.41421356237309505 * (low + wy * (high - low)), -1.0, 1.0);
    }

    // Calls `see(square of the distance in cells, number of the point)` for the scattered points
    // near a place, one in each cell of the grid.
    template <typename See> void points(const Point2d& at, int reach, const See& see) const {
        const Point2d here = place(at);
        const auto p = static_cast<std::int64_t>(std::floor(here.x));
        const auto q = static_cast<std::int64_t>(std::floor(here.y));
        for (std::int64_t i = p - reach; i <= p + reach; ++i) {
            for (std::int64_t j = q - reach; j <= q + reach; ++j) {
                const std::uint32_t hash = number(i, j);
                const double dx = static_cast<double>(i) + 0.15 + 0.7 * share(hash) - here.x;
                const double dy =
                    static_cast<double>(j) + 0.15 + 0.7 * share(number(i, j, 1)) - here.y;
                see(dx * dx + dy * dy, i, j);
            }
        }
    }

private:
    // Takes whole rounds off `main`, and the same rounds off `other`.
    static void reduce(std::int64_t& main, std::int64_t mainSteps, std::int64_t& other,
                       std::int64_t otherSteps) {
        std::int64_t rounds = main / mainSteps;
        if (main - rounds * mainSteps < 0) {
            rounds += mainSteps > 0 ? -1 : 1;
        }
        main -= rounds * mainSteps;
        other -= rounds * otherSteps;
    }

    double px_ = 1.0;
    double py_ = 0.0;
    double qx_ = 0.0;
    double qy_ = 1.0;
    std::int64_t stepsP_ = 0;
    std::int64_t stepsQ_ = 0;
    std::uint32_t seed_ = 0;
};

// Even, soft crests: 0 on the crest, 1 in the trough.
double waves(const TextureSpec& spec, const Point2d& at) {
    const double q = Grid(spec, spec.scale, spec.scale, 0).place(at).y;
    const double part = q - std::floor(q);
    return soft(part < 0.5 ? 2.0 * part : 2.0 - 2.0 * part);
}

// Grain lines that wander and swell, with fine fibres between them.
double wood(const TextureSpec& spec, const Point2d& at) {
    const double s = spec.scale;
    const double wander = 1.3 * Grid(spec, 14.0 * s, 5.0 * s, 1).noise(at) +
                          0.25 * Grid(spec, 5.0 * s, 1.7 * s, 2).noise(at);
    const double q = Grid(spec, s, s, 0).place(at).y + wander;
    const double part = q - std::floor(q);
    // A soft rise to the line, a steeper one behind it, as the rings of a tree have.
    const double line = part < 0.7 ? soft((part - 0.25) / 0.45) : 1.0 - soft((part - 0.7) / 0.3);
    const double swell = 0.75 + 0.25 * Grid(spec, 9.0 * s, 1.5 * s, 3).noise(at);
    const double fibre = 0.5 + 0.5 * Grid(spec, 4.0 * s, 0.4 * s, 4).noise(at);
    return 0.85 * line * swell + 0.15 * fibre;
}

// Irregular pads with wrinkles between them.
double leather(const TextureSpec& spec, const Point2d& at) {
    // The pads are not quite straight-sided.
    const Grid bend(spec, 0.9 * spec.scale, 0.9 * spec.scale, 5);
    const Grid bendToo(spec, 0.9 * spec.scale, 0.9 * spec.scale, 6);
    const Point2d there{at.x + 0.16 * spec.scale * bend.noise(at),
                        at.y + 0.16 * spec.scale * bendToo.noise(at)};
    double first = std::numeric_limits<double>::infinity();
    double second = first;
    Grid(spec, spec.scale, spec.scale, 0)
        .points(there, 2, [&](double square, std::int64_t, std::int64_t) {
            if (square < first) {
                second = first;
                first = square;
            } else {
                second = std::min(second, square);
            }
        });
    const double wrinkle = 1.0 - soft((std::sqrt(second) - std::sqrt(first)) / 0.38);
    return 0.82 * wrinkle + 0.18 * soft(std::sqrt(first));
}

// Overlapping round dents, each with its own strength; sharp ridges are left between them.
double hammered(const TextureSpec& spec, const Point2d& at) {
    const Grid grid(spec, spec.scale, spec.scale, 0);
    double deepest = 0.0;
    grid.points(at, 1, [&](double square, std::int64_t i, std::int64_t j) {
        const double strength = 0.65 + 0.35 * share(grid.number(i, j, 2));
        deepest = std::max(deepest, strength - square / 1.1);
    });
    return deepest;
}

} // namespace

bool textureHasDirection(TextureStyle style) {
    return style == TextureStyle::wood || style == TextureStyle::waves;
}

bool textureIsRandom(TextureStyle style) {
    return style != TextureStyle::waves;
}

double textureAt(const TextureSpec& given, const Point2d& at) {
    TextureSpec spec = given;
    if (!textureHasDirection(spec.style)) {
        spec.degrees = 0.0;
    }
    double depth = 0.0;
    switch (spec.style) {
    case TextureStyle::wood:
        depth = wood(spec, at);
        break;
    case TextureStyle::leather:
        depth = leather(spec, at);
        break;
    case TextureStyle::hammered:
        depth = hammered(spec, at);
        break;
    case TextureStyle::waves:
        depth = waves(spec, at);
        break;
    }
    // Rounded to a millionth: the last digits differ between computers.
    constexpr double kSteps = 1048576.0;
    return std::round(std::clamp(depth, 0.0, 1.0) * kSteps) / kSteps;
}

} // namespace fission::geo
