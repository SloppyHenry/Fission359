// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/core/document.h"
#include "fission/core/expression.h"
#include "fission/core/help_reason.h"
#include "fission/core/sketch_solve.h"
#include "fission/geo/field.h"
#include "fission/geo/kernel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/pattern.h"
#include "fission/geo/rotation.h"
#include "fission/geo/sketch_solver.h"

namespace fission::core {

/// What is wrong with a step. Codes and values only: the interface turns them into sentences
/// through the message catalogue (rule 5), and no raw kernel text ever reaches a person.
enum class FeatureIssueCode {
    unknownType,            ///< No feature type of that name is registered.
    parameterInvalid,       ///< A value's formula has an error; `expression` says which.
    parameterOutOfRange,    ///< Understandable, but not usable (size zero or negative).
    inputMissing,           ///< A body the step works on does not exist (any more).
    inputFailed,            ///< An earlier step it depends on has an error.
    namingContractViolated, ///< The step did not name every face it created (a bug).
    kernelRejected,         ///< The kernel could not use the input.
    kernelResultInvalid,    ///< The kernel's result failed the validity check.
    kernelFailed,           ///< The kernel could not compute it.
    cancelled,              ///< A newer change replaced this calculation.
    textGlyphsMissing,      ///< The font has no character for part of a text; `subject` lists them.
    fontNotFound,           ///< The font is not on this computer; `subject` is its name.
    fontStyleMissing,       ///< The font has no such style (bold, italic); `subject` is its name.
    combineEmpty,           ///< Combining left nothing (an overlap of bodies that do not overlap).
    combineNoOverlap,       ///< A tool does not touch the body it was to cut.
    importFileUnreadable,   ///< The embedded file is not a STEP or IGES file.
    importFileEmpty,        ///< The embedded file holds no usable solid body.
    pictureEmpty,     ///< A picture relief has no thickness anywhere: nothing is left to make.
    transitionUnsure, ///< Only a hint: at thin places a soft transition may have gaps or bridges
                      ///< that depend on how finely it is calculated.
    detailReduced,    ///< Only a hint: a free-form body is coarser than the printer could print,
                      ///< because it would need too many triangles; `numbers`: "spacing" (mm). Or a
                      ///< low-poly body needs more facets than asked for: "facets".
    inputFreeForm,    ///< The step needs exact edges and faces, but an input is a free-form (mesh)
                      ///< body.
    referenceNeedsHelp, ///< A face or edge the step points to cannot be found safely again.
    connectorsLeftOut,  ///< Only a hint: connectors of a split found no place inside the material;
                        ///< `numbers`: "missing" (how many), "diameter" (mm).
    cutterNarrow,       ///< Only a hint: the walls of a cookie cutter meet in a narrow cut of the
                        ///< outline; `numbers`: "gap", "blade" (the wall that would fit, 0: none),
                        ///< "factor" (how much larger the drawing has to be, 0: too much).
    cutterBlunt,        ///< Only a hint: the wall of a cookie cutter could not be sharpened.
};

struct FeatureIssue {
    FeatureIssueCode code = FeatureIssueCode::kernelFailed;
    std::string subject; ///< The parameter concerned, if any (for a reference: its slot).
    HelpReason helpReason = HelpReason::none; ///< For `referenceNeedsHelp`: why.
    std::size_t refIndex = 0;                 ///< For `referenceNeedsHelp`: position in the slot.
    ElementKind refKind = ElementKind::face;  ///< For `referenceNeedsHelp`: face or edge.
    FeatureId consumedBy; ///< For `referenceNeedsHelp` with reason `consumed`: the step that did.
    std::optional<ExpressionError> expression;
    /// Numbers (mm) a message can name, e.g. "maxRadius": the largest value that would work. A
    /// feature type that knows one sets it; the catalogue says what to do with it (AP-2.14).
    std::map<std::string, double> numbers;
    std::optional<geo::Point3d> where; ///< The place in 3D the message belongs to, if there is one.
    std::vector<std::string> elements; ///< Names of the faces or edges it concerns (shown red).
    std::string detail;                ///< For the log only, never shown (except "copy details").
};

/// What a feature type says about a value it takes.
struct ParamSpec {
    std::string name;
    QuantityKind kind = QuantityKind::length;
    std::string defaultExpression;
    /// Rarely changed: the properties panel keeps it behind "More" (e.g. "through").
    bool advanced = false;
};

/// A word-valued field of a step (a text, the name of a font) with its default.
struct TextFieldSpec {
    std::string name;
    std::string defaultValue;
};

/// Values of a step after formulas and named measures were worked out (mm, degrees).
using ResolvedParams = std::map<std::string, Quantity>;

/// The step as a recipe sentence, without words: the interface owns the text (rule 4) and
/// builds "Box 20 × 20 × 20 mm" from key `box` and its three values.
struct Description {
    std::string key;
    std::vector<Quantity> values;
};

enum class HandleKind { distance, radius };

/// What a handle is for, which decides how loudly it is shown: a main size of the shape (with its
/// measure band and label), a detail that refines it (a wall, an inner radius: its label shows
/// when the pointer is on it), or a rounding (a detail with the quarter-circle grip).
enum class HandleRole { size, detail, rounding };

/// A handle in the 3D view that changes one value of the step (rule 1). The handle changes the
/// value, never scales the geometry (rule 11).
struct HandleSpec {
    std::string id;
    HandleKind kind = HandleKind::distance;
    HandleRole role = HandleRole::size;
    std::string parameter;  ///< The value it changes.
    geo::Point3d origin;    ///< Where it sits (mm).
    geo::Point3d direction; ///< Unit vector along which it is dragged.
    double sign = 1.0;      ///< +1: dragging along `direction` increases the value, -1: decreases.
    /// How far the handle moves (mm) when the value grows by 1 mm. 1 for a handle on a face that
    /// grows alone; 0.5 for a face of a shape that grows to both sides around its middle (the
    /// width of a box): the face then follows the pointer when the value changes twice as much.
    double travel = 1.0;
    /// How far (mm) the handle also rises when the value grows by 1 mm. A sphere stands on its
    /// plane: as it grows, its middle rises, and a handle on its equator moves out and up at once.
    /// Dragging follows that slanted way, so the dot stays under the pointer.
    double rise = 0.0;
    /// The way it rises (unit vector): up, unless the body is turned.
    geo::Point3d riseDirection{0.0, 0.0, 1.0};
    /// The length (mm) this handle measures, along `direction` and ending at `origin`: the
    /// interface draws it as a measure band from `origin − direction × extent` to `origin`.
    double extent = 0.0;
};

/// One body a step made or changed, with the role of each of its faces.
struct FeatureOutput {
    BodyId body;
    geo::Solid solid;
    std::vector<geo::NamedFace> faces; ///< Roles, as the feature type reports them.
    /// What the step did to the names of its inputs' faces (empty for steps that do not change
    /// faces). The recompute uses it to decide whether elements were used up.
    geo::ElementHistory history = {};
    /// Set instead of `solid` for a free-form body (a mesh): exactly one of the two is filled.
    /// Free bodies have no named faces; `faces` and `history` stay empty (ADR-0015).
    geo::MeshBody mesh = {};

