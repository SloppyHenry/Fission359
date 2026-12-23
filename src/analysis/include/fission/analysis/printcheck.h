// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/geo/mesh.h"
#include "fission/geo/types.h"

namespace fission::analysis {

/// What the print check measures against (AP-3.2a). Lengths in millimetres. Filled from the
/// printer profile by the caller; the analysis itself knows no printers.
struct PrintLimits {
    double bedX = 256.0;
    double bedY = 256.0;
    double bedZ = 256.0;
    double nozzle = 0.4;
    double minWall = 0.8;          ///< walls thinner than this are not reliable
    double overhangDegrees = 45.0; ///< angle from vertical above which a surface hangs in the air
    /// Only what depends on where the whole model stands: floating, starts in the air, bed size,
    /// below the bed.
    /// For a mesh made of all bodies together (they may overlap and lean on each other).
    bool placementOnly = false;
    double weldMm = 1e-4; ///< corners closer than this are one
};

enum class FindingCode {
    openMesh,       ///< a gap: edges with only one triangle
    nonManifold,    ///< an edge shared by more than two triangles, or by two wrongly turned ones
    selfIntersect,  ///< the surface cuts through itself
    thinWall,       ///< wall thinner than the profile's minimum
    thinSpike,      ///< a tip or rib thinner than the nozzle over more than 2 mm
    tooSmallDetail, ///< a detail (< 2 mm) thinner than the nozzle
    overhang,       ///< a surface steeper than the limit that hangs in the air
    bridge,         ///< a flat underside over air
    floating,       ///< a body that does not touch the bed or another body
    tooLargeForBed, ///< the bounding box does not fit the build volume
    belowBed,       ///< part of the model lies under the bed
    startsInAir,    ///< a place of a body begins in mid-air although the body stands (a hook's tip)
};

enum class Severity { note, warning, error };
enum class Traffic { green, yellow, red };

/// What one triangle is, for the overhang heat map.
/// How a measured wall prints. The limits are those of the findings: what is `tooThin` or `thin`
/// here is what a finding is made of.
enum class WallClass : std::uint8_t {
    none,    ///< not measured
    tooThin, ///< not thicker than the nozzle: it does not print (red)
    thin,    ///< under the safe wall of the printer (yellow)
    good,    ///< up to twice the safe wall
    thick,
};
/// Two facets stand up to 0.01 mm off a round surface each: a wall measured this much under a
/// limit may well be as thick as the limit.
inline constexpr double kWallSlack = 0.02;
WallClass wallClass(double thickness, const PrintLimits& limits);

enum class OverhangClass : std::uint8_t { none, bedContact, overhang, bridge };

struct Finding {
    FindingCode code = FindingCode::openMesh;
    Severity severity = Severity::warning;
    geo::Point3f where;    ///< the place to show (the worst spot)
    double value = 0.0;    ///< the measured number (mm thickness, mm² area, mm size, count)
    double limit = 0.0;    ///< the limit it is measured against, 0 if none
    std::size_t count = 0; ///< how many triangles (or edges / pairs) are affected
    std::vector<std::uint32_t> triangles; ///< the affected triangles (capped, for marking)
};

struct PrintReport {
    Traffic traffic = Traffic::green;
    std::vector<Finding> findings;
    /// Per triangle: thickness of the wall behind it (mm), or -1 when there is no wall (open
    /// mesh, ray misses, bed contact).
    std::vector<float> wallThickness;
    std::vector<OverhangClass> overhangClass; ///< per triangle
};

/// Checks a triangle mesh (normally the export tessellation "Normal") for things that print
/// badly. Pure computation, no Qt; call it from a worker. Returns nothing when `cancel` asked
/// to stop. Triangles must wind counter-clockwise seen from outside; vertices may be shared or
/// not (they are welded by position).
std::optional<PrintReport> checkPrintability(const geo::TriangleMesh& mesh,
                                             const PrintLimits& limits,
                                             const core::CancelToken& cancel = {});

} // namespace fission::analysis
