// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "fission/core/expression.h"
#include "fission/core/id.h"
#include "fission/core/measures.h"
#include "fission/core/persistent_ref.h"
#include "fission/core/sketch.h"

namespace fission::core {

using Bytes = std::vector<std::uint8_t>;

/// Files embedded in the project (an imported STEP file, later fonts and images), by name. The
/// content never changes under a name; copies of a document share it.
using AssetMap = std::map<std::string, std::shared_ptr<const Bytes>>;

/// A number as the person typed it. The calculated value is not stored here: it is the result
/// of a recompute and depends on the named measures at that moment.
struct Value {
    std::string expression;
    QuantityKind kind = QuantityKind::length;

    bool operator==(const Value&) const = default;
};

/// The range of the slider that turns a model into a configurator (AP-2.9).
struct SliderRange {
    double min = 0.0;
    double max = 100.0;
    double step = 1.0;

    /// min < max, step > 0, all finite.
    bool valid() const;
    bool operator==(const SliderRange&) const = default;
};

/// A named measure (benanntes Maß).
struct Parameter {
    std::string name;
    std::string expression;
    QuantityKind kind = QuantityKind::length;
    std::string comment;
    /// Set when the measure is a slider in the configurator view.
    std::optional<SliderRange> slider = std::nullopt;

    bool operator==(const Parameter&) const = default;
};

/// One set of values for the named measures ("Klein", "Groß"; AP-5.7b): the same model in
/// another size. Names, kinds, comments and sliders of the measures are the same in all variants.
struct Variant {
    std::string name;
    /// The formulas, one per measure in the order of the measures. Empty for the active variant:
    /// its formulas are those of the measures themselves, so there is only one truth.
    std::vector<std::string> expressions;

    bool operator==(const Variant&) const = default;
};

/// All variants with everything switching between them changes (commands undo with it).
struct VariantSet {
    std::vector<Variant> variants;
    std::optional<std::size_t> active;    ///< Set exactly when there are variants.
    std::vector<std::string> expressions; ///< The formulas of the measures now.

    bool operator==(const VariantSet&) const = default;
};

/// True when the variants fit `measures` measures: names set and all different, one of them active
/// and without formulas of its own, the others with one formula per measure.
bool variantsFit(const std::vector<Variant>& variants, std::optional<std::size_t> active,
                 std::size_t measures);

/// One step of the recipe. Everything a step does is described by its type and its values;
/// nothing is hidden in geometry (rule 3: everything stays changeable).
struct Feature {
    FeatureId id;
    int number = 0;      ///< "F5": counted up per document, never used twice (ADR-0003).
    std::string type;    ///< "box", "cylinder", ...
    int typeVersion = 1; ///< For migrations of one feature type.
    std::string label;   ///< Optional name given by the person.
    std::map<std::string, Value> params;
    std::map<std::string, std::string> texts; ///< Words the person typed (not formulas).
    std::map<std::string, std::vector<PersistentRef>> refs;
    std::vector<BodyId> inputs;  ///< Bodies this step works on (made by earlier steps).
    std::vector<BodyId> outputs; ///< Bodies this step creates or changes.
    bool suppressed = false;
    /// The elements of a sketch step (type `sketch`, ADR-0013); other steps have none.
    std::optional<SketchData> sketch;

    bool operator==(const Feature&) const = default;
};

enum class BodyKind { precise, free };

struct Color {
    std::uint8_t red = 233;
    std::uint8_t green = 234;
    std::uint8_t blue = 236;

    bool operator==(const Color&) const = default;
};

/// The colour of one face of a body (AP-3.4a). The face is named by its name (`ElementNames`),
/// not by its number, so the colour stays on the face when the body changes.
struct FaceColor {
    std::string face;
    Color color;

