// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Finding installed slicers and building the command that opens a file in one (AP-3.5), with
// made-up folders: nothing is started.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <unistd.h>

#include "fission/services/slicers.h"

using namespace fission::services;
namespace fs = std::filesystem;

namespace {

struct Folder {
    fs::path path;
    Folder() {
        static const unsigned salt = std::random_device{}();
        static int counter = 0;
        path = fs::temp_directory_path() / ("fission-slicers-" + std::to_string(::getpid()) + "-" +
                                            std::to_string(salt) + "-" + std::to_string(++counter));
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;

    void program(const std::string& name) const {
        std::ofstream(path / name) << "#!/bin/sh\n";
        fs::permissions(path / name, fs::perms::owner_all);
    }
};

} // namespace

TEST_CASE("slicers: the four makers are known with their own download pages", "[slicers]") {
    const auto& list = knownSlicers();
    REQUIRE(list.size() == 4);
    for (const SlicerInfo& info : list) {
        CHECK(info.downloadUrl.rfind("https://", 0) == 0);
    }
    CHECK(list[0].id == "bambu");
    CHECK(list[3].id == "cura");
}

#ifndef __EMSCRIPTEN__
TEST_CASE("slicers: apps, flatpaks, programs and AppImages are found in the folders", "[slicers]") {
    Folder apps;
    Folder flatpaks;
    Folder programs;
    fs::create_directories(apps.path / "BambuStudio.app");
    fs::create_directories(flatpaks.path / "io.github.softfever.OrcaSlicer");
    programs.program("prusa-slicer");
    programs.program("UltiMaker-Cura-5.7.1-linux.AppImage");
    programs.program("notes.txt");

    SlicerSearch search;
    search.appFolders = {apps.path};
    search.flatpakFolders = {flatpaks.path};
    search.programFolders = {programs.path};
    const auto found = findSlicers(search);
    REQUIRE(found.size() == 4);
    CHECK(found[0].id == "bambu");
    CHECK(found[0].kind == SlicerKind::macApp);
    CHECK(found[1].id == "orca");
    CHECK(found[1].kind == SlicerKind::flatpak);
    CHECK(found[2].id == "prusa");
    CHECK(found[2].target == (programs.path / "prusa-slicer").string());
    CHECK(found[3].id == "cura");
    CHECK(found[3].kind == SlicerKind::program);
}

TEST_CASE("slicers: a file that cannot run is not a slicer, and nothing found is empty",
          "[slicers]") {
    Folder programs;
    std::ofstream(programs.path / "orca-slicer") << "not runnable";
    SlicerSearch search;
    search.programFolders = {programs.path};
    CHECK(findSlicers(search).empty());
    CHECK(findSlicers({}).empty());
}
#endif

TEST_CASE("slicers: the command for each kind, and the choice of the preferred one", "[slicers]") {
    const fs::path file = "/tmp/fission/Modell.3mf";
    CHECK(slicerCommand({"bambu", SlicerKind::macApp, "/Applications/BambuStudio.app"}, file) ==
          std::vector<std::string>{"open", "-a", "/Applications/BambuStudio.app",
                                   "/tmp/fission/Modell.3mf"});
    CHECK(slicerCommand({"orca", SlicerKind::flatpak, "io.github.softfever.OrcaSlicer"}, file) ==
          std::vector<std::string>{"flatpak", "run", "--filesystem=/tmp/fission:ro",
                                   "io.github.softfever.OrcaSlicer", "/tmp/fission/Modell.3mf"});
    CHECK(slicerCommand({"prusa", SlicerKind::program, "/usr/bin/prusa-slicer"}, file) ==
          std::vector<std::string>{"/usr/bin/prusa-slicer", "/tmp/fission/Modell.3mf"});

    const std::vector<InstalledSlicer> installed = {{"orca", SlicerKind::program, "a"},
                                                    {"prusa", SlicerKind::program, "b"}};
    CHECK(chooseSlicer(installed, "prusa")->id == "prusa");
    CHECK(chooseSlicer(installed, "bambu")->id == "orca"); // not installed: the first one
    CHECK(chooseSlicer({}, "bambu") == nullptr);
}
