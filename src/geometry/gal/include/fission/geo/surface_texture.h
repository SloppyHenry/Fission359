// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Surface structures (AP-4.7d): wood, leather, hammered metal and waves.
//
// The first half is pure calculation: how deep a structure is at a place of the unrolled face. The
// same numbers give the same structure on every computer. The second half presses it into one face
// of a mesh: the face gets more points, the rest of the body stays where it is.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "fission/geo/mesh.h"
#include "fission/geo/outline.h"
#include "fission/geo/refine.h"
#include "fission/geo/types.h"

namespace fission::geo {

enum class TextureStyle { wood, leather, hammered, waves };

/// Whether the structure runs in a direction (else `degrees` has no effect).
bool textureHasDirection(TextureStyle style);
/// Whether another `seed` makes another structure.
bool textureIsRandom(TextureStyle style);

struct TextureSpec {
    TextureStyle style = TextureStyle::wood;
    /// From one grain line, wrinkle, dent or crest to the next (mm, about; positive).
    double scale = 4.0;
    /// Grain and crests run along x, turned by this towards y.
    double degrees = 0.0;
    std::uint32_t seed = 1;
    /// The face closes on itself after this way along y (mm; the way round a cylinder), and so
    /// does the structure, without a seam: it is stretched or turned a little to fit. 0: flat.
    double around = 0.0;
};

/// How deep the structure is at a place of the unrolled face: 0 (as it was) to 1 (all the depth).
double textureAt(const TextureSpec& spec, const Point2d& at);

/// Where a face lies: flat (`radius` 0) or round. The structure looks from outside: `out` is the
/// normal of a flat face; on a round one it is the way from the axis to where y begins.
struct TextureGround {
    Point3d origin;           ///< On the face (flat), on the axis (round).
    Point3d x{1.0, 0.0, 0.0}; ///< Unit vector: x of the structure; the axis of a round face.
    Point3d out{0.0, 0.0, 1.0};
    double radius = 0.0;
    bool outside = true; ///< Round only: material lies towards the axis (a pin), else around it.

    /// The place on the unrolled face.
    Point2d unrolled(const Point3d& p) const;
    /// The way into the material (unit vector).
    Point3d inwards(const Point3d& p) const;
};

struct TextureInput {
    TriangleSoup soup;                ///< The closed body, equal points merged.
    std::vector<std::uint8_t> onFace; ///< One per triangle: 1 on the chosen face.
    TextureGround ground;
    TextureSpec look;
    double depth = 0.5;   ///< mm
    double fade = 1.0;    ///< The structure begins at the edge of the face within this way (mm).
    double spacing = 0.2; ///< Edges are split down to this length where the structure needs it.
    std::size_t maxTriangles = 2'000'000;
};

struct TextureResult {
    TriangleSoup soup; ///< Empty when `stop` asked to give up or a limit below is broken.
    /// The largest depth that works, when `depth` is more: half the wall behind the face
    /// (measured at every point, less where the structure begins), or half the radius of a pin.
    std::optional<double> largestDepth;
    /// `maxTriangles` is not enough: the smallest `spacing` that works.
    std::optional<double> smallestSpacing;
};

/// The way along which the structure begins at the edge, for `TextureInput::fade`.
double textureFade(double scale);

/// Presses the structure into the face. It only goes inwards, and is 0 at the edge of the face.
TextureResult texturedMesh(TextureInput input, const StopAsked& stop = {});

} // namespace fission::geo
