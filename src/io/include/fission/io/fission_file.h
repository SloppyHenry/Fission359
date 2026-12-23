// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/document.h"
#include "fission/core/serialize.h"

namespace fission::io {

/// Why saving or opening did not work. Codes only; the interface turns them into sentences
/// from the message catalogue (rule 5).
enum class FileProblemCode {
    cannotWrite,        ///< The target folder or file cannot be written (or the disk is full).
    cannotRead,         ///< The file cannot be read.
    notAFissionFile,    ///< Not a ZIP, or no `manifest.json` / `document.json` inside.
    damaged,            ///< A checksum does not match: the file was changed or is broken.
    documentUnreadable, ///< `document.json` is not usable; `documentProblems` says why.
    newerFormat,        ///< Saved by a newer program; opened as far as understood.
    notAPart,           ///< A `.fissionpart` file without a usable description of the part.
    tooLarge,           ///< Larger than a file of its kind may be (`OpenOptions::maxBytes`).
};

struct FileProblem {
    FileProblemCode code = FileProblemCode::cannotRead;
    /// For `damaged`: true when `document.json` can be read anyway, so the interface may offer
    /// "Open anyway" (`OpenOptions::openDamaged`).
    bool readableAnyway = false;
};

/// What goes into the file besides the document.
struct SaveExtras {
    std::vector<std::uint8_t> previewPng; ///< `preview.png`; empty = none.
    std::string appVersion;               ///< Written to the manifest.
    /// When the file was first saved (ISO 8601, UTC); empty = now. Saving over a file passes the
    /// old value on so that it stays.
    std::string created;
    /// Keeps the history (AP-5.7a): what the file holds before it is written over becomes a version
    /// in `versions/<n>/` when its content differs, and the versions it already has are taken
    /// along, within the limits below. False writes a file without any history. Only for saving a
    /// project over its own file: a foreign file must not become the past of this project.
    bool keepVersions = false;
    /// `part.json`: makes the file a part of the library (`io/part_file.h`); empty = a project.
    std::string partJson = {};
};

/// The most versions a file holds, and the most bytes (not compressed, files that only versions
/// need included) they take together. The oldest go first.
inline constexpr std::size_t maxVersions = 50;
inline constexpr std::size_t maxVersionBytes = 20U * 1024U * 1024U;

/// True when `name` may be used as the name of an embedded file: a plain file name, not empty,
/// without `/`, `\\` or a leading `.`. The embedded files are those of the document that a step
/// still names (`core::Document::usedAssetNames`); saving a name that is not valid fails with
/// `cannotWrite`.
bool isValidAssetName(const std::string& name);

/// Switches for tests.
struct SaveOptions {
    /// Simulates a crash: only this many bytes of the new file get written, then saving stops
    /// as if the program had died. Never set outside tests.
    std::optional<std::size_t> failAfterBytes;
    /// Writes a wrong checksum for `document.json`, as a damaged file would have. Never set
    /// outside tests.
    bool wrongChecksum = false;
    /// Smaller limits of the history, so that a test need not write 20 MB.
    std::size_t maxVersions = io::maxVersions;
    std::size_t maxVersionBytes = io::maxVersionBytes;
};

struct SaveResult {
    bool ok = false;
    std::optional<FileProblem> problem;
};

/// Writes the document as a `.fission` file: a ZIP with `manifest.json`, `document.json`,
/// `preview.png` and the embedded files in `assets/` (docs/03-architektur.md §7). Atomic:
/// everything goes to a temporary file in the same folder, which is flushed to disk and then
/// renamed over the target. Whatever fails on the way, the old file is untouched and no temporary
/// file stays behind.
SaveResult save(const core::Document& document, const std::filesystem::path& path,
                const SaveExtras& extras, const SaveOptions& options = {});

struct OpenOptions {
    /// Open although a checksum does not match, when the document can be read (the person
    /// chose "Open anyway").
    bool openDamaged = false;
    /// The most bytes the content may take when it is unpacked; 0 = no limit. Looked at before
    /// anything is unpacked, for files that come from somebody else.
    std::uint64_t maxBytes = 0;
};

/// What the manifest says.
struct FileInfo {
    int formatVersion = 0;
    std::string appVersion;
    std::string created;
    std::string modified;
};

struct OpenResult {
    std::optional<core::Document> document; ///< Empty when the file cannot be used.
    std::vector<FileProblem> problems;
    std::vector<core::LoadProblem> documentProblems; ///< From reading `document.json`.
    FileInfo info;
    std::vector<std::uint8_t> previewPng;
    std::string partJson = {}; ///< Empty for a project.
};

OpenResult open(const std::filesystem::path& path, const OpenOptions& options = {});
/// The same for a file that is in memory already.
OpenResult open(const std::vector<std::uint8_t>& bytes, const OpenOptions& options = {});

/// Only the small picture of a `.fission` file (`preview.png`), for the tiles of the start page;
/// empty when the file has none or cannot be read.
std::vector<std::uint8_t> readPreview(const std::filesystem::path& path);

/// What the start page shows of a file without opening it.
struct Glance {
    enum class State : std::uint8_t {
        fine,
        missing, ///< there is no such file
        damaged  ///< it cannot be read, is no project, or what is in it was changed or cut off
    };
    State state = State::fine;
    std::vector<std::uint8_t> previewPng; ///< empty when the file has none
};
Glance glance(const std::filesystem::path& path);

// --- the history in the file (AP-5.7a) -----------------------------------------------------------
// versions/<n>/document.json   the document as it was saved then
// versions/<n>/preview.png     its small picture (may be missing)
// versions/<n>/info.json       when and by which program, counts, checksums, the files it needs
// versions/assets/<sha256>     embedded files only versions need, once each; those the current
//                              document has too are taken from `assets/`
// The manifest does not mention any of it: programs that do not know versions ignore them, and a
// damaged version never keeps the project itself from opening.

struct VersionInfo {
    int number = 0;    ///< Stays the same for as long as the version is kept.
    std::string saved; ///< When it was saved (ISO 8601, UTC); empty when unknown.
    std::string appVersion;
    int steps = 0;  ///< Steps of the recipe.
    int bodies = 0; ///< Bodies that are not part of another one.
    std::vector<std::uint8_t> previewPng;
};

struct VersionList {
    std::vector<VersionInfo> versions; ///< Newest first; only those that can be restored.
    int damaged = 0;                   ///< How many are in the file but cannot be read.
};

VersionList readVersions(const std::filesystem::path& path);

struct OpenedVersion {
    core::Document document; ///< With its embedded files.
    std::string saved;       ///< When it was saved (ISO 8601, UTC).
};

/// One version, brought to the current format like any old file. nullopt when the version is not
/// there or is damaged.
std::optional<OpenedVersion> openVersion(const std::filesystem::path& path, int number);

/// Writes the file again without its history (atomic); everything else stays byte for byte.
SaveResult removeVersions(const std::filesystem::path& path);

} // namespace fission::io