    bool operator==(const FaceColor&) const = default;
};

/// What is left of the steps: a body the person sees, names and colours. Its geometry is a
/// result of the recompute, not part of the document.
struct Body {
    BodyId id;
    std::string name; ///< Empty = the interface shows a default name for the type.
    Color color;
    bool visible = true;
    /// Marked "as hole" (Als Loch): the body is a tool that cuts out of the bodies it touches
    /// instead of being part. Shown as a ghost; the cutting itself arrives with AP-1.7.
    bool hole = false;
    BodyKind kind = BodyKind::precise;
    FeatureId createdBy;
    /// Colours of single faces that differ from `color`, one entry per face, sorted by face name.
    std::vector<FaceColor> faceColors;
    /// Bodies this hole must not cut although it touches them (the person took them off the label
    /// "cuts out: ..."). Named by the body they were when the hole met them, see `reconcileCuts`.
    std::vector<BodyId> cutExceptions;

    bool operator==(const Body&) const = default;
};

/// What the filament of a palette entry is made of (AP-5.5). It decides how bodies and faces of
/// that colour look in the view, and is told to the slicer; the shape never depends on it.
enum class FilamentMaterial { plaMatte, silk, petg, clear, marble, wood };

/// The word of a material in the file and between the layers: "plaMatte", "silk", ...
const char* materialKey(FilamentMaterial material) noexcept;
/// The material of a word; nothing for an unknown one.
std::optional<FilamentMaterial> materialFromKey(std::string_view key) noexcept;

/// One swatch of the project's colour palette that differs from the built-in filament colours,
/// or an own colour the person added. An empty list means "the built-in palette, unchanged".
struct PaletteEntry {
    std::string key; ///< "black" ... for a filament colour, "custom" for an own one.
    Color color;
    bool custom = false;
    std::string name{}; ///< What the person calls the filament ("Red PLA"); empty = not named.
    FilamentMaterial material = FilamentMaterial::plaMatte;

    bool operator==(const PaletteEntry&) const = default;
};

struct DocumentSettings {
    /// What a bare number in a length field means: 1.0 for millimetres, 25.4 for inches.
    double defaultUnitMillimetres = 1.0;
    /// The project's palette (AP-1.8). Empty = built-in. Edits are no commands (no undo) but are
    /// saved with the file.
    std::vector<PaletteEntry> palette;
    /// Id of the printer profile the document was built for (AP-3.1); empty = none chosen. Only
    /// the id is saved, the values always come from the profile.
    std::string printerId;

    bool operator==(const DocumentSettings&) const = default;
};

/// The step type that puts a part on another body (ADR-0017, `core/docking.h`). Its second input is
/// the body it is put on, which it only looks at.
inline constexpr std::string_view kDockType = "dock";

/// What a kit made in the recipe for one of its roles ("background"), see `KitState`.
struct KitRole {
    std::string role;
    std::string what; ///< The type of the step ("box") or "part:" and the building block.
    std::vector<FeatureId> steps; ///< In the order of the recipe; the person may have deleted some.
    /// Every value as the kit left it, by which one sees what the person changed since. The
    /// measures of the kit are written as "kit_" and their key in here.
    std::map<std::string, std::string> made;
    /// For a building block: its measures by what they are called in the document.
    std::map<std::string, std::string> measures;

    bool operator==(const KitRole&) const = default;
};

/// What a kit (ADR-0018, `core/kit.h`) remembers in its group, to be opened again.
struct KitState {
    std::string kit; ///< "nameSign"
    int version = 1;
    std::uint32_t seed = 0;                      ///< Of the last throw of the dice; 0 = none.
    std::map<std::string, std::string> choices;  ///< The option chosen of every choice.
    std::map<std::string, std::string> texts;    ///< What the person typed.
    std::map<std::string, std::string> measures; ///< What its measures are called in the document.
    std::vector<KitRole> roles;

    bool operator==(const KitState&) const = default;
};

/// Several steps of the recipe under one name (ADR-0017): "screw holes". A group only puts the
/// recipe in order; it never changes what is calculated, and every step in it stays an ordinary
/// step.
struct StepGroup {
    GroupId id;
    std::string name;
    std::vector<FeatureId> steps; ///< Never empty; a step is in one group at most.
    /// The part of the library the group came from ("eyelet") and its version; empty and 0 for a
    /// group a person made.
    std::string part;
    int partVersion = 0;
    std::optional<KitState> kit = std::nullopt; ///< Set for a group a kit made.

