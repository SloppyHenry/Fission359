// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QVector3D>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"

namespace fission::render {

/// A body as the renderer wants it: its tessellation and the colour it is drawn in.
///
/// The renderer keeps the graphics buffers of a body as long as `id`, `meshVersion` and the
/// colours stay the same, so a change to one body uploads that body only. `mesh` is shared:
/// building a scene does not copy any triangles.
struct RenderBody {
    std::string id;                ///< Stable for one body across rebuilds of the scene.
    std::uint64_t meshVersion = 0; ///< Changes whenever the tessellation is a different one.
    /// Which shape it is, whatever mesh shows it (coarse or fine); 0: not told.
    std::uint64_t shapeVersion = 0;
    std::shared_ptr<const geo::TriangleMesh> mesh;
    /// The exact points to catch on (pflege P7), worked out in the background with the mesh;
    /// null or empty: use the points of the mesh.
    std::shared_ptr<const std::vector<geo::SnapPointGal>> snapPoints;
    QColor color{233, 234, 236};
    /// Faces with a colour of their own (AP-3.4): number of the face in the mesh -> colour. They
    /// are as see-through as the body itself (the alpha of `color` counts, not theirs).
    std::map<std::uint32_t, QColor> faceColors{};
    /// What it is printed with (AP-5.5): how light plays on it, never its shape.
    core::FilamentMaterial material = core::FilamentMaterial::plaMatte;
    /// The materials of the coloured faces, where they are not matte PLA.
    std::map<std::uint32_t, core::FilamentMaterial> faceMaterials{};
    /// Not a part but a helper of the view (a hole, the red preview of a step that failed): left
    /// out of pictures for sharing.
    bool tool = false;
    /// Made to be held against the light (AP-4.6): it glows when `Frame::againstLight` is on.
    bool lithophane = false;
    /// The sides of the triangles of an export (AP-3.8), two points per line; null: no net.
    std::shared_ptr<const std::vector<geo::Point3f>> net{};
    bool netPale = false; ///< The net is about to be replaced by one with other values.

    /// The tessellation, or an empty one if there is none yet.
    const geo::TriangleMesh& geometry() const;
    bool operator==(const RenderBody& other) const {
        return id == other.id && meshVersion == other.meshVersion && color == other.color &&
               faceColors == other.faceColors && material == other.material &&
               faceMaterials == other.faceMaterials && tool == other.tool &&
               lithophane == other.lithophane && net == other.net && netPale == other.netPale;
    }
};

/// The print bed (Druckbett): a flat plate with rounded corners, origin in the middle.
struct BedSpec {
    float sizeX = 256.0F; ///< mm
    float sizeY = 256.0F; ///< mm
    float cornerRadius = 6.0F;
    float thickness = 5.0F;
    float height = 0.0F; ///< The build height of the printer in mm; 0 = not known.
};

/// How much of the build height a body has to reach before the frame of the build volume shows.
inline constexpr float kNearBuildHeight = 0.9F;
/// The dashed frame of the build volume (AP-3.1): two points per line, in mm. Empty unless `top`,
/// the highest point of the bodies, comes close to the build height or lies above it: nobody is
/// to work in a cage.
std::vector<QVector3D> buildHeightFrame(const BedSpec& bed, float top);

/// A plane that cuts bodies away for display (AP-2.11b): what lies on the side the normal points
/// to is not drawn and cannot be picked. Nothing is stored in the document.
struct ClipPlane {
    QVector3D point;
    QVector3D normal;
    bool operator==(const ClipPlane&) const = default;

    /// True if `p` lies on the cut-away side.
    bool cuts(const QVector3D& p) const { return QVector3D::dotProduct(normal, p - point) > 0.0F; }
};

/// The cut face of one body in the section view, as triangles in the plane (AP-2.11c).
struct CapMesh {
    std::vector<float> positions; ///< x, y, z per vertex (mm)
    std::vector<std::uint32_t> indices;
    QColor color{233, 234, 236};
};
using CapSet = std::vector<CapMesh>;

/// The colours of a check on one body (AP-3.2b): they belong to the triangles of the mesh that was
/// checked, so that mesh is drawn, in place of the one of the view.
struct HeatBody {
    std::string id;
    std::uint64_t shapeVersion = 0; ///< the shape that was checked (`RenderBody::shapeVersion`)
    std::shared_ptr<const geo::TriangleMesh> mesh;
    std::vector<QRgb> colors; ///< one per triangle
};
using HeatSet = std::vector<HeatBody>;

struct RenderScene {
    std::vector<RenderBody> bodies;
    BedSpec bed;
};

/// True if every body of the heat map is in the scene with the very shape that was checked.
bool heatFits(const HeatSet& heat, const RenderScene& scene);

/// Colours of the 3D view; they come from the theme tokens (docs/08-gestaltung.md §2).
struct ViewPalette {
    QColor viewCenter{0x2B, 0x2D, 0x31};
    QColor viewEdge{0x23, 0x25, 0x28};
    QColor bed{0x25, 0x27, 0x2B};
    QColor bedEdge{0x44, 0x47, 0x4E};
    QColor grid{0x30, 0x32, 0x37};
    QColor gridMajor{0x3A, 0x3D, 0x43};
    QColor axisX{0xE5, 0x53, 0x4B};
    QColor axisY{0x57, 0xAB, 0x5A};
    QColor origin{0xA4, 0xA8, 0xB0};
    QColor edgeLine{10, 11, 13, 140};
    QColor shadow{0, 0, 0, 150};

    bool operator==(const ViewPalette&) const = default;
};

} // namespace fission::render
