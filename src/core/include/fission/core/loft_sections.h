// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The profiles of a "loft" step (AP-2.3, "Übergang") as they are written in its word "sections":
// one entry per profile, in the order of the blend, joined by ";". An entry is
// "<sketch>:<region>:<u>:<v>": the id of the sketch step, the id of the region in it
// (`features::SketchRegionInfo::id`) and a point inside the region in sketch coordinates (mm,
// with a decimal point). Ids never hold ":" or ";".

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/id.h"
#include "fission/core/sketch.h"

namespace fission::core {

struct LoftSection {
    FeatureId sketch;
    std::string region;
    SketchPoint inside;

    bool operator==(const LoftSection&) const = default;
};

std::string encodeLoftSections(const std::vector<LoftSection>& sections);

/// Nothing when the text is not written as above (an empty text is an empty list).
std::optional<std::vector<LoftSection>> decodeLoftSections(std::string_view text);

} // namespace fission::core
