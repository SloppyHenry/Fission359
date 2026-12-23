// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/kit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "fission/core/expression.h"
#include "fission/geo/error.h"
#include "fission/geo/kernel.h"

namespace fission::core {

namespace {

template <class T> const T* byKey(const std::vector<T>& list, const std::string& key) {
    const auto found = std::ranges::find(list, key, &T::key);
    return found == list.end() ? nullptr : &*found;
}

/// Puts words in the place of "{name}", once from left to right: what is put in is not looked at
/// again, whatever a person typed.
std::string filled(const std::string& text, const std::map<std::string, std::string>& words) {
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t end = text[i] == '{' ? text.find('}', i) : std::string::npos;
        const auto word =
            end != std::string::npos ? words.find(text.substr(i + 1, end - i - 1)) : words.end();
        if (word != words.end()) {
            out += word->second;
            i = end + 1;
        } else {
            out += text[i++];
        }
    }
    return out;
}

std::string written(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.4f", value);
    std::string text = buffer;
    std::ranges::replace(text, ',', '.'); // whatever the locale says
    return text;
}

Lettering guessed(const std::string& text) {
    const auto letters = std::ranges::count_if(
        text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
    return {std::max(1.0, 0.9 * static_cast<double>(letters)), 1.4, {}};
}

class Planner {
public:
    void run(const KitOp& op) {
        const auto at = std::ranges::find(steps_, op.role, &PlannedStep::role);
        switch (op.kind) {
        case KitOp::Kind::addStep:
        case KitOp::Kind::placePart: {
            PlannedStep step;
            step.role = op.role;
            step.type = op.type;
            step.part = op.kind == KitOp::Kind::placePart;
            step.values = op.values;
            step.texts = op.texts;
            step.inputs = step.part ? std::vector<std::string>{"body"} : op.inputs;
            if (at == steps_.end()) {
                steps_.push_back(std::move(step));
                spots_.push_back(op.on);
            } else { // another way to do the same: in the same place
                spots_[static_cast<std::size_t>(at - steps_.begin())] = op.on;
                *at = std::move(step);
            }
            break;
        }
        case KitOp::Kind::removeStep:
            if (at != steps_.end()) {
                spots_.erase(spots_.begin() + (at - steps_.begin()));
                steps_.erase(at);
            }
            break;
        case KitOp::Kind::setValue:
            if (at != steps_.end()) { // values of measures are for `applyKit`
                std::string& value = at->values[op.name];
                value = filled(op.value, {{"value", value}});
            }
            break;
        case KitOp::Kind::setText:
            if (at != steps_.end()) {
                at->texts[op.name] = op.value;
            }
            break;
        case KitOp::Kind::setColour:
            if (op.role == "body") {
                colour_ = op.value;
            } else if (at != steps_.end()) {
                at->colour = op.value;
            }
            break;
        }
    }

    KitPlan finish(const Kit& kit, const std::map<std::string, std::string>& words,
                   const LetteringFn& lettering) {
        // A step whose tool is gone has nothing to do.
        for (bool again = true; again;) {
            again = false;
            for (std::size_t i = 0; i < steps_.size(); ++i) {
                const auto missing = [&](const std::string& input) {
                    return input != "body" &&
                           std::ranges::find(steps_, input, &PlannedStep::role) == steps_.end();
                };
                if (std::ranges::any_of(steps_[i].inputs, missing)) {
                    steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(i));
                    spots_.erase(spots_.begin() + static_cast<std::ptrdiff_t>(i));
                    again = true;
                    break;
                }
            }
        }
        KitPlan plan;
        std::string body;
        for (std::size_t i = 0; i < steps_.size(); ++i) {
            PlannedStep& step = steps_[i];
            const bool onBody = std::ranges::find(step.inputs, "body") != step.inputs.end();
            std::ranges::replace(step.inputs, std::string("body"), body);
            step.carriesBody = onBody || (body.empty() && step.inputs.empty());
            if (step.carriesBody) {
                body = step.role;
            }
            const auto spot = std::ranges::find_if(spots_[i], [&](const KitSpot& candidate) {
                return std::ranges::find(steps_, candidate.role, &PlannedStep::role) !=
                       steps_.end();
            });
            if (spot != spots_[i].end()) {
                step.on = *spot;
            }
            for (auto& [name, text] : step.texts) {
                for (const auto& [key, typed] : words) {
                    if (text.find("{" + key + "}") != std::string::npos) {
                        step.words[name].insert(key);
                    }
                }
                text = filled(text, words);
            }
            if (const auto text = step.texts.find("text"); text != step.texts.end()) {
                const auto of = [&](const char* name, const char* standard) {
                    const auto found = step.texts.find(name);
                    return found != step.texts.end() ? found->second : std::string(standard);
                };
                Lettering room = lettering ? lettering(text->second, of("font", "IBM Plex Sans"),
                                                       of("style", "regular"))
                                           : Lettering{};
                if (!(room.width > 0.0) || !(room.height > 0.0)) {
                    room = guessed(text->second);
                }
                for (auto& [name, value] : step.values) {
                    value = filled(value, {{"textWidth", written(room.width)},
                                           {"textHeight", written(room.height)}});
                }
                step.letters = std::move(room.faces);
            }
            for (const auto& [name, value] : step.values) {
                for (const KitMeasure& measure : kit.measures) {
                    if (renameInExpression(value, measure.key, measure.key + "_") != value) {
                        plan.measures.insert(measure.key);
                    }
                }
            }
        }
        plan.steps = std::move(steps_);
        plan.colour = colour_;
        return plan;
    }

private:
    std::vector<PlannedStep> steps_;
    std::vector<std::vector<KitSpot>> spots_; ///< Of each step.
    std::optional<std::string> colour_;
};

bool isColour(const std::string& text) {
    return text.size() == 7 && text[0] == '#' &&
           std::all_of(text.begin() + 1, text.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
           });
}

