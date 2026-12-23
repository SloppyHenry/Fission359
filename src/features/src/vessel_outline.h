// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/features: the outline of a vase that is another one at the top than at the foot,
// or that ends in waves (AP-5.11).
//
// Every outline here is seen whole from the middle: on each ray there is one point. Both outlines
// are cut at the same rays, those of all their corners, and on its way up a point stays between
// the two points of its ray. So the outline has as many sides on every level, it is exact at the
// foot and at the top, and it can never run through itself.

#pragma once

#include <vector>

#include "fission/geo/outline.h"

namespace fission::features {

/// A regular outline at radius 1 with a side in front: round, angular, or fluted (the middles of
/// the sides moved in).
class RayShape {
public:
    /// `corners` below 3: round. `fluting`: 0 (straight sides) to 1 (no corner gets sharper than a
    /// right angle).
    RayShape(int corners, double fluting);

    bool round() const noexcept { return corners_ < 3; }
    /// How far the outline is from the middle in this direction (radians).
    double radiusAt(double angle) const;
    /// The directions of its corners, also of those between the flutes; none when it is round.
    std::vector<double> cornerAngles() const;

private:
    int corners_ = 0;
    bool fluted_ = false;
    double half_ = 0.0; ///< half the angle of a side
    double notchX_ = 0.0;
    double notchY_ = 0.0;
};

/// The outline from the foot to the top.
class VesselOutline {
public:
    /// `waves`: how many at the rim (0: none), `depth` how far they go in, as a part of the
    /// radius, and `waveStart` where they begin (0 at the foot, 1 at the top).
    VesselOutline(const RayShape& foot, const RayShape& top, int waves, double depth,
                  double waveStart);

    struct Level {
        std::vector<geo::Point2d> corners;
        std::vector<geo::Point2d> bends;
    };
    /// At `part` of the height, 0 to 1.
    Level at(double part) const;
    /// How close each side comes to its bend.
    const std::vector<double>& weights() const noexcept { return weights_; }

    /// A place on the outline: the point, and across (length 1) the direction out of the vessel.
    struct Sample {
        geo::Point2d at;
        geo::Point2d out;
    };
    std::vector<Sample> samples(double part) const;

private:
    double waveAt(double angle, double& rise) const;

    std::vector<double> angles_;
    std::vector<double> weights_;
    Level foot_;
    Level top_;
    bool round_ = false; ///< at the foot and at the top
    int waves_ = 0;
    double depth_ = 0.0;
    double waveStart_ = 1.0;
};

/// The largest distance on a ray between the two outlines (at radius 1).
double farthestApart(const RayShape& a, const RayShape& b);

} // namespace fission::features
