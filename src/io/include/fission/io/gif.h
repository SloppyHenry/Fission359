// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace fission::io {

/// One picture of an animation: width × height × 3 bytes (red, green, blue), top row first.
using RgbPicture = std::vector<std::uint8_t>;

/// An animated GIF (89a) of pictures of the same size that runs for ever (AP-5.5). All pictures
/// share one table of at most 256 colours, chosen from all of them (median cut), so that the
/// colours do not flicker. `delayHundredths`: how long each picture stays, in 1/100 s.
/// `progress` (0 to 1) is called between the pictures; returning false cancels. Nothing when
/// cancelled, without pictures, or when a picture has the wrong size.
std::optional<std::vector<std::uint8_t>>
encodeGif(const std::vector<RgbPicture>& pictures, int width, int height, int delayHundredths,
          const std::function<bool(double)>& progress = {});

/// Writes a finished file (a picture, an animation) whole or not at all.
bool writeBytes(const std::filesystem::path& target, const std::vector<std::uint8_t>& bytes);

} // namespace fission::io