    bool operator==(const StepGroup&) const = default;
};

/// Everything a saved file holds, to build a document from (`Document::fromParts`).
struct DocumentParts {
    std::string title;
    DocumentSettings settings;
    std::vector<Parameter> parameters;
    std::vector<Variant> variants;
    std::optional<std::size_t> activeVariant;
    std::vector<Feature> features;
    std::vector<Body> bodies;
    std::vector<StepGroup> groups;
    int lastFeatureNumber = 0;
    std::optional<std::size_t> rollback;
    AssetMap assets;
};

/// True when the groups fit the recipe: ids all different, steps that exist, none in two groups, no
/// group empty.
bool groupsFit(const std::vector<StepGroup>& groups, const std::vector<Feature>& features);

/// A new step, before the document gave it an id and a number.
struct FeatureDraft {
    std::string type;
    int typeVersion = 1;
    std::string label;
    std::map<std::string, Value> params;
    std::map<std::string, std::string> texts;
    std::map<std::string, std::vector<PersistentRef>> refs;
    std::vector<BodyId> inputs;
    int newBodies = 0;                ///< How many new bodies the step creates.
    std::optional<SketchData> sketch; ///< For a `sketch` step.
};

/// A sketch element taken out, with the place it had (undo of removing it).
struct RemovedSketchElement {
    SketchElement element;
    std::size_t index = 0;
};

/// A step taken out of the recipe, with everything needed to put it back exactly where it was
/// (same id, same number, same place, same bodies at the same places). Commands use this to
/// undo and redo adding and removing steps.
struct RemovedFeature {
    Feature feature;
    std::size_t index = 0;
    std::vector<std::pair<std::size_t, Body>> bodies; ///< Ascending by index.
    bool movedMarker = false; ///< taking it out moved the time marker one step back
    /// The groups as they were, when the step was in one.
    std::optional<std::vector<StepGroup>> groups;
};

/// The document: named measures, the recipe (features in order) and the bodies it makes.
///
/// A plain value: copies are independent, so the recompute works on a snapshot while the
/// interface goes on editing. There is no global state; any number of documents can be open.
/// The interface changes a document only through commands (AP-1.2, `History`); the member
/// functions that change it are what those commands call.
class Document {
public:
    Document() = default;
    /// Deterministic ids (tests).
    explicit Document(std::uint64_t idSeed) : ids_(idSeed) {}

    /// Builds a document from loaded content. Ids, numbers and the order stay exactly as given
    /// (references and names like "F5/..." depend on it); no new ids are made. The caller checks
    /// that the parts agree with each other (see `fromJson`).
    static Document fromParts(DocumentParts parts);

    std::string title;
    const DocumentSettings& settings() const noexcept { return settings_; }
    void setSettings(const DocumentSettings& settings);

    /// Increases with every change; lets others see "did it change since I looked".
    std::uint64_t revision() const noexcept { return revision_; }

    /// Makes the revision at least `floor`. A document that replaces another (a file was
    /// opened) continues after the old one's revisions, so that calculation results of the old
    /// one are never taken for newer ones.
    void raiseRevisionTo(std::uint64_t floor) noexcept { revision_ = std::max(revision_, floor); }

    /// True when both documents hold the same content (title, settings, measures, variants,
    /// recipe, bodies).
    /// Revision and id generator state are not content. Used to prove that undo restores a state.
    bool sameContentAs(const Document& other) const;

