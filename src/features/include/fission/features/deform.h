// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <optional>
#include <string>

#include "fission/core/feature_type.h"
#include "fission/geo/types.h"

namespace fission::features {

/// What a step "deform" does (AP-4.3): its word `kind`.
enum class DeformKind { twist, bend, taper, waves, bumps, sphere, lowPoly, distort };

/// "twist", "bend", "taper", "waves", "bumps", "sphere", "lowPoly", "distort".
std::optional<DeformKind> parseDeformKind(const std::string& word);
/// Whether the kind works along an axis that can be chosen.
bool deformHasAxis(DeformKind kind);

/// A straight line with a direction (unit vector).
struct DeformAxis {
    geo::Point3d point;
    geo::Point3d way;
};

/// The axis of the step for a body with these bounds: its word `axis` is "x", "y" or "z" (through
/// the middle of the body) or "line:<id>", a line of the sketch step in its word `sketch`. Nothing
/// when that line is not there (any more).
std::optional<DeformAxis>
deformAxisOf(const core::Feature& step, const geo::Bounds& body,
             const std::map<core::FeatureId, core::SketchResult>& sketches);

/// Where the step bends to (unit vector across the axis), by its value `bendWay`: 0 is the x
/// direction for an upright axis and up for a lying one.
geo::Point3d deformSide(const DeformAxis& axis, double degrees);

/// The most a body is twisted (degrees, ten turns).
inline constexpr double kLargestTwist = 3600.0;

} // namespace fission::features
