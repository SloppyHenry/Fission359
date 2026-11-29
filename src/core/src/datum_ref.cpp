// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/datum_ref.h"

#include <string>

#include "fission/core/document.h"
#include "fission/core/feature_type.h"

namespace fission::core {

PersistentRef datumRefTo(const Feature& helperPlane) {
    PersistentRef ref;
    ref.kind = ElementKind::face;
    ref.name = elementName(helperPlane, "plane");
    ref.look.shape = ElementShape::plane;
    return ref;
}

const PersistentRef* datumRefOf(const Feature& feature) {
    const auto slot = feature.refs.find(std::string(kDatumSlot));
    return slot == feature.refs.end() || slot->second.empty() ? nullptr : &slot->second.front();
}

bool namesDatumOf(const PersistentRef& ref, const Feature& step) {
    return step.type == kHelperPlaneType && ref.name == elementName(step, "plane");
}

} // namespace fission::core
