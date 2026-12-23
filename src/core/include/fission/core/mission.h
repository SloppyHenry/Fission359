// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "fission/core/condition.h"

namespace fission::core {

/// A sentence for the person in both languages. It stands in the mission file itself, so that a
/// new mission needs no change of the program (AP-5.1).
struct MissionText {
    std::string de;
    std::string en;

    bool empty() const noexcept { return de.empty() && en.empty(); }
    bool operator==(const MissionText&) const = default;
};

/// What the guide points at: an element of the interface by `objectName`, or a place on the body
/// that a step made. A step can name several; the first one that is on screen counts.
struct MissionHighlight {
    std::string item;
    std::string step; ///< "last", "chosen" or a type like "box"; empty = none.
    /// top, bottom, left, right, front, back or middle.
    std::string at = "middle";
};

/// A usual detour: while `when` holds, the guide says `text`. Nothing is ever blocked.
struct MissionDetour {
    Condition when;
    MissionText text;
};

struct MissionStep {
    MissionText title;
    MissionText text;
    std::vector<MissionHighlight> highlights;
    Condition condition;
    /// Said once the step is done ("Super, der Quader ist 50 mm breit!").
    MissionText reward;
    MissionText hint; ///< Said after `hintAfterSeconds` on this step; empty = none.
    double hintAfterSeconds = 30.0;
    std::vector<MissionDetour> detours;
    /// The state should stay: when it is gone later (an undo), the guide says so. Steps about
    /// something passing (a card is open) leave it off.
    bool stays = false;
};

/// A guided little project, read from a file (`resources/missions/<id>.json`).
struct Mission {
    std::string id;
    int number = 0; ///< The order in the overview.
    std::string icon;
    int minutes = 5;
    MissionText title;
    MissionText description;
    MissionText finished; ///< Said at the end.
    std::vector<MissionStep> steps;
};

/// Reads a mission. The error names the place ("steps[2].text.en is missing"); it is for the log
/// and the checks. Unknown keys are errors too: they are typing mistakes.
std::variant<Mission, std::string> parseMission(std::string_view json);

/// A mission that is being done: which steps are done and what the guide says now. Knows nothing
/// of the interface; whoever owns it calls `update` when something changed and now and then.
///
/// A step counts as soon as its state is there, also when it is not its turn yet. Steps that are
/// done stay done: after an undo the guide only says that something is missing.
class MissionRun {
public:
    enum class Advice { none, detour, missing, hint };

    /// Continues at `firstStep` (the ones before count as done).
    explicit MissionRun(Mission mission, std::size_t firstStep = 0);

    /// Looks at the model. `seconds` is a clock that only goes forward. `busy`: a number is being
    /// typed, so nothing is said about detours yet. True when something changed.
    /// A condition that cannot be used ends the mission, see `defect`.
    bool update(const ConditionLookup& lookup, double seconds, bool busy);

    const Mission& mission() const noexcept { return mission_; }
    /// The step to do now; the number of steps when all are done.
    std::size_t current() const noexcept { return current_; }
    std::size_t doneCount() const noexcept;
    bool done(std::size_t step) const { return done_.at(step); }
    bool finished() const noexcept { return current_ >= mission_.steps.size(); }
    /// The step whose reward is shown now: the last one that was done while looking.
    std::optional<std::size_t> rewarded() const noexcept { return rewarded_; }
    Advice advice() const noexcept { return advice_; }
    /// The sentence for `detour` and `hint`; for `missing` the title of the step that is undone.
    const MissionText& adviceText() const noexcept { return adviceText_; }
    /// Not empty: the mission is broken (a sentence for the log).
    const std::string& defect() const noexcept { return defect_; }

    /// How long a detour must last before it is mentioned: whoever is just changing a number is
    /// not interrupted.
    static constexpr double kPatienceSeconds = 1.5;

private:
    bool holds(const Condition& condition, const ConditionLookup& lookup);

    Mission mission_;
    std::vector<bool> done_;
    std::size_t current_ = 0;
    std::optional<std::size_t> rewarded_;
    Advice advice_ = Advice::none;
    MissionText adviceText_;
    std::string defect_;
    std::optional<double> stepSince_;
    /// The advice that waits for its time, and since when.
    Advice pending_ = Advice::none;
    MissionText pendingText_;
    double pendingSince_ = 0.0;
};

} // namespace fission::core
