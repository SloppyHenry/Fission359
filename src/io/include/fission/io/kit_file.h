// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "fission/core/kit.h"

namespace fission::io {

/// The format of a kit file (ADR-0018, `resources/kits/schema.json`).
inline constexpr int currentKitFormat = 1;

struct OpenKitResult {
    std::optional<core::Kit> kit; ///< Empty when the text is no kit.
    std::string problem;          ///< Then: where and what, for the log ("steps[1].name: ...").
};

/// Reads a kit. Every field has to be there and to be known, so that a typing mistake is found.
/// Whether its options make sense says `core::kitProblems`.
OpenKitResult kitFromJson(std::string_view text);

} // namespace fission::io
