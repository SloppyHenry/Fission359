// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fission/core/command.h"
#include "fission/core/document.h"
#include "fission/core/feature_type.h"
#include "fission/core/history.h"
#include "fission/core/part.h"

namespace fission::core {

/// Kits (AP-5.8, ADR-0018): a way through the decisions of one object, described by a file. What a
/// person chooses becomes ordinary steps in a group of the recipe (rule 3).
///
/// All chosen options together say what the recipe is to look like (`planKit`); applying one
/// (`applyKit`) changes only what differs from what the kit made before. So the order in which
/// options are chosen never matters.

/// A face a building block can go on: "bottom" of the step with the role "recess".
struct KitSpot {
    std::string role;
    std::string face;
    /// Which way that face looks in the finished body: up, down, front, back, left or right.
    std::string looks;

    bool operator==(const KitSpot&) const = default;
};

/// One operation of an option. There is no other language in a kit.
struct KitOp {
    enum class Kind { setValue, setText, addStep, removeStep, placePart, setColour };
    Kind kind = Kind::setValue;
    std::string role;    ///< The step it is about; "body" for the colour of the whole.
    std::string measure; ///< `setValue`: a measure of the kit instead of a step.
    std::string name;    ///< `setValue`, `setText`: which value of the step.
    std::string value;   ///< The formula or text; `setColour`: "#rrggbb".
    std::string type;    ///< `addStep`: the type of the step; `placePart`: the building block.
    std::map<std::string, std::string> values;
    std::map<std::string, std::string> texts;
    /// Roles the step works on; "body" is the body as it is so far, and the step carries it on.
    std::vector<std::string> inputs;
    std::vector<KitSpot> on; ///< `placePart`: the first one that is there counts.

    bool operator==(const KitOp&) const = default;
};

/// A number of the kit. In the document it is a named measure with a slider.
struct KitMeasure {
    std::string key; ///< What formulas of the kit call it.
    LocalText name;  ///< What it is called in the document (a valid name of a measure).
    LocalText comment;
    std::string value;
    QuantityKind kind = QuantityKind::length;
    SliderRange range;
};

/// Words the person types; "{key}" stands for them in the texts of a step.
struct KitText {
    std::string key;
    LocalText label;
    LocalText value; ///< Until something is typed.
};

/// What a printer can do, as far as options care.
struct KitPrinter {
    double bedX = 0.0;
    double bedY = 0.0;
    double bedZ = 0.0;
    double nozzle = 0.0;
    int colours = 1;
};

/// What an option needs of the printer. One that does not have it is told so, never refused.
struct KitNeeds {
    std::optional<double> bedX; ///< At least; the bed may be used turned by 90 degrees.
    std::optional<double> bedY;
    std::optional<double> bedZ;
    std::optional<double> nozzle; ///< At most.
    std::optional<int> colours;   ///< At least.
    LocalText tip; ///< What to do instead. There is one as soon as it needs something.

