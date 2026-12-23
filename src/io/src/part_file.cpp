// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/part_file.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <nlohmann/json.hpp>

namespace fission::io {

namespace {

using Json = nlohmann::json;
using core::PartDock;
using core::PartUse;

constexpr std::pair<const char*, PartUse> useWords[] = {
    {"merge", PartUse::merge}, {"subtract", PartUse::subtract}, {"separate", PartUse::separate}};
constexpr std::pair<const char*, PartDock::On> onWords[] = {
    {"face", PartDock::On::face}, {"edge", PartDock::On::edge}, {"tip", PartDock::On::tip}};

template <class T, std::size_t n>
const char* wordOf(const std::pair<const char*, T> (&words)[n], T value) {
    for (const auto& [word, known] : words) {
        if (known == value) {
            return word;
        }
    }
    return words[0].first;
}

/// Thrown while reading; never leaves this file.
struct Unusable {};

template <class T, std::size_t n>
T fromWord(const std::pair<const char*, T> (&words)[n], const std::string& text) {
    for (const auto& [word, known] : words) {
        if (text == word) {
            return known;
        }
    }
    throw Unusable{};
}

const Json& need(const Json& object, const char* key) {
    const auto found = object.find(key);
    if (!object.is_object() || found == object.end()) {
        throw Unusable{};
    }
    return *found;
}

std::string text(const Json& object, const char* key) {
    const Json& value = need(object, key);
    if (!value.is_string()) {
        throw Unusable{};
    }
    return value.get<std::string>();
}

double number(const Json& object, const char* key) {
    const Json& value = need(object, key);
    if (!value.is_number() || !std::isfinite(value.get<double>())) {
        throw Unusable{};
    }
    return value.get<double>();
}

const Json& list(const Json& object, const char* key) {
    const Json& value = need(object, key);
    if (!value.is_array()) {
        throw Unusable{};
    }
    return value;
}

std::map<std::string, std::string> texts(const Json& object, const char* key) {
    const Json& value = need(object, key);
    if (!value.is_object()) {
        throw Unusable{};
    }
    std::map<std::string, std::string> all;
    for (const auto& [name, entry] : value.items()) {
        if (!entry.is_string()) {
            throw Unusable{};
        }
        all[name] = entry.get<std::string>();
    }
    return all;
}

OpenPartResult partFrom(OpenResult opened) {
    OpenPartResult result;
    if (!opened.document || !opened.problems.empty()) {
        result.problem = opened.problems.empty() ? FileProblem{FileProblemCode::notAPart}
                                                 : opened.problems.front();
        result.problem->readableAnyway = false; // a part is used as it is or not at all
        return result;
    }
    auto info = partFromJson(opened.partJson);
    if (info) {
        core::Part part{std::move(*info), std::move(*opened.document),
                        std::move(opened.previewPng)};
        if (core::partIsUsable(part)) {
            result.part = std::move(part);
            return result;
        }
    }
    const Json json = Json::parse(opened.partJson, nullptr, false);
    const bool newer = json.is_object() && json.contains("partFormat") &&
                       json["partFormat"].is_number_integer() &&
                       json["partFormat"].get<std::int64_t>() > currentPartFormat;
    result.problem = FileProblem{newer ? FileProblemCode::newerFormat : FileProblemCode::notAPart};
    return result;
}

} // namespace

std::string partToJson(const core::PartInfo& info) {
    Json measures = Json::array();
    for (const core::PartMeasure& measure : info.measures) {
        measures.push_back({{"name", measure.name},
                            {"label", measure.label},
                            {"comment", measure.comment},
                            {"min", measure.range.min},
                            {"max", measure.range.max},
                            {"step", measure.range.step},
                            {"fit", measure.fit},
                            {"fitLess", measure.fitLess}});
    }
    Json docks = Json::array();
    for (const PartDock& dock : info.docks) {
        Json on = Json::array();
        for (const PartDock::On kind : dock.on) {
            on.push_back(wordOf(onWords, kind));
        }
        docks.push_back({{"on", std::move(on)}, {"anchor", dock.anchor}, {"values", dock.values}});
    }
    const Json root = {{"partFormat", currentPartFormat},
                       {"key", info.key},
                       {"version", info.version},
                       {"name", info.name},
                       {"description", info.description},
                       {"keywords", info.keywords},
                       {"author", info.author},
                       {"license", info.license},
                       {"use", wordOf(useWords, info.use)},
                       {"measures", std::move(measures)},
                       {"docks", std::move(docks)}};
    return root.dump(2);
}

std::optional<core::PartInfo> partFromJson(std::string_view source) {
    const Json root = Json::parse(source.begin(), source.end(), nullptr, false);
    try {
        if (!root.is_object() || number(root, "partFormat") != currentPartFormat) {
            return std::nullopt;
        }
        core::PartInfo info;
        info.key = text(root, "key");
        info.version = static_cast<int>(std::clamp(number(root, "version"), 0.0, 1e6));
        info.name = texts(root, "name");
        info.description = texts(root, "description");
        info.keywords = texts(root, "keywords");
        info.author = text(root, "author");
        info.license = text(root, "license");
        info.use = fromWord(useWords, text(root, "use"));
        for (const Json& entry : list(root, "measures")) {
            core::PartMeasure measure;
            measure.name = text(entry, "name");
            measure.label = texts(entry, "label");
            measure.comment = texts(entry, "comment");
            measure.range = {number(entry, "min"), number(entry, "max"), number(entry, "step")};
            measure.fit = text(entry, "fit");
            measure.fitLess = number(entry, "fitLess");
            if (!measure.fit.empty() && measure.fit != "along" && measure.fit != "across" &&
                measure.fit != "clearance") {
                return std::nullopt;
            }
            info.measures.push_back(std::move(measure));
        }
        for (const Json& entry : list(root, "docks")) {
            PartDock dock;
            for (const Json& kind : list(entry, "on")) {
                if (!kind.is_string()) {
                    return std::nullopt;
                }
                dock.on.push_back(fromWord(onWords, kind.get<std::string>()));
            }
            dock.anchor = text(entry, "anchor");
            dock.values = texts(entry, "values");
            info.docks.push_back(std::move(dock));
        }
        return info;
    } catch (const Unusable&) {
        return std::nullopt;
    }
}

SaveResult savePart(const core::Part& part, const std::filesystem::path& path,
                    const std::string& appVersion) {
    SaveExtras extras;
    extras.previewPng = part.previewPng;
    extras.appVersion = appVersion;
    extras.partJson = partToJson(part.info);
    return save(part.document, path, extras);
}

OpenPartResult openPart(const std::filesystem::path& path) {
    return partFrom(open(path));
}

OpenPartResult openPart(const std::vector<std::uint8_t>& bytes) {
    return partFrom(open(bytes));
}

} // namespace fission::io
