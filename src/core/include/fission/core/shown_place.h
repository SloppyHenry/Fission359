// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where a hole is shown (AP-3.6e). A hole that was cut out of a body stays where its own step puts
// it; when later steps move or turn that body (`place`), the cut goes along and the hole's own
// shape does not. The view shows the hole where its cut is now. This is only a matter of display:
// nothing of it is stored in the document.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/geo/kernel.h"
#include "fission/geo/pattern.h"

namespace fission::core {

/// First `first`, then `then`.
geo::Transform3 composed(const geo::Transform3& then, const geo::Transform3& first);
/// The way back. Only for moves and turns.
geo::Transform3 inverseOf(const geo::Transform3& move);
bool isIdentity(const geo::Transform3& move);

struct ShownPlace {
    /// From where the step of the hole puts it to where it is shown.
    geo::Transform3 move;
    /// The steps that moved it, in the order of the recipe.
    std::vector<FeatureId> steps;

    bool moved() const { return !isIdentity(move); }
};

/// Where `body` is shown. Only a body cut out of another one can be shown elsewhere than its step
/// puts it. A hole that cuts several bodies is shown in one that did not move, if there is one,
/// otherwise in the first; of the parts of a split, in the one that holds most of it.
ShownPlace shownPlaceOf(const Document& document, const FeatureRegistry& registry,
                        const geo::GeometryKernel& kernel, const RecomputeResult& result,
                        const BodyId& body, const geo::MeshKernel* meshKernel = nullptr);

/// A value of a step to be written.
struct PlacedValue {
    FeatureId feature;
    std::string name;
    std::string expression;
};

/// The values that make the steps `body` consists of put it where `move` takes it. Nothing if one
/// of them has no place, or no turn although one is needed.
std::optional<std::vector<PlacedValue>>
valuesForMove(const Document& document, const FeatureRegistry& registry,
              const RecomputeResult& result, const BodyId& body, const geo::Transform3& move);

} // namespace fission::core
