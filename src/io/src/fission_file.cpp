// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/fission_file.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <system_error>
#include <unistd.h>
#include <utility>

#include "fission/core/id.h"

#include "atomic_file.h"
#include <minizip-ng/mz.h>
#include <minizip-ng/mz_crypt.h>
#include <minizip-ng/mz_strm.h>
#include <minizip-ng/mz_strm_mem.h>
#include <minizip-ng/mz_zip.h>
#include <minizip-ng/mz_zip_rw.h>
#include <nlohmann/json.hpp>

namespace fission::io {

namespace {

using Bytes = std::vector<std::uint8_t>;
using Json = nlohmann::json;

constexpr const char* manifestName = "manifest.json";
constexpr const char* documentName = "document.json";
constexpr const char* previewName = "preview.png";
constexpr const char* partName = "part.json";
constexpr std::string_view assetsFolder = "assets/";
constexpr std::string_view versionsFolder = "versions/";
constexpr std::string_view versionAssetsFolder = "versions/assets/";
constexpr const char* versionInfoName = "info.json";

// --- small RAII wrappers around minizip-ng's C handles -------------------------------------

struct MemoryStream {
    void* handle = mz_stream_mem_create();
    ~MemoryStream() {
        mz_stream_close(handle);
        mz_stream_mem_delete(&handle);
    }
    MemoryStream() = default;
    MemoryStream(const MemoryStream&) = delete;
    MemoryStream& operator=(const MemoryStream&) = delete;
};

struct ZipWriter {
    void* handle = mz_zip_writer_create();
    ~ZipWriter() { mz_zip_writer_delete(&handle); }
    ZipWriter() = default;
    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;
};

struct ZipReader {
    void* handle = mz_zip_reader_create();
    ~ZipReader() { mz_zip_reader_delete(&handle); }
    ZipReader() = default;
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
};

std::string sha256Hex(const Bytes& data) {
    void* sha = mz_crypt_sha_create();
    mz_crypt_sha_set_algorithm(sha, MZ_HASH_SHA256);
    mz_crypt_sha_begin(sha);
    mz_crypt_sha_update(sha, data.data(), static_cast<std::int32_t>(data.size()));
    std::uint8_t digest[MZ_HASH_SHA256_SIZE] = {};
    mz_crypt_sha_end(sha, digest, sizeof digest);
    mz_crypt_sha_delete(&sha);
    static constexpr char digits[] = "0123456789abcdef";
    std::string text = "sha256:";
    for (const std::uint8_t byte : digest) {
        text += digits[byte >> 4];
        text += digits[byte & 0xF];
    }
    return text;
}

Bytes bytesOf(const std::string& text) {
    return Bytes(text.begin(), text.end());
}

std::string nowIso() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm parts{};
    gmtime_r(&now, &parts);
    char buffer[32];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%dT%H:%M:%SZ", &parts);
    return buffer;
}

// --- building and reading the ZIP in memory ------------------------------------------------

bool addEntry(void* writer, const char* name, const Bytes& data) {
    mz_zip_file info{};
    info.filename = name; // always with "/" as separator; ours have none
    info.modified_date = std::time(nullptr);
    info.compression_method = MZ_COMPRESS_METHOD_DEFLATE;
    info.flag = MZ_ZIP_FLAG_UTF8;
    std::uint8_t nothing = 0; // an empty file has no buffer to point to
    return mz_zip_writer_add_buffer(
               writer, data.empty() ? &nothing : const_cast<std::uint8_t*>(data.data()),
               static_cast<std::int32_t>(data.size()), &info) == MZ_OK;
}

std::optional<Bytes> buildZip(const std::vector<std::pair<std::string, Bytes>>& entries) {
    MemoryStream stream;
    ZipWriter writer;
    if (mz_stream_open(stream.handle, nullptr, MZ_OPEN_MODE_CREATE | MZ_OPEN_MODE_WRITE) != MZ_OK ||
        mz_zip_writer_open(writer.handle, stream.handle, 0) != MZ_OK) {
        return std::nullopt;
    }
    mz_zip_writer_set_compress_method(writer.handle, MZ_COMPRESS_METHOD_DEFLATE);
    for (const auto& [name, data] : entries) {
        if (!addEntry(writer.handle, name.c_str(), data)) {
            return std::nullopt;
        }
    }
    if (mz_zip_writer_close(writer.handle) != MZ_OK) {
        return std::nullopt;
    }
    const void* buffer = nullptr;
    const std::int32_t length = mz_stream_mem_get_buffer(stream.handle, &buffer);
    std::int32_t size = 0;
    mz_stream_mem_get_buffer_length(stream.handle, &size);
    (void)length;
    if (buffer == nullptr || size <= 0) {
        return std::nullopt;
    }
    const auto* begin = static_cast<const std::uint8_t*>(buffer);
    return Bytes(begin, begin + size);
}

using Entries = std::map<std::string, Bytes>;

/// What `readZip` does with the entries of the history.
enum class History {
    skip, ///< Not even unpacked: whatever is wrong with them does not matter.
    read, ///< Read; one that cannot be read is left out, but its name is noted.
};

struct ZipContent {
    Entries entries;
    std::vector<std::string> unreadable; ///< Names of entries of the history.
};

/// Unpacks the current entry; nullopt when it is cut off or its CRC is wrong.
std::optional<Bytes> readEntry(void* reader, std::int64_t size) {
    if (size < 0 || size > std::numeric_limits<std::int32_t>::max()) {
        return std::nullopt;
    }
    Bytes data(static_cast<std::size_t>(size));
    if (mz_zip_reader_entry_open(reader) != MZ_OK) {
        return std::nullopt;
    }
    const std::int32_t got =
        data.empty()
            ? 0
            : mz_zip_reader_entry_read(reader, data.data(), static_cast<std::int32_t>(data.size()));
    const bool closed = mz_zip_reader_entry_close(reader) == MZ_OK;
    if (got != static_cast<std::int32_t>(data.size()) || !closed) {
        return std::nullopt;
    }
    return data;
}

/// Whether the entries of a ZIP say they are larger than `most` bytes in all.
bool isLargerThan(const Bytes& zip, std::uint64_t most) {
    ZipReader reader;
    if (zip.empty() || zip.size() > most ||
        mz_zip_reader_open_buffer(reader.handle, const_cast<std::uint8_t*>(zip.data()),
                                  static_cast<std::int32_t>(zip.size()), 0) != MZ_OK) {
        return zip.size() > most;
    }
    std::uint64_t total = 0;
    for (std::int32_t status = mz_zip_reader_goto_first_entry(reader.handle);
         status == MZ_OK && total <= most; status = mz_zip_reader_goto_next_entry(reader.handle)) {
        mz_zip_file* info = nullptr;
        if (mz_zip_reader_entry_get_info(reader.handle, &info) != MZ_OK || info == nullptr) {
            break;
        }
        // An entry that says less than nothing is as bad as one that says too much.
        const std::uint64_t size = info->uncompressed_size < 0
                                       ? most + 1
                                       : static_cast<std::uint64_t>(info->uncompressed_size);
        total = size > most ? most + 1 : total + size;
    }
    mz_zip_reader_close(reader.handle);
    return total > most;
}

/// Reads the entries of a ZIP held in memory. nullopt when it is not a readable ZIP.
std::optional<ZipContent> readZip(const Bytes& zip, History history) {
    ZipReader reader;
    if (zip.empty() ||
        mz_zip_reader_open_buffer(reader.handle, const_cast<std::uint8_t*>(zip.data()),
                                  static_cast<std::int32_t>(zip.size()), 0) != MZ_OK) {
        return std::nullopt;
    }
    ZipContent content;
    std::int32_t status = mz_zip_reader_goto_first_entry(reader.handle);
    while (status == MZ_OK) {
        mz_zip_file* info = nullptr;
        if (mz_zip_reader_entry_get_info(reader.handle, &info) != MZ_OK || info == nullptr) {
            mz_zip_reader_close(reader.handle);
            return std::nullopt;
        }
        const std::string name = info->filename;
        const bool past = name.starts_with(versionsFolder);
        if (mz_zip_reader_entry_is_dir(reader.handle) != MZ_OK &&
            !(past && history == History::skip)) {
            // A version holds no more than the limit; a larger size is a damaged entry.
            std::optional<Bytes> data;
            if (!past || info->uncompressed_size <= static_cast<std::int64_t>(maxVersionBytes)) {
                data = readEntry(reader.handle, info->uncompressed_size);
            }
            if (data) {
                content.entries[name] = std::move(*data);
            } else if (past) {
                content.unreadable.push_back(name);
            } else {
                mz_zip_reader_close(reader.handle);
                return std::nullopt; // cut off or CRC error inside the ZIP
            }
        }
        status = mz_zip_reader_goto_next_entry(reader.handle);
    }
    mz_zip_reader_close(reader.handle);
    if (status != MZ_END_OF_LIST) {
        return std::nullopt;
    }
    return content;
}

std::optional<Bytes> readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::nullopt;
    }
    Bytes data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (stream.bad()) {
        return std::nullopt;
    }
    return data;
}