    bool isFree() const noexcept { return !mesh.empty(); }
};

/// What a sketch step leaves behind (ADR-0013). Curves and areas follow with the later parts of
/// AP-2.1; for now the result is the plane and the elements, as the step has them.
struct SketchResult {
    /// Where the sketch lies: a base plane, or the plane of a flat face of a body (worked out from
    /// the face every time, so it follows the body; AP-2.1b). A sketch is never put on a guessed
    /// plane (rule 6): a face that cannot be found again safely means no result at all.
    std::optional<SketchPlane> plane;
    SketchData data;
    /// The elements that can still move (ids), after solving (AP-2.2c1). Without rules and
    /// measures every element that does not follow a body edge.
    std::vector<std::string> movable;
    /// Directions the sketch can still move in; 0 = fully fixed, -1 = not worked out.
    int dof = -1;
    /// Rules and measures that contradict each other (ids "R3"), after solving (AP-2.2d). The
    /// sketch keeps its last solved points then.
    std::vector<std::string> conflicting;
    /// Rules and measures that follow from the others already (AP-2.2d): no error, a hint.
    std::vector<std::string> redundant;
    /// The solver found no solution for another reason (no contradiction named).
    bool failed = false;

    bool operator==(const SketchResult&) const = default;
};

/// A numbered place a step decided itself (a connector of a split), to be shown in the view.
struct DecidedPlace {
    int number = 0;
    geo::Point3d at;
    bool used = true; ///< False: there is nothing here, it would not fit.
};

struct FeatureResult {
    std::vector<FeatureOutput> outputs;
    /// Set by a sketch step, which makes no body.
    std::optional<SketchResult> sketch = std::nullopt;
    /// Something worth knowing that only came out while calculating, like `FeatureType::hint`.
    std::optional<FeatureIssue> hint = std::nullopt;
    std::vector<DecidedPlace> places{};
    /// Handles whose place only came out while calculating (at the edge of an outline). They are
    /// shown instead of `FeatureType::handles`.
    std::vector<HandleSpec> handles{};
};

class FeatureType;

/// The step that made an input body, for a step that has to rebuild its input differently
/// (a hole made longer, see `FeatureType::throughParams`).
struct InputStep {
    const Feature* feature = nullptr;
    const FeatureType* type = nullptr;
    ResolvedParams params; ///< As worked out.
};

/// A reference of a step as the recompute found it again in the first input body.
struct ResolvedRef {
    ElementKind kind = ElementKind::face;
    std::string element;  ///< Current name of the face or edge (may be empty for an unnamed one).
    std::uint32_t id = 0; ///< Its number in the body (as in the tessellation).
    /// For a tip (`core/docking.h`): the faces to the left and right of it; empty otherwise.
    std::vector<std::uint32_t> sides = {};

