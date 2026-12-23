// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/io/kit_file.h"

#include <cmath>
#include <set>
#include <utility>

#include <nlohmann/json.hpp>

namespace fission::io {

namespace {

using Json = nlohmann::json;
using core::KitOp;

/// Thrown while reading; never leaves this file.
struct Unusable {
    std::string what;
};

/// One object of the file. Remembers what was asked for: anything else in it is a mistake.
class Entry {
public:
    Entry(const Json& json, std::string path) : json_(json), path_(std::move(path)) {
        if (!json.is_object()) {
            fail("", "has to be an object");
        }
    }

    [[noreturn]] void fail(const std::string& key, const std::string& what) const {
        throw Unusable{path_ + (key.empty() || path_.empty() ? key : "." + key) + ": " + what};
    }

    bool has(const char* key) const { return json_.contains(key); }

    const Json& need(const char* key) {
        known_.insert(key);
        const auto found = json_.find(key);
        if (found == json_.end()) {
            fail(key, "is missing");
        }
        return *found;
    }
    std::string text(const char* key) {
        const Json& value = need(key);
        if (!value.is_string()) {
            fail(key, "has to be a text");
        }
        return value.get<std::string>();
    }
    std::string textOr(const char* key) { return has(key) ? text(key) : std::string(); }
    bool yesOr(const char* key, bool standard) {
        if (!has(key)) {
            return standard;
        }
        const Json& value = need(key);
        if (!value.is_boolean()) {
            fail(key, "has to be true or false");
        }
        return value.get<bool>();
    }
    double number(const char* key) {
        const Json& value = need(key);
        if (!value.is_number() || !std::isfinite(value.get<double>())) {
            fail(key, "has to be a number");
        }
        return value.get<double>();
    }
    int whole(const char* key) {
        const double value = number(key);
        if (value != std::floor(value) || std::abs(value) > 1e6) {
            fail(key, "has to be a whole number");
        }
        return static_cast<int>(value);
    }
    std::map<std::string, std::string> texts(const char* key) {
        const Json& value = need(key);
        std::map<std::string, std::string> all;
        if (!value.is_object()) {
            fail(key, "has to be an object of texts");
        }
        for (const auto& [name, entry] : value.items()) {
            if (!entry.is_string()) {
                fail(std::string(key) + "." + name, "has to be a text");
            }
            all[name] = entry.get<std::string>();
        }
        return all;
    }
    std::map<std::string, std::string> textsOr(const char* key) {
        return has(key) ? texts(key) : std::map<std::string, std::string>{};
    }
    std::vector<std::string> words(const char* key) {
        std::vector<std::string> all;
        for (const Json& entry : list(key)) {
            if (!entry.is_string()) {
                fail(key, "has to be a list of texts");
            }
            all.push_back(entry.get<std::string>());
        }
        return all;
    }
    /// Reads every object of a list with `read(Entry&)`.
    template <class Read> auto each(const char* key, const Read& read) {
        std::vector<decltype(read(std::declval<Entry&>()))> all;
        const Json& entries = list(key);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            Entry entry(entries[i],
                        (path_.empty() ? "" : path_ + ".") + key + "[" + std::to_string(i) + "]");
            all.push_back(read(entry));
            entry.finish();
        }
        return all;
    }

    /// Reads one object with `read(Entry&)`.
    template <class Read> auto object(const char* key, const Read& read) {
        Entry entry(need(key), (path_.empty() ? "" : path_ + ".") + key);
        auto value = read(entry);
        entry.finish();
        return value;
    }

    void finish() const {
        for (const auto& [name, value] : json_.items()) {
            if (!known_.contains(name)) {
                fail(name, "is not known");
            }
        }
    }

private:
    const Json& list(const char* key) {
        const Json& value = need(key);
        if (!value.is_array()) {
            fail(key, "has to be a list");
        }
        return value;
    }

