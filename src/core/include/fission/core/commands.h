// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "fission/core/command.h"
#include "fission/core/document.h"
#include "fission/geo/sketch_solver.h"

namespace fission::core {

/// The standard commands. Each `make...` returns a command for `History::execute`.
/// Everything that changes a document goes through one of these (rule 3).

/// Adds a step (at the end, or before `position`).
class AddFeatureCommand final : public Command {
public:
    explicit AddFeatureCommand(FeatureDraft draft,
                               std::optional<std::size_t> position = std::nullopt);

    ApplyResult apply(Document& document) override;
    void revert(Document& document) override;
    CommandDescription describe() const override;

    /// The id of the new step once the command was applied.
    const std::optional<FeatureId>& result() const noexcept { return id_; }

private:
    FeatureDraft draft_;
    std::optional<std::size_t> position_;
    std::optional<FeatureId> id_;
    std::optional<RemovedFeature> taken_; // while undone
    int numberBefore_ = 0;
    int numberAfter_ = 0;
    std::string type_;
    int number_ = 0;
};

/// One body of an imported file: the step that reads it, and what the body is called and how it
/// looks (taken from the file).
struct ImportedPart {
    FeatureDraft draft;
    std::string bodyName;
    std::optional<Color> color;
};

/// Embeds a file and adds one step per body in it, as **one** step of the history (AP-2.13).
/// The steps name the embedded file in their word `asset`; the command fills that in.
/// Description key `importFile`, values `file` and `count`.
std::unique_ptr<Command> makeImportFile(std::string fileName, Bytes bytes,
                                        std::vector<ImportedPart> parts);
/// Gives a step that has a file (word `asset`) another one. The file it had leaves the project when
/// no other step uses it. Description key `replaceFile`, value `file`.
std::unique_ptr<Command> makeReplaceFile(FeatureId step, std::string fileName, Bytes bytes);

// --- sketches (ADR-0013) ------------------------------------------------------------------

/// Adds an element to the sketch of a step. Description key `addSketchElement`, values `type`,
/// `number` (of the step), `kind` ("line", ...) and `element` (the id it got, once applied).
/// Refused when the step has no sketch or the points are not usable for the kind. Undoing it gives
/// the number of the id back, so redo gives the same id.
class AddSketchElementCommand final : public Command {
public:
    AddSketchElementCommand(FeatureId step, SketchElementKind kind, std::vector<SketchPoint> points,
                            bool construction = false, std::optional<SketchLink> link = {});

    ApplyResult apply(Document& document) override;
    void revert(Document& document) override;
    CommandDescription describe() const override;

    /// The id of the new element once the command was applied.
    const std::optional<std::string>& result() const noexcept { return element_; }

private:
    FeatureId step_;
    SketchElementKind kind_;
    std::vector<SketchPoint> points_;
    bool construction_;
    std::optional<SketchLink> link_;
    std::optional<std::string> element_;
    int numberBefore_ = 0;
    CommandDescription description_;
};

/// Removes an element from the sketch of a step; its number is not given out again. Description
/// key `removeSketchElement`, values `type`, `number`, `element`.
std::unique_ptr<Command> makeRemoveSketchElement(FeatureId step, std::string element);

/// The new points of one element (all of them, in order).
struct SketchPointMove {
    std::string element;
    std::vector<SketchPoint> points;

