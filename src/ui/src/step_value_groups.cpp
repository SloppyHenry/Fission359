// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "step_value_groups.h"

#include <array>
#include <string_view>
#include <utility>

namespace fission::ui {

bool isInternalValue(const core::Feature& step, const std::string& name) {
    const auto is = [&](std::string_view type, std::string_view start) {
        return step.type == type && name.starts_with(start);
    };
    // Where grips stand, and where the person pointed inside an area of a sketch.
    if (name.starts_with("anchor") || name == "insideU" || name == "insideV") {
        return true;
    }
    // The axis of a turn is chosen in the view, not typed; a tilted face keeps its hinge; a part
    // put on another one keeps the point it holds on to; an imported file its numbers.
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kSetOnce{
        {{"revolve", "axis"},
         {"tiltFace", "pivot"},
         {"tiltFace", "axis"},
         {"dock", "from"},
         {"import", "part"},
         {"import", "unitFactor"}}};
    for (const auto& [type, start] : kSetOnce) {
        if (is(type, start)) {
            return true;
        }
    }
    if (step.type == "hole") { // only what this kind of hole has
        const auto word = step.texts.find("kind");
        const std::string kind = word != step.texts.end() ? word->second : "plain";
        return (name.starts_with("head") && kind != "counterbore" && kind != "countersink") ||
               (name.starts_with("nut") && kind != "nutTrap");
    }
    return false;
}

std::string valueLabelName(const core::Feature& step, const std::string& name) {
    return step.type == "extrude" && name == "taper" ? "sideAngle" : name;
}

} // namespace fission::ui
