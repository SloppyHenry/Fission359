// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/part.h"
#include "fission/io/fission_file.h"

namespace fission::io {

/// The format of `part.json`. A part of a newer format is not used: it could need something this
/// program does not know.
inline constexpr int currentPartFormat = 1;

/// Limits for a part, which may come from anybody: the file, its content unpacked, its steps, its
/// named measures, those a person sees, the places it goes on, and the length of a text.
inline constexpr std::uint64_t kMaxPartFileBytes = 64ULL << 20U;
inline constexpr std::uint64_t kMaxPartContentBytes = 256ULL << 20U;
inline constexpr std::size_t kMaxPartSteps = 500;
inline constexpr std::size_t kMaxPartMeasures = 200;
inline constexpr std::size_t kMaxShownMeasures = 32;
inline constexpr std::size_t kMaxPartDocks = 16;
inline constexpr std::size_t kMaxPartText = 2000;

/// Whether a part keeps to these limits, so that its file can be opened again.
bool partFits(const core::Part& part);

/// Writes a part as a `.fissionpart` file: the container of a `.fission` file with one more entry,
/// `part.json` (docs/03-architektur.md §7).
SaveResult savePart(const core::Part& part, const std::filesystem::path& path,
                    const std::string& appVersion = {});

struct OpenPartResult {
    std::optional<core::Part> part; ///< Empty when the file cannot be used.
    std::optional<FileProblem> problem;
};

OpenPartResult openPart(const std::filesystem::path& path);
/// The same for a file that is in memory already (the parts the program brings along).
OpenPartResult openPart(const std::vector<std::uint8_t>& bytes);

/// `part.json` alone. nullopt for text that does not describe a part.
std::string partToJson(const core::PartInfo& info);
std::optional<core::PartInfo> partFromJson(std::string_view text);

} // namespace fission::io