    bool operator==(const SketchPointMove&) const = default;
};

/// Moves the points of one or more elements to new places, as one step of the history. Inside a
/// transaction, further moves of the same elements merge into it: a drag is one undo step.
/// Refused when an element does not exist or a move changes the number of points of an element
/// (only a spline takes more or fewer) or has non-finite numbers. Description key
/// `moveSketchPoints`, values `type`, `number`, `element` (the first) and `count`.
std::unique_ptr<Command> makeMoveSketchPoints(FeatureId step, std::vector<SketchPointMove> moves);

/// Turns an element into an aid ("Hilfslinie") or back. Description key `sketchConstructionOn` /
/// `sketchConstructionOff`, values `type`, `number`, `element`.
std::unique_ptr<Command> makeSetSketchConstruction(FeatureId step, std::string element,
                                                   bool construction);

/// Makes an element a plain one again (`std::nullopt`): it keeps its points and stops following
/// its edge; the reference it pointed to stays in its place but is not used any more (AP-2.1f).
/// Description key `unlinkSketchElement` (or `linkSketchElement` when a link is put back), values
/// `type`, `number`, `element`.
std::unique_ptr<Command> makeSetSketchLink(FeatureId step, std::string element,
                                           std::optional<SketchLink> link);

/// Turns the kaleidoscope mode of a sketch on, off (`mode` empty) or changes it (AP-4.9b): one
/// undo step; the derived copies need nothing else. Refused when the setting is not usable.
/// Unchanged when it is the same. Description key `setSketchKaleidoscope`, values `type`,
/// `number`, `n`, `mirror` ("true"/"false"; `n` is "0" when it is off).
std::unique_ptr<Command> makeSetSketchKaleidoscope(FeatureId step,
                                                   std::optional<SketchKaleidoscope> mode);

/// Adds a rule to the sketch of a step and solves the sketch again (AP-2.2b). The solver must
/// outlive the command (only a pointer to it is stored). Refused when the kind word is unknown
/// or a reference does not exist. Description key `addSketchRule`, values `type`, `number`,
/// `rule`.
std::unique_ptr<Command> makeAddSketchRule(FeatureId step, std::string kind,
                                           std::vector<std::string> elements,
                                           const geo::SketchSolver& solver);

/// Adds a measure to the sketch of a step and solves the sketch again (AP-2.2b); `expression`
/// is the value as typed, `evaluated` its value now. The solver must outlive the command.
/// Refused when the kind word is unknown or a reference does not exist. Description key
/// `addSketchMeasure`, values `type`, `number`, `measure`, `value`.
std::unique_ptr<Command> makeAddSketchMeasure(FeatureId step, std::string kind,
                                              std::vector<std::string> elements,
                                              std::string expression, double evaluated,
                                              const geo::SketchSolver& solver);

/// Changes the value of a measure of the sketch and solves again (AP-2.2b). The solver must
/// outlive the command. Refused when no measure has that id. Description key `setSketchMeasure`,
/// values `type`, `number`, `id`, `value`.
std::unique_ptr<Command> makeSetSketchMeasure(FeatureId step, std::string measureId,
                                              std::string expression, double evaluated,
                                              const geo::SketchSolver& solver);

/// Removes a rule or a measure from the sketch of a step (no solving, the coordinates stay).
/// Refused when neither has that id. Description key `removeSketchConstraint`, values `type`,
/// `number`, `id`.
std::unique_ptr<Command> makeRemoveSketchConstraint(FeatureId step, std::string id);

/// Removes a step and the bodies it made.
std::unique_ptr<Command> makeRemoveFeature(FeatureId id);

/// Moves a step to `newIndex` (its index after the move); undo moves it back.
std::unique_ptr<Command> makeMoveFeature(FeatureId id, std::size_t newIndex);

/// Sets a value of a step (a number or a formula).
std::unique_ptr<Command> makeSetFeatureValue(FeatureId id, std::string name,
                                             std::string expression);
/// The same, also for a step from a file that is older than the value `name`: until now it counted
/// as `standard`. The caller knows that this kind of step has such a value.
std::unique_ptr<Command> makeSetFeatureValueOr(FeatureId id, std::string name,
                                               std::string expression, Value standard);
/// Sets a word-valued field of a step (the text of a lettering, the name of its font).
std::unique_ptr<Command> makeSetFeatureText(FeatureId id, std::string name, std::string text);
/// The same, also for a step from a file that is older than the text `name`: until now it counted
/// as `standard`. The caller knows that this kind of step has such a text.
std::unique_ptr<Command> makeSetFeatureTextOr(FeatureId id, std::string name, std::string text,
                                              std::string standard);
/// Replaces the bodies a step works on (a combine step gets another tool).
std::unique_ptr<Command> makeSetFeatureInputs(FeatureId id, std::vector<BodyId> inputs);
/// Points the references of slot `slot` of a step at other elements (the person picked again).
std::unique_ptr<Command> makeSetFeatureRefs(FeatureId id, std::string slot,
                                            std::vector<PersistentRef> refs);
std::unique_ptr<Command> makeSetFeatureLabel(FeatureId id, std::string label);
/// Switches a step off or on ("ausblenden").
std::unique_ptr<Command> makeSetFeatureSuppressed(FeatureId id, bool suppressed);

/// Pulls the time marker back to `count` steps (nullopt: all of them count, "jetzt" at the end).
std::unique_ptr<Command> makeSetRollback(std::optional<std::size_t> count);

std::unique_ptr<Command> makeSetBodyName(BodyId id, std::string name);
std::unique_ptr<Command> makeSetBodyColor(BodyId id, Color color);
/// Colours one face of a body, or (`std::nullopt`) takes its colour off (AP-3.4a). Key
/// "colorFace".
std::unique_ptr<Command> makeSetFaceColor(BodyId id, std::string face, std::optional<Color> color);
std::unique_ptr<Command> makeSetBodyVisible(BodyId id, bool visible);
/// Marks a body as a hole ("Als Loch") or takes the mark away.
std::unique_ptr<Command> makeSetBodyHole(BodyId id, bool hole);

/// Sets the bodies a hole must not cut (the choices of the label "cuts out: ...").
std::unique_ptr<Command> makeSetBodyCutExceptions(BodyId id, std::vector<BodyId> exceptions);

/// Puts `version`, an earlier saved state, in place of the whole document (AP-5.7a); undo brings
/// everything back. `current` are the settings the document has now (the interface keeps the
/// palette outside of the document, so they are handed in for the way back). Description key
/// `restoreVersion`, value `saved`: when that version was saved.
std::unique_ptr<Command> makeRestoreVersion(Document version, DocumentSettings current,
                                            std::string saved);

// Groups of steps (ADR-0017). They never change a result.
/// Puts steps together under a name. Description key `addGroup`, value `name`.
std::unique_ptr<Command> makeAddGroup(std::string name, std::vector<FeatureId> steps,
                                      std::string part = {}, int partVersion = 0);
/// Takes the group away and leaves its steps. Description key `removeGroup`.
std::unique_ptr<Command> makeRemoveGroup(GroupId id);
/// Description key `nameGroup`, values `name` and `value`.
std::unique_ptr<Command> makeSetGroupName(GroupId id, std::string name);

/// Puts `group` in the place of the one with its id, or adds it (a kit writes its state).
/// Description key `setGroup`.
std::unique_ptr<Command> makeSetGroup(StepGroup group);

/// Embeds a file under a name that is still free (`Document::putAsset`); refused when it is taken
/// by another one. Description key `addAsset`.
std::unique_ptr<Command> makeAddAsset(std::string name, std::shared_ptr<const Bytes> content);

// Named measures
std::unique_ptr<Command> makeAddParameter(Parameter parameter);
std::unique_ptr<Command> makeRemoveParameter(std::string name);
std::unique_ptr<Command> makeSetParameterExpression(std::string name, std::string expression);
std::unique_ptr<Command> makeRenameParameter(std::string name, std::string newName);
/// Renames a measure **and** every formula of steps and other measures that uses it, as one step
/// of the history (AP-2.9). Refused when the new name is not a valid name or another measure has
/// it already. Description key `renameMeasure`.
std::unique_ptr<Command> makeRenameMeasureEverywhere(std::string name, std::string newName);
/// Changes the comment of a measure. Description key `setMeasureComment`.
std::unique_ptr<Command> makeSetParameterComment(std::string name, std::string comment);
/// Sets (or, with nothing, takes away) the slider range of a measure. Description key
/// `setMeasureSlider`.
std::unique_ptr<Command> makeSetParameterSlider(std::string name,
                                                std::optional<SliderRange> slider);

// Variants: sets of values for the named measures (AP-5.7b), see `Document::addVariant` and the
// functions after it. Each is one step of the history. Description keys `addVariant`,
// `renameVariant`, `removeVariant`, `activateVariant`; value `name`, for renaming also `value`.
std::unique_ptr<Command> makeAddVariant(std::string name, std::string firstName = {});
std::unique_ptr<Command> makeRenameVariant(std::size_t index, std::string name);
std::unique_ptr<Command> makeRemoveVariant(std::size_t index);
std::unique_ptr<Command> makeActivateVariant(std::size_t index);

} // namespace fission::core
