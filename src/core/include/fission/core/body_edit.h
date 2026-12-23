// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <vector>

#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/recompute.h"
#include "fission/geo/kernel.h"
#include "fission/geo/mesh_body.h"

namespace fission::core {

/// A step that works on a body makes a new one, but for the person it goes on being the same body.
/// The functions here see to that: what was set on the body moves along, and a hole goes on
/// cutting (rule 13).

/// Is this a cut that the program keeps for a hole (ADR-0011)?
bool isAutoCut(const Feature& step);

/// Does `step` carry the body on, so that its result takes the place of `body`? Not when it only
/// uses the body: the tool of a subtraction, the body a sketch or a part of the library lies on,
/// the cut of a hole (`isAutoCut`). Not when it is switched off either.
bool continuesBody(const Feature& step, const BodyId& body);

/// The step that uses the body up, other than the cuts of holes: a hole that cuts can still be
/// worked on.
std::optional<FeatureId> usedUpBy(const Document& document, const BodyId& body);

/// What the body is after all steps that carry it on (several after a split or a mirror image).
/// A body whose own step is switched off stands for the one that step worked on.
std::vector<BodyId> bodyNow(const Document& document, const BodyId& body);

/// Gives the body `after` what `before` had: name, colour, the mark "as hole", whether it is
/// shown, the bodies it does not cut and the colours of its faces (which are kept by name: a face
/// that is not there any more shows none). Holes that leave `before` out leave `after` out too.
/// Through commands: call it inside the transaction of the step. `asHole` = false for a result
/// that is material although `before` was a hole. Returns false if a command was refused.
bool carryBody(History& history, const Body& before, const BodyId& after, bool asHole = true);

/// Why a hole that cuts cannot be worked on; nothing is to be changed then.
enum class EditRefusal {
    none,
    goesThrough, ///< It cuts deeper than it is long, the result of the step would not.
    cannotCut,   ///< The result cannot take the place of the hole in its cuts.
};

/// To be called at the end of the transaction that put one or more steps on the bodies `edited`,
/// after `carryBody`: brings the cuts up to date. Where one of the bodies is a hole that cuts, its
/// result cuts instead of it, exactly once; the new steps go before the cuts for that. Unless
/// `none` comes back, the caller must cancel the transaction.
EditRefusal finishBodyEdit(History& history, const FeatureRegistry& registry,
                           const geo::GeometryKernel& kernel, RecomputeCache& cache,
                           const geo::MeshKernel* meshKernel, const std::vector<BodyId>& edited);

} // namespace fission::core
