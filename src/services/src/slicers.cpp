// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/services/slicers.h"

#include <QProcess>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <system_error>

#include "fission/services/platform.h"

namespace fission::services {

namespace fs = std::filesystem;

namespace {

struct Names {
    const char* id;
    std::vector<std::string> apps; ///< macOS bundle names
    const char* flatpak;
    std::vector<std::string> programs; ///< names on the PATH
    std::vector<std::string> images;   ///< start of the name of an AppImage (lower case)
};

const std::vector<Names>& names() {
    static const std::vector<Names> list = {
        {"bambu",
         {"BambuStudio.app", "Bambu Studio.app"},
         "com.bambulab.BambuStudio",
         {"bambu-studio"},
         {"bambustudio", "bambu-studio", "bambu_studio"}},
        {"orca",
         {"OrcaSlicer.app", "Orca Slicer.app"},
         "io.github.softfever.OrcaSlicer",
         {"orca-slicer"},
         {"orcaslicer", "orca-slicer", "orca_slicer"}},
        {"prusa",
         {"PrusaSlicer.app", "Prusa Slicer.app"},
         "com.prusa3d.PrusaSlicer",
         {"prusa-slicer"},
         {"prusaslicer", "prusa-slicer", "prusa_slicer"}},
        {"cura",
         {"UltiMaker Cura.app", "Ultimaker Cura.app", "Cura.app"},
         "com.ultimaker.cura",
         {"cura"},
         {"ultimaker-cura", "ultimaker_cura", "ultimaker cura", "cura"}},
    };
    return list;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool pathExists(const fs::path& path) {
    std::error_code ignored;
    return fs::exists(path, ignored);
}

bool isRunnable(const fs::path& path) {
    std::error_code ignored;
    if (!fs::is_regular_file(path, ignored)) {
        return false;
    }
    const auto permissions = fs::status(path, ignored).permissions();
    return (permissions & (fs::perms::owner_exec | fs::perms::group_exec |
                           fs::perms::others_exec)) != fs::perms::none;
}

} // namespace

const std::vector<SlicerInfo>& knownSlicers() {
    static const std::vector<SlicerInfo> list = {
        {"bambu", "Bambu Studio", "https://bambulab.com/en/download/studio"},
        {"orca", "OrcaSlicer", "https://github.com/SoftFever/OrcaSlicer/releases"},
        {"prusa", "PrusaSlicer", "https://www.prusa3d.com/page/prusaslicer_424/"},
        {"cura", "UltiMaker Cura", "https://ultimaker.com/software/ultimaker-cura/"},
    };
    return list;
}

SlicerSearch SlicerSearch::standard() {
    SlicerSearch search;
    const char* home = std::getenv("HOME");
    const fs::path user = home != nullptr ? fs::path(home) : fs::path();
    search.appFolders = {"/Applications", user / "Applications"};
    search.flatpakFolders = {"/var/lib/flatpak/app", user / ".local/share/flatpak/app"};
    if (const char* path = std::getenv("PATH")) {
        std::stringstream stream(path);
        std::string part;
        while (std::getline(stream, part, ':')) {
            if (!part.empty()) {
                search.programFolders.emplace_back(part);
            }
        }
    }
    search.programFolders.insert(search.programFolders.end(),
                                 {user / "Applications", user / ".local/bin", "/opt",
                                  user / "Downloads/AppImages", "/usr/local/bin"});
    return search;
}

std::vector<InstalledSlicer> findSlicers(const SlicerSearch& search) {
    std::vector<InstalledSlicer> found;
    if (isBrowser()) {
        return found;
    }
    for (const SlicerInfo& info : knownSlicers()) {
        const auto& entry = *std::find_if(names().begin(), names().end(),
                                          [&](const Names& n) { return info.id == n.id; });
        const auto add = [&](SlicerKind kind, std::string target) {
            found.push_back({info.id, kind, std::move(target)});
        };
        bool done = false;
        for (const fs::path& folder : search.appFolders) {
            for (const std::string& app : entry.apps) {
                if (!done && pathExists(folder / app)) {
                    add(SlicerKind::macApp, (folder / app).string());
                    done = true;
                }
            }
        }
        for (const fs::path& folder : search.flatpakFolders) {
            if (!done && pathExists(folder / entry.flatpak)) {
                add(SlicerKind::flatpak, entry.flatpak);
                done = true;
            }
        }
        for (const fs::path& folder : search.programFolders) {
            for (const std::string& program : entry.programs) {
                if (!done && isRunnable(folder / program)) {
                    add(SlicerKind::program, (folder / program).string());
                    done = true;
                }
            }
        }
        for (const fs::path& folder : search.programFolders) {
            std::error_code ignored;
            if (done || !fs::is_directory(folder, ignored)) {
                continue;
            }
            for (const fs::directory_entry& file : fs::directory_iterator(folder, ignored)) {
                const std::string name = lower(file.path().filename().string());
                if (name.size() < 9 || name.substr(name.size() - 9) != ".appimage") {
                    continue;
                }
                for (const std::string& start : entry.images) {
                    if (!done && name.rfind(start, 0) == 0 && isRunnable(file.path())) {
                        add(SlicerKind::program, file.path().string());
                        done = true;
                    }
                }
            }
        }
    }
    return found;
}

std::vector<std::string> slicerCommand(const InstalledSlicer& slicer, const fs::path& file) {
    switch (slicer.kind) {
    case SlicerKind::macApp:
        return {"open", "-a", slicer.target, file.string()};
    case SlicerKind::flatpak:
        return {"flatpak", "run", "--filesystem=" + file.parent_path().string() + ":ro",
                slicer.target, file.string()};
    case SlicerKind::program:
        break;
    }
    return {slicer.target, file.string()};
}

const InstalledSlicer* chooseSlicer(const std::vector<InstalledSlicer>& installed,
                                    const std::string& preferredId) {
    for (const InstalledSlicer& slicer : installed) {
        if (slicer.id == preferredId) {
            return &slicer;
        }
    }
    return installed.empty() ? nullptr : &installed.front();
}

bool startDetached(const std::vector<std::string>& command) {
#ifdef __EMSCRIPTEN__
    (void)command;
    return false;
#else
    if (command.empty()) {
        return false;
    }
    QStringList arguments;
    for (std::size_t i = 1; i < command.size(); ++i) {
        arguments << QString::fromStdString(command[i]);
    }
    return QProcess::startDetached(QString::fromStdString(command.front()), arguments);
#endif
}

} // namespace fission::services