SaveResult refused(FileProblemCode code) {
    return {false, FileProblem{code, false}};
}

Json parseObject(const Entries& entries, const std::string& name) {
    const auto found = entries.find(name);
    if (found == entries.end()) {
        return Json::object();
    }
    Json parsed = Json::parse(found->second.begin(), found->second.end(), nullptr, false);
    return parsed.is_object() ? parsed : Json::object();
}

std::string textOf(const Json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

int countOf(const Json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_number_integer() ? found->get<int>() : 0;
}

// --- the history -----------------------------------------------------------------------------

/// One version with everything it needs, taken out of a file.
struct Version {
    VersionInfo info;
    std::shared_ptr<const Bytes> document;
    core::AssetMap assets;
};

struct Versions {
    std::map<int, Version> intact; ///< By number: the oldest first.
    int damaged = 0;
    int lastNumber = 0; ///< The highest number in use, damaged versions included.
};

/// The number in "versions/<n>/...", or 0.
int versionNumberOf(std::string_view name) {
    if (!name.starts_with(versionsFolder)) {
        return 0;
    }
    name.remove_prefix(versionsFolder.size());
    int number = 0;
    const char* const end = name.data() + name.size();
    const auto [after, error] = std::from_chars(name.data(), end, number);
    return error == std::errc() && after != end && *after == '/' && number > 0 ? number : 0;
}

std::string versionPath(int number, const char* part) {
    return std::string(versionsFolder) + std::to_string(number) + "/" + part;
}

/// The part after "sha256:", as a file name.
std::string hashName(const std::string& checksum) {
    return checksum.substr(checksum.find(':') + 1);
}

/// Embedded files by checksum, from wherever the file keeps them.
using Pool = std::map<std::string, std::shared_ptr<const Bytes>>;

std::optional<Version> readVersion(const Entries& entries, const Pool& pool, int number) {
    const auto document = entries.find(versionPath(number, documentName));
    const Json info = parseObject(entries, versionPath(number, versionInfoName));
    if (document == entries.end() || textOf(info, "document") != sha256Hex(document->second)) {
        return std::nullopt;
    }
    Version version;
    version.info.number = number;
    version.info.saved = textOf(info, "saved");
    version.info.appVersion = textOf(info, "appVersion");
    version.info.steps = countOf(info, "steps");
    version.info.bodies = countOf(info, "bodies");
    version.document = std::make_shared<const Bytes>(document->second);
    // Without its picture a version is still good.
    if (const auto preview = entries.find(versionPath(number, previewName));
        preview != entries.end() && textOf(info, "preview") == sha256Hex(preview->second)) {
        version.info.previewPng = preview->second;
    }
    const auto assets = info.find("assets");
    if (assets == info.end() || !assets->is_object()) {
        return std::nullopt;
    }
    for (const auto& [name, checksum] : assets->items()) {
        const auto content =
            checksum.is_string() ? pool.find(checksum.get<std::string>()) : pool.end();
        if (!isValidAssetName(name) || content == pool.end()) {
            return std::nullopt; // incomplete: never handed out as if it were whole
        }
        version.assets[name] = content->second;
    }
    return version;
}

Versions versionsIn(const ZipContent& content) {
    std::set<int> numbers;
    Pool pool;
    for (const auto& [name, data] : content.entries) {
        if (const int number = versionNumberOf(name); number > 0) {
            numbers.insert(number);
        } else if (name.starts_with(assetsFolder) || name.starts_with(versionAssetsFolder)) {
            // By what is in it, not by what it is called: a changed file is simply not found.
            pool[sha256Hex(data)] = std::make_shared<const Bytes>(data);
        }
    }
    for (const std::string& name : content.unreadable) {
        if (const int number = versionNumberOf(name); number > 0) {
            numbers.insert(number);
        }
    }
    Versions versions;
    for (const int number : numbers) {
        versions.lastNumber = number;
        if (auto version = readVersion(content.entries, pool, number)) {
            versions.intact.emplace(number, std::move(*version));
        } else {
            ++versions.damaged;
        }
    }
    return versions;
}

int bodyCount(const core::Document& document) {
    return static_cast<int>(
        std::count_if(document.bodies().begin(), document.bodies().end(),
                      [&](const core::Body& body) { return !document.consumerOf(body.id); }));
}

std::string_view viewOf(const Bytes& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

/// What the file holds now, as a version of its own; nullopt when it is the same as `next` (bytes
/// `nextBytes`), or not sound enough to be worth keeping.
std::optional<Version> currentAsVersion(const ZipContent& content, const core::Document& next,
                                        const Bytes& nextBytes) {
    const auto document = content.entries.find(documentName);
    const Json manifest = parseObject(content.entries, manifestName);
    const Json checksums = manifest.value("checksums", Json::object());
    if (document == content.entries.end() || !checksums.is_object() ||
        textOf(checksums, documentName) != sha256Hex(document->second)) {
        return std::nullopt;
    }
    const core::LoadResult loaded = core::fromJson(viewOf(document->second));
    if (!loaded.document || loaded.hasFatalProblem()) {
        return std::nullopt;
    }
    Version version;
    bool sameAssets = true;
    // The names only tell which files are used once the document has them.
    core::Document old = *loaded.document;
    for (const auto& [name, data] : content.entries) {
        if (name.starts_with(assetsFolder) && textOf(checksums, name.c_str()) == sha256Hex(data)) {
            old.putAsset(name.substr(assetsFolder.size()), std::make_shared<const Bytes>(data));
        }
    }
    for (const std::string& name : old.usedAssetNames()) {
        const std::shared_ptr<const Bytes>& data = old.assets().at(name);
        const auto now = next.assets().find(name);
        sameAssets = sameAssets && now != next.assets().end() && *now->second == *data;
        version.assets[name] = data;
    }
    // Compared as this program writes it: a file that only gets a newer format has not changed.
    if (sameAssets && bytesOf(core::toJson(*loaded.document)) == nextBytes) {
        return std::nullopt;
    }
    version.info.saved = textOf(manifest, "modified");
    version.info.appVersion = textOf(manifest, "appVersion");
    version.info.steps = static_cast<int>(old.features().size());
    version.info.bodies = bodyCount(old);
    version.document = std::make_shared<const Bytes>(document->second);
    if (const auto preview = content.entries.find(previewName); preview != content.entries.end()) {
        version.info.previewPng = preview->second;
    }
    return version;
}

/// Adds the history to the entries of a new file: the newest versions that fit the limits.
/// `present`: checksums of the files the new file has in `assets/` anyway.
void addVersions(std::vector<std::pair<std::string, Bytes>>& entries, const Versions& versions,
                 std::set<std::string> present, const SaveOptions& options) {
    std::size_t count = 0;
    std::size_t bytes = 0;
    for (auto it = versions.intact.rbegin(); it != versions.intact.rend(); ++it) {
        const Version& version = it->second;
        const int number = it->first;
        Json assets = Json::object();
        Pool own; // files that no newer version and not the document has
        for (const auto& [name, data] : version.assets) {
            const std::string checksum = sha256Hex(*data);
            assets[name] = checksum;
            if (!present.contains(checksum)) {
                own[checksum] = data;
            }
        }
        Json info = {{"saved", version.info.saved},
                     {"appVersion", version.info.appVersion},
                     {"steps", version.info.steps},
                     {"bodies", version.info.bodies},
                     {"document", sha256Hex(*version.document)},
                     {"assets", std::move(assets)}};
        if (!version.info.previewPng.empty()) {
            info["preview"] = sha256Hex(version.info.previewPng);
        }
        Bytes infoBytes = bytesOf(info.dump(2));
        std::size_t size =
            infoBytes.size() + version.document->size() + version.info.previewPng.size();
        for (const auto& [checksum, data] : own) {
            size += data->size();
        }
        if (count + 1 > options.maxVersions || bytes + size > options.maxVersionBytes) {
            return; // this one and all older ones go
        }
        ++count;
        bytes += size;
        entries.emplace_back(versionPath(number, versionInfoName), std::move(infoBytes));
        entries.emplace_back(versionPath(number, documentName), *version.document);
        if (!version.info.previewPng.empty()) {
            entries.emplace_back(versionPath(number, previewName), version.info.previewPng);
        }
        for (const auto& [checksum, data] : own) {
            entries.emplace_back(std::string(versionAssetsFolder) + hashName(checksum), *data);
            present.insert(checksum);
        }
    }
}

std::optional<ZipContent> readContent(const std::filesystem::path& path, History history) {
    const auto file = readFile(path);
    return file ? readZip(*file, history) : std::nullopt;
}

} // namespace

bool isValidAssetName(const std::string& name) {
    return !name.empty() && name.front() != '.' && name.find_first_of("/\\") == std::string::npos &&
           name.find('\0') == std::string::npos;
}

SaveResult save(const core::Document& document, const std::filesystem::path& path,
                const SaveExtras& extras, const SaveOptions& options) {
    const std::vector<std::string> assetNames = document.usedAssetNames();
    for (const std::string& name : assetNames) {
        if (!isValidAssetName(name)) {
            return refused(FileProblemCode::cannotWrite);
        }
    }
    const Bytes documentBytes = bytesOf(core::toJson(document));
    Json checksums = {{documentName, sha256Hex(options.wrongChecksum ? Bytes{0} : documentBytes)}};
    if (!extras.previewPng.empty()) {
        checksums[previewName] = sha256Hex(extras.previewPng);
    }
    if (!extras.partJson.empty()) {
        checksums[partName] = sha256Hex(bytesOf(extras.partJson));
    }
    for (const std::string& name : assetNames) {
        checksums[std::string(assetsFolder) + name] = sha256Hex(*document.assets().at(name));
    }
    const std::string now = nowIso();
    const Json manifest = {{"formatVersion", core::currentFormatVersion},
                           {"appVersion", extras.appVersion},
                           {"created", extras.created.empty() ? now : extras.created},
                           {"modified", now},
                           {"checksums", std::move(checksums)}};

    std::vector<std::pair<std::string, Bytes>> entries;
    entries.emplace_back(manifestName, bytesOf(manifest.dump(2)));
    entries.emplace_back(documentName, documentBytes);
    if (!extras.previewPng.empty()) {
        entries.emplace_back(previewName, extras.previewPng);
    }
    if (!extras.partJson.empty()) {
        entries.emplace_back(partName, bytesOf(extras.partJson));
    }
    for (const std::string& name : assetNames) {
        entries.emplace_back(std::string(assetsFolder) + name, *document.assets().at(name));
    }
    if (extras.keepVersions) {
        if (const auto before = readContent(path, History::read)) {
            Versions versions = versionsIn(*before);
            if (auto version = currentAsVersion(*before, document, documentBytes)) {
                version->info.number = versions.lastNumber + 1;
                versions.intact.emplace(version->info.number, std::move(*version));
            }
            std::set<std::string> present;
            for (const std::string& name : assetNames) {
                present.insert(sha256Hex(*document.assets().at(name)));
            }
            addVersions(entries, versions, std::move(present), options);
        }
    }
    const auto zip = buildZip(entries);
    if (!zip || !writeFileAtomically(path, *zip, options.failAfterBytes)) {
        return refused(FileProblemCode::cannotWrite);
    }
    return {true, std::nullopt};
}

OpenResult open(const std::filesystem::path& path, const OpenOptions& options) {
    const auto file = readFile(path);
    if (!file) {
        OpenResult result;
        result.problems.push_back({FileProblemCode::cannotRead});
        return result;
    }
    return open(*file, options);
}

OpenResult open(const std::vector<std::uint8_t>& bytes, const OpenOptions& options) {
    OpenResult result;
    const auto fail = [&](FileProblemCode code, bool readableAnyway = false) {
        result.document.reset();
        result.problems.push_back({code, readableAnyway});
        return std::move(result);
    };

    if (options.maxBytes != 0 && isLargerThan(bytes, options.maxBytes)) {
        return fail(FileProblemCode::tooLarge);
    }
    // The history is not looked at: a damaged version never keeps the project from opening.
    const auto content = readZip(bytes, History::skip);
    const Entries* const entries = content ? &content->entries : nullptr;
    if (entries == nullptr || !entries->contains(manifestName) ||
        !entries->contains(documentName)) {
        return fail(FileProblemCode::notAFissionFile);
    }

    const Bytes& manifestBytes = entries->at(manifestName);
    const Json manifest = Json::parse(manifestBytes.begin(), manifestBytes.end(), nullptr, false);
    if (!manifest.is_object() || !manifest.contains("checksums") ||
        !manifest["checksums"].is_object()) {
        return fail(FileProblemCode::notAFissionFile);
    }
    const auto text = [&](const char* key) {
        const auto found = manifest.find(key);
        return found != manifest.end() && found->is_string() ? found->get<std::string>()
                                                             : std::string();
    };
    result.info.formatVersion = manifest.value("formatVersion", 0);
    result.info.appVersion = text("appVersion");
    result.info.created = text("created");
    result.info.modified = text("modified");

    // Every part that has a checksum must match it, and the document must have one.
    bool damaged = !manifest["checksums"].contains(documentName);
    for (const auto& [name, sum] : manifest["checksums"].items()) {
        const auto found = entries->find(name);
        if (found == entries->end() || !sum.is_string() ||
            sum.get<std::string>() != sha256Hex(found->second)) {
            damaged = true;
        }
    }

    // Embedded files: only those with a usable name; one without a checksum counts as damaged.
    core::AssetMap assets;
    for (const auto& [name, data] : *entries) {
        if (!name.starts_with(assetsFolder)) {
            continue;
        }
        const std::string assetName = name.substr(assetsFolder.size());
        if (!isValidAssetName(assetName)) {
            continue;
        }
        if (!manifest["checksums"].contains(name)) {
            damaged = true;
        }
        assets[assetName] = std::make_shared<const Bytes>(data);
    }

    const Bytes& documentBytes = entries->at(documentName);
    core::LoadResult loaded = core::fromJson(std::string_view(
        reinterpret_cast<const char*>(documentBytes.data()), documentBytes.size()));
    result.documentProblems = loaded.problems;
    const bool readable = loaded.document && !loaded.hasFatalProblem();
    if (damaged) {
        result.problems.push_back({FileProblemCode::damaged, readable});
    }
    if (!readable) {
        result.problems.push_back({FileProblemCode::documentUnreadable, false});
        return result;
    }
    if (damaged && !options.openDamaged) {
        return result; // no document: the person decides about "Open anyway"
    }
    if (std::any_of(loaded.problems.begin(), loaded.problems.end(), [](const core::LoadProblem& p) {
            return p.code == core::LoadProblemCode::newerFormat;
        })) {
        result.problems.push_back({FileProblemCode::newerFormat, false});
    }
    if (const auto preview = entries->find(previewName); preview != entries->end()) {
        result.previewPng = preview->second;
    }
    if (const auto part = entries->find(partName);
        part != entries->end() && manifest["checksums"].contains(partName)) {
        result.partJson = std::string(viewOf(part->second));
    }
    result.document = std::move(loaded.document);
    for (const auto& [name, data] : assets) {
        result.document->putAsset(name, data);
    }
    return result;
}

std::vector<std::uint8_t> readPreview(const std::filesystem::path& path) {
    const auto content = readContent(path, History::skip);
    if (!content) {
        return {};
    }
    const auto preview = content->entries.find(previewName);
    return preview == content->entries.end() ? Bytes{} : preview->second;
}

Glance glance(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        return {Glance::State::missing, {}};
    }
    auto content = readContent(path, History::skip);
    if (!content || !content->entries.contains(manifestName) ||
        !content->entries.contains(documentName)) {
        return {Glance::State::damaged, {}};
    }
    Glance seen;
    const Bytes& manifestBytes = content->entries.at(manifestName);
    const Json manifest = Json::parse(manifestBytes.begin(), manifestBytes.end(), nullptr, false);
    const auto sums = manifest.is_object() ? manifest.find("checksums") : manifest.end();
    if (!manifest.is_object() || sums == manifest.end() || !sums->is_object() ||
        !sums->contains(documentName)) {
        seen.state = Glance::State::damaged;
    } else {
        for (const auto& [name, sum] : sums->items()) {
            const auto found = content->entries.find(name);
            if (found == content->entries.end() || !sum.is_string() ||
                sum.get<std::string>() != sha256Hex(found->second)) {
                seen.state = Glance::State::damaged;
            }
        }
    }
    if (const auto preview = content->entries.find(previewName);
        preview != content->entries.end()) {
        seen.previewPng = std::move(preview->second);
    }
    return seen;
}

