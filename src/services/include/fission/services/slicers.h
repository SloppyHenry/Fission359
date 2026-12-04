// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace fission::services {

/// A slicer the program knows (AP-3.5). `id` is the one the printer profiles use.
struct SlicerInfo {
    std::string id;          ///< bambu | orca | prusa | cura
    std::string name;        ///< as the maker writes it
    std::string downloadUrl; ///< the maker's own page
};

/// The slicers that can be opened, in the order they are offered.
const std::vector<SlicerInfo>& knownSlicers();

/// How an installed slicer is started.
enum class SlicerKind { macApp, flatpak, program };

struct InstalledSlicer {
    std::string id;
    SlicerKind kind = SlicerKind::program;
    /// macApp: the `.app` folder; flatpak: the flatpak id; program: the file to run
    /// (a program in a folder of the PATH, or an AppImage).
    std::string target;
};

/// Where to look. The defaults are the usual places of this computer; tests give folders of
/// their own.
struct SlicerSearch {
    std::vector<std::filesystem::path> appFolders;     ///< macOS: folders holding `.app` bundles
    std::vector<std::filesystem::path> flatpakFolders; ///< Linux: `<folder>/<flatpak id>` exists
    std::vector<std::filesystem::path> programFolders; ///< Linux: the PATH and AppImage folders
    static SlicerSearch standard();
};

/// Finds the installed slicers: at most one entry per slicer (a macOS app, then a Flatpak, then a
/// program). Looks at folders only, never starts anything. Empty in the browser.
std::vector<InstalledSlicer> findSlicers(const SlicerSearch& search);

/// The command (program and arguments) that opens `file` in the slicer. A Flatpak is allowed to
/// read the folder of the file. Nothing is started here.
std::vector<std::string> slicerCommand(const InstalledSlicer& slicer,
                                       const std::filesystem::path& file);

/// The slicer to open: the preferred one when it is installed, else the first installed one in
/// the order of `knownSlicers()`; nullptr when there is none.
const InstalledSlicer* chooseSlicer(const std::vector<InstalledSlicer>& installed,
                                    const std::string& preferredId);

/// Starts the command without waiting for it (the slicer lives on after the program ends). False
/// when it could not be started, and always in the browser (there is no process to start).
bool startDetached(const std::vector<std::string>& command);

} // namespace fission::services
