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

} // namespace fission::test
