// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"
#include "fission/geo/pattern.h"
#include "fission/geo/pattern2d.h"
#include "fission/geo/refine.h"
#include "fission/geo/section.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// Kernel-specific data of a mesh body; opaque like `SolidData`.
class MeshBodyData {
public:
    MeshBodyData() = default;
    MeshBodyData(const MeshBodyData&) = delete;
    MeshBodyData& operator=(const MeshBodyData&) = delete;
    virtual ~MeshBodyData() = default;

    /// How many triangles it has: what it costs to keep it.
    virtual std::size_t triangleCount() const noexcept = 0;
};

/// A free-form body (AP-4.1, ADR-0015): a closed triangle mesh without exact faces. It is
/// opaque like `Solid`; it has no face names, so nothing can refer to a part of it. Cheap to
/// copy: copies share the immutable data.
class MeshBody {
public:
    MeshBody() = default;
    explicit MeshBody(std::shared_ptr<const MeshBodyData> data) : data_(std::move(data)) {}

    bool empty() const noexcept { return data_ == nullptr; }
    const MeshBodyData* data() const noexcept { return data_.get(); }
    std::size_t triangleCount() const noexcept {
        return data_ != nullptr ? data_->triangleCount() : 0;
    }

private:
    std::shared_ptr<const MeshBodyData> data_;
};

/// What golden tests and the property panel need to know about a mesh body.
struct MeshReport {
    double volume = 0.0; ///< mm³
    double area = 0.0;   ///< mm²
    Point3d boxMin;
    Point3d boxMax;
    std::size_t triangles = 0;
    std::size_t vertices = 0;
    bool manifold = false; ///< Closed, every edge shared by exactly two triangles.
};

/// How a body hangs together.
struct MeshTopology {
    int parts = 0; ///< Separate pieces (a closed hollow inside counts as one of its own).
    int holes = 0; ///< Ways through, of all pieces together: 1 for a ring.
};

class Field;

/// A body made from a distance field.
struct FieldBody {
    MeshBody body;        ///< Empty when the calculation was asked to stop.
    double cell = 0.0;    ///< The size of the grid it was made with (mm).
    bool coarser = false; ///< The size asked for would have needed too much memory.
};

/// What features may ask of mesh bodies. Like `GeometryKernel`, safe to call from several
/// threads; throws `GeometryError` for input it cannot work with.
class MeshKernel {
public:
    MeshKernel() = default;
    MeshKernel(const MeshKernel&) = delete;
    MeshKernel& operator=(const MeshKernel&) = delete;
    virtual ~MeshKernel() = default;

    /// Builds a body from triangles. Points that coincide are merged. Throws `invalidInput`
    /// (subject "notManifold") when the triangles do not form a closed surface, and
    /// `invalidInput` for indices out of range or coordinates that are not numbers.
    virtual MeshBody fromTriangles(const TriangleSoup& soup) const = 0;

    /// The body moved and turned by `transform` (a reflection is allowed; the body stays
    /// outward-facing).
    virtual MeshBody transformed(const MeshBody& body, const Transform3& transform) const = 0;

    /// Combines two bodies. Throws `emptyResult` when nothing is left.
    virtual MeshBody boolean(BooleanOp op, const MeshBody& target, const MeshBody& tool) const = 0;

    /// The surface of a distance field (AP-4.2, ADR-0016), sampled every `cell` mm (see
    /// `fieldCell`) and always closed. Details smaller than a cell are lost, sharp edges are cut
    /// off by a part of a cell. A grid that would need too much memory is made coarser. The result
    /// does not depend on the number of processors. Throws `emptyResult` when the field has no
    /// inside, `invalidInput` for a size that is not positive, `kernelFailure` when the surface is
    /// not accepted as a closed body (never a silent stand-in).
    virtual FieldBody fromField(const Field& field, double cell,
                                const StopAsked& stop = {}) const = 0;

    /// Flat areas (each with its outside first, then its holes; they do not overlap) as a body that
    /// stands on the XY plane, `height` mm tall.
    virtual MeshBody extruded(const std::vector<AreaLoops>& areas, double height) const = 0;

    /// Flat outlines moved outwards by `distance` (mm): everything within that distance of the area
    /// they enclose. Outsides run counter-clockwise, holes clockwise, here and in the result.
    /// Corners become round, within `sag` mm of the true arc.
    virtual std::vector<std::vector<Point2d>>
    offsetLoops(const std::vector<std::vector<Point2d>>& loops, double distance,
                double sag) const = 0;

    /// The body with fewer triangles: the surface moves by at most `tolerance` (mm), the body
    /// hangs together as before.
    virtual MeshBody simplified(const MeshBody& body, double tolerance) const = 0;

    virtual MeshReport report(const MeshBody& body) const = 0;
    virtual MeshTopology topology(const MeshBody& body) const = 0;

    /// The box round a body (mm), exactly and quickly. The default asks `report`.
    virtual Bounds bounds(const MeshBody& body) const {
        const MeshReport all = report(body);
        return {all.boxMin, all.boxMax};
    }

    /// The triangles of the body (merged points).
    virtual TriangleSoup triangles(const MeshBody& body) const = 0;

    /// The display mesh: every triangle has its own vertices and a flat normal; all triangles
    /// belong to face 1 (a free-form body has no named faces), no edge lines.
    virtual TriangleMesh tessellate(const MeshBody& body) const = 0;

    /// The cut face of a body along a plane, like `GeometryKernel::sectionMesh`: holes stay holes,
    /// the triangles face the way the normal points, empty where the plane misses the body or only
    /// touches an outer face. Throws `invalidInput` for a zero or not finite normal or point.
    virtual SectionMesh section(const MeshBody& body, const Point3d& planePoint,
                                const Point3d& planeNormal) const = 0;
};

/// An exact body as a mesh body, as fine as an export (`TessellationParams`: 0.01 mm), for
/// calculations that mix exact and free-form bodies (ADR-0015). Throws `invalidResult` when the
/// triangles of the body do not close.
MeshBody meshOfSolid(const GeometryKernel& kernel, const MeshKernel& meshKernel,
                     const Solid& solid);

} // namespace fission::geo
