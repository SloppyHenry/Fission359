// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where a lettering stands on a face that is neither flat nor evenly round, or on a free-form body
// (AP-4.4d), for the step and for the interface that makes it.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "fission/geo/emboss.h"
#include "fission/geo/kernel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/rotation.h"
#include "fission/geo/surface_ink.h"

namespace fission::features {

/// The place of a lettering, as the step keeps it: seen from the body itself, so that it goes along
/// when the body is moved or turned.
struct InkPlace {
    /// Between the ends (0 to 1) of the box round the face (exact) or the body (free-form).
    geo::Point3d at;
    geo::Point3d out; ///< The normal there; 0 when the step has no such place.
    geo::Point3d u;   ///< The way the text runs.
};

/// The step's values with these names: "spotX" ..., "spotNx" ..., "spotUx" ...
std::map<std::string, double> valuesOf(const InkPlace& place);
/// All names, for the list of parameters.
const std::array<const char*, 9>& inkPlaceNames();

/// The surface a lettering can go on, with its body as a mesh. `turn`: how the body is turned
/// (`core::turnOfBody`).
class InkGround {
public:
    /// One face of an exact body.
    static InkGround onFace(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                            std::uint32_t faceId, const geo::Angles& turn);
    /// A free-form body.
    static InkGround onBody(const geo::MeshKernel& meshes, const geo::MeshBody& body,
                            const geo::Angles& turn);

    const geo::InkSurface& surface() const { return surface_; }

    /// The frame of an upright text (as seen from the front, or from above on a lid) at the place
    /// nearest to `point`; without a point in the middle of the front.
    std::optional<geo::SketchFrame> uprightAt(const std::optional<geo::Point3d>& point) const;
    InkPlace placeOf(const geo::SketchFrame& frame) const;
    /// The frame of a kept place on the body as it is now. On a free-form body, which has no faces
    /// one could recognise, only where its surface still is as it was; else nothing. `unsure`: the
    /// nearest place then, for a person who has looked at it.
    std::optional<geo::SketchFrame> find(const InkPlace& place, bool unsure = false) const;

private:
    InkGround(geo::InkSurface surface, bool free, const geo::Angles& turn);
    geo::Point3d inBody(const geo::Point3d& way) const;  // a direction
    geo::Point3d inSpace(const geo::Point3d& way) const; // and back

    geo::InkSurface surface_;
    bool free_ = false;
    std::array<geo::Point3d, 3> axes_; // of the body, in space
    geo::Bounds box_;                  // along them
};

/// Raises or engraves lettering on the ground, with the errors of `GeometryKernel::emboss`; the
/// result is a free-form body.
geo::MeshBody embossOnGround(const geo::GeometryKernel& kernel, const geo::MeshKernel& meshes,
                             const InkGround& ground, const geo::EmbossSpec& spec);

/// The room for a lettering there, see `GeometryKernel::textRoom`.
geo::TextRoom textRoomOnGround(const geo::GeometryKernel& kernel, const InkGround& ground,
                               const geo::EmbossSpec& spec, double margin, bool anywhere);

/// Whether the face takes exact lettering (`letteringPlace`).
bool takesExactLettering(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                         std::uint32_t faceId);

} // namespace fission::features