    // --- named measures -----------------------------------------------------------------
    const std::vector<Parameter>& parameters() const noexcept { return parameters_; }
    const Parameter* findParameter(std::string_view name) const;
    /// Adds a measure at the end. Mistakes (repeated name, broken formula) are not refused:
    /// they show up as errors on the measure so that nothing a person typed is lost.
    void addParameter(Parameter parameter);
    bool setParameterExpression(std::string_view name, std::string expression);
    bool renameParameter(std::string_view name, std::string newName);
    bool removeParameter(std::string_view name);
    /// Position of a measure in the list, or nullopt.
    std::optional<std::size_t> indexOfParameter(std::string_view name) const;
    /// Removes the measure at a position (exact, even when names repeat).
    bool removeParameterAt(std::size_t index);
    /// Renames the measure at a position (exact, even when names repeat).
    bool setParameterNameAt(std::size_t index, std::string newName);
    /// Puts a measure back at a given place (undo of removing it). `inVariants` are its formulas in
    /// the variants (`variantExpressionsAt`); without them every variant gets the same formula.
    void insertParameter(std::size_t index, Parameter parameter,
                         const std::vector<std::string>& inVariants = {});
    std::vector<MeasureDefinition> measureDefinitions() const;
    /// Changes the comment of the measure at a position.
    bool setParameterCommentAt(std::size_t index, std::string comment);
    /// Sets or takes away the slider of the measure at a position.
    bool setParameterSliderAt(std::size_t index, std::optional<SliderRange> slider);
    /// The steps (by number in the recipe, 0-based) and the other measures (by position) whose
    /// formulas use the measure `name`.
    struct MeasureUse {
        std::vector<std::size_t> steps;
        std::vector<std::size_t> measures;
        /// The variants that are not active and use it in a formula of theirs.
        std::vector<std::size_t> variants;
    };
    MeasureUse usesOfParameter(std::string_view name) const;
    /// Rewrites every formula of steps and measures that uses `oldName` to use `newName`; returns
    /// what was rewritten, to undo it with `restoreFormulas`.
    struct FormulaEdit {
        bool inMeasure = false;
        std::size_t index = 0; ///< Position of the step or of the measure.
        std::string field;     ///< The value of a step.
        std::string before;
        /// Set for a formula of a variant that is not active.
        std::optional<std::size_t> variant = std::nullopt;
    };
    std::vector<FormulaEdit> renameInFormulas(std::string_view oldName, std::string_view newName);
    void restoreFormulas(const std::vector<FormulaEdit>& edits);

    // --- variants (AP-5.7b) ----------------------------------------------------------------
    // Sets of values for the named measures. `parameters()` always shows the active one; what
    // adds, removes or renames a measure does so in every variant.
    const std::vector<Variant>& variants() const noexcept { return variants_; }
    /// Set exactly when there are variants.
    std::optional<std::size_t> activeVariant() const noexcept { return activeVariant_; }
    /// Position of a variant by name (case and umlauts do not matter), or nullopt.
    std::optional<std::size_t> indexOfVariant(std::string_view name) const;
    /// The measures as they are in one variant, to work out its values.
    std::vector<MeasureDefinition> measureDefinitions(std::size_t variant) const;
    /// The formulas of one measure in the variants (empty text for the active one).
    std::vector<std::string> variantExpressionsAt(std::size_t parameter) const;
    /// Adds a variant with the values of now and makes it the active one. The first one needs a
    /// name for the state so far too (`firstName`), which becomes a variant of its own: nothing
    /// is lost. False when a name is empty or taken.
    bool addVariant(std::string name, std::string firstName = {});
    bool renameVariant(std::size_t index, std::string name);
    /// Removes a variant. For the active one the next one (or the one before) becomes active; the
    /// last one leaves its values to the measures.
    bool removeVariant(std::size_t index);
    /// Puts the values of a variant into the measures and keeps the present ones in theirs.
    bool activateVariant(std::size_t index);
    VariantSet variantSet() const;
    /// Puts everything back (undo). False when it does not fit the measures.
    bool setVariantSet(VariantSet set);

    // --- recipe --------------------------------------------------------------------------
    const std::vector<Feature>& features() const noexcept { return features_; }
    const Feature* findFeature(const FeatureId& id) const;
    /// Index in the recipe, or nullopt.
    std::optional<std::size_t> indexOf(const FeatureId& id) const;

