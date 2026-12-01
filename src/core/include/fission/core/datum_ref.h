// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string_view>

#include "fission/core/persistent_ref.h"

namespace fission::core {

struct Feature;

/// A step may lie on a helper plane (AP-2.12c): a sketch, a split and a mirror name it with one
/// reference in the slot `datum`, "F<n>/helperPlane/plane". No coordinates are stored: the
/// recompute hands the step the plane the helper plane has at that moment. A reference whose step
/// is gone (or switched off) "needs help"; it is never replaced by another plane (rule 6).
inline constexpr std::string_view kDatumSlot = "datum";
inline constexpr std::string_view kHelperPlaneType = "helperPlane";

/// The reference to the plane of a helper plane step.
PersistentRef datumRefTo(const Feature& helperPlane);

/// The helper plane reference of a step; null when it has none.
const PersistentRef* datumRefOf(const Feature& feature);

/// Whether `ref` names the plane of `step`.
bool namesDatumOf(const PersistentRef& ref, const Feature& step);

} // namespace fission::core