    bool any() const { return bedX || bedY || bedZ || nozzle || colours; }
};

/// What is missing: "bed", "height", "nozzle", "colours".
std::vector<std::string> missing(const KitNeeds& needs, const KitPrinter& printer);

struct KitOption {
    std::string key;
    LocalText name;
    LocalText tip;
    /// The picture until there is one of the person's own model: "shape:box", "icon:star" or
    /// "colour:#rrggbb".
    std::string picture;
    KitNeeds needs;
    /// False: "surprise me" never takes it (a sign without words looks like a mistake).
    bool dice = true;
    std::vector<KitOp> ops;
};

/// "Shape": one option of several.
struct KitChoice {
    std::string key; ///< Different from all other choices of the kit.
    LocalText name;
    std::string standard;
    std::vector<KitOption> options;
};

struct KitStep {
    std::string key;
    LocalText name;
    LocalText tip;
    std::vector<KitChoice> choices;
    std::vector<std::string> texts;
    std::vector<std::string> measures; ///< Behind "More".
    LocalText note;                    ///< Always in sight, for what must not be missed.
    std::string check;                 ///< "" or `kVaseModeCheck`.
};

/// The step says whether the finished thing can be printed in the vase mode of a slicer.
inline constexpr std::string_view kVaseModeCheck = "vaseMode";

struct Kit {
    std::string key;
    int version = 1;
    LocalText name;
    LocalText description;
    LocalText keywords;
    std::string picture;
    std::string author;
    std::string license;
    std::vector<KitMeasure> measures;
    std::vector<KitText> texts;
    std::vector<KitOp> start; ///< Done before the options.
    std::vector<KitStep> steps;
};

const KitChoice* findChoice(const Kit& kit, const std::string& key);
const KitOption* findOption(const KitChoice& choice, const std::string& key);
const KitMeasure* findMeasure(const Kit& kit, const std::string& key);
/// Whether the options bring, take away or colour the step with this role (or set the measure
/// "measure:<key>"): a change of the person there is shown at this choice.
bool ownsRole(const KitChoice& choice, const std::string& role);

/// How much room words take, for capitals 1 mm high, and the names of the faces of the letters.
struct Lettering {
    double width = 0.0;
    double height = 0.0;
    std::vector<std::string> faces;
};
using LetteringFn = std::function<Lettering(const std::string& text, const std::string& font,
                                            const std::string& style)>;

/// Asks the kernel. Nothing (width 0) for words it cannot write.
Lettering letteringOf(const geo::GeometryKernel& kernel, const std::string& text,
                      const std::string& font, const std::string& style);

/// One step (or building block) the recipe is to have.
struct PlannedStep {
    std::string role;
    std::string type; ///< Of the step, or the key of the building block.
    bool part = false;
    bool carriesBody = false; ///< What it makes is the body from here on.
    std::map<std::string, std::string> values;
    std::map<std::string, std::string> texts;
    std::vector<std::string> inputs; ///< Roles.
    /// Which of its texts hold words of the person: name of the text -> keys of `KitText`.
    std::map<std::string, std::set<std::string>> words;
    std::optional<KitSpot> on;
    std::optional<std::string> colour;
    std::vector<std::string> letters; ///< Names of the faces of its letters.
};

struct KitPlan {
    std::vector<PlannedStep> steps;
    std::optional<std::string> colour; ///< Of the whole body.
    std::set<std::string> measures;    ///< The measures of the kit its formulas use.
};

using KitChoices = std::map<std::string, std::string>;

/// What the recipe is to look like with these choices (the standard for a missing one).
KitPlan planKit(const Kit& kit, const KitChoices& choices,
                const std::map<std::string, std::string>& texts, const std::string& language,
                const LetteringFn& lettering);

using PartsFn = std::function<const Part*(const std::string& key)>;

/// What is wrong with a kit, one line each for the log; empty for one that can be used. Every
/// option is tried: unknown types, values and building blocks, formulas that cannot be worked out,
/// texts that miss a language.
std::vector<std::string> kitProblems(const Kit& kit, const FeatureRegistry& registry,
                                     const PartsFn& parts);

/// What is needed to turn a kit into steps.
struct KitTools {
    const FeatureRegistry& registry;
    PartsFn parts;
    LetteringFn lettering;
    std::string language = "en";
};

struct KitRequest {
    std::optional<GroupId> group; ///< None: a new one.
    KitChoices choices;           ///< The options that are newly chosen.
    /// Newly typed words. Without a choice they never ask and replace nothing but themselves: all
    /// else the person changed stays, and a step the person deleted stays away.
    std::map<std::string, std::string> texts;
    std::optional<std::uint32_t> seed; ///< Of the dice that made the choices.
    bool overwrite = false;            ///< Also what the person changed.
    geo::Point3d at;                   ///< A new group: where it stands.
};

struct KitOutcome {
    enum class State {
        done,
        asks,  ///< Nothing happened: it would change what the person changed (`roles`).
        failed ///< Nothing happened.
    };
    State state = State::failed;
    GroupId group;
    std::vector<std::string> roles;
};

/// Brings the group of a kit to its new choices, as one step of the history called `label`. The
/// commands join an open transaction.
KitOutcome applyKit(History& history, const Kit& kit, const KitTools& tools,
                    const KitRequest& request, CommandDescription label);

/// The roles of which `applyKit` would ask whether to replace them.
std::vector<std::string> kitConflicts(const Document& document, const Kit& kit,
                                      const KitTools& tools, const KitRequest& request);

/// The roles whose steps the person changed or deleted since the kit made them.
std::set<std::string> changedRoles(const Document& document, const FeatureRegistry& registry,
                                   const StepGroup& group);

} // namespace fission::core