    /// Inserts a step (at the end, or before `position`). The new bodies it creates get ids.
    /// Refused (nullopt) when an input body does not exist or is made only by a later step.
    std::optional<FeatureId> addFeature(FeatureDraft draft,
                                        std::optional<std::size_t> position = std::nullopt);
    /// Removes the step and the bodies it created. Steps that used them stay and report a
    /// missing input; `dependentsOf` tells beforehand who that will be.
    bool removeFeature(const FeatureId& id);
    /// The steps that need the step `id`: they work on a body it created, or they read a sketch
    /// it is (its word `sketch`), directly or through the steps in between.
    std::vector<FeatureId> dependentsOf(const FeatureId& id) const;
    /// Like `removeFeature`, but hands back what is needed to restore the step exactly.
    std::optional<RemovedFeature> takeFeature(const FeatureId& id);
    /// Puts a step taken out with `takeFeature` back where it was.
    void restoreFeature(RemovedFeature removed);
    /// Moves a step to `newIndex` (its index after the move). Refused (false) when the step does
    /// not exist, newIndex >= number of steps, or the new order breaks a dependency: every input
    /// body of a step must be made by an earlier step (see addFeature), and every reference of a
    /// step to another step must point to an earlier step.
    bool moveFeature(const FeatureId& id, std::size_t newIndex);
    /// The number the last new step got. Commands set it back on undo so that numbers stay
    /// gapless in what the person sees; removing a step alone never frees its number.
    int lastFeatureNumber() const noexcept { return lastFeatureNumber_; }
    void setLastFeatureNumber(int number) noexcept { lastFeatureNumber_ = number; }

    bool setFeatureValue(const FeatureId& id, std::string_view name, std::string expression);
    /// The same for a value the step may not have yet: a file from before it existed lacks it.
    bool addFeatureValue(const FeatureId& id, std::string_view name, Value value);
    /// Sets a text of a step; false when the step has no text of that name.
    bool setFeatureText(const FeatureId& id, std::string_view name, std::string text);
    /// The same for a text the step may not have yet: a file from before the text existed lacks it.
    bool addFeatureText(const FeatureId& id, std::string_view name, std::string text);
    bool setFeatureLabel(const FeatureId& id, std::string label);
    /// Replaces the bodies a step works on. Refused (false) when one does not exist or is made by
    /// this step or a later one.
    bool setFeatureInputs(const FeatureId& id, std::vector<BodyId> inputs);
    /// The step that uses the body as an input, which is then "consumed": it is part of that
    /// step's result and not a body of its own any more (ADR-0011). Steps that are switched off
    /// consume nothing, and a combine with the word `keepTools` = `yes` only uses its tools (all
    /// inputs but the first): they stay bodies of their own. A step that docks a part only looks at
    /// the body it docks to (ADR-0017). A sketch step reads a face of a body
    /// (ADR-0013, AP-2.1b) and consumes nothing. nullopt when no step uses it.
    std::optional<FeatureId> consumerOf(const BodyId& id) const;
    bool setFeatureSuppressed(const FeatureId& id, bool suppressed);
    bool setFeatureRefs(const FeatureId& id, std::string_view name,
                        std::vector<PersistentRef> refs);

    // --- sketches (ADR-0013) -----------------------------------------------------------------
    // These change the sketch of a `sketch` step; the commands call them. They return false (or
    // nothing) when the step does not exist or has no sketch, the element does not exist, or the
    // points are not usable (wrong number, not finite numbers).
    /// Adds an element at the end and returns the id it got (the kind's counter counts up).
    std::optional<std::string> addSketchElement(const FeatureId& id, SketchElementKind kind,
                                                std::vector<SketchPoint> points,
                                                bool construction = false,
                                                std::optional<SketchLink> link = std::nullopt);
    /// Takes an element out. Its number stays used (the counter is not touched).
    std::optional<RemovedSketchElement> takeSketchElement(const FeatureId& id,
                                                          std::string_view elementId);
    bool restoreSketchElement(const FeatureId& id, RemovedSketchElement removed);
    /// Sets the counter of a kind of id (undo of adding an element gives its number back).
    bool setSketchLastNumber(const FeatureId& id, SketchElementKind kind, int number);
    /// Replaces the points of an element (same number of points unless the element is a spline).
    bool setSketchPoints(const FeatureId& id, std::string_view elementId,
                         std::vector<SketchPoint> points);
    bool setSketchConstruction(const FeatureId& id, std::string_view elementId, bool construction);
    /// Sets or clears the link of an element to an edge of a body (AP-2.1f).
    bool setSketchLink(const FeatureId& id, std::string_view elementId,
                       std::optional<SketchLink> link);
    /// Replaces the whole sketch of a sketch step (rules, measures, coordinates); used by the
    /// commands that solve the sketch. False when the step has no sketch or `sketch` is not
    /// consistent().
    bool setSketchData(const FeatureId& id, SketchData sketch);

