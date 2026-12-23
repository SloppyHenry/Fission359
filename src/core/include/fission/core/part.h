// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/docking.h"
#include "fission/core/document.h"
#include "fission/core/history.h"

namespace fission::core {

/// Parts of the library (AP-5.3, ADR-0017): a small document with one body, and what one has to
/// know to put it into another document. Once it is in, there is no part any more: only ordinary
/// steps in a group (rule 3).

/// A text in several languages ("de", "en").
using LocalText = std::map<std::string, std::string>;
/// The text in `language`, else the English one, else any.
std::string textIn(const LocalText& text, const std::string& language);

/// A named measure of the part's document a person sees and changes in the group.
struct PartMeasure {
    std::string name;  ///< In the part's document.
    LocalText label;   ///< What it is called in the document the part is put into.
    LocalText comment; ///< One line about it.
    SliderRange range; ///< The part is valid for every value in here.
    /// On what the first value depends: "along" or "across", the size of the face or edge the part
    /// is put on; "clearance", the play the printer needs between two parts; empty = the value of
    /// the part's document.
    std::string fit;
    double fitLess = 0.0; ///< Taken off that size (mm).

    bool operator==(const PartMeasure&) const = default;
};

/// A place a part can be put on, and how it stands there.
struct PartDock {
    enum class On { face, edge, tip };
    std::vector<On> on;
    std::map<std::string, std::string> values; ///< Formulas for the values of the step `dock`.
    std::string anchor = "middle";             ///< Its word `anchor`.

    bool operator==(const PartDock&) const = default;
};

/// What happens with the body of the part where it is put on another one.
enum class PartUse { merge, subtract, separate };

struct PartInfo {
    std::string key; ///< "eyelet"
    int version = 1;
    LocalText name;
    LocalText description; ///< One sentence.
    LocalText keywords;    ///< Other words for it, separated by spaces.
    std::string author;
    std::string license; ///< SPDX identifier; empty = not told.
    PartUse use = PartUse::merge;
    std::vector<PartMeasure> measures;
    std::vector<PartDock> docks;

    bool operator==(const PartInfo&) const = default;
};

struct Part {
    PartInfo info;
    Document document;
    std::vector<std::uint8_t> previewPng;
};

/// The body the part is: the only one no other step uses. nullopt when there is not exactly one.
std::optional<BodyId> bodyOf(const Document& document);
/// Whether the part can be used: it has a name, one body, and its measures are there
/// with sensible limits.
bool partIsUsable(const Part& part);
/// How the part stands on an element of this kind; null when it does not go there.
const PartDock* dockFor(const PartInfo& info, PartDock::On on);

/// Where a part is put.
struct PartTarget {
    BodyId body;
    PersistentRef ref;  ///< A face, an edge or a tip (`findTip`).
    DockFrame frame;    ///< As it is now, for the first values.
    double along = 0.0; ///< Off the middle of the element (mm).
    double across = 0.0;
};

struct PartPlace {
    std::optional<PartTarget> target;
    geo::Point3d at;        ///< Without a target: where its origin comes to lie.
    double clearance = 0.0; ///< The play between two printed parts (mm); 0 = not known.
};

/// A part that a kit (AP-5.8) puts into its own group.
struct PartInKit {
    std::map<std::string, std::string> values; ///< Formulas for measures of the part.
    std::size_t position = 0;                  ///< Where in the recipe its steps go.
};

struct InsertedPart {
    GroupId group;
    std::vector<FeatureId> steps;
    std::vector<std::string> measures; ///< Their names now, in the order of the part's list.
    FeatureId placed;                  ///< The step `dock`, or `place` without a target.
    BodyId body;                       ///< The part, joined with the target if it is.
};

/// Puts a part into the document as one step of the history: its measures (with free names), its
/// steps with new ids and numbers, a step that puts it in its place, the combination, all in one
/// group. nullopt, and nothing changed, when it does not go there. The commands join an open
/// transaction.
std::optional<InsertedPart> insertPart(History& history, const FeatureRegistry& registry,
                                       const Part& part, const PartPlace& place,
                                       const std::string& language);

/// The same for a kit: at a place in the recipe, without a group, and on a body that a later step
/// uses already (the kit points that step at the new body). No transaction of its own.
std::optional<InsertedPart> insertPartInKit(History& history, const FeatureRegistry& registry,
                                            const Part& part, const PartPlace& place,
                                            const PartInKit& inKit, const std::string& language);

/// A name for a measure that is not in the document yet: "Width", "Width2", ...
std::string freeMeasureName(const Document& document, const std::string& wanted);
/// The same for a group: "Sign", "Sign 2", ...
std::string freeGroupName(const Document& document, const std::string& wanted);

} // namespace fission::core
