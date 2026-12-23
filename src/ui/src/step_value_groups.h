// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Which values of a step are the program's business: set when the step is made, of no use to the
// person, and so never shown. Every other value needs a name in the interface (the unit test "every
// value the panel shows has a name" looks after that).

#pragma once

#include <string>

#include "fission/core/document.h"

namespace fission::ui {

/// True when the value `name` of `step` is not to be shown in the panel.
bool isInternalValue(const core::Feature& step, const std::string& name);

/// The name under which the interface finds the words for a value: mostly the value's own. Two
/// steps may use one name for different things (`taper`: an angle of a pull, percent of a
/// deformation).
std::string valueLabelName(const core::Feature& step, const std::string& name);

} // namespace fission::ui