/// Looks at a kit as a whole; every problem names its place.
class Checker {
public:
    Checker(const Kit& kit, const FeatureRegistry& registry, const PartsFn& parts)
        : kit_(kit), registry_(registry), parts_(parts) {}

    std::vector<std::string> run() {
        words();
        measures();
        operations();
        // (The value of a measure is a number: with another measure in it, it would be refused by
        // `measures` and `operations`, which know no names.)
        // Every option with the standard of all others: what it makes has to be possible.
        plan({}, "the standard options");
        for (const KitStep& step : kit_.steps) {
            for (const KitChoice& choice : step.choices) {
                for (const KitOption& option : choice.options) {
                    if (option.key != choice.standard) {
                        plan({{choice.key, option.key}}, choice.key + "." + option.key);
                    }
                }
            }
        }
        return std::move(problems_);
    }

private:
    void say(const std::string& where, const std::string& what) {
        const std::string line = where + ": " + what;
        if (std::ranges::find(problems_, line) == problems_.end()) {
            problems_.push_back(line);
        }
    }
    void both(const LocalText& text, const std::string& where) {
        for (const char* language : {"de", "en"}) {
            const auto found = text.find(language);
            if (found == text.end() || found->second.empty()) {
                say(where, std::string("no text in the language ") + language);
            }
        }
    }
    void unique(std::set<std::string>& seen, const std::string& key, const std::string& where) {
        if (key.empty() || !seen.insert(key).second) {
            say(where, "the key \"" + key + "\" is empty or used twice");
        }
    }

    void words() {
        if (kit_.key.empty() || kit_.license.empty() || kit_.version < 1) {
            say("kit", "needs a key, a version and a licence");
        }
        both(kit_.name, "name");
        both(kit_.description, "description");
        both(kit_.keywords, "keywords");
        if (kit_.steps.empty()) {
            say("steps", "there are none");
        }
        std::set<std::string> texts;
        for (const KitText& text : kit_.texts) {
            unique(texts, text.key, "texts");
            both(text.label, "texts." + text.key + ".label");
            both(text.value, "texts." + text.key + ".value");
        }
        std::set<std::string> steps;
        std::set<std::string> choices;
        for (const KitStep& step : kit_.steps) {
            const std::string where = "steps." + step.key;
            unique(steps, step.key, "steps");
            both(step.name, where + ".name");
            both(step.tip, where + ".tip");
            if (!step.note.empty()) {
                both(step.note, where + ".note");
            }
            if (!step.check.empty() && step.check != kVaseModeCheck) {
                say(where, "there is no check \"" + step.check + "\"");
            }
            for (const std::string& key : step.texts) {
                if (byKey(kit_.texts, key) == nullptr) {
                    say(where, "there is no text \"" + key + "\"");
                }
            }
            for (const std::string& key : step.measures) {
                if (byKey(kit_.measures, key) == nullptr) {
                    say(where, "there is no measure \"" + key + "\"");
                }
            }
            for (const KitChoice& choice : step.choices) {
                unique(choices, choice.key, where);
                both(choice.name, where + "." + choice.key + ".name");
                if (byKey(choice.options, choice.standard) == nullptr) {
                    say(where + "." + choice.key, "its standard is none of its options");
                }
                std::set<std::string> options;
                for (const KitOption& option : choice.options) {
                    unique(options, option.key, where + "." + choice.key);
                    const std::string at = where + "." + choice.key + "." + option.key;
                    both(option.name, at + ".name");
                    if (option.needs.any()) {
                        both(option.needs.tip, at + ".requires.tip");
                    }
                }
            }
        }
    }

