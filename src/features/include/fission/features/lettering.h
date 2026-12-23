// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where lettering stands on a face (AP-4.4): shared by the step and by the interface that makes it.

#pragma once

#include <cstdint>

#include "fission/geo/kernel.h"

namespace fission::features {

struct LetteringPlace {
    geo::SketchFrame frame; ///< See `EmbossSpec::frame`.
    double round = 0.0;     ///< See `EmbossSpec::round`.
};

/// On a flat face the middle of it, on a round one half way along the axis and `around` degrees
/// about it (counted from a direction that turns with the body). Worked out from the face itself,
/// so that the lettering follows the body. Throws `GeometryError` for any other face.
LetteringPlace letteringPlace(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                              std::uint32_t faceId, double around);

/// The angle for `letteringPlace` (degrees) that points from the axis to `towards`.
double angleAround(const geo::RoundFace& face, const geo::Point3d& towards);

/// The middle of the lettering and the ways about it, on the face: `anchor` is where the frame of
/// the place touches it, `round` as in `LetteringPlace`.
struct LetteringSeat {
    geo::Point3d middle;
    geo::Point3d out;
    geo::Point3d u;
};
LetteringSeat letteringSeat(const geo::Point3d& anchor, const geo::Point3d& out,
                            const geo::Point3d& u, const geo::Point3d& v, double round, double x,
                            double y);

} // namespace fission::features
