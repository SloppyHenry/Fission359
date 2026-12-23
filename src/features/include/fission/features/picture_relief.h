// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// From a picture to a closed mesh (AP-4.6): brightness becomes thickness on a grid of points, and
// the grid is laid flat, bent, rolled into a cylinder or put on a dome. No kernel, no Qt.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/types.h"

namespace fission::features {

/// Brightness of a picture, 0 = black to 1 = white, row by row from the top.
struct BrightPicture {
    int width = 0;
    int height = 0;
    std::vector<float> light;
};

struct PictureSize {
    int width = 0;
    int height = 0;
};

/// The size of a PNG, JPG, BMP or GIF picture from its first bytes; nothing for other data and for
/// a picture that is too small (under 2 pixels) or too big (over 100 million pixels) to use.
std::optional<PictureSize> pictureSize(const std::vector<std::uint8_t>& file);

/// The picture as brightness (Rec. 709; see-through parts lie on white); nothing when damaged.
std::optional<BrightPicture> readPicture(const std::vector<std::uint8_t>& file);

enum class ReliefShape {
    flat,     ///< Lies on its back, the picture faces up.
    curved,   ///< Stands upright, bent about an upright axis, the picture faces outwards.
    cylinder, ///< Stands upright and closes all the way round.
    sphere,   ///< A dome (a cap of a sphere, at most half of it), the picture on the outside.
};

std::optional<ReliefShape> parseReliefShape(std::string_view word);

struct ReliefSpec {
    ReliefShape shape = ReliefShape::flat;
    double width = 100.0;      ///< Over all, along the smooth back (mm). Not used by a cylinder.
    double minThickness = 0.0; ///< mm
    double maxThickness = 2.0; ///< mm; the frame has this thickness
    double frameWidth = 0.0;   ///< mm; a cylinder has it at the top and the bottom only
    double contrast = 1.0;     ///< About middle grey; 1 = as it is.
    double gamma = 1.0;        ///< Above 1 the middle tones get brighter.
    double radius = 40.0;      ///< Of the smooth inner side of the bent shapes (mm).
    double spacing = 0.2;      ///< Wanted distance of the grid points (mm).
    bool darkIsThick = false;  ///< Else bright is thick.
};

/// The most triangles a relief may have; beyond it the grid gets coarser.
inline constexpr std::size_t kMaxReliefTriangles = 2'000'000;
/// The same while a value is being dragged.
inline constexpr std::size_t kMaxDraftTriangles = 60'000;

/// The size of a relief along its back. `ratio`: height of the picture divided by its width.
struct ReliefSize {
    double width = 0.0;
    double height = 0.0;
};
ReliefSize reliefSize(const ReliefSpec& spec, double ratio);

/// The box round the relief (as if it had its largest thickness everywhere), before it is placed:
/// it stands on z = 0 and its middle lies above the origin. `shift` is what the raw shape (axis
/// or centre of the bend at the origin) is moved by.
struct ReliefBox {
    double sizeX = 0.0;
    double sizeY = 0.0;
    double sizeZ = 0.0;
    geo::Point3d shift;
};
ReliefBox reliefBox(const ReliefSpec& spec, double ratio);

struct ReliefPlan {
    double spacing = 0.0; ///< As used (mm).
    std::size_t columns = 0;
    std::size_t rows = 0;
    std::size_t triangles = 0; ///< At most (places without any thickness have none).
    bool coarser = false;      ///< The wanted spacing would have needed too many triangles.
};
ReliefPlan planRelief(const ReliefSpec& spec, double ratio,
                      std::size_t maxTriangles = kMaxReliefTriangles);

/// The thickness at every point of the grid.
struct ReliefGrid {
    std::vector<double> u;         ///< Places across, from the middle (mm).
    std::vector<double> v;         ///< Places upwards, from the lower edge (mm).
    std::vector<double> thickness; ///< Row by row from the lower edge, `u.size()` in a row.
};
/// Empty when `cancel` asked to stop.
ReliefGrid reliefGrid(const BrightPicture& picture, const ReliefSpec& spec, const ReliefPlan& plan,
                      const core::CancelToken& cancel = {});

/// The closed mesh of the grid, standing on z = 0 with its middle above the origin. Places without
/// any thickness are left out. Empty when nothing has a thickness or `cancel` asked to stop.
geo::TriangleSoup reliefTriangles(const ReliefGrid& grid, const ReliefSpec& spec, double ratio,
                                  const core::CancelToken& cancel = {});

/// Where a picture lies on a flat face: its middle on the face, the ways its right and its top
/// point (along the face), and the way out of the body. All unit vectors, right-handed.
struct FacePlace {
    geo::Point3d middle;
    geo::Point3d right;
    geo::Point3d top;
    geo::Point3d out;
};

/// What is added to a body to raise a flat relief on its face, or (`engraved`) taken away from it
/// to sink the same relief into it: there the thickest places stay level with the face. The mesh
/// reaches a hair (`kFaceOverlap`) past the face, so that the two bodies really meet. It is not
/// yet cut off at the rim of the face. Empty when nothing changes anywhere or when stopped.
geo::TriangleSoup reliefOnFace(ReliefGrid grid, const ReliefSpec& spec, double ratio, bool engraved,
                               const FacePlace& place, const core::CancelToken& cancel = {});
inline constexpr double kFaceOverlap = 0.005; ///< mm

/// The column over (and under) a flat face with its holes: from `below` under it to `above` over
/// it. `triangles` are those of the face, `out` the way out of the body.
geo::TriangleSoup columnOverFace(const geo::TriangleSoup& triangles, const geo::Point3d& out,
                                 double below, double above);

} // namespace fission::features