    void measures() {
        std::set<std::string> seen;
        for (const KitMeasure& measure : kit_.measures) {
            const std::string where = "measures." + measure.key;
            unique(seen, foldMeasureName(measure.key), "measures");
            both(measure.name, where + ".name");
            both(measure.comment, where + ".comment");
            for (const auto& [language, name] : measure.name) {
                if (!isValidMeasureName(name)) {
                    say(where, "\"" + name + "\" is no name for a measure");
                }
            }
            const auto value = evaluateExpression(measure.value, measure.kind);
            if (!isValidMeasureName(measure.key) || !measure.range.valid() || !value ||
                *value < measure.range.min || *value > measure.range.max) {
                say(where, "its key, value or range cannot be used");
            } else {
                known_[foldMeasureName(measure.key)] = {*value, dimensionOf(measure.kind)};
            }
        }
    }

    void operations() {
        std::set<std::string> roles{"body"};
        const auto each = [&](const auto& visit) {
            for (const KitOp& op : kit_.start) {
                visit(op, std::string("start"));
            }
            for (const KitStep& step : kit_.steps) {
                for (const KitChoice& choice : step.choices) {
                    for (const KitOption& option : choice.options) {
                        for (const KitOp& op : option.ops) {
                            visit(op, choice.key + "." + option.key);
                        }
                    }
                }
            }
        };
        std::set<std::string> letters; // roles that have words
        each([&](const KitOp& op, const std::string& where) {
            if (op.kind == KitOp::Kind::addStep || op.kind == KitOp::Kind::placePart) {
                if (op.role.empty() || op.role == "body") {
                    say(where, "a step needs a role of its own");
                }
                roles.insert(op.role);
                if (op.type == "text") {
                    letters.insert(op.role);
                }
            }
        });
        each([&](const KitOp& op, const std::string& where) {
            if (!op.measure.empty()) {
                const KitMeasure* measure = byKey(kit_.measures, op.measure);
                const auto value =
                    measure != nullptr ? evaluateExpression(op.value, measure->kind) : std::nullopt;
                if (!value || *value < measure->range.min || *value > measure->range.max) {
                    say(where, "the measure \"" + op.measure + "\" cannot have the value \"" +
                                   op.value + "\"");
                }
            } else if (!roles.contains(op.role)) {
                say(where, "there is no step with the role \"" + op.role + "\"");
            }
            if (op.kind == KitOp::Kind::setColour &&
                (!isColour(op.value) || (op.role != "body" && !letters.contains(op.role)))) {
                say(where, "a colour is \"#rrggbb\", for \"body\" or for words");
            }
        });
    }

    void plan(const KitChoices& choices, const std::string& where) {
        const KitPlan plan = planKit(kit_, choices, {}, "en", {});
        if (plan.steps.empty()) {
            say(where, "makes nothing");
            return;
        }
        for (const PlannedStep& step : plan.steps) {
            const std::string here = where + ", " + step.role;
            if (step.part) {
                part(step, here);
                continue;
            }
            const FeatureType* type = registry_.find(step.type);
            if (type == nullptr) {
                say(here, "there is no step \"" + step.type + "\"");
                continue;
            }
            const FeatureDraft draft = defaultDraft(*type);
            for (const auto& [name, value] : step.values) {
                const auto known = draft.params.find(name);
                if (known == draft.params.end()) {
                    say(here, "\"" + step.type + "\" has no value \"" + name + "\"");
                } else if (!worksOut(value, known->second.kind)) {
                    say(here, "the formula \"" + value + "\" cannot be worked out");
                }
            }
            for (const auto& [name, text] : step.texts) {
                if (!draft.texts.contains(name)) {
                    say(here, "\"" + step.type + "\" has no text \"" + name + "\"");
                }
            }
            for (const std::string& input : step.inputs) {
                const auto maker = std::ranges::find(plan.steps, input, &PlannedStep::role);
                if (input.empty() || maker == plan.steps.end() || &*maker >= &step) {
                    say(here, "works on something that is not there yet");
                }
            }
        }
    }

    bool worksOut(const std::string& formula, QuantityKind kind) const {
        const auto parsed = Expression::parse(formula);
        if (!parsed) {
            return false;
        }
        EvaluationContext context;
        context.kind = kind;
        context.lookup = [this](std::string_view key) -> std::optional<Quantity> {
            const auto found = known_.find(std::string(key));
            return found != known_.end() ? std::optional(found->second) : std::nullopt;
        };
        return parsed.value().evaluate(context).ok();
    }

