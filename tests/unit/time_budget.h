// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace fission::test {

/// What a time limit for the installed program is multiplied with. WebAssembly under Node on a
/// shared machine, with several test programs at once, only has to show that nothing runs away.
#ifdef __EMSCRIPTEN__
inline constexpr double kTimeFactor = 4.0;
#else
inline constexpr double kTimeFactor = 1.0;
#endif

/// Whether the memory checker is built in: everything is about ten times slower then, and time
/// limits say nothing. GCC tells it with a macro, clang (macOS) with a feature.
#if defined(__SANITIZE_ADDRESS__)
inline constexpr bool kMemoryChecked = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
inline constexpr bool kMemoryChecked = true;
#else
inline constexpr bool kMemoryChecked = false;
#endif
#else
inline constexpr bool kMemoryChecked = false;
#endif

} // namespace fission::test