    bool operator==(const ResolvedRef&) const = default;
};

struct ExecuteInput {
    const Feature& feature;
    const ResolvedParams& params;
    /// Results for `feature.inputs`, in the same order. Their face roles are full names
    /// ("F1/box/top"), so a step can pass them on.
    const std::vector<FeatureOutput>& inputs;
    /// The steps that made `inputs`, in the same order (empty where the recompute had none).
    std::vector<InputStep> producers = {};
    /// The step's references (`Feature::refs`), resolved against the first input body: slot name
    /// to the elements found, in the order of the references. Only safely found elements are
    /// here; a step with a reference that needs help is not calculated at all.
    std::map<std::string, std::vector<ResolvedRef>> refs = {};
    /// The evaluated measures of a sketch step, by measure id (mm, degrees for angles); null for
    /// other steps or when the step has no measures. A measure's formula may use a named measure
    /// ("2 * width"), so the recompute evaluates them with the named measures of the document.
    const SketchMeasureValues* sketchMeasures = nullptr;
    /// The sketch steps calculated so far (AP-2.3), for a step that reads a sketch
    /// (`readsSketch`); null where nobody passes them.
    const std::map<FeatureId, SketchResult>* sketches = nullptr;
    /// The plane of the helper plane the step lies on (AP-2.12c, `datumRefOf`), as that step
    /// calculated it just now; null for a step without such a reference.
    const SketchPlane* datum = nullptr;
    /// How the first input body is turned (`turnOfBody`), for a step that keeps a place on it.
    geo::Angles turn = {};
};

struct ExecuteContext {
    const geo::GeometryKernel& kernel;
    CancelToken cancel; ///< Long steps look at it and give up when asked to.
    /// The files embedded in the document (a step that reads one names it in its word `asset`).
    const AssetMap* assets = nullptr;
    /// The sketch solver (a second GAL interface next to the kernel, ADR-0013 addendum 2.2a). Null
    /// where nobody solves sketches (tests, previews); a step that needs it says so.
    const geo::SketchSolver* sketchSolver = nullptr;
    const geo::MeshKernel* meshKernel = nullptr; ///< For free-form bodies; may be null.
};

/// A tip of a body (of a star), named by the faces of the step that makes it: the edge between
/// `left` and `right`, or the face `rounding` between them. Seen from outside with the body's top
/// up, `left` is the face reached first going counter-clockwise from the tip.
struct TipSpec {
    std::string left;
    std::string right;
    std::string rounding = {}; ///< Empty for a sharp tip.
};

/// A worked-out value that is only there while something is dragged (`FeatureType::draftable`).
inline constexpr std::string_view kDraftParameter = "derived.draft";

/// A kind of step (box, cylinder, later extrude, fillet ...). Feature types are plug-ins: a new
/// tool is a new type, the document and the recompute do not change (docs/03-architektur.md §3.2).
///
/// Naming contract (ADR-0003): `execute` names every face of every body it makes and passes on
/// the names of faces it keeps. The recompute checks this after each call and turns a violation
/// into an error on the step; a type that cannot keep the contract is not added.
class FeatureType {
public:
    FeatureType() = default;
    FeatureType(const FeatureType&) = delete;
    FeatureType& operator=(const FeatureType&) = delete;
    virtual ~FeatureType() = default;

