// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/body_looks.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"

namespace fission::core {

/// Putting a part on a face, a straight edge or a tip of another body (ADR-0017).
///
/// The step `dock` holds one reference in the slot `target`. A tip is named by the step that makes
/// it, "F1/star/tip[3]", and by nothing else: when that step has no third tip any more, or the tip
/// was cut off, the step needs help. It is never moved to another tip on its own (rule 6).
inline constexpr std::string_view kDockSlot = "target";

/// The name of tip `number` (from 1) of a step.
std::string tipName(const Feature& maker, int number);
/// 3 for "F1/star/tip[3]"; nullopt for a name that names no tip.
std::optional<int> tipNumber(std::string_view name);

/// A tip on a body as it is now.
struct FoundTip {
    int number = 0;
    PersistentRef ref;     ///< What a step keeps to find it again.
    ResolvedRef target;    ///< The edge or the rounding it consists of.
    std::size_t index = 0; ///< Of that element in the looks.
};

/// The tip `number` of the step `maker` on the body `looks`; nullopt when it is not there whole.
std::optional<FoundTip> findTip(const Feature& maker, const FeatureType& type,
                                const ResolvedParams& params, int number, const BodyLooks& looks,
                                const PlacementFn& placement);

/// All tips a body has now, made by whichever steps.
std::vector<FoundTip> tipsOf(const Document& document, const FeatureRegistry& registry,
                             const RecomputeResult& result, const BodyLooks& looks);

/// Where a part comes to stand. `side`, `across` and `out` are unit vectors at right angles, in
/// this order right-handed: the X, Y and Z axes of the part.
struct DockFrame {
    geo::Point3d at; ///< The middle of the face, the edge or the tip.
    geo::Point3d side;
    geo::Point3d across;
    geo::Point3d out;    ///< Away from the body.
    double length = 0.0; ///< How far the element reaches along `side` (mm).
    double width = 0.0;  ///< The same along `across`; 0 for an edge or a tip.
};

/// The frame of a flat face, of a straight edge between two flat faces, or of a tip. `faces` are
/// the names of the faces of the body. Throws `geo::GeometryError` for anything else.
DockFrame dockFrame(const geo::GeometryKernel& kernel, const geo::Solid& solid,
                    const std::vector<geo::NamedFace>& faces, const ResolvedRef& target);

} // namespace fission::core
