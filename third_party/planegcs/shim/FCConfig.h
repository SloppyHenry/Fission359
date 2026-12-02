// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: LGPL-2.1-or-later

// Replacement for FreeCAD's FCConfig.h. PlaneGCS only includes it for platform macros that
// it does not use when built standalone.
#pragma once

// WebAssembly (set by CMakeLists.txt for Emscripten builds only): GCS.cpp runs a QR decomposition
// of the diagnosis through `std::async` with the default policy and waits for it at once. In the
// browser that starts a new thread from the main thread and blocks it; the thread can only start
// when the main thread returns to the browser, so the program hangs. Deferred, the work runs in
// the waiting thread itself: the same result, one after the other. GCS.cpp has included <future>
// before this header, so only its own two calls are affected.
#ifdef FISSION_PLANEGCS_DEFERRED_ASYNC
#include <future>
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): the vendored sources stay byte-for-byte.
#define async(...) async(std::launch::deferred, __VA_ARGS__)
#endif
