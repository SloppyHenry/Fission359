// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/part.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <utility>

#include "fission/core/body_edit.h"
#include "fission/core/commands.h"
#include "fission/core/expression.h"

namespace fission::core {

namespace {

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/// Gives the names of steps in a text new numbers: "F3/box/top" becomes "F12/box/top".
std::string renumbered(const std::string& text, const std::map<int, int>& numbers) {
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        const bool begins = i == 0 || text[i - 1] == '[' || text[i - 1] == '|';
        std::size_t end = i + 1;
        int number = 0;
        while (begins && text[i] == 'F' && end < text.size() && isDigit(text[end]) && end - i < 9) {
            number = number * 10 + (text[end] - '0');
            ++end;
        }
        const auto known = numbers.find(number);
        if (end > i + 1 && end < text.size() && text[end] == '/' && known != numbers.end()) {
            out += 'F' + std::to_string(known->second);
            i = end;
        } else {
            out += text[i++];
        }
    }
    // The names inside "edge[A|B]" are sorted (`ElementNames`); new numbers can change the order.
    const std::size_t open = out.find('[');
    if (open != std::string::npos && out.back() == ']' && out.find('|') != std::string::npos) {
        std::set<std::string> names;
        std::size_t from = open + 1;
        while (from < out.size()) {
            const std::size_t to = std::min(out.find('|', from), out.size() - 1);
            names.insert(out.substr(from, to - from));
            from = to + 1;
        }
        std::string sorted = out.substr(0, open + 1);
        for (const std::string& name : names) {
            sorted += (sorted.back() == '[' ? "" : "|") + name;
        }
        return sorted + ']';
    }
    return out;
}

void renumber(PersistentRef& ref, const std::map<int, int>& numbers) {
    ref.name = renumbered(ref.name, numbers);
    for (std::string& name : ref.look.neighbours) {
        name = renumbered(name, numbers);
    }
    std::ranges::sort(ref.look.neighbours);
    for (NeighbourLook& neighbour : ref.look.neighbourLooks) {
        neighbour.name = renumbered(neighbour.name, numbers);
    }
}

std::string replacedAll(std::string text, const std::string& from, const std::string& to) {
    for (std::size_t at = text.find(from); at != std::string::npos;
         at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
    return text;
}

/// A name for a measure that neither the document nor `taken` has: "Loch", "Loch2", ...
std::string freeName(const Document& document, const std::set<std::string>& taken,
                     const std::string& wanted) {
    const auto used = [&](const std::string& name) {
        return document.indexOfParameter(name).has_value() || taken.contains(foldMeasureName(name));
    };
    std::string name = wanted;
    for (int n = 2; used(name); ++n) {
        name = wanted + std::to_string(n);
    }
    return name;
}

std::string written(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.10g", std::round(value * 1e4) / 1e4);
    std::string text = buffer;
    std::ranges::replace(text, ',', '.'); // whatever the locale says
    return text;
}

PartDock::On kindOf(const PersistentRef& ref) {
    if (tipNumber(ref.name)) {
        return PartDock::On::tip;
    }
    return ref.kind == ElementKind::edge ? PartDock::On::edge : PartDock::On::face;
}

/// The first value of a measure where the part is put (mm); nullopt for the value of the part.
std::optional<double> firstValue(const PartMeasure& measure, const PartPlace& place) {
    const std::optional<PartTarget>& target = place.target;
    const double size = measure.fit == "clearance" ? place.clearance
                        : !target                  ? 0.0
                        : measure.fit == "along"   ? target->frame.length
                        : measure.fit == "across"  ? target->frame.width
                                                   : 0.0;
    if (!(size > 0.0)) {
        return std::nullopt;
    }
    const SliderRange& range = measure.range;
    const double exact = (size - measure.fitLess - range.min) / range.step;
    // On a face it has to fit, so rather less; play is rather more than too little.
    const double steps =
        measure.fit == "clearance" ? std::ceil(exact - 1e-9) : std::floor(exact + 1e-9);
    return std::clamp(range.min + steps * range.step, range.min, range.max);
}

class Inserter {
public:
    Inserter(History& history, const FeatureRegistry& registry, const Part& part,
             const PartPlace& place, const std::string& language, const PartInKit* inKit = nullptr)
        : history_(history), registry_(registry), part_(part), place_(place), language_(language),
          inKit_(inKit),
          partMeasures_(resolveMeasures(part.document.measureDefinitions(), partUnit())) {}

    std::optional<InsertedPart> run() {
        const PartDock* dock = nullptr;
        if (place_.target) {
            dock = dockFor(part_.info, kindOf(place_.target->ref));
            if (dock == nullptr) {
                return std::nullopt;
            }
            // A body another step has used up (a hole that cuts already) would be there twice.
            if (inKit_ == nullptr && document().consumerOf(place_.target->body)) {
                return std::nullopt;
            }
        }
        if (!partIsUsable(part_) || !addMeasures() || !addAssets() || !addSteps() ||
            !putInPlace(dock)) {
            return std::nullopt;
        }
        if (inKit_ != nullptr) {
            return out_;
        }
        const std::string name = textIn(part_.info.name, language_);
        if (!history_.execute(makeAddGroup(freeGroupName(document(), name), out_.steps,
                                           part_.info.key, part_.info.version))) {
            return std::nullopt;
        }
        out_.group = document().groups().back().id;
        return out_;
    }

private:
    const Document& document() const { return history_.document(); }

    double partUnit() const { return part_.document.settings().defaultUnitMillimetres; }
    double unit() const { return document().settings().defaultUnitMillimetres; }

    /// A formula of the part, for this document: its measures by their new names, and the units
    /// written out when the two documents count in different ones.
    std::string formula(std::string text, QuantityKind kind) const {
        if (partUnit() != unit()) {
            text = withUnitsWritten(text, {kind, partUnit(), partMeasures_.lookup()});
        }
        // In two rounds, so that a new name is never taken for an old one.
        for (std::size_t i = 0; i < names_.size(); ++i) {
            text = renameInExpression(text, names_[i].first, between(i));
        }
        for (std::size_t i = 0; i < names_.size(); ++i) {
            text = renameInExpression(text, between(i), names_[i].second);
        }
        return text;
    }
    /// Millimetres as a formula of this document.
    std::string millimetres(double value) const {
        const std::string text = written(value);
        return unit() == 1.0 || text == "0" ? text : text + " mm";
    }
    static std::string between(std::size_t i) { return "part_measure_" + std::to_string(i) + "_"; }

    bool addMeasures() {
        std::set<std::string> taken;
        for (const Parameter& parameter : part_.document.parameters()) {
            const auto shown =
                std::ranges::find(part_.info.measures, parameter.name, &PartMeasure::name);
            std::string wanted =
                shown == part_.info.measures.end() ? "" : textIn(shown->label, language_);
            if (!isValidMeasureName(wanted)) {
                wanted = parameter.name;
            }
            names_.emplace_back(parameter.name, freeName(document(), taken, wanted));
            taken.insert(foldMeasureName(names_.back().second));
        }
        for (std::size_t i = 0; i < names_.size(); ++i) {
            Parameter added = part_.document.parameters()[i];
            const auto shown =
                std::ranges::find(part_.info.measures, added.name, &PartMeasure::name);
            added.name = names_[i].second;
            added.expression = formula(added.expression, added.kind);
            if (shown != part_.info.measures.end()) {
                if (const auto fitting = firstValue(*shown, place_)) {
                    added.expression = millimetres(*fitting);
                }
                added.comment = textIn(shown->comment, language_);
                if (inKit_ != nullptr) {
                    const auto given = inKit_->values.find(shown->name);
                    if (given != inKit_->values.end()) {
                        added.expression = given->second;
                    }
                }
                // One that is worked out from others has none: pulling it would undo the formula.
                const auto parsed = Expression::parse(added.expression);
                if (parsed.ok() && parsed.value().references().empty()) {
                    added.slider = shown->range;
                }
            }
            if (!history_.execute(makeAddParameter(std::move(added)))) {
                return false;
            }
        }
        for (const PartMeasure& measure : part_.info.measures) {
            const auto found = std::ranges::find(names_, measure.name,
                                                 &std::pair<std::string, std::string>::first);
            out_.measures.push_back(found->second);
        }
        return true;
    }

    bool addAssets() {
        for (const std::string& name : part_.document.usedAssetNames()) {
            const auto& content = part_.document.assets().at(name);
            const auto same = std::ranges::find_if(
                document().assets(), [&](const auto& entry) { return *entry.second == *content; });
            if (same != document().assets().end()) {
                assets_[name] = same->first;
                continue;
            }
            std::string free = name;
            for (int n = 2; document().assets().contains(free); ++n) {
                free = std::to_string(n) + "-" + name;
            }
            assets_[name] = free;
            if (!history_.execute(makeAddAsset(free, content))) {
                return false;
            }
        }
        return true;
    }

    bool addSteps() {
        for (const Feature& step : part_.document.features()) {
            FeatureDraft draft;
            draft.type = step.type;
            draft.typeVersion = step.typeVersion;
            draft.label = step.label;
            draft.params = step.params;
            for (auto& [name, value] : draft.params) {
                value.expression = formula(value.expression, value.kind);
            }
            draft.texts = step.texts;
            for (auto& [name, text] : draft.texts) {
                for (const auto& [before, after] : steps_) {
                    text = replacedAll(text, before.value, after.value);
                }
            }
            if (const auto asset = draft.texts.find("asset"); asset != draft.texts.end()) {
                if (const auto known = assets_.find(asset->second); known != assets_.end()) {
                    asset->second = known->second;
                }
            }
            draft.refs = step.refs;
            for (auto& [slot, refs] : draft.refs) {
                for (PersistentRef& ref : refs) {
                    renumber(ref, numbers_);
                }
            }
            for (const BodyId& input : step.inputs) {
                const auto known = bodies_.find(input);
                if (known == bodies_.end()) {
                    return false;
                }
                draft.inputs.push_back(known->second);
            }
            draft.newBodies = static_cast<int>(step.outputs.size());
            draft.sketch = step.sketch;
            if (draft.sketch) {
                for (SketchMeasure& measure : draft.sketch->measures) {
                    measure.value.expression = formula(
                        measure.value.expression,
                        measure.kind == "angle" ? QuantityKind::angle : QuantityKind::length);
                }
            }
            const Feature* added = add(std::move(draft));
            if (added == nullptr) {
                return false;
            }
            steps_[step.id] = added->id;
            numbers_[step.number] = added->number;
            for (std::size_t i = 0; i < step.outputs.size(); ++i) {
                bodies_[step.outputs[i]] = added->outputs[i];
            }
            const FeatureId id = added->id;
            if (step.suppressed && !history_.execute(makeSetFeatureSuppressed(id, true))) {
                return false;
            }
        }
        out_.body = bodies_.at(*bodyOf(part_.document));
        return true;
    }

    bool putInPlace(const PartDock* dock) {
        const FeatureType* type = registry_.find(dock != nullptr ? kDockType : "place");
        if (type == nullptr) {
            return false;
        }
        FeatureDraft draft = defaultDraft(*type);
        draft.inputs = {out_.body};
        if (dock == nullptr) {
            draft.params.at("x").expression = millimetres(place_.at.x);
            draft.params.at("y").expression = millimetres(place_.at.y);
            draft.params.at("z").expression = millimetres(place_.at.z);
        } else {
            const PartTarget& target = *place_.target;
            draft.inputs.push_back(target.body);
            draft.refs[std::string(kDockSlot)] = {target.ref};
            draft.texts.at("anchor") = dock->anchor;
            for (const auto& [name, text] : dock->values) {
                const auto found = draft.params.find(name);
                if (found == draft.params.end()) {
                    return false;
                }
                found->second.expression = formula(text, found->second.kind);
            }
            const auto shift = [&](const char* name, double by) {
                if (std::abs(by) > 1e-6) {
                    std::string& text = draft.params.at(name).expression;
                    text = text == "0" ? millimetres(by)
                                       : "(" + text + ") + (" + millimetres(by) + ")";
                }
            };
            shift("along", target.along);
            shift("across", target.across);
        }
        const Feature* placed = add(std::move(draft));
        if (placed == nullptr) {
            return false;
        }
        out_.placed = placed->id;
        out_.body = placed->outputs.front();
        const std::string name = textIn(part_.info.name, language_);
        if (!keepColours()) {
            return false;
        }
        if (dock == nullptr) {
            // A part that cuts is a hole wherever it stands (rule 13).
            return history_.execute(makeSetBodyName(out_.body, name)) &&
                   (part_.info.use != PartUse::subtract ||
                    history_.execute(makeSetBodyHole(out_.body, true)));
        }
        if (!history_.execute(makeSetBodyName(out_.body, name))) {
            return false;
        }
        if (part_.info.use == PartUse::separate) {
            return true;
        }
        const FeatureType* combine = registry_.find("combine");
        const Body* target = document().findBody(place_.target->body);
        if (combine == nullptr || target == nullptr) {
            return false;
        }
        const Body before = *target;
        FeatureDraft joined = defaultDraft(*combine);
        joined.inputs = {before.id, out_.body};
        joined.texts.at("mode") = part_.info.use == PartUse::merge ? "merge" : "subtract";
        const Feature* made = add(std::move(joined));
        if (made == nullptr) {
            return false;
        }
        out_.body = made->outputs.front();
        // The body goes on being the one it was: a hole stays a hole.
        return carryBody(history_, before, out_.body);
    }

    /// The colour the part was given, for as long as it is a body of its own.
    bool keepColours() {
        const Body* own = part_.document.findBody(*bodyOf(part_.document));
        const Body* now = document().findBody(out_.body);
        return own == nullptr || now == nullptr || own->color == now->color ||
               history_.execute(makeSetBodyColor(out_.body, own->color));
    }

    const Feature* add(FeatureDraft draft) {
        std::optional<std::size_t> position;
        if (inKit_ != nullptr &&
            inKit_->position + out_.steps.size() < document().features().size()) {
            position = inKit_->position + out_.steps.size();
        }
        const auto id = history_.addFeature(std::move(draft), position);
        if (!id) {
            return nullptr;
        }
        out_.steps.push_back(*id);
        return document().findFeature(*id);
    }

    History& history_;
    const FeatureRegistry& registry_;
    const Part& part_;
    const PartPlace& place_;
    const std::string& language_;
    const PartInKit* inKit_;
    MeasureResolution partMeasures_;
    std::vector<std::pair<std::string, std::string>> names_; ///< Of the measures: before, after.
    std::map<std::string, std::string> assets_;
    std::map<FeatureId, FeatureId> steps_;
    std::map<int, int> numbers_;
    std::map<BodyId, BodyId> bodies_;
    InsertedPart out_;
};

} // namespace

std::string freeMeasureName(const Document& document, const std::string& wanted) {
    return freeName(document, {}, wanted);
}

std::string freeGroupName(const Document& document, const std::string& wanted) {
    const auto used = [&](const std::string& name) {
        return std::ranges::any_of(document.groups(),
                                   [&](const StepGroup& group) { return group.name == name; });
    };
    std::string name = wanted;
    for (int n = 2; used(name); ++n) {
        name = wanted + " " + std::to_string(n);
    }
    return name;
}

std::string textIn(const LocalText& text, const std::string& language) {
    for (const std::string& wanted : {language, std::string("en")}) {
        if (const auto found = text.find(wanted); found != text.end()) {
            return found->second;
        }
    }
    return text.empty() ? std::string() : text.begin()->second;
}

std::optional<BodyId> bodyOf(const Document& document) {
    std::optional<BodyId> found;
    for (const Body& body : document.bodies()) {
        if (document.consumerOf(body.id)) {
            continue;
        }
        if (found) {
            return std::nullopt;
        }
        found = body.id;
    }
    return found;
}

bool partIsUsable(const Part& part) {
    const PartInfo& info = part.info;
    if (info.key.empty() || info.version < 1 || textIn(info.name, "en").empty() ||
        info.docks.empty() || !bodyOf(part.document) || part.document.rollback()) {
        return false;
    }
    std::set<std::string> seen;
    for (const PartMeasure& measure : info.measures) {
        if (part.document.findParameter(measure.name) == nullptr || !measure.range.valid() ||
            !std::isfinite(measure.fitLess) || !seen.insert(measure.name).second) {
            return false;
        }
    }
    return true;
}

const PartDock* dockFor(const PartInfo& info, PartDock::On on) {
    const auto found = std::ranges::find_if(info.docks, [&](const PartDock& dock) {
        return std::ranges::find(dock.on, on) != dock.on.end();
    });
    return found == info.docks.end() ? nullptr : &*found;
}

std::optional<InsertedPart> insertPart(History& history, const FeatureRegistry& registry,
                                       const Part& part, const PartPlace& place,
                                       const std::string& language) {
    // Tried on a copy first: inside an open transaction a half inserted part could not be taken
    // out.
    History trial(history.document());
    if (!Inserter(trial, registry, part, place, language).run()) {
        return std::nullopt;
    }
    history.beginTransaction({"insertPart", {{"name", textIn(part.info.name, language)}}});
    std::optional<InsertedPart> made = Inserter(history, registry, part, place, language).run();
    history.commitTransaction();
    return made;
}

std::optional<InsertedPart> insertPartInKit(History& history, const FeatureRegistry& registry,
                                            const Part& part, const PartPlace& place,
                                            const PartInKit& inKit, const std::string& language) {
    return Inserter(history, registry, part, place, language, &inKit).run();
}

} // namespace fission::core