    void part(const PlannedStep& step, const std::string& here) {
        const Part* part = parts_ ? parts_(step.type) : nullptr;
        if (part == nullptr) {
            say(here, "there is no building block \"" + step.type + "\"");
            return;
        }
        for (const auto& [name, value] : step.values) {
            const auto known = std::ranges::find(part->info.measures, name, &PartMeasure::name);
            const Parameter* parameter = part->document.findParameter(name);
            if (known == part->info.measures.end() || parameter == nullptr) {
                say(here, "\"" + step.type + "\" has no measure \"" + name + "\"");
            } else if (!worksOut(value, parameter->kind)) {
                say(here, "the formula \"" + value + "\" cannot be worked out");
            }
        }
        static const std::set<std::string> ways{"up", "down", "front", "back", "left", "right"};
        if (!step.on || !ways.contains(step.on->looks) ||
            dockFor(part->info, PartDock::On::face) == nullptr) {
            say(here, "needs a face it can go on");
        }
    }

    const Kit& kit_;
    const FeatureRegistry& registry_;
    const PartsFn& parts_;
    std::map<std::string, Quantity> known_; ///< The measures with their standard values.
    std::vector<std::string> problems_;
};

} // namespace

Lettering letteringOf(const geo::GeometryKernel& kernel, const std::string& text,
                      const std::string& font, const std::string& style) {
    Lettering room;
    const auto known = geo::parseFontStyle(style);
    if (!known) {
        return room;
    }
    try {
        constexpr double kSize = 10.0; // measured larger: the kernel is made for millimetres
        const geo::NamedSolid made =
            kernel.makePrimitive(geo::TextSpec{text, font, kSize, 1.0, *known}, {});
        const geo::Bounds box = kernel.bounds(made.solid);
        room.width = (box.max.x - box.min.x) / kSize;
        room.height = (box.max.y - box.min.y) / kSize;
        for (const geo::NamedFace& face : made.faces) {
            room.faces.push_back(face.role);
        }
    } catch (const geo::GeometryError&) {
        return {}; // a letter the font does not have: the step says so
    }
    return room;
}

const KitChoice* findChoice(const Kit& kit, const std::string& key) {
    for (const KitStep& step : kit.steps) {
        if (const KitChoice* found = byKey(step.choices, key)) {
            return found;
        }
    }
    return nullptr;
}

const KitOption* findOption(const KitChoice& choice, const std::string& key) {
    return byKey(choice.options, key);
}

const KitMeasure* findMeasure(const Kit& kit, const std::string& key) {
    return byKey(kit.measures, key);
}

std::vector<std::string> missing(const KitNeeds& needs, const KitPrinter& printer) {
    std::vector<std::string> all;
    const double x = needs.bedX.value_or(0.0);
    const double y = needs.bedY.value_or(0.0);
    if ((x > printer.bedX || y > printer.bedY) && (y > printer.bedX || x > printer.bedY)) {
        all.emplace_back("bed");
    }
    if (needs.bedZ.value_or(0.0) > printer.bedZ) {
        all.emplace_back("height");
    }
    if (needs.nozzle && printer.nozzle > *needs.nozzle + 1e-9) {
        all.emplace_back("nozzle");
    }
    if (needs.colours.value_or(0) > printer.colours) {
        all.emplace_back("colours");
    }
    return all;
}

bool ownsRole(const KitChoice& choice, const std::string& role) {
    return std::ranges::any_of(choice.options, [&](const KitOption& option) {
        return std::ranges::any_of(option.ops, [&](const KitOp& op) {
            using Kind = KitOp::Kind;
            if (!op.measure.empty()) {
                return role == "measure:" + op.measure;
            }
            return op.role == role &&
                   (op.kind == Kind::addStep || op.kind == Kind::removeStep ||
                    op.kind == Kind::placePart || (op.kind == Kind::setColour && role == "body"));
        });
    });
}

KitPlan planKit(const Kit& kit, const KitChoices& choices,
                const std::map<std::string, std::string>& texts, const std::string& language,
                const LetteringFn& lettering) {
    Planner planner;
    for (const KitOp& op : kit.start) {
        planner.run(op);
    }
    for (const KitStep& step : kit.steps) {
        for (const KitChoice& choice : step.choices) {
            const auto chosen = choices.find(choice.key);
            const KitOption* option =
                chosen != choices.end() ? findOption(choice, chosen->second) : nullptr;
            if (option == nullptr) {
                option = findOption(choice, choice.standard);
            }
            if (option != nullptr) {
                for (const KitOp& op : option->ops) {
                    planner.run(op);
                }
            }
        }
    }
    std::map<std::string, std::string> words;
    for (const KitText& text : kit.texts) {
        const auto typed = texts.find(text.key);
        const bool blank =
            typed == texts.end() || typed->second.find_first_not_of(" \t\r\n") == std::string::npos;
        words[text.key] = blank ? textIn(text.value, language) : typed->second;
    }
    return planner.finish(kit, words, lettering);
}

std::vector<std::string> kitProblems(const Kit& kit, const FeatureRegistry& registry,
                                     const PartsFn& parts) {
    return Checker(kit, registry, parts).run();
}

} // namespace fission::core
