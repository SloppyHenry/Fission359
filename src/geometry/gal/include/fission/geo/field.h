// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "fission/geo/kernel.h"
#include "fission/geo/mesh.h"
#include "fission/geo/pattern.h"
#include "fission/geo/primitives.h"
#include "fission/geo/refine.h"
#include "fission/geo/types.h"

namespace fission::geo {

/// Asks one field at many places, one after the other. It may remember the last place to answer
/// faster, so every thread needs its own.
class FieldProbe {
public:
    FieldProbe() = default;
    FieldProbe(const FieldProbe&) = delete;
    FieldProbe& operator=(const FieldProbe&) = delete;
    virtual ~FieldProbe() = default;

    /// Signed distance to the surface (mm): negative inside.
    virtual double at(const Point3d& p) = 0;
    /// Forgets the last place. The answers after it do not depend on what was asked before, not
    /// even in the last digit.
    virtual void forget() {}
};

/// A shape as a signed distance field (AP-4.2, ADR-0016): for every place, how far the surface is.
/// Immutable; safe to use from several threads, each with its own probe.
class Field {
public:
    Field() = default;
    Field(const Field&) = delete;
    Field& operator=(const Field&) = delete;
    virtual ~Field() = default;

    /// The field must outlive the probe.
    virtual std::unique_ptr<FieldProbe> probe() const = 0;
    /// A box the whole shape lies in.
    virtual Bounds bounds() const = 0;
    /// Whether the value never changes by more than the way gone. True for every closed shape and
    /// all that is made from them; false for a mesh with gaps, whose sign may jump in a gap.
    virtual bool steady() const { return true; }

    /// One place only; for many places take a probe.
    double distance(const Point3d& p) const { return probe()->at(p); }
};

using FieldPtr = std::shared_ptr<const Field>;

// --- basic shapes, exact -------------------------------------------------------------------------
// They stand where the same shape of `GeometryKernel` stands. Sizes that make no body throw
// `invalidInput`.

FieldPtr boxField(double sizeX, double sizeY, double sizeZ, const Point3d& corner,
                  double cornerRadius = 0.0);
FieldPtr cylinderField(double radius, double height, const Point3d& base);
/// Nothing for a text and for the bodies of the generators: they have no formula, take `meshField`.
FieldPtr primitiveField(const PrimitiveSpec& spec, const Point3d& base);

// --- meshes --------------------------------------------------------------------------------------

/// The exact distance to the triangles. What is inside is decided by the winding number, so small
/// gaps and overlapping parts do no harm; the triangles must look outwards. Throws `invalidInput`
/// without triangles.
FieldPtr meshField(TriangleSoup soup);

// --- changing and combining ----------------------------------------------------------------------

/// Moved, turned or mirrored. Throws `invalidInput` for a transform that changes sizes.
FieldPtr movedField(FieldPtr field, const Transform3& transform);

/// All of them, the first minus the others, or what they have in common. Where two surfaces are
/// closer than `softness` (mm) to a place, they flow into each other: along an edge between two
/// flat faces the blend begins `softness` away from the edge. 0 combines them sharply. More than
/// two are taken one after the other. Throws `invalidInput` for an empty list or a softness that is
/// negative or not a number.
FieldPtr smoothUnion(std::vector<FieldPtr> fields, double softness);
FieldPtr smoothSubtract(std::vector<FieldPtr> targetAndTools, double softness);
FieldPtr smoothIntersect(std::vector<FieldPtr> fields, double softness);

/// Blown up by `by` (mm), or shrunk when negative.
FieldPtr offsetField(FieldPtr field, double by);

// --- making a mesh of it -------------------------------------------------------------------------

/// What the size of the grid depends on.
struct FieldDetail {
    double softness = 0.0; ///< mm
    double nozzle = 0.4;   ///< mm
    double fineness = 1.0; ///< Factor on the size of a cell, 0.5 (finer) to 2 (coarser).
    bool draft = false;    ///< For showing something while dragging: cells four times as big.
};

/// Size of a cell (mm): `max(size / 256, min(softness / 3, nozzle / 2))`, where `size` is the
/// longest side of `box`; without softness the nozzle alone counts.
double fieldCell(const Bounds& box, const FieldDetail& detail);

/// Two grids of nx * ny * nz points, `spacing` apart: the second one lies half a cell before the
/// first, so that its points are the middles of the cells.
struct FieldGrid {
    Point3d origin;
    Point3d spacing;
    std::size_t nx = 0;
    std::size_t ny = 0;
    std::size_t nz = 0;

    /// 64 bits also where `std::size_t` has 32 (WebAssembly): a grid that is asked for but never
    /// made may well have more than 2^32 points.
    std::uint64_t points() const { return std::uint64_t{2} * nx * ny * nz; }
    std::size_t index(std::size_t x, std::size_t y, std::size_t z, bool shifted) const {
        return 2 * (x + nx * (y + ny * z)) + (shifted ? 1 : 0);
    }
};

/// The field at every point of the grid. Exact wherever a neighbouring point may lie on the other
/// side of the surface; further away only the sign counts, and large empty parts are skipped (not
/// for a field that is not `steady`). `threads` 0: as many as the computer has, at most 16; the
/// result is the same for every number. Empty when `stop` asked to give up.
std::vector<float> sampleField(const Field& field, const FieldGrid& grid, unsigned threads = 0,
                               const StopAsked& stop = {});

struct FieldSurface {
    TriangleSoup soup;         ///< Empty when nothing is inside, for too many or when stopped.
    std::size_t triangles = 0; ///< How many there are; with an empty soup, about how many.
    bool stopped = false;      ///< `stop` asked to give up.
};

/// The surface where the values of `sampleField` change from inside (below 0) to outside (0 and
/// above). Always closed, with every triangle looking outwards and none without an area; the same
/// for every number of threads. More than about `maxTriangles` are not made. Throws
/// `kernelFailure` when the inside reaches the rim of the grid: it would be cut off there.
FieldSurface fieldSurface(const FieldGrid& grid, const std::vector<float>& values,
                          std::size_t maxTriangles, unsigned threads = 0,
                          const StopAsked& stop = {});

} // namespace fission::geo