    // --- the time marker ("jetzt", AP-1.9) -------------------------------------------------
    /// How many steps of the recipe count, or nullopt for all of them. The steps after the
    /// marker are not calculated: the model shows an earlier state, and a new step is put in at
    /// the marker (it moves on behind it). Adding and taking out steps keeps it in its place.
    std::optional<std::size_t> rollback() const noexcept;
    /// Moves the marker; `count` at or beyond the end of the recipe means "all".
    bool setRollback(std::optional<std::size_t> count);

    // --- groups of steps (ADR-0017) ---------------------------------------------------------
    const std::vector<StepGroup>& groups() const noexcept { return groups_; }
    const StepGroup* findGroup(const GroupId& id) const;
    /// The group a step is in; null when it is in none.
    const StepGroup* groupOf(const FeatureId& step) const;
    /// Puts steps together. nullopt when there are none, one does not exist or one is in a group
    /// already. Taking out the last step of a group takes the group away too.
    std::optional<GroupId> addGroup(std::string name, std::vector<FeatureId> steps,
                                    std::string part = {}, int partVersion = 0);
    /// Replaces all groups (undo). False when they do not fit the recipe.
    bool setGroups(std::vector<StepGroup> groups);
    bool setGroupName(const GroupId& id, std::string name);

    // --- embedded files ------------------------------------------------------------------
    const AssetMap& assets() const noexcept { return assets_; }
    /// Embeds a file and returns the name it got: `preferredName` made safe (a plain file name),
    /// and numbered ("part-2.step") when the name is taken.
    std::string addAsset(std::string preferredName, Bytes bytes);
    /// Puts a file back under exactly this name (undo and redo, opening a file). False when the
    /// name is taken by other content.
    bool putAsset(const std::string& name, std::shared_ptr<const Bytes> content);
    bool removeAsset(const std::string& name);
    /// The files some step still names (`texts["asset"]`); the others are not saved.
    std::vector<std::string> usedAssetNames() const;

    // --- bodies --------------------------------------------------------------------------
    const std::vector<Body>& bodies() const noexcept { return bodies_; }
    const Body* findBody(const BodyId& id) const;
    bool setBodyName(const BodyId& id, std::string name);
    bool setBodyColor(const BodyId& id, Color color);
    /// Colours one face of a body (AP-3.4a); `std::nullopt` takes the colour off again (the face
    /// has the colour of the body). False when the body or the face name is not there.
    bool setFaceColor(const BodyId& id, const std::string& face, std::optional<Color> color);
    bool setBodyVisible(const BodyId& id, bool visible);
    bool setBodyHole(const BodyId& id, bool hole);
    bool setBodyCutExceptions(const BodyId& id, std::vector<BodyId> exceptions);

private:
    Feature* mutableFeature(const FeatureId& id);
    Body* mutableBody(const BodyId& id);
    /// True when every step of `order` only uses what earlier steps of `order` made: its input
    /// bodies (by their maker) and its references to other steps ("F<n>/...") point to steps
    /// before it.
    bool orderIsValid(const std::vector<Feature>& order) const;
    void touch() noexcept { ++revision_; }

    DocumentSettings settings_;
    std::vector<Parameter> parameters_;
    std::vector<Variant> variants_;
    std::optional<std::size_t> activeVariant_;
    std::vector<Feature> features_;
    std::vector<Body> bodies_;
    std::vector<StepGroup> groups_;
    int lastFeatureNumber_ = 0;
    std::optional<std::size_t> rollback_;
    AssetMap assets_;
    std::uint64_t revision_ = 0;
    IdSource ids_;
};

} // namespace fission::core
