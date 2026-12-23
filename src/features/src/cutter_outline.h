// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Private to src/features: the flat part of the cookie cutter (AP-4.5d). An area of a sketch as a
// chain of lines and arcs, and that chain moved outwards.
//
// Lines, arcs and circles of the sketch are taken as they are; a spline becomes a chain of arcs
// that follow each other without a corner and stay within `kChainDeviation` of it. The chain moved
// outwards consists of lines and arcs again (parallel lines, arcs about the same centre, arcs about
// the outer corners), so it is exact. Which of them are left where the outline runs back into
// itself is read from the offset of a fine polygon (`MeshKernel::offsetLoops`), which copes with
// any outline.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "fission/geo/cutter.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/sketch_curve.h"
#include "fission/geo/sketch_regions.h"

namespace fission::features {

/// How far (mm) the chain of arcs may lie from a spline of the sketch.
inline constexpr double kChainDeviation = 0.005;

/// One line or arc of an outline, run through with the area on the left.
struct ChainElement {
    std::string name;
    bool arc = false;
    geo::Point2d from;
    geo::Point2d to;
    geo::Point2d centre; ///< arcs only
    double radius = 0.0;
    bool counterClockwise = true;
};
using Chain = std::vector<ChainElement>;

/// The boundary of the area as chains: the outside first, then (with `holes`) its holes. `ids`:
/// the name of every curve of the sketch.
std::vector<Chain> chainsOf(const geo::SketchRegion& region,
                            const std::vector<geo::SketchCurve>& curves,
                            const std::vector<std::string>& ids, bool holes);

/// The chain as loops for the kernel.
std::vector<geo::FlatLoop> loopsOf(const std::vector<Chain>& chains);

/// The chain as a fine polygon (`sag`: mm off an arc at most).
std::vector<geo::Point2d> polygonOf(const Chain& chain, double sag);

/// The outline moved outwards by a distance.
struct MovedOutline {
    std::vector<geo::FlatLoop> loops;
    /// For every edge of every loop the piece of the outline it comes from (the same numbers for
    /// every distance); empty when the outline is only a polygon.
    std::vector<std::vector<std::size_t>> pieces;
};

/// Never fails for a sound outline: where the exact way does not work out the result is a polygon
/// within 0.005 mm (`exact` false asks for it).
MovedOutline movedOutwards(const std::vector<Chain>& chains, double distance,
                           const geo::MeshKernel& kernel, bool exact = true);

/// The outline without cuts so narrow that the wall in them would be thinner than `width`: nothing
/// can print that. There the outline goes round at this width; everything else stays as it is.
std::vector<Chain> withoutSlivers(const std::vector<Chain>& chains, double width,
                                  const geo::MeshKernel& kernel);

/// The upper end of a leaning wall (`CutterSpec::tips`); nothing when it does not go with the foot.
std::vector<std::vector<geo::CutterSpec::TipEdge>> tipsFor(const MovedOutline& blade,
                                                           const MovedOutline& tip);

/// A cut into the outline that is so narrow that the walls on both sides of it are one.
struct NarrowPlace {
    geo::Point2d at;
    double gap = 0.0; ///< mm
};
/// The narrowest one below `width`. The end of a pointed cut is always narrow and does not count.
std::optional<NarrowPlace> narrowestCut(const std::vector<Chain>& chains, double width);

/// Bars that hold the walls of the holes: every hole hangs together with the outside, by two bars
/// where there is room. The ends reach `overlap` mm past the outline.
std::vector<geo::CutterSpec::Bar> barsFor(const std::vector<Chain>& chains, double width,
                                          double overlap);

} // namespace fission::features