    virtual std::string_view id() const = 0;
    virtual int version() const = 0;

    /// How many new bodies a new step of this type makes.
    virtual int newBodies() const { return 1; }

    /// Whether the step can work with free-form (mesh) bodies as inputs. Steps that need exact
    /// edges and faces keep the default; the recompute then reports `inputFreeForm` for them.
    virtual bool acceptsFreeBodies() const { return false; }

    /// The same for one input (by position), for a step that needs exact edges of some of them
    /// only.
    virtual bool acceptsFreeInput(std::size_t input) const {
        (void)input;
        return acceptsFreeBodies();
    }

    /// The tips of the body, tip 1 first. A part can be put on them (`core/docking.h`).
    virtual std::vector<TipSpec> tips(const ResolvedParams& params) const {
        (void)params;
        return {};
    }

    /// True for a type whose steps hold a sketch (`Feature::sketch`, ADR-0013): a new step then
    /// starts with an empty one.
    virtual bool carriesSketch() const { return false; }

    /// The sketch step this step takes its curves from (AP-2.3), named in one of the step's words
    /// (an id as text); nullopt when the step reads no sketch. The recompute passes the sketches of
    /// the earlier steps in `ExecuteInput::sketches` and puts the sketch into the cache key, so a
    /// changed sketch is calculated again.
    virtual std::optional<FeatureId> readsSketch(const Feature& feature) const {
        (void)feature;
        return std::nullopt;
    }

    /// All the sketch steps this step reads (a step that sweeps along a path of a second sketch
    /// reads two). The default is the one of `readsSketch`. `Document::dependentsOf` and the cache
    /// key of the recompute use this list.
    virtual std::vector<FeatureId> readsSketches(const Feature& feature) const {
        std::vector<FeatureId> all;
        if (const std::optional<FeatureId> one = readsSketch(feature)) {
            all.push_back(*one);
        }
        return all;
    }

    /// Which of the step's input bodies the reference `index` of `slot` points into (by position in
    /// `Feature::inputs`), or nothing when the reference is not used (any more) and so is not
    /// looked up. The default: every reference points into the first input.
    virtual std::optional<std::size_t> refInput(const Feature& feature, const std::string& slot,
                                                std::size_t index) const {
        (void)feature;
        (void)slot;
        (void)index;
        return std::size_t{0};
    }

    /// The values the step takes, with their defaults.
    virtual std::vector<ParamSpec> parameters() const = 0;

    /// The words the step takes (most steps take none), with their defaults. They are read from
    /// `Feature::texts` in `execute`.
    virtual std::vector<TextFieldSpec> texts() const { return {}; }

    /// Adds numbers the step's words and embedded files decide (the shape a word names, the
    /// proportions of a picture) to the worked-out values, for `validate`, `bodyCentre`, `handles`
    /// and `hint`, which only see values. Their names start with "derived." and never belong to
    /// the document; they are part of the memory key of the result. Cheap: asked on every run.
    virtual void addDerived(const Feature& feature, const AssetMap& assets,
                            ResolvedParams& params) const {
        (void)feature;
        (void)assets;
        (void)params;
    }

    /// The body as a distance field, for a type whose body has a formula (the basic shapes); null
    /// for all others. It is the very body `execute` makes of the same values.
    virtual geo::FieldPtr field(const ResolvedParams& params) const {
        (void)params;
        return nullptr;
    }

    /// Whether `execute` has a quicker, coarser way for the moments of a drag. It is asked for by
    /// the value `kDraftParameter`.
    virtual bool draftable() const { return false; }

    /// Something worth knowing about a step that works (never an error): shown as a quiet line in
    /// the panel, in the words of the message catalogue. The default has nothing to say.
    virtual std::optional<FeatureIssue> hint(const ResolvedParams& params) const {
        (void)params;
        return std::nullopt;
    }

    /// Checks the resolved values before the kernel is asked (cheap, no geometry).
    virtual std::optional<FeatureIssue> validate(const ResolvedParams& params) const = 0;

