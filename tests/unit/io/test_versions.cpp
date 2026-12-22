// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The history in the .fission file (AP-5.7a): versions made by saving, their limits, damage.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/serialize.h"
#include "fission/io/fission_file.h"

using namespace fission::core;
using namespace fission::io;
namespace fs = std::filesystem;

namespace {

struct TempFile {
    fs::path folder;
    fs::path path;
    TempFile() {
        static int counter = 0;
        static const unsigned salt = std::random_device{}();
        folder = fs::temp_directory_path() / ("fission-versions-test-" + std::to_string(salt) +
                                              "-" + std::to_string(++counter));
        fs::create_directories(folder);
        path = folder / "model.fission";
    }
    ~TempFile() {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
};

std::string slurp(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void spit(const fs::path& path, const std::string& data) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream << data;
}

SaveExtras keeping() {
    SaveExtras extras;
    extras.previewPng = {0x89, 'P', 'N', 'G', 1, 2, 3};
    extras.appVersion = "0.1.0";
    extras.keepVersions = true;
    return extras;
}

FeatureDraft boxDraft() {
    FeatureDraft draft;
    draft.type = "box";
    draft.newBodies = 1;
    draft.params["width"] = Value{"20", QuantityKind::length};
    return draft;
}

/// Names an embedded file, as an import does.
FeatureDraft importDraft(const std::string& asset) {
    FeatureDraft draft;
    draft.type = "import";
    draft.newBodies = 1;
    draft.texts["asset"] = asset;
    return draft;
}

/// `noise` cannot be compressed, so its bytes stay together in the ZIP.
std::vector<std::uint8_t> noise(std::size_t size, unsigned seed) {
    std::mt19937 random(seed);
    std::vector<std::uint8_t> bytes(size);
    for (auto& byte : bytes) {
        byte = static_cast<std::uint8_t>(random());
    }
    return bytes;
}

/// Breaks the packed content of the first entry whose name starts with `entry` (not its header),
/// `offset` bytes after its start.
void damage(const fs::path& path, const std::string& entry, std::size_t offset = 3) {
    std::string data = slurp(path);
    const std::size_t name = data.find(entry);
    REQUIRE(name != std::string::npos);
    REQUIRE(name >= 30);
    const auto byteAt = [&](std::size_t at) { return static_cast<unsigned char>(data[at]); };
    const std::size_t length = byteAt(name - 4) + 256U * byteAt(name - 3);
    const std::size_t extra = byteAt(name - 2) + 256U * byteAt(name - 1);
    data.at(name + length + extra + offset) ^= 0x55;
    spit(path, data);
}

} // namespace

TEST_CASE("versions: saving 12 times, version 2 comes back as it was", "[versions]") {
    TempFile file;
    std::vector<Document> saved;
    Document document(7);
    for (int i = 1; i <= 12; ++i) {
        REQUIRE(document.addFeature(boxDraft()));
        document.title = "State " + std::to_string(i);
        REQUIRE(save(document, file.path, keeping()).ok);
        saved.push_back(document);
    }

    const VersionList list = readVersions(file.path);
    CHECK(list.damaged == 0);
    REQUIRE(list.versions.size() == 11); // the 12th is the project itself
    CHECK(list.versions.front().number == 11);
    CHECK(list.versions.back().number == 1);
    const VersionInfo& second = list.versions[9];
    CHECK(second.number == 2);
    CHECK(second.steps == 2);
    CHECK(second.bodies == 2);
    CHECK_FALSE(second.saved.empty());
    CHECK(second.appVersion == "0.1.0");
    CHECK(second.previewPng == keeping().previewPng);

    for (int number = 1; number <= 11; ++number) {
        const auto version = openVersion(file.path, number);
        REQUIRE(version);
        CHECK(version->document.sameContentAs(saved[static_cast<std::size_t>(number - 1)]));
    }
    CHECK_FALSE(openVersion(file.path, 12));

    const OpenResult now = open(file.path);
    REQUIRE(now.document);
    CHECK(now.problems.empty());
    CHECK(now.documentProblems.empty());
    CHECK(now.document->sameContentAs(document));
    CHECK(now.info.formatVersion == currentFormatVersion);
}

TEST_CASE("versions: saving without a change makes none", "[versions]") {
    TempFile file;
    Document document(7);
    document.addFeature(boxDraft());
    REQUIRE(save(document, file.path, keeping()).ok);
    REQUIRE(save(document, file.path, keeping()).ok);
    CHECK(readVersions(file.path).versions.empty());
    document.title = "Changed";
    REQUIRE(save(document, file.path, keeping()).ok);
    REQUIRE(save(document, file.path, keeping()).ok);
    CHECK(readVersions(file.path).versions.size() == 1);
}

TEST_CASE("versions: without keepVersions the file has no history", "[versions]") {
    TempFile file;
    Document document(7);
    for (const char* title : {"a", "b", "c"}) {
        document.title = title;
        REQUIRE(save(document, file.path, keeping()).ok);
    }
    REQUIRE(readVersions(file.path).versions.size() == 2);
    REQUIRE(save(document, file.path, SaveExtras{}).ok);
    CHECK(readVersions(file.path).versions.empty());
    CHECK(slurp(file.path).find("versions/") == std::string::npos);
}

TEST_CASE("versions: at most 50, the oldest go first", "[versions]") {
    TempFile file;
    Document document(7);
    for (int i = 1; i <= 54; ++i) {
        document.title = std::to_string(i);
        REQUIRE(save(document, file.path, keeping()).ok);
    }
    const VersionList list = readVersions(file.path);
    REQUIRE(list.versions.size() == 50);
    CHECK(list.versions.front().number == 53);
    CHECK(list.versions.back().number == 4); // numbers do not move up
    REQUIRE(openVersion(file.path, 4));
    CHECK(openVersion(file.path, 4)->document.title == "4");
}

TEST_CASE("versions: the limit in bytes counts the files only versions need", "[versions]") {
    CHECK(maxVersionBytes == 20U * 1024U * 1024U);
    TempFile file;
    SaveOptions options;
    options.maxVersionBytes = 100'000;
    // Every state has a file of 30 kB of its own: three fit, a fourth does not.
    for (unsigned i = 1; i <= 6; ++i) {
        Document document(i);
        document.title = std::to_string(i);
        document.addFeature(importDraft(document.addAsset("part.step", noise(30'000, i))));
        REQUIRE(save(document, file.path, keeping(), options).ok);
    }
    const VersionList list = readVersions(file.path);
    REQUIRE(list.versions.size() == 3);
    CHECK(list.versions.front().number == 5);
    CHECK(list.versions.back().number == 3);
    CHECK(fs::file_size(file.path) < 30'000 + 100'000 + 10'000); // nothing is left behind
}

TEST_CASE("versions: embedded files stay for as long as a version needs them", "[versions]") {
    TempFile file;
    const auto first = noise(5'000, 1);
    const auto second = noise(5'000, 2);
    Document withFirst(1);
    withFirst.addFeature(importDraft(withFirst.addAsset("part.step", first)));
    REQUIRE(save(withFirst, file.path, keeping()).ok);
    Document renamed = withFirst;
    renamed.title = "Renamed";
    REQUIRE(save(renamed, file.path, keeping()).ok);
    // Another file under the same name, and in the end none at all.
    Document withSecond(2);
    withSecond.addFeature(importDraft(withSecond.addAsset("part.step", second)));
    REQUIRE(save(withSecond, file.path, keeping()).ok);
    REQUIRE(save(Document(3), file.path, keeping()).ok);

    const OpenResult now = open(file.path);
    REQUIRE(now.document);
    CHECK(now.document->assets().empty()); // files of versions are not files of the project
    const std::vector<const Document*> wanted = {&withFirst, &renamed, &withSecond};
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const auto version = openVersion(file.path, static_cast<int>(i) + 1);
        REQUIRE(version);
        CHECK(version->document.sameContentAs(*wanted[i]));
    }
    // Shared content is stored once.
    CHECK(fs::file_size(file.path) < 16'000);

    SaveOptions one;
    one.maxVersions = 1;
    Document last(4);
    last.title = "Last";
    REQUIRE(save(last, file.path, keeping(), one).ok);
    CHECK(slurp(file.path).find("versions/assets/") == std::string::npos);
}

TEST_CASE("versions: only the content of an embedded file changed", "[versions]") {
    TempFile file;
    Document before(1);
    before.addFeature(importDraft(before.addAsset("part.step", noise(100, 1))));
    Document after = before;
    REQUIRE(after.removeAsset("part.step"));
    REQUIRE(after.addAsset("part.step", noise(100, 2)) == "part.step");
    REQUIRE(save(before, file.path, keeping()).ok);
    REQUIRE(save(after, file.path, keeping()).ok);
    REQUIRE(readVersions(file.path).versions.size() == 1);
    CHECK(openVersion(file.path, 1)->document.sameContentAs(before));
}

TEST_CASE("versions: a damaged version keeps nothing else from opening", "[versions]") {
    TempFile file;
    Document document(7);
    std::vector<Document> saved;
    for (int i = 1; i <= 4; ++i) {
        document.addFeature(boxDraft());
        REQUIRE(save(document, file.path, keeping()).ok);
        saved.push_back(document);
    }
    damage(file.path, "versions/2/document.json");

    const OpenResult now = open(file.path);
    REQUIRE(now.document);
    CHECK(now.problems.empty());
    CHECK(now.document->sameContentAs(document));
    CHECK_FALSE(readPreview(file.path).empty());
    const VersionList list = readVersions(file.path);
    CHECK(list.damaged == 1);
    REQUIRE(list.versions.size() == 2);
    CHECK_FALSE(openVersion(file.path, 2));
    CHECK(openVersion(file.path, 1)->document.sameContentAs(saved[0]));
    CHECK(openVersion(file.path, 3)->document.sameContentAs(saved[2]));

    // The next save goes on with the sound ones, and no number is used twice.
    document.title = "On";
    REQUIRE(save(document, file.path, keeping()).ok);
    const VersionList after = readVersions(file.path);
    CHECK(after.damaged == 0);
    REQUIRE(after.versions.size() == 3);
    CHECK(after.versions.front().number == 4);
}

TEST_CASE("versions: a version whose embedded file is damaged is not handed out", "[versions]") {
    TempFile file;
    Document document(1);
    document.addFeature(importDraft(document.addAsset("part.step", noise(5'000, 1))));
    REQUIRE(save(document, file.path, keeping()).ok);
    REQUIRE(save(Document(2), file.path, keeping()).ok);
    REQUIRE(readVersions(file.path).versions.size() == 1);
    // In the middle of the bytes: noise is stored unpacked, and macOS does not mind a wrong control
    // byte in front of it (the content comes out right all the same).
    damage(file.path, "versions/assets/", 2'000);
    CHECK(open(file.path).document);
    CHECK(readVersions(file.path).versions.empty());
    CHECK(readVersions(file.path).damaged == 1);
    CHECK_FALSE(openVersion(file.path, 1));
}

TEST_CASE("versions: a flipped byte never gives a wrong project or version", "[versions]") {
    TempFile file;
    Document old(1);
    old.addFeature(boxDraft());
    Document document = old;
    document.title = "New";
    REQUIRE(save(old, file.path, keeping()).ok);
    REQUIRE(save(document, file.path, keeping()).ok);
    const std::string whole = slurp(file.path);
    for (std::size_t at = 0; at < whole.size(); at += 5) {
        std::string copy = whole;
        copy[at] ^= 0x10;
        spit(file.path, copy);
        const OpenResult opened = open(file.path);
        if (opened.document) {
            CHECK(opened.document->sameContentAs(document));
        }
        if (const auto version = openVersion(file.path, 1)) {
            CHECK(version->document.sameContentAs(old));
        }
    }
}

TEST_CASE("versions: a crash while saving loses no version", "[versions]") {
    TempFile file;
    Document document(1);
    for (const char* title : {"a", "b", "c"}) {
        document.title = title;
        REQUIRE(save(document, file.path, keeping()).ok);
    }
    const std::string whole = slurp(file.path);
    document.title = "d";
    SaveOptions crash;
    crash.failAfterBytes = 200;
    CHECK_FALSE(save(document, file.path, keeping(), crash).ok);
    CHECK(slurp(file.path) == whole);
}

TEST_CASE("versions: removing them leaves the project as it is", "[versions]") {
    TempFile file;
    Document document(1);
    document.addFeature(importDraft(document.addAsset("part.step", noise(500, 1))));
    for (const char* title : {"a", "b", "c"}) {
        document.title = title;
        REQUIRE(save(document, file.path, keeping()).ok);
    }
    REQUIRE(removeVersions(file.path).ok);
    CHECK(readVersions(file.path).versions.empty());
    const OpenResult now = open(file.path);
    REQUIRE(now.document);
    CHECK(now.problems.empty());
    CHECK(now.document->sameContentAs(document));
    CHECK(now.previewPng == keeping().previewPng);
    CHECK_FALSE(removeVersions(file.folder / "missing.fission").ok);
}

TEST_CASE("versions: a version from an older file format is brought up to date", "[versions]") {
    TempFile file;
    const fs::path old = fs::path(FISSION_TEST_FIXTURES_DIR) / "files" / "v1" / "import.fission";
    fs::copy_file(old, file.path);
    const OpenResult before = open(file.path);
    REQUIRE(before.document);
    REQUIRE(before.info.formatVersion < currentFormatVersion);
    // Saved unchanged it only gets the newer format: that is no change of the project.
    REQUIRE(save(*before.document, file.path, keeping()).ok);
    CHECK(readVersions(file.path).versions.empty());

    fs::copy_file(old, file.path, fs::copy_options::overwrite_existing);
    REQUIRE(save(Document(1), file.path, keeping()).ok);
    const auto version = openVersion(file.path, 1);
    REQUIRE(version);
    CHECK(version->document.sameContentAs(*before.document));
}
