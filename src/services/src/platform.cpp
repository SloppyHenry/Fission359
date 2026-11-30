// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/services/platform.h"

#include <QCoreApplication>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace fission::services {

void endProgram(int code) {
#ifdef __EMSCRIPTEN__
    // Qt's event loop in the browser cannot return from exec() (no asyncify): end the page's
    // program directly, which reports the code to the loader (onExit).
    emscripten_force_exit(code);
#else
    QCoreApplication::exit(code);
#endif
}

} // namespace fission::services
