// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <utility>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/geo/kernel.h"
#include "fission/geo/pattern.h"

namespace fission::core {

/// What goes on while the cuts are brought up to date.
struct CutMoment {
    /// A drag is not over yet.
    bool dragging = false;
    /// The hole that is being changed, and where it is shown meanwhile (`shownPlaceOf`).
    std::optional<std::pair<BodyId, geo::Transform3>> held{};
};

/// Keeps the cuts of holes up to date (ADR-0011, rule 13): a body marked "as hole" that touches a
/// body cuts it out, without anybody grouping anything.
///
/// The cuts are ordinary `combine` steps (mode `subtract`, word `auto` = `yes`) that this function
/// adds, changes and removes through commands of `history`; steps the person made by hand are
/// never touched. Call it inside the transaction of the change that may have moved a hole (so
/// that change and its cuts are one step to undo), or let it run alone if none is open.
///
///  - a hole that left a body it cut is taken out of that cut (a cut without holes goes away,
///    and what used it as input uses the body it cut again);
///  - a hole that does not cut any more because it is no longer marked as hole leaves its cuts;
///  - a hole that another step works on is replaced in its cuts by what that step makes of it
///    (body_edit.h);
///  - a hole that touches a body it does not cut yet gets a new cut step after the hole's own.
///
/// A hole shown elsewhere than its step puts it (the body it cuts was laid down after the cut,
/// `shownPlaceOf`) belongs to that body: it cuts no other one, for nobody would see why. When it
/// leaves the body, its step gets the place where it was shown, and it is a hole like any other
/// again. That happens at the end of a drag, never in the middle.
///
/// "Touches" is exact (the kernel intersects both bodies, a box test comes first). A hole that goes
/// all the way through also reaches what it lies on: it is tested made long as well. Calculates the
/// document on the calling thread, but only when it has holes; `cache` is kept between calls so
/// that unchanged steps cost nothing. Free-form bodies are cut like others when `meshKernel` is
/// given (ADR-0015). Returns true if the document changed.
bool reconcileCuts(History& history, const FeatureRegistry& registry,
                   const geo::GeometryKernel& kernel, RecomputeCache& cache,
                   const geo::MeshKernel* meshKernel = nullptr, const CutMoment& moment = {});

/// A body a hole cuts or could cut.
struct CutTarget {
    BodyId head; ///< The body as it is shown now.
    BodyId root; ///< The body it started as: what `Body::cutExceptions` names.
    bool cutNow = false;
};

/// The body it started as (`CutTarget::root`): cuts, merges and turns are looked through.
BodyId cutRootOf(const Document& document, const BodyId& body);

/// The bodies `hole` touches (and cuts, or would cut if it were not taken off the list), in the
/// order of the document. Empty for a body that is no hole.
std::vector<CutTarget> cutTargetsOf(const Document& document, const RecomputeResult& result,
                                    const FeatureRegistry& registry,
                                    const geo::GeometryKernel& kernel, const BodyId& hole,
                                    const geo::MeshKernel* meshKernel = nullptr);

} // namespace fission::core
