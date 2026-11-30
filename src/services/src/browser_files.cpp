// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Files in the browser (AP-6.7c). Only this file talks to the browser (Emscripten); the
// desktop build compiles the empty branches.

#include "fission/services/browser_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace fission::services {

#ifdef __EMSCRIPTEN__
namespace {

constexpr const char* kScratchFolder = "/download";
constexpr const char* kDataFolder = "/persist";

} // namespace
#endif

#ifdef __EMSCRIPTEN__

// clang-format off
// The answer of the browser's file chooser is copied into /upload/<name>; the program asks for it
// with fissionPickedName() (polling: no call from JavaScript into C++ is needed).
EM_JS(void, fissionStartPick, (const char* accept), {
    Module.fissionPicked = "";
    var input = document.createElement("input");
    input.type = "file";
    input.accept = UTF8ToString(accept);
    input.style.display = "none";
    input.onchange = function () {
        var file = input.files && input.files[0];
        if (!file) { Module.fissionPicked = "-"; return; }
        file.arrayBuffer().then(function (buffer) {
            try { FS.mkdir("/upload"); } catch (e) {}
            var path = "/upload/" + file.name.split("/").join("_").split(String.fromCharCode(92)).join("_");
            FS.writeFile(path, new Uint8Array(buffer));
            console.log("fission: file ready " + path);
            Module.fissionPicked = path;
        }, function () { Module.fissionPicked = "-"; });
    };
    input.oncancel = function () { Module.fissionPicked = "-"; };
    document.body.appendChild(input);
    input.click();
    setTimeout(function () { input.remove(); }, 0);
});

EM_JS(char*, fissionPickedName, (), {
    var value = Module.fissionPicked;
    if (value === undefined || value === "") { return 0; }
    Module.fissionPicked = "";
    return stringToNewUTF8(value);
});

EM_JS(int, fissionDownload, (const char* path, const char* name), {
    try {
        var bytes = FS.readFile(UTF8ToString(path));
        var url = URL.createObjectURL(new Blob([bytes], { type: "application/octet-stream" }));
        var link = document.createElement("a");
        link.href = url;
        link.download = UTF8ToString(name);
        document.body.appendChild(link);
        link.click();
        link.remove();
        console.log("fission: download " + link.download);
        setTimeout(function () { URL.revokeObjectURL(url); }, 60000);
        return 1;
    } catch (e) {
        return 0;
    }
});

EM_JS(void, fissionMountStorage, (const char* folder), {
    var path = UTF8ToString(folder);
    Module.fissionStorage = "loading";
    try { FS.mkdir(path); } catch (e) {}
    FS.mount(IDBFS, {}, path);
    FS.syncfs(true, function () {
        Module.fissionStorage = "ready";
        console.log("fission: browser storage ready");
    });
});

EM_JS(int, fissionStorageReady, (), {
    return Module.fissionStorage === "ready" || Module.fissionStorage === "saving" ? 1 : 0;
});

EM_JS(void, fissionSyncStorage, (), {
    if (Module.fissionStorage !== "ready") { return; }
    Module.fissionStorage = "saving";
    FS.syncfs(false, function () {
        Module.fissionStorage = "ready";
        console.log("fission: browser storage written");
    });
});
// clang-format on

#endif

BrowserFiles::BrowserFiles(QObject* parent) : QObject(parent) {
    m_poll.setInterval(200);
    connect(&m_poll, &QTimer::timeout, this, &BrowserFiles::poll);
}

bool BrowserFiles::available() const noexcept {
#ifdef __EMSCRIPTEN__
    return true;
#else
    return false;
#endif
}

void BrowserFiles::pick(const QString& accept, const QString& purpose) {
#ifdef __EMSCRIPTEN__
    m_purpose = purpose;
    fissionStartPick(accept.toUtf8().constData());
    m_poll.start();
#else
    (void)accept;
    (void)purpose;
#endif
}

void BrowserFiles::poll() {
#ifdef __EMSCRIPTEN__
    char* answer = fissionPickedName();
    if (answer == nullptr) {
        return; // the person is still choosing
    }
    const QString path = QString::fromUtf8(answer);
    free(answer); // NOLINT(cppcoreguidelines-no-malloc): allocated by stringToNewUTF8
    m_poll.stop();
    if (path != QLatin1String("-")) {
        emit picked(QUrl::fromLocalFile(path), m_purpose);
    }
#endif
}

QUrl BrowserFiles::scratchFile(const QString& fileName) const {
#ifdef __EMSCRIPTEN__
    const QString folder = QString::fromLatin1(kScratchFolder);
#else
    // Only the browser hands files over this way; elsewhere a temporary folder stands in.
    const QString folder = QDir::tempPath() + QStringLiteral("/fission359-download");
#endif
    QDir().mkpath(folder);
    QString name = QFileInfo(fileName).fileName();
    if (name.isEmpty()) {
        name = QStringLiteral("file");
    }
    return QUrl::fromLocalFile(folder + QLatin1Char('/') + name);
}

bool BrowserFiles::download(const QUrl& file, const QString& fileName) {
#ifdef __EMSCRIPTEN__
    const QString path = file.toLocalFile();
    if (!QFile::exists(path)) {
        return false;
    }
    const QString name = fileName.isEmpty() ? QFileInfo(path).fileName() : fileName;
    return fissionDownload(path.toUtf8().constData(), name.toUtf8().constData()) != 0;
#else
    (void)file;
    (void)fileName;
    return false;
#endif
}

QString browserDataFolder() {
#ifdef __EMSCRIPTEN__
    return QString::fromLatin1(kDataFolder);
#else
    return {};
#endif
}

void startLoadingBrowserStorage() {
#ifdef __EMSCRIPTEN__
    fissionMountStorage(kDataFolder);
#endif
}

bool browserStorageReady() {
#ifdef __EMSCRIPTEN__
    return fissionStorageReady() != 0;
#else
    return true;
#endif
}

void keepBrowserStorage() {
#ifdef __EMSCRIPTEN__
    fissionSyncStorage();
#endif
}

} // namespace fission::services
