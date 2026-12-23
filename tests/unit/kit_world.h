// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include "fission/io/kit_file.h"
#include "fission/io/part_file.h"

namespace fission::testing {

inline std::string textOfFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

/// The kit the program brings along, or (`own`) the one that only tests have.
inline core::Kit kitOf(const std::string& key, bool own = false) {
    const std::filesystem::path folder =
        own ? std::filesystem::path(FISSION_TEST_FIXTURES_DIR) / "kits"
            : std::filesystem::path(FISSION_KITS_DIR);
    auto opened = io::kitFromJson(textOfFile(folder / (key + ".json")));
    INFO(opened.problem);
    REQUIRE(opened.kit);
    return std::move(*opened.kit);
}

/// The building blocks of the library.
class Library {
public:
    Library() {
        for (const auto& entry :
             std::filesystem::directory_iterator(std::filesystem::path(FISSION_PARTS_DIR))) {
            auto opened = io::openPart(entry.path());
            REQUIRE(opened.part);
            parts_.emplace(opened.part->info.key, std::move(*opened.part));
        }
    }
    core::PartsFn fn() const {
        return [this](const std::string& key) -> const core::Part* {
            const auto found = parts_.find(key);
            return found != parts_.end() ? &found->second : nullptr;
        };
    }

private:
    std::map<std::string, core::Part> parts_;
};

} // namespace fission::testing
