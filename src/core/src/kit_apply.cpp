// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Brings the steps of a kit's group to a new plan. What stays the same is left alone, so that what
// the person changed lives on; what the person changed is only written over when asked to.

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

#include "fission/core/commands.h"
#include "fission/core/docking.h"
#include "fission/core/expression.h"
#include "fission/core/kit.h"

namespace fission::core {

namespace {

using Words = std::map<std::string, std::string>;

const std::string kWhole = "body"; ///< The role that keeps the colour of the whole body.
const std::string kColour = "colour";
const std::string kMeasure = "measure"; ///< `KitRole::what` of a measure an option has set.
const std::string kGone = "gone";

/// The formula with other names for its measures, all at once.
std::string renamed(std::string text, const Words& names) {
    int i = 0;
    for (const auto& [from, to] : names) {
        text = renameInExpression(text, from, "kit_between_" + std::to_string(i++) + "_");
    }
    i = 0;
    for (const auto& [from, to] : names) {
        text = renameInExpression(text, "kit_between_" + std::to_string(i++) + "_", to);
    }
    return text;
}

std::string hexOf(const Color& color) {
    char buffer[8];
    std::snprintf(buffer, sizeof buffer, "#%02x%02x%02x", color.red, color.green, color.blue);
    return buffer;
}

Color colorOf(const std::string& hex) {
    const auto digit = [&](std::size_t at) {
        const char c = hex[at];
        return static_cast<unsigned>(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
    };
    const auto part = [&](std::size_t at) {
        return static_cast<std::uint8_t>(digit(at) * 16U + digit(at + 1));
    };
    return {part(1), part(3), part(5)};
}

/// How the person's document calls things, and what is in it now, in the words of the kit.
class Reader {
public:
    Reader(const Document& document, const FeatureRegistry& registry, const KitState& state)
        : document_(document), registry_(registry), state_(state) {}

    /// Names in the document -> "kit_" + key.
    Words toKit() const {
        Words names;
        for (const auto& [key, name] : state_.measures) {
            names[name] = "kit_" + key;
        }
        return names;
    }

    const Feature* step(const KitRole& role, std::size_t index) const {
        return index < role.steps.size() ? document_.findFeature(role.steps[index]) : nullptr;
    }
    /// The step whose result others go on with; null when the person deleted it.
    const Feature* last(const KitRole& role) const {
        return role.steps.empty() ? nullptr : document_.findFeature(role.steps.back());
    }

    /// Every value of the role, as `KitRole::made` keeps it.
    Words now(const KitRole& role) const {
        Words found;
        if (role.what == kMeasure) {
            const auto name = state_.measures.find(role.role.substr(kMeasure.size() + 1));
            const Parameter* parameter =
                name != state_.measures.end() ? document_.findParameter(name->second) : nullptr;
            found["value"] = parameter != nullptr ? renamed(parameter->expression, toKit()) : kGone;
            return found;
        }
        Words names = toKit();
        for (const auto& [key, name] : role.measures) {
            names[name] = "part_" + key;
            const Parameter* parameter = document_.findParameter(name);
            found["m." + key] =
                parameter != nullptr ? renamed(parameter->expression, toKit()) : kGone;
        }
        for (std::size_t i = 0; i < role.steps.size(); ++i) {
            // A plain step has short names; the steps of a building block are counted.
            const std::string front =
                role.what.starts_with("part:") ? std::to_string(i) + "." : std::string();
            const Feature* step = document_.findFeature(role.steps[i]);
            if (step == nullptr) {
                found[front + "step"] = kGone;
                continue;
            }
            found[front + "step"] = step->suppressed ? "off" : "on";
            if (const FeatureType* type = registry_.find(step->type)) { // values older files lack
                for (const ParamSpec& spec : type->parameters()) {
                    found[front + "p." + spec.name] = spec.defaultExpression;
                }
                for (const TextFieldSpec& spec : type->texts()) {
                    found[front + "t." + spec.name] = spec.defaultValue;
                }
            }
            for (const auto& [name, value] : step->params) {
                found[front + "p." + name] = renamed(value.expression, names);
            }
            for (const auto& [name, text] : step->texts) {
                found[front + "t." + name] = text;
            }
            if (step->type == kDockType) {
                found["on"] = spotOf(*step);
            }
        }
        if (role.role == kWhole || role.made.contains(kColour)) {
            found[kColour] = colourOf(role);
        }
        return found;
    }

    /// The body the group ends in.
    const Body* whole() const {
        for (auto role = state_.roles.rbegin(); role != state_.roles.rend(); ++role) {
            const Feature* step = last(*role);
            if (step != nullptr && !step->outputs.empty()) {
                return document_.findBody(step->outputs.front());
            }
        }
        return nullptr;
    }

private:
    /// The face a building block is on: "recess/bottom", or its name when it is not the kit's.
    std::string spotOf(const Feature& dock) const {
        const auto refs = dock.refs.find(std::string(kDockSlot));
        if (refs == dock.refs.end() || refs->second.empty()) {
            return kGone;
        }
        const std::string& name = refs->second.front().name;
        for (const KitRole& role : state_.roles) {
            for (const FeatureId& id : role.steps) {
                const Feature* maker = document_.findFeature(id);
                const std::string front = maker != nullptr ? elementName(*maker, "") : "";
                if (!front.empty() && name.starts_with(front)) {
                    return role.role + "/" + name.substr(front.size());
                }
            }
        }
        return name;
    }

    std::string colourOf(const KitRole& role) const {
        const Body* body = whole();
        if (body == nullptr) {
            return {};
        }
        if (role.role == kWhole) {
            return hexOf(body->color);
        }
        const Feature* step = last(role);
        if (step == nullptr) {
            return kGone;
        }
        std::optional<std::string> one;
        for (const FaceColor& face : body->faceColors) {
            if (!face.face.starts_with(elementName(*step, ""))) {
                continue;
            }
            const std::string hex = hexOf(face.color);
            if (one && *one != hex) {
                return "mixed";
            }
            one = hex;
        }
        return one.value_or("");
    }

    const Document& document_;
    const FeatureRegistry& registry_;
    const KitState& state_;
};

class Builder {
public:
    Builder(History& history, const Kit& kit, const KitTools& tools, const KitRequest& request)
        : history_(history), kit_(kit), tools_(tools), request_(request) {}

    /// Works out what there is to do; false when it does not go.
    bool prepare() {
        if (request_.group) {
            const StepGroup* group = document().findGroup(*request_.group);
            if (group == nullptr || !group->kit || group->kit->kit != kit_.key) {
                return false;
            }
            group_ = *group;
            old_ = *group->kit;
        }
        state_ = old_;
        state_.kit = kit_.key;
        state_.version = kit_.version;
        for (const auto& [choice, option] : request_.choices) {
            const KitChoice* known = findChoice(kit_, choice);
            if (known == nullptr || findOption(*known, option) == nullptr) {
                return false;
            }
            state_.choices[choice] = option;
        }
        for (const KitStep& step : kit_.steps) {
            for (const KitChoice& choice : step.choices) {
                const auto chosen = state_.choices.find(choice.key);
                if (chosen == state_.choices.end() ||
                    findOption(choice, chosen->second) == nullptr) {
                    state_.choices[choice.key] = choice.standard;
                }
            }
        }
        for (const auto& [key, text] : request_.texts) {
            state_.texts[key] = text;
        }
        state_.seed = request_.seed.value_or(state_.seed);
        plan_ = planKit(kit_, state_.choices, state_.texts, tools_.language, tools_.lettering);
        before_ = planKit(kit_, old_.choices, old_.texts, tools_.language, tools_.lettering);
        typing_ = request_.group.has_value() && request_.choices.empty();
        if (plan_.colour) { // kept like the value of a step
            wholeColour_ = *plan_.colour;
        }
        // What the newly chosen options (all of them for a new group) say about measures.
        for (const KitStep& step : kit_.steps) {
            for (const KitChoice& choice : step.choices) {
                if (request_.group && !request_.choices.contains(choice.key)) {
                    continue;
                }
                const KitOption* option = findOption(choice, state_.choices.at(choice.key));
                for (const KitOp& op : option->ops) {
                    if (!op.measure.empty()) {
                        wanted_[op.measure] = op.value;
                    }
                }
            }
        }
        return !plan_.steps.empty();
    }

    /// The roles that would lose what the person changed.
    std::vector<std::string> conflicts() const {
        std::vector<std::string> found;
        if (typing_) {
            return found;
        }
        const Reader reader(document(), tools_.registry, old_);
        for (const auto& [key, wish] : wanted_) {
            const auto name = old_.measures.find(key);
            const Parameter* parameter =
                name != old_.measures.end() ? document().findParameter(name->second) : nullptr;
            const std::string made = madeOf(key);
            if (parameter != nullptr && wish != made && parameter->expression != made &&
                parameter->expression != wish) {
                found.push_back(kMeasure + ":" + key);
            }
        }
        for (const KitRole& role : old_.roles) {
            const Words now = reader.now(role);
            if (role.what == kMeasure) {
                continue;
            }
            const PlannedStep* step = planned(role.role);
            const bool goes =
                role.role == kWhole ? false : step == nullptr || !sameKind(role, *step);
            const bool lost = std::ranges::any_of(role.made, [&](const auto& made) {
                const auto value = now.find(made.first);
                const bool changed = value == now.end() || value->second != made.second;
                if (!changed) {
                    return false;
                }
                if (goes) {
                    return value == now.end() || value->second != kGone;
                }
                const auto wish = wishes(role, step, made.first);
                return wish && *wish != made.second && value != now.end() &&
                       value->second != kGone && *wish != value->second;
            });
            if (lost) {
                found.push_back(role.role);
            }
        }
        return found;
    }

    bool run() {
        // Everything counts again: a new step behind the time marker would not be calculated.
        if (document().rollback() && !history_.execute(makeSetRollback(std::nullopt))) {
            return false;
        }
        const Reader before(document(), tools_.registry, old_);
        const Body* body = before.whole();
        if (body != nullptr) {
            look_ = *body;
        }
        // As they are now: the text may keep a colour the person gave it.
        for (const KitRole& role : old_.roles) {
            now_[role.role] = before.now(role);
        }
        if (!putMeasures() || !putSteps() || !removeRest() || !putGroup() || !putLooks()) {
            return false;
        }
        remember();
        return history_.execute(makeSetGroup(group_));
    }

    const GroupId& group() const { return group_.id; }

private:
    const Document& document() const { return history_.document(); }

    const PlannedStep* planned(const std::string& role) const {
        const auto found = std::ranges::find(plan_.steps, role, &PlannedStep::role);
        return found == plan_.steps.end() ? nullptr : &*found;
    }
    static std::string whatOf(const PlannedStep& step) {
        return step.part ? "part:" + step.type : step.type;
    }
    static bool sameKind(const KitRole& role, const PlannedStep& step) {
        return role.what == whatOf(step);
    }
    const KitRole* oldRole(const std::string& role) const {
        const auto found = std::ranges::find(old_.roles, role, &KitRole::role);
        return found == old_.roles.end() ? nullptr : &*found;
    }

    /// What the kit left in one of its measures.
    std::string madeOf(const std::string& measure) const {
        if (const KitRole* role = oldRole(kMeasure + ":" + measure)) {
            return role->made.at("value");
        }
        return findMeasure(kit_, measure)->value;
    }

    /// A formula of the kit as `KitRole::made` writes it.
    std::string marked(const std::string& text) const {
        Words names;
        for (const KitMeasure& measure : kit_.measures) {
            names[measure.key] = "kit_" + measure.key;
        }
        return renamed(text, names);
    }
    /// And as the document writes it.
    std::string real(const std::string& text) const {
        Words names;
        for (const auto& [key, name] : state_.measures) {
            names[key] = name;
        }
        return renamed(text, names);
    }

    /// What the kit wants the value `name` of `KitRole::made` to be; nullopt: it does not care.
    std::optional<std::string> wishes(const KitRole& role, const PlannedStep* step,
                                      const std::string& name) const {
        if (role.role == kWhole) {
            return name == kColour ? wholeColour_ : std::nullopt;
        }
        if (step == nullptr) {
            return std::nullopt;
        }
        if (name == kColour) {
            return step->colour;
        }
        if (name == "on" && step->on) {
            return step->on->role + "/" + step->on->face;
        }
        if (step->part) {
            const auto value =
                name.starts_with("m.") ? step->values.find(name.substr(2)) : step->values.end();
            return value != step->values.end() ? std::optional(marked(value->second))
                                               : std::nullopt;
        }
        const FeatureType* type = tools_.registry.find(step->type);
        if (type == nullptr || name.size() < 3 || name[1] != '.') {
            return std::nullopt;
        }
        const std::string key = name.substr(2);
        if (name[0] == 'p') {
            if (const auto value = step->values.find(key); value != step->values.end()) {
                return marked(value->second);
            }
            // A value no option speaks of any more goes back to its standard. The one that puts
            // the finished thing in its place is the person's.
            for (const ParamSpec& spec : type->parameters()) {
                if (spec.name == key && spokenOf(step->role, key)) {
                    return spec.defaultExpression;
                }
            }
            return std::nullopt;
        }
        if (const auto text = step->texts.find(key); text != step->texts.end()) {
            return text->second;
        }
        for (const TextFieldSpec& spec : type->texts()) {
            if (spec.name == key && spokenOf(step->role, key)) {
                return spec.defaultValue;
            }
        }
        return std::nullopt;
    }

    /// Whether anything in the kit ever sets this value of the role.
    bool spokenOf(const std::string& role, const std::string& name) const {
        const auto speaks = [&](const KitOp& op) {
            return op.role == role && op.measure.empty() &&
                   (op.name == name || op.values.contains(name) || op.texts.contains(name));
        };
        if (std::ranges::any_of(kit_.start, speaks)) {
            return true;
        }
        for (const KitStep& step : kit_.steps) {
            for (const KitChoice& choice : step.choices) {
                for (const KitOption& option : choice.options) {
                    if (std::ranges::any_of(option.ops, speaks)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool putMeasures() {
        for (const KitMeasure& measure : kit_.measures) {
            const auto value = wanted_.find(measure.key);
            const auto known = state_.measures.find(measure.key);
            if (known != state_.measures.end() && document().findParameter(known->second)) {
                // Like the values of steps: what is to stay as the kit made it is not touched.
                if (value != wanted_.end() && value->second != madeOf(measure.key) &&
                    !history_.execute(makeSetParameterExpression(known->second, value->second))) {
                    return false;
                }
                continue;
            }
            if (value == wanted_.end() && !plan_.measures.contains(measure.key)) {
                continue;
            }
            Parameter added;
            added.name = known != state_.measures.end()
                             ? known->second // deleted by the person, and needed again
                             : freeMeasureName(document(), textIn(measure.name, tools_.language));
            added.expression = value != wanted_.end() ? value->second : measure.value;
            added.kind = measure.kind;
            added.comment = textIn(measure.comment, tools_.language);
            added.slider = measure.range;
            state_.measures[measure.key] = added.name;
            if (!history_.execute(makeAddParameter(std::move(added)))) {
                return false;
            }
        }
        return true;
    }

    // --- steps ---------------------------------------------------------------------------

    bool putSteps() {
        cursor_ = document().features().size();
        if (request_.group) {
            for (const FeatureId& step : group_.steps) {
                kitSteps_.insert(step);
                if (const auto at = document().indexOf(step)) {
                    cursor_ = std::min(cursor_, *at);
                }
            }
        }
        for (const PlannedStep& step : plan_.steps) {
            const KitRole* old = oldRole(step.role);
            KitRole role{step.role, whatOf(step), {}, {}, {}};
            const bool there = old != nullptr && !old->steps.empty() &&
                               document().findFeature(old->steps.back()) != nullptr;
            // What was deleted with it comes back with it, or it would hang in the air.
            const bool needed = std::ranges::any_of(
                step.inputs, [&](const std::string& input) { return returned_.contains(input); });
            if (old != nullptr && sameKind(*old, step)) {
                role.steps = old->steps;
                role.measures = old->measures;
                role.made = old->made;
                if (!there && (typing_ || (!needed && unchanged(*old, step)))) {
                    // Deleted by the person: it stays away, the next step goes on without it. What
                    // it would be now is written down, so that a later option finds nothing new.
                    for (auto& [name, made] : role.made) {
                        made = wishes(role, &step, name).value_or(made);
                    }
                    kept_.push_back(std::move(role));
                    outputs_[step.role] = step.inputs.empty() ? BodyId{} : outputOf(step.inputs[0]);
                    continue;
                }
                if (there) {
                    if (!update(role, step)) {
                        return false;
                    }
                    kept_.push_back(std::move(role));
                    continue;
                }
                role = KitRole{step.role, whatOf(step), {}, {}, {}};
            }
            if (!(step.part ? addPart(role, step) : addStep(role, step))) {
                return false;
            }
            fresh_.insert(step.role);
            if (old != nullptr && !there) {
                returned_.insert(step.role);
            }
            kept_.push_back(std::move(role));
        }
        return true;
    }

    bool unchanged(const KitRole& old, const PlannedStep& step) const {
        return std::ranges::all_of(old.made, [&](const auto& made) {
            const auto wish = wishes(old, &step, made.first); // a colour is no reason to come back
            return !wish || *wish == made.second || made.first == kColour;
        });
    }

    BodyId outputOf(const std::string& role) const {
        const auto found = outputs_.find(role);
        return found != outputs_.end() ? found->second : BodyId{};
    }

    /// Goes on behind a step that is there; one the person moved forward comes back.
    bool goOnBehind(const std::vector<FeatureId>& steps) {
        for (const FeatureId& id : steps) {
            const auto at = document().indexOf(id);
            if (!at) {
                continue;
            }
            if (*at < cursor_) {
                if (!history_.execute(makeMoveFeature(id, cursor_ - 1))) {
                    return false;
                }
            } else {
                cursor_ = *at + 1;
            }
        }
        return true;
    }

    /// Points input `slot` of a step at `want`. Steps of the person in between stay in between.
    bool wire(const FeatureId& id, std::size_t slot, const BodyId& want) {
        const Feature* step = document().findFeature(id);
        if (step == nullptr || slot >= step->inputs.size() || want.empty()) {
            return false;
        }
        FeatureId holder = id;
        std::size_t at = slot;
        BodyId now = step->inputs[slot];
        while (now != want) {
            const Body* body = document().findBody(now);
            if (body == nullptr || kitSteps_.contains(body->createdBy)) {
                break;
            }
            const Feature* maker = document().findFeature(body->createdBy);
            if (maker == nullptr || maker->inputs.empty()) {
                holder = id; // a body of its own: what the kit works on takes its place
                at = slot;
                break;
            }
            holder = maker->id;
            at = 0;
            now = maker->inputs.front();
        }
        if (now == want) {
            return true;
        }
        std::vector<BodyId> inputs = document().findFeature(holder)->inputs;
        inputs[at] = want;
        return history_.execute(makeSetFeatureInputs(holder, std::move(inputs)));
    }

    bool update(KitRole& role, const PlannedStep& step) {
        if (!goOnBehind(role.steps)) {
            return false;
        }
        const Words& now = now_.at(role.role);
        for (auto& [name, made] : role.made) {
            const auto wish = wishes(role, &step, name);
            const bool typed = isTyped(step, name);
            if (!wish || (*wish == made && !typed) || name == kColour || name == "on") {
                continue;
            }
            const auto value = now.find(name);
            const bool own = value != now.end() && value->second != made;
            made = *wish;
            if (value != now.end() && value->second == *wish) {
                continue;
            }
            if (typing_ && own && !typed) {
                continue; // the person's: only an option may ask for it
            }
            const std::string key = name.substr(2);
            bool done = false;
            if (step.part) {
                const auto given = step.values.find(key);
                done = history_.execute(
                    makeSetParameterExpression(role.measures.at(key), real(given->second)));
            } else if (name[0] == 'p') {
                const auto given = step.values.find(key);
                const FeatureDraft standard = defaultDraft(*tools_.registry.find(step.type));
                done = history_.execute(
                    makeSetFeatureValueOr(role.steps.back(), key,
                                          given != step.values.end() ? real(given->second) : *wish,
                                          standard.params.at(key)));
            } else {
                const FeatureDraft standard = defaultDraft(*tools_.registry.find(step.type));
                done = history_.execute(
                    makeSetFeatureTextOr(role.steps.back(), key, *wish, standard.texts.at(key)));
            }
            if (!done) {
                return false;
            }
        }
        if (step.part) {
            if (!updateSpot(role, step)) {
                return false;
            }
        } else {
            for (std::size_t i = 0; i < step.inputs.size(); ++i) {
                if (!wire(role.steps.back(), i, outputOf(step.inputs[i]))) {
                    return false;
                }
            }
        }
        const Feature* last = document().findFeature(role.steps.back());
        outputs_[step.role] = last->outputs.empty() ? BodyId{} : last->outputs.front();
        return true;
    }

    /// Whether the value `name` of `KitRole::made` holds words that were typed just now.
    bool isTyped(const PlannedStep& step, const std::string& name) const {
        if (!name.starts_with("t.")) {
            return false;
        }
        const auto words = step.words.find(name.substr(2));
        return words != step.words.end() &&
               std::ranges::any_of(words->second, [&](const std::string& key) {
                   return request_.texts.contains(key);
               });
    }

    /// The part stands on the body as it is so far, on the face the kit says.
    bool updateSpot(KitRole& role, const PlannedStep& step) {
        const BodyId target = outputOf(step.inputs.front());
        const auto dock = std::ranges::find_if(role.steps, [&](const FeatureId& id) {
            const Feature* found = document().findFeature(id);
            return found != nullptr && found->type == kDockType;
        });
        if (dock == role.steps.end() || !step.on) {
            return false;
        }
        const Feature* old = document().findFeature(*dock);
        const auto slot = old->refs.find(std::string(kDockSlot));
        const auto ref = refOn(*step.on);
        if (!ref || old->inputs.size() < 2) {
            return false;
        }
        const std::string wish = step.on->role + "/" + step.on->face;
        const auto made = role.made.find("on");
        const auto now = now_.at(role.role).find("on");
        // The face the kit chose, also when its step is a new one; the person's choice stays.
        const bool own = made == role.made.end() || made->second != wish ||
                         (now != now_.at(role.role).end() && now->second == made->second);
        if (own &&
            (slot == old->refs.end() || slot->second.empty() ||
             slot->second.front().name != ref->name) &&
            !history_.execute(makeSetFeatureRefs(*dock, std::string(kDockSlot), {*ref}))) {
            return false;
        }
        role.made["on"] = wish;
        if (!wire(*dock, 1, target)) {
            return false;
        }
        const Feature* last = document().findFeature(role.steps.back());
        return last->type != "combine" || wire(last->id, 0, target);
    }

    /// A reference to a face the kit knows by its name. Its look is filled in by the recompute.
    std::optional<PersistentRef> refOn(const KitSpot& spot) const {
        const auto role = std::ranges::find(kept_, spot.role, &KitRole::role);
        const Feature* maker = role != kept_.end() && !role->steps.empty()
                                   ? document().findFeature(role->steps.back())
                                   : nullptr;
        if (maker == nullptr) {
            return std::nullopt;
        }
        static const std::map<std::string, geo::Point3d> ways{
            {"up", {0, 0, 1}},   {"down", {0, 0, -1}}, {"front", {0, -1, 0}},
            {"back", {0, 1, 0}}, {"left", {-1, 0, 0}}, {"right", {1, 0, 0}}};
        PersistentRef ref;
        ref.kind = ElementKind::face;
        ref.name = elementName(*maker, spot.face);
        ref.look.kind = ElementKind::face;
        ref.look.shape = ElementShape::plane;
        ref.look.direction = ways.at(spot.looks);
        ref.look.hasDirection = true;
        ref.look.directed = true;
        return ref;
    }

    std::optional<std::size_t> position() const {
        return cursor_ < document().features().size() ? std::optional(cursor_) : std::nullopt;
    }

    bool addStep(KitRole& role, const PlannedStep& step) {
        const FeatureType* type = tools_.registry.find(step.type);
        if (type == nullptr) {
            return false;
        }
        FeatureDraft draft = defaultDraft(*type);
        for (const auto& [name, value] : step.values) {
            const auto found = draft.params.find(name);
            if (found == draft.params.end()) {
                return false;
            }
            found->second.expression = real(value);
        }
        for (const auto& [name, text] : step.texts) {
            draft.texts[name] = text;
        }
        for (const std::string& input : step.inputs) {
            draft.inputs.push_back(outputOf(input));
        }
        const auto id = history_.addFeature(std::move(draft), position());
        if (!id) {
            return false;
        }
        ++cursor_;
        kitSteps_.insert(*id);
        role.steps = {*id};
        const Feature* made = document().findFeature(*id);
        outputs_[step.role] = made->outputs.empty() ? BodyId{} : made->outputs.front();
        return true;
    }

    bool addPart(KitRole& role, const PlannedStep& step) {
        const Part* part = tools_.parts ? tools_.parts(step.type) : nullptr;
        const auto ref = step.on ? refOn(*step.on) : std::nullopt;
        if (part == nullptr || !ref) {
            return false;
        }
        PartInKit inKit;
        inKit.position = cursor_;
        for (const auto& [name, value] : step.values) {
            inKit.values[name] = real(value);
        }
        PartPlace place;
        place.target = PartTarget{outputOf(step.inputs.front()), *ref, {}, 0.0, 0.0};
        const auto made =
            insertPartInKit(history_, tools_.registry, *part, place, inKit, tools_.language);
        if (!made) {
            return false;
        }
        cursor_ += made->steps.size();
        kitSteps_.insert(made->steps.begin(), made->steps.end());
        role.steps = made->steps;
        for (std::size_t i = 0; i < made->measures.size(); ++i) {
            role.measures[part->info.measures[i].name] = made->measures[i];
        }
        outputs_[step.role] = made->body;
        return true;
    }

    /// Takes out what the plan has no more, with the measures only it had.
    bool removeRest() {
        std::set<FeatureId> stays;
        for (const KitRole& role : kept_) {
            stays.insert(role.steps.begin(), role.steps.end());
        }
        for (auto role = old_.roles.rbegin(); role != old_.roles.rend(); ++role) {
            bool gone = false;
            for (auto step = role->steps.rbegin(); step != role->steps.rend(); ++step) {
                if (stays.contains(*step)) {
                    continue;
                }
                gone = true;
                const Feature* feature = document().findFeature(*step);
                if (feature == nullptr) {
                    continue;
                }
                goneNames_.push_back(elementName(*feature, ""));
                if (!history_.execute(makeRemoveFeature(*step))) {
                    return false;
                }
            }
            if (!gone) {
                continue;
            }
            for (const auto& [key, name] : role->measures) {
                const Document::MeasureUse use = document().usesOfParameter(name);
                if (document().findParameter(name) != nullptr && use.steps.empty() &&
                    use.measures.empty() && !history_.execute(makeRemoveParameter(name))) {
                    return false;
                }
            }
        }
        return true;
    }

    // --- the group -----------------------------------------------------------------------

    bool putGroup() {
        std::set<FeatureId> members(group_.steps.begin(), group_.steps.end());
        for (const KitRole& role : kept_) {
            members.insert(role.steps.begin(), role.steps.end());
        }
        std::vector<FeatureId> steps;
        for (const Feature& step : document().features()) {
            if (members.contains(step.id)) {
                steps.push_back(step.id);
            }
        }
        if (!request_.group) {
            const std::string name = freeGroupName(document(), textIn(kit_.name, tools_.language));
            if (!history_.execute(makeAddGroup(name, steps))) {
                return false;
            }
            group_ = document().groups().back();
        }
        group_.steps = std::move(steps);
        return true;
    }

    /// Name and colours of the body it all ends in.
    bool putLooks() {
        BodyId last;
        for (const PlannedStep& step : plan_.steps) {
            if (step.carriesBody && !outputOf(step.role).empty()) {
                last = outputOf(step.role);
            }
        }
        const Body* body = document().findBody(last);
        if (body == nullptr) {
            return false;
        }
        bool ok = true;
        if (!request_.group) {
            ok = history_.execute(makeSetBodyName(last, group_.name));
        } else if (look_ && look_->id != last) {
            ok = history_.execute(makeSetBodyName(last, look_->name)) &&
                 history_.execute(makeSetBodyColor(last, look_->color)) &&
                 history_.execute(makeSetBodyVisible(last, look_->visible)) &&
                 history_.execute(makeSetBodyHole(last, look_->hole));
            for (const FaceColor& face : look_->faceColors) {
                ok = ok && history_.execute(makeSetFaceColor(last, face.face, face.color));
            }
        }
        // Colours of faces that went with their step.
        const std::vector<FaceColor> before = document().findBody(last)->faceColors;
        for (const FaceColor& face : before) {
            if (std::ranges::any_of(goneNames_, [&](const std::string& name) {
                    return face.face.starts_with(name);
                })) {
                ok = ok && history_.execute(makeSetFaceColor(last, face.face, std::nullopt));
            }
        }
        const KitRole* old = oldRole(kWhole);
        if (wholeColour_ && (old == nullptr || old->made.at(kColour) != *wholeColour_)) {
            ok = ok && history_.execute(makeSetBodyColor(last, colorOf(*wholeColour_)));
        }
        for (KitRole& role : kept_) {
            const PlannedStep* step = planned(role.role);
            const Feature* maker =
                role.steps.empty() ? nullptr : document().findFeature(role.steps.back());
            if (step == nullptr || !step->colour || maker == nullptr) {
                continue;
            }
            ok = ok && paintLetters(role, *step, *maker, last);
        }
        return ok;
    }

    /// The letters get their colour when it is new. Otherwise those that were there keep what they
    /// have, whoever gave it to them, and new ones follow the others.
    bool paintLetters(const KitRole& role, const PlannedStep& step, const Feature& maker,
                      const BodyId& body) {
        const auto was = now_.find(role.role);
        const auto made = role.made.find(kColour);
        const bool keep = !fresh_.contains(role.role) && made != role.made.end() &&
                          made->second == *step.colour && was != now_.end();
        std::set<std::string> letters;
        for (const std::string& face : step.letters) {
            letters.insert(elementName(maker, face));
        }
        std::set<std::string> known;
        std::optional<Color> colour = colorOf(*step.colour);
        if (keep) {
            const auto before = std::ranges::find(before_.steps, role.role, &PlannedStep::role);
            if (before != before_.steps.end()) {
                for (const std::string& face : before->letters) {
                    known.insert(elementName(maker, face));
                }
            }
            const auto now = was->second.find(kColour);
            if (now != was->second.end() && now->second.starts_with('#')) {
                colour = colorOf(now->second);
            } else if (now != was->second.end() && now->second.empty()) {
                colour.reset(); // the person took the colour off
            }
        }
        const std::string front = elementName(maker, "");
        bool ok = true;
        const std::vector<FaceColor> painted = document().findBody(body)->faceColors;
        for (const FaceColor& face : painted) {
            if (!face.face.starts_with(front)) {
                continue;
            }
            if (letters.contains(face.face)) {
                known.insert(face.face);
            } else {
                ok = ok && history_.execute(makeSetFaceColor(body, face.face, std::nullopt));
            }
        }
        for (const std::string& face : letters) {
            if (colour && !(keep && known.contains(face))) {
                ok = ok && history_.execute(makeSetFaceColor(body, face, *colour));
            }
        }
        return ok;
    }

    /// Writes down how everything was left.
    void remember() {
        std::vector<KitRole> roles = std::move(kept_);
        state_.roles = roles;
        for (KitRole& role : roles) {
            const PlannedStep* step = planned(role.role);
            if (fresh_.contains(role.role)) {
                role.made.clear();
                if (step->colour) {
                    role.made[kColour] = *step->colour;
                }
                const Words now = Reader(document(), tools_.registry, state_).now(role);
                role.made.insert(now.begin(), now.end());
            } else if (step->colour) {
                role.made[kColour] = *step->colour;
            } else {
                role.made.erase(kColour);
            }
        }
        for (const KitRole& role : old_.roles) { // what it set stays set until it is set again
            if (role.what == kMeasure && !wanted_.contains(role.role.substr(kMeasure.size() + 1))) {
                roles.push_back(role);
            }
        }
        for (const auto& [key, value] : wanted_) {
            roles.push_back({kMeasure + ":" + key, kMeasure, {}, {{"value", value}}, {}});
        }
        if (wholeColour_) {
            roles.push_back({kWhole, "", {}, {{kColour, *wholeColour_}}, {}});
        }
        // The place the person gives the finished thing is no change of what the kit made.
        if (!request_.group) {
            standAt(roles);
        }
        state_.roles = std::move(roles);
        group_.kit = state_;
    }

    void standAt(std::vector<KitRole>& roles) {
        for (KitRole& role : roles) {
            if (role.what != "place" || role.steps.empty()) {
                continue;
            }
            for (const auto& [name, value] :
                 {std::pair{"x", request_.at.x}, std::pair{"y", request_.at.y}}) {
                if (value != 0.0) {
                    char buffer[32];
                    std::snprintf(buffer, sizeof buffer, "%.10g", value);
                    std::string text = buffer;
                    std::ranges::replace(text, ',', '.');
                    history_.execute(makeSetFeatureValue(role.steps.back(), name, text));
                }
            }
        }
    }

    History& history_;
    const Kit& kit_;
    const KitTools& tools_;
    const KitRequest& request_;
    StepGroup group_;
    KitState old_;
    KitState state_;
    KitPlan plan_;
    KitPlan before_;      ///< Of the last state.
    bool typing_ = false; ///< Only words are new, no option.
    std::optional<std::string> wholeColour_;
    Words wanted_; ///< What newly chosen options say about measures.
    std::optional<Body> look_;
    std::map<std::string, Words> now_;
    std::size_t cursor_ = 0;
    std::set<FeatureId> kitSteps_;
    std::vector<KitRole> kept_;
    std::set<std::string> fresh_;
    std::set<std::string> returned_;     ///< Deleted by the person, back because of an option.
    std::vector<std::string> goneNames_; ///< What names of faces of removed steps begin with.
    std::map<std::string, BodyId> outputs_;
};

} // namespace

KitOutcome applyKit(History& history, const Kit& kit, const KitTools& tools,
                    const KitRequest& request, CommandDescription label) {
    KitOutcome outcome;
    // Tried on a copy first: inside an open transaction half a kit could not be taken out.
    {
        History trial(history.document());
        Builder builder(trial, kit, tools, request);
        if (!builder.prepare()) {
            return outcome;
        }
        if (!request.overwrite) {
            outcome.roles = builder.conflicts();
            if (!outcome.roles.empty()) {
                outcome.state = KitOutcome::State::asks;
                return outcome;
            }
        }
        if (!builder.run()) {
            return outcome;
        }
    }
    Builder builder(history, kit, tools, request);
    history.beginTransaction(std::move(label));
    const bool done = builder.prepare() && builder.run();
    history.commitTransaction();
    outcome.state = done ? KitOutcome::State::done : KitOutcome::State::failed;
    outcome.group = builder.group();
    return outcome;
}

std::vector<std::string> kitConflicts(const Document& document, const Kit& kit,
                                      const KitTools& tools, const KitRequest& request) {
    History trial(document);
    Builder builder(trial, kit, tools, request);
    return builder.prepare() ? builder.conflicts() : std::vector<std::string>{};
}

std::set<std::string> changedRoles(const Document& document, const FeatureRegistry& registry,
                                   const StepGroup& group) {
    std::set<std::string> changed;
    if (!group.kit) {
        return changed;
    }
    const Reader reader(document, registry, *group.kit);
    for (const KitRole& role : group.kit->roles) {
        if (role.what == "place") {
            continue; // where the finished thing stands is the person's own business
        }
        const Words now = reader.now(role);
        if (std::ranges::any_of(role.made, [&](const auto& made) {
                const auto value = now.find(made.first);
                return value == now.end() || value->second != made.second;
            })) {
            changed.insert(role.role);
        }
    }
    return changed;
}

} // namespace fission::core