    /// Makes the geometry. May throw `geo::GeometryError`; the recompute turns it into an issue.
    virtual FeatureResult execute(const ExecuteInput& input,
                                  const ExecuteContext& context) const = 0;

    virtual Description describe(const ResolvedParams& params) const = 0;

    /// For a hole that goes all the way through (ADR-0011): the values of the step with the body
    /// made `reach` mm longer at both ends along its own axis, so that it leaves whatever it cuts
    /// on both sides. nullopt for a shape that does not run straight (a sphere) or when the person
    /// switched "through" off. The default is nullopt.
    virtual std::optional<ResolvedParams> throughParams(const ResolvedParams& params,
                                                        double reach) const {
        (void)params;
        (void)reach;
        return std::nullopt;
    }

    /// Like `describe`, for a step whose sentence depends on its words or inputs (a combine says
    /// how many tools it has). The default asks `describe`.
    virtual Description describeStep(const Feature& feature, const ResolvedParams& params) const {
        (void)feature;
        return describe(params);
    }

    /// True for a type whose result keeps the full names of its input faces ("F1/box/top"): the
    /// roles it reports are final and not prefixed with this step's number and type.
    virtual bool passesOnNames() const { return false; }

    /// The handles of the step, in the order they are shown. A value that can be changed from
    /// several equal places (both ends of a box, all around a cylinder) is listed once for
    /// each place, with the same `parameter`: the interface picks the one facing the viewer, so
    /// the handle is always where one expects it.
    virtual std::vector<HandleSpec> handles(const ResolvedParams& params) const = 0;

    /// The middle of the box round the body as the step makes it before it is turned (mm): the
    /// point it is turned about (ADR-0010). The default fits a body that stands on the plane z,
    /// centred on (x, y), with a value `height`; a type with another shape says so.
    virtual geo::Point3d bodyCentre(const ResolvedParams& params) const;

    /// What the step does to the body it takes in, if all it does is move and turn it (`place`).
    virtual std::optional<geo::Transform3> movement(const ResolvedParams&) const {
        return std::nullopt;
    }

    /// The turn of the body: the values `rotX`, `rotY`, `rotZ` (degrees), none for a type that
    /// has no such values.
    static geo::Angles turnOf(const ResolvedParams& params);

    /// The handles where they stand once the body is turned: `handles` turned about
    /// `bodyCentre` by `turnOf`. This is what the interface shows.
    std::vector<HandleSpec> placedHandles(const ResolvedParams& params) const;

    /// The values that are sizes of the shape (AP-1.6b2): they all grow by the same factor when
    /// the body is made larger or smaller in all directions alike, so that it keeps its form (a
    /// box with 5 mm corners at 200 % has 10 mm corners). The default is every length but the
    /// place (`x`, `y`, `z`); counts (the points of a star) and angles are no sizes.
    virtual std::vector<std::string> sizeParameters() const;
};

/// The three values of the turn (degrees, default 0), to be listed by every type that puts a
/// body in a place.
std::vector<ParamSpec> turnParameters();

/// The feature types a program knows. One per program (or per test); no global instance.
class FeatureRegistry {
public:
    /// False (and nothing added) when a type with that id is already there.
    bool add(std::unique_ptr<const FeatureType> type);
    const FeatureType* find(std::string_view id) const;
    std::vector<std::string> ids() const;

private:
    std::map<std::string, std::unique_ptr<const FeatureType>, std::less<>> types_;
};

/// A new step of this type with every value at its default and the bodies it will create.
FeatureDraft defaultDraft(const FeatureType& type);

/// The body of `step` made again for a hole that goes all the way through: `reach` mm longer at
/// both ends (see `FeatureType::throughParams`). Its faces are named as the faces of the short
/// body are ("F2/cylinder/side"), so the walls of the hole keep their names. nullopt when the
/// shape cannot be longer or the person switched "through" off.
std::optional<geo::NamedSolid> throughTool(const InputStep& step, double reach,
                                           const ExecuteContext& context);

/// The name of a face as a reference stores it: "F5/box/top".
std::string elementName(const Feature& feature, std::string_view role);

/// Checks the naming contract for a result: every face of the body has exactly one role.
std::optional<FeatureIssue> checkNamingContract(const FeatureOutput& output,
                                                const geo::SolidReport& report);

} // namespace fission::core