VersionList readVersions(const std::filesystem::path& path) {
    VersionList list;
    const auto content = readContent(path, History::read);
    if (!content) {
        return list;
    }
    Versions versions = versionsIn(*content);
    list.damaged = versions.damaged;
    for (auto it = versions.intact.rbegin(); it != versions.intact.rend(); ++it) {
        list.versions.push_back(std::move(it->second.info));
    }
    return list;
}

std::optional<OpenedVersion> openVersion(const std::filesystem::path& path, int number) {
    const auto content = readContent(path, History::read);
    if (!content) {
        return std::nullopt;
    }
    const Versions versions = versionsIn(*content);
    const auto found = versions.intact.find(number);
    if (found == versions.intact.end()) {
        return std::nullopt;
    }
    core::LoadResult loaded = core::fromJson(viewOf(*found->second.document));
    if (!loaded.document || loaded.hasFatalProblem()) {
        return std::nullopt;
    }
    for (const auto& [name, data] : found->second.assets) {
        loaded.document->putAsset(name, data);
    }
    return OpenedVersion{std::move(*loaded.document), found->second.info.saved};
}

SaveResult removeVersions(const std::filesystem::path& path) {
    const auto content = readContent(path, History::skip);
    if (!content || !content->entries.contains(manifestName) ||
        !content->entries.contains(documentName)) {
        return refused(FileProblemCode::cannotRead);
    }
    std::vector<std::pair<std::string, Bytes>> entries;
    entries.emplace_back(manifestName, content->entries.at(manifestName));
    for (const auto& [name, data] : content->entries) {
        if (name != manifestName) {
            entries.emplace_back(name, data);
        }
    }
    const auto zip = buildZip(entries);
    if (!zip || !writeFileAtomically(path, *zip)) {
        return refused(FileProblemCode::cannotWrite);
    }
    return {true, std::nullopt};
}

} // namespace fission::io