    const Json& json_;
    std::string path_;
    std::set<std::string> known_;
};

KitOp opFrom(Entry& entry) {
    KitOp op;
    const std::string kind = entry.text("op");
    if (kind == "addStep") {
        op.kind = KitOp::Kind::addStep;
        op.role = entry.text("role");
        op.type = entry.text("type");
        op.values = entry.textsOr("values");
        op.texts = entry.textsOr("texts");
        if (entry.has("inputs")) {
            op.inputs = entry.words("inputs");
        }
    } else if (kind == "removeStep") {
        op.kind = KitOp::Kind::removeStep;
        op.role = entry.text("role");
    } else if (kind == "setValue") {
        op.kind = KitOp::Kind::setValue;
        if (entry.has("measure")) {
            op.measure = entry.text("measure");
        } else {
            op.role = entry.text("role");
            op.name = entry.text("name");
        }
        op.value = entry.text("value");
    } else if (kind == "setText") {
        op.kind = KitOp::Kind::setText;
        op.role = entry.text("role");
        op.name = entry.text("name");
        op.value = entry.text("value");
    } else if (kind == "placePart") {
        op.kind = KitOp::Kind::placePart;
        op.role = entry.text("role");
        op.type = entry.text("part");
        op.values = entry.textsOr("values");
        op.on = entry.each("on", [](Entry& spot) {
            return core::KitSpot{spot.text("role"), spot.text("face"), spot.text("looks")};
        });
    } else if (kind == "setColour") {
        op.kind = KitOp::Kind::setColour;
        op.role = entry.text("role");
        op.value = entry.text("value");
    } else { // `placeMotif` too: it comes with the motifs
        entry.fail("op", "\"" + kind + "\" is no operation");
    }
    return op;
}

core::KitMeasure measureFrom(Entry& entry) {
    core::KitMeasure measure;
    measure.key = entry.text("key");
    measure.name = entry.texts("name");
    measure.comment = entry.texts("comment");
    measure.value = entry.text("value");
    const std::string kind = entry.text("kind");
    if (kind == "length") {
        measure.kind = core::QuantityKind::length;
    } else if (kind == "angle") {
        measure.kind = core::QuantityKind::angle;
    } else if (kind == "plain") {
        measure.kind = core::QuantityKind::plain;
    } else {
        entry.fail("kind", "has to be length, angle or plain");
    }
    measure.range = {entry.number("min"), entry.number("max"), entry.number("step")};
    return measure;
}

core::KitNeeds needsFrom(Entry& entry) {
    core::KitNeeds needs;
    const auto size = [&](const char* key) -> std::optional<double> {
        if (!entry.has(key)) {
            return std::nullopt;
        }
        const double value = entry.number(key);
        if (value <= 0.0) {
            entry.fail(key, "has to be more than 0");
        }
        return value;
    };
    needs.bedX = size("bedX");
    needs.bedY = size("bedY");
    needs.bedZ = size("bedZ");
    needs.nozzle = size("nozzle");
    if (entry.has("colours")) {
        needs.colours = entry.whole("colours");
        if (*needs.colours < 2) {
            entry.fail("colours", "has to be 2 or more");
        }
    }
    needs.tip = entry.texts("tip");
    if (!needs.any()) {
        entry.fail("", "needs nothing");
    }
    return needs;
}

core::KitOption optionFrom(Entry& entry) {
    core::KitOption option;
    option.key = entry.text("key");
    option.name = entry.texts("name");
    option.tip = entry.textsOr("tip");
    option.picture = entry.text("picture");
    if (entry.has("requires")) {
        option.needs = entry.object("requires", needsFrom);
    }
    option.dice = entry.yesOr("dice", true);
    option.ops = entry.each("do", opFrom);
    return option;
}

core::KitStep stepFrom(Entry& entry) {
    core::KitStep step;
    step.key = entry.text("key");
    step.name = entry.texts("name");
    step.tip = entry.texts("tip");
    step.note = entry.textsOr("note");
    step.check = entry.has("check") ? entry.text("check") : std::string();
    step.texts = entry.words("texts");
    step.measures = entry.words("measures");
    step.choices = entry.each("choices", [](Entry& json) {
        core::KitChoice choice;
        choice.key = json.text("key");
        choice.name = json.texts("name");
        choice.standard = json.text("default");
        choice.options = json.each("options", optionFrom);
        return choice;
    });
    return step;
}

} // namespace

OpenKitResult kitFromJson(std::string_view source) {
    const Json root = Json::parse(source.begin(), source.end(), nullptr, false);
    if (root.is_discarded()) {
        return {std::nullopt, "not JSON"};
    }
    try {
        Entry entry(root, "");
        if (entry.whole("kitFormat") != currentKitFormat) {
            entry.fail("kitFormat", "is not the format this version reads");
        }
        core::Kit kit;
        kit.key = entry.text("key");
        kit.version = entry.whole("version");
        kit.name = entry.texts("name");
        kit.description = entry.texts("description");
        kit.keywords = entry.texts("keywords");
        kit.picture = entry.text("picture");
        kit.author = entry.text("author");
        kit.license = entry.text("license");
        kit.measures = entry.each("measures", measureFrom);
        kit.texts = entry.each("texts", [](Entry& json) {
            return core::KitText{json.text("key"), json.texts("label"), json.texts("value")};
        });
        kit.start = entry.each("start", opFrom);
        kit.steps = entry.each("steps", stepFrom);
        entry.finish();
        return {std::move(kit), {}};
    } catch (const Unusable& problem) {
        return {std::nullopt, problem.what};
    }
}

} // namespace fission::io
