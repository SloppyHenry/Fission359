// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/command.h"
#include "fission/core/docking.h"
#include "fission/core/document.h"
#include "fission/core/element_names.h"
#include "fission/core/expression.h"
#include "fission/core/feature_type.h"
#include "fission/core/generator.h"
#include "fission/core/history.h"
#include "fission/core/kit.h"
#include "fission/core/part.h"
#include "fission/core/recompute.h"
#include "fission/core/shown_place.h"
#include "fission/features/print_cuts.h"
#include "fission/features/surface_lettering.h"
#include "fission/geo/kernel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/seat.h"
#include "fission/geo/sketch_solver.h"
#include "fission/render/scene.h"
#include "fission/services/printer_profiles.h"
#include "fission/ui/clipboard_payload.h"
#include "fission/ui/export_net.h"

namespace fission::interaction {
struct SketchEdit;
}

namespace fission::ui {

class ShownMeshes;

class Numbers;

/// Connects the document of the core to the interface (QML): the recipe as sentences-in-waiting,
/// the bodies, the values of the chosen step and the scene for the 3D view.
///
/// The core calculates in a worker thread; this object receives the results on the interface
/// thread. It hands QML numbers and codes, never finished sentences: the texts (German and
/// English) are composed in QML with qsTr (rule 4).
///
/// Every change the interface makes is a command in the history (AP-1.2): the model holds a
/// `core::History`, so the document can only be looked at from outside. Undo, redo and the list
/// of recent actions are offered here; the sentences for the list are composed in QML.
class DocumentModel : public QObject {
    Q_OBJECT
    /// [{ index, type, state, values: [number], problem: { code, subject, field, detail } }]
    /// `state` is ok | warning | fails | off | pending.
    Q_PROPERTY(QVariantList recipe READ recipe NOTIFY recipeChanged)
    /// The named measures: [{ index, name, expression, comment, kind (length | angle | plain),
    /// unit ("mm" | "°" | ""), valid, value, error: { code, subject, path }, usedIn: [step index],
    /// usedInNumbers: [step number], usedByMeasures: [name], slider: { min, max, step } }].
    Q_PROPERTY(QVariantList measures READ measures NOTIFY measuresChanged)
    /// The variants, sets of values for the measures (AP-5.7b): [{ index, name, active,
    /// problems: [{ measure, code, subject, path }] }]. The problems are worked out for every
    /// variant, also for those that are not active.
    Q_PROPERTY(QVariantList variants READ variants NOTIFY variantsChanged)
    /// [{ index, type, number, name, color, visible, hole }]; `name` is empty unless the person
    /// named it. `hole` is true for a body marked "As hole".
    Q_PROPERTY(QVariantList bodies READ bodies NOTIFY bodiesChanged)
    /// The time marker "now": how many steps of the recipe count, -1 when all of them do. The
    /// steps behind it are not calculated, what they make is not shown.
    Q_PROPERTY(int marker READ marker NOTIFY recipeChanged)
    /// There is a lithophane: the view can be held "against the light" (AP-4.6c).
    Q_PROPERTY(bool hasLithophane READ hasLithophane NOTIFY recipeChanged)
    /// The colours on offer for bodies: [{ key, nameKey, color, custom }] (`nameKey`: the plain
    /// word for the colour now). The filament colours of the program, as adjusted for this project,
    /// then the person's own colours. A setting of the project for this session, not a step of the
    /// history; a new project starts with the defaults.
    Q_PROPERTY(QVariantList palette READ palette NOTIFY paletteChanged)
    /// Index in the recipe of the step whose values are shown, or -1.
    Q_PROPERTY(int currentStep READ currentStep NOTIFY currentStepChanged)
    /// Values of the current step: [{ name, group, expression, value, kind, error }].
    /// `expression` is empty when the value was typed as a plain number.
    Q_PROPERTY(QVariantList stepValues READ stepValues NOTIFY stepValuesChanged)
    /// Words of the current step (text, font): [{ name, value, kind }], `kind` is text | font.
    Q_PROPERTY(QVariantList stepTexts READ stepTexts NOTIFY stepValuesChanged)
    /// The handles of the current step in the world (mm): [{ parameter, kind, role, x, y, z, dx,
    /// dy, dz, sign, travel, rise, extent, value }]. `kind` is distance | radius, `role` is size |
    /// detail | rounding. Empty when the step has none or failed.
    Q_PROPERTY(QVariantList stepHandles READ stepHandles NOTIFY stepValuesChanged)
    /// The fonts lettering can use; filled in the background shortly after the start.
    Q_PROPERTY(QStringList fontFamilies READ fontFamilies NOTIFY fontsChanged)
    /// A shape is being put down (dragged in): not yet a step in the history.
    Q_PROPERTY(bool placing READ placing NOTIFY placingChanged)
    /// The body of the shape being put down (empty when none).
    Q_PROPERTY(QString placingBodyId READ placingBodyId NOTIFY placingChanged)
    /// Something was copied and can be pasted.
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    /// The height of the surface the last shape was put down on (0 = the print bed) and the
    /// body whose top it is (empty = the bed): the work plane (Arbeitsebene).
    Q_PROPERTY(double workplaneZ READ workplaneZ NOTIFY workplaneChanged)
    Q_PROPERTY(QString workplaneBodyId READ workplaneBodyId NOTIFY workplaneChanged)
    Q_PROPERTY(bool calculating READ calculating NOTIFY calculatingChanged)
    /// What is shown is only rough, because a value is being dragged; the fine result follows.
    Q_PROPERTY(bool rough READ rough NOTIFY roughChanged)
    /// A step with a reference that "needs help" is being repaired: the next click on a face or
    /// edge (`repairKind`) of its body picks again (AP-2.10e).
    Q_PROPERTY(bool repairing READ repairing NOTIFY repairChanged)
    /// What is to be picked while repairing: "face" or "edge".
    Q_PROPERTY(QVariantList groups READ groups NOTIFY recipeChanged)
    Q_PROPERTY(QString repairKind READ repairKind NOTIFY repairChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    /// What `undo` / `redo` would do next, as { key, type, number, field, value, name } (text
    /// values of a `CommandDescription`); empty when there is nothing to do.
    Q_PROPERTY(QVariantMap nextUndo READ nextUndo NOTIFY historyChanged)
    Q_PROPERTY(QVariantMap nextRedo READ nextRedo NOTIFY historyChanged)
    /// Recent actions, oldest first: [{ key, type, number, field, value, name, done }].
    /// `done` is false for the ones that were undone and can be redone.
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    /// Number of actions that are done (= the position in `history`).
    Q_PROPERTY(int historyPosition READ historyPosition NOTIFY historyChanged)
    /// The printer whose print bed is shown (id from the printer list).
    Q_PROPERTY(QString printerId READ printerId NOTIFY printerChanged)
    /// Brand and model; empty for the generic printer (the interface says "My printer").
    Q_PROPERTY(QString printerName READ printerName NOTIFY printerChanged)
    Q_PROPERTY(double bedX READ bedX NOTIFY printerChanged)
    Q_PROPERTY(double bedY READ bedY NOTIFY printerChanged)
    Q_PROPERTY(double bedZ READ bedZ NOTIFY printerChanged)
    Q_PROPERTY(double nozzle READ nozzle NOTIFY printerChanged)
    /// [{ id, name, bedX, bedY, bedZ, nozzle }]
    Q_PROPERTY(double printerLayerHeight READ printerLayerHeight NOTIFY printerChanged)
    Q_PROPERTY(double printerMinWall READ printerMinWall NOTIFY printerChanged)
    /// How many colours the chosen printer prints without a manual change (4 with an AMS).
    Q_PROPERTY(int printerColours READ printerColours NOTIFY printerChanged)
    /// True when the chosen printer is one the person made (its numbers can be edited).
    Q_PROPERTY(bool printerIsOwn READ printerIsOwn NOTIFY printerChanged)
    /// [{ id, name, bedX, bedY, bedZ, nozzle, layerHeight, minWall, holeCorrection, clearance,
    ///    colours, slicer, own }]
    Q_PROPERTY(QVariantList printers READ printers NOTIFY printersChanged)
    /// The display unit for lengths of this document (P23b): "in" when a bare number in it counts
    /// as inches (defaultUnitMillimetres 25.4), else "mm".
    Q_PROPERTY(QString unit READ unit NOTIFY unitChanged)

public:
    /// `kernel` does the geometry work; the application hands in the OpenCASCADE one.
    /// `sketchSolver` solves the sketches of the sketch steps (the application hands in the
    /// PlaneGCS one); without it no rule or measure can be added to a sketch. It must outlive
    /// this model.
    explicit DocumentModel(std::shared_ptr<const geo::GeometryKernel> kernel,
                           QObject* parent = nullptr,
                           std::shared_ptr<const geo::SketchSolver> sketchSolver = nullptr,
                           std::shared_ptr<const geo::MeshKernel> meshKernel = nullptr);
    /// With more feature types than the built-in ones (tests register steps that only exist
    /// there, like one that holds a reference).
    DocumentModel(std::shared_ptr<const geo::GeometryKernel> kernel,
                  std::vector<std::unique_ptr<const core::FeatureType>> extraTypes,
                  QObject* parent = nullptr,
                  std::shared_ptr<const geo::SketchSolver> sketchSolver = nullptr,
                  std::shared_ptr<const geo::MeshKernel> meshKernel = nullptr);
    ~DocumentModel() override;

    /// The number fields use the named measures of the document in their formulas.
    void setNumbers(Numbers* numbers);

    /// The one box the program starts with (replaces the demo body of AP-0.8).
    void addDemoBox();

    /// A body as the export needs it: what the person sees as a body (visible, no hole, not part
    /// of another body's result), with its geometry.
    struct ExportBody {
        core::BodyId id;
        core::Color color;
        geo::Solid solid;
        bool stale = false; ///< its step has an error: the geometry shown is an old one
        /// Faces with a colour of their own: face number -> colour (AP-3.4a).
        std::map<std::uint32_t, core::Color> faceColors{};
        geo::MeshBody mesh{}; ///< Instead of `solid` for a free-form body (AP-4.1d).
        std::shared_ptr<const geo::MeshKernel> meshKernel{}; ///< The one that knows `mesh`.
        std::uint64_t shapeKey = 0; ///< Another number whenever the shape is another one.
        /// The mesh on the screen (null when there is none), for its edges and corners.
        std::shared_ptr<const geo::TriangleMesh> shown{};

        bool isFree() const noexcept { return !mesh.empty(); }
        /// The triangles of the body, with face numbers: an exact one stays within `params`
        /// everywhere on its surface (rule 12), a free-form one is taken as it is. For files and
        /// checks: without normals, edges and corners. Throws `GeometryError`. May run on any
        /// thread.
        geo::TriangleMesh triangles(const geo::GeometryKernel& kernel,
                                    const geo::TessellationParams& params) const;
        /// The exact box round the body. Throws `GeometryError`.
        geo::Bounds bounds(const geo::GeometryKernel& kernel) const;
    };
    /// The bodies to export, in the order of the list of bodies; `onlyIds` empty = all of them.
    std::vector<ExportBody> exportBodies(const QStringList& onlyIds) const;
    /// The colours of the faces of `body` that have one of their own, by the number the face has
    /// now. Faces that cannot be found any more are left out (rule 6).
    std::map<std::uint32_t, core::Color> faceColorsByNumber(const core::Body& body) const;

    bool hasLithophane() const;
    QVariantList measures() const { return m_measureList; }
    QVariantList variants() const { return m_variantList; }
    /// Adds a variant with the values of now and switches to it. The first time the state so far
    /// becomes a variant too: both are named `base` and a number. "" when it did not work.
    Q_INVOKABLE QString addVariant(const QString& base);
    /// "" when it was renamed, else "invalidName" (empty) or "duplicateName".
    Q_INVOKABLE QString renameVariant(int index, const QString& name);
    /// Removing the active one switches to its neighbour; the last one leaves its values.
    Q_INVOKABLE bool removeVariant(int index);
    /// Switches to a variant, as one step of the history.
    Q_INVOKABLE bool activateVariant(int index);
    /// Adds a named measure at the end. "" when it was added, else why not: "invalidName" (letters,
    /// digits and _ only, starting with a letter) or "duplicateName". `kind`: length | angle |
    /// plain.
    Q_INVOKABLE QString addMeasure(const QString& name, const QString& expression,
                                   const QString& kind);
    /// A name for a new measure that no measure has yet: `base` made into a valid name, numbered
    /// ("Breite2") when taken.
    Q_INVOKABLE QString suggestMeasureName(const QString& base) const;
    /// Who uses a measure: { steps: [step index], numbers: [step number], measures: [name],
    /// variants: [name of a variant that is not active and uses it in a formula] }.
    Q_INVOKABLE QVariantMap measureUses(const QString& name) const;
    Q_INVOKABLE bool removeMeasure(const QString& name);
    Q_INVOKABLE bool setMeasureExpression(const QString& name, const QString& expression);
    Q_INVOKABLE bool setMeasureComment(const QString& name, const QString& comment);
    /// Renames a measure and every formula that uses it, as one step of the history. "" when it
    /// worked, else why not: "invalidName" or "duplicateName".
    Q_INVOKABLE QString renameMeasure(const QString& name, const QString& newName);
    /// The slider of a measure (min < max, step > 0); `clearMeasureSlider` takes it away.
    Q_INVOKABLE bool setMeasureSlider(const QString& name, double min, double max, double step);
    Q_INVOKABLE bool clearMeasureSlider(const QString& name);
    /// "Save as named measure" at a number field of a step: a measure with the field's formula (or
    /// value) is made and the field uses its name, as one step of the history. Returns the name,
    /// "" when it did not work.
    Q_INVOKABLE QString saveStepValueAsMeasure(int stepIndex, const QString& field,
                                               const QString& suggestedName);

    /// What the file said about one of its bodies.
    struct ImportedBodyInfo {
        std::string name; ///< Empty = the interface shows the default name.
        std::optional<core::Color> color;
    };
    /// A drawing read from an SVG file (AP-4.5a): embeds the file and adds a sketch step on the
    /// ground plane holding `sketch`, as one step of the history. Returns the name of the embedded
    /// file, empty when nothing was added.
    QString addImportedSketch(const QString& fileName, std::vector<std::uint8_t> bytes,
                              core::SketchData sketch);
    /// Embeds a STEP or IGES file that was read (AP-2.13) and adds one step per body, as one step
    /// of the history. Returns the name the file got inside the project, empty when nothing was
    /// added.
    QString addImportedFile(const QString& fileName, std::vector<std::uint8_t> bytes, bool iges,
                            const std::vector<ImportedBodyInfo>& bodies);
    /// A picture as a relief or a lithophane (AP-4.6): embeds the picture and adds the step that
    /// makes it, as one step of the history. `use` is "relief" or "lithophane" and decides the
    /// thicknesses to start with (whole layers of the printer), `shape` "flat", "curved",
    /// "cylinder" or "sphere"; `size` is the width, for a cylinder the inner diameter (mm).
    /// Returns the id of the new body, empty when nothing was added.
    QString addPictureRelief(const QString& fileName, std::vector<std::uint8_t> picture,
                             const QString& use, const QString& shape, double size);
    /// A flat face a picture is to lie on (AP-4.6d), named so that it is found again after a
    /// change.
    struct ReliefFace {
        core::BodyId body;
        core::PersistentRef face;
        double turn = 0.0; ///< Degrees, so that the picture stands upright.
    };
    /// Nothing for a face that is not flat, or on a body that is free-form or part of another one.
    std::optional<ReliefFace> reliefFace(const QString& bodyId, int faceNumber) const;
    /// How much room a picture has there: { ok, body, face, width, height } (mm, upright).
    Q_INVOKABLE QVariantMap reliefRoom(const QString& bodyId, int faceNumber) const;
    /// A picture as a relief on that face, `side` "raised" or "engraved", as one step of the
    /// history. Returns the id of the new body, empty when nothing was added.
    QString addFaceRelief(const QString& fileName, std::vector<std::uint8_t> picture,
                          const ReliefFace& where, const QString& side, double width);
    /// Changes a word of a relief step ("shape", "invert", "side") as one step of the history. A
    /// shape that needs a larger radius for this width gets one.
    Q_INVOKABLE bool setReliefWord(int stepIndex, const QString& name, const QString& value);
    /// One body of a mesh file that was read (AP-4.1c).
    struct ImportedMeshInfo {
        std::string name;
        std::optional<core::Color> color;
        std::vector<std::uint8_t> file; ///< As `geo::encodeMeshFile` writes it.
        geo::Bounds box;                ///< Round the body, in millimetres of the file.
    };
    /// Embeds the bodies of a mesh file and adds one free-form step for each, as one step of the
    /// history. They keep their places to one another; together they stand on the print bed, in its
    /// middle. Returns the names of the embedded meshes, empty when nothing was added.
    QStringList addImportedMeshes(const QString& fileName, std::vector<ImportedMeshInfo> bodies);
    /// Puts right the unit of embedded meshes ("mm", "cm", "in", "m" or "um"), as one step of the
    /// history: the bodies become larger or smaller about the middle of the bed, with the point
    /// they turn about; a place that was typed as a formula is kept. False when nothing changed.
    bool setMeshUnit(const QStringList& assets, const QString& unit);
    /// Puts right the unit of an embedded file (25.4 for "it was inches"): every step that reads
    /// it gets the factor, as one step of the history. False when no step reads that file.
    bool setImportUnitFactor(const QString& asset, double factor);

    /// A whole document as it can be put aside while another one is shown: its steps and undo
    /// list, the palette and what it had chosen (AP-1.11e, tabs). Opaque; only the model looks in.
    class DocumentSlot {
    public:
        DocumentSlot();
        ~DocumentSlot();
        DocumentSlot(DocumentSlot&&) noexcept;
        DocumentSlot& operator=(DocumentSlot&&) noexcept;
        /// Something not saved in it (steps since the last save, a palette change).
        bool hasUnsavedChanges() const;
        /// How many steps its recipe has.
        std::size_t stepCount() const;

    private:
        friend class DocumentModel;
        struct Impl;
        std::unique_ptr<Impl> d;
    };
    /// An empty document in a slot (`unitMillimetres`: what a bare number means in it).
    DocumentSlot emptySlot(double unitMillimetres) const;
    /// Shows the document of `incoming` and hands back the one that was shown, with its undo list
    /// and everything, to be put aside. What was chosen or in progress is gone (a drag is ended
    /// first by the caller).
    DocumentSlot exchange(DocumentSlot incoming);

    // --- files (AP-1.10c; the file handling itself is `FileController`) ---
    /// The document as it is written to a file: the steps as they are now plus the palette of
    /// the project in the settings (empty while it is the built-in one).
    core::Document documentForSaving() const;
    /// Changes whenever the document or the palette changes: "did it change since I looked".
    std::uint64_t saveStamp() const noexcept;
    /// True when there is something not saved: steps since the last save, or a palette change.
    bool hasUnsavedChanges() const { return !m_history.isClean() || m_paletteDirty; }
    /// The document counts as changed although no step was made (restored work: it is not what is
    /// on disk).
    void markChanged();
    /// The state now is the state on disk. Call only when `saveStamp()` is still the one the
    /// written file was made from.
    void markSaved();
    /// Opens another document in place of the current one: the steps are gone, so is the list
    /// of undo steps, the choice, the work plane; the palette is the one of the file.
    void replaceDocument(core::Document document);
    /// Puts an earlier saved state in place of the document, as one step that undo takes back
    /// (AP-5.7a). `saved`: when it was saved (ISO 8601). False in the middle of a change.
    bool restoreVersion(core::Document version, const QString& saved);

    const core::Document& document() const noexcept { return m_history.document(); }
    std::shared_ptr<const core::RecomputeResult> result() const { return m_result; }
    std::shared_ptr<const render::RenderScene> scene() const { return m_scene; }

    /// The names of the faces, edges and corners of every body, from the last result. They
    /// belong to the numbers of the meshes in `scene()` (the numbers do not change with the
    /// level of detail).
    using ElementNameMap = std::map<core::BodyId, core::ElementNames>;
    std::shared_ptr<const ElementNameMap> elementNames() const { return m_elementNames; }
    /// Id of the body at a position in `bodies`, or empty.
    Q_INVOKABLE QString bodyIdAt(int index) const;
    /// Position of a body in `bodies`, or -1.
    Q_INVOKABLE int bodyIndexOf(const QString& id) const;
    /// Position in the recipe of the step that made a body, or -1.
    Q_INVOKABLE int stepOfBody(const QString& id) const;
    /// Id of the first body a step made, or empty.
    Q_INVOKABLE QString bodyOfStep(int step) const;

    /// Blocks until the calculation that is running is done and its result is shown
    /// (start of the program, tests).
    void waitForCalculation();

    QVariantList recipe() const { return m_recipe; }
    QVariantList bodies() const { return m_bodies; }
    QVariantList palette() const;
    int marker() const;
    int currentStep() const noexcept { return m_currentStep; }
    QVariantList stepValues() const { return m_stepValues; }
    QVariantList stepTexts() const { return m_stepTexts; }
    QVariantList stepHandles() const { return m_stepHandles; }
    /// Would the current step accept `value` for `parameter` (checked without geometry)? A handle
    /// that is dragged stops where the shape stops being possible.
    bool acceptsValue(const QString& parameter, double value) const;
    QStringList fontFamilies() const { return m_fontFamilies; }
    bool placing() const noexcept { return m_placing; }
    QString placingBodyId() const;
    double workplaneZ() const noexcept { return m_workplaneZ; }
    QString workplaneBodyId() const { return m_workplaneBody; }
    bool calculating() const noexcept { return m_calculating; }
    /// True when `result()` belongs to the last change that needed a calculation. An older result
    /// may still arrive after such a change and end `calculating` a moment too early.
    bool resultIsCurrent() const noexcept {
        return m_askedRevision == 0 || (m_result && m_result->revision >= m_askedRevision);
    }
    bool rough() const noexcept { return m_result && m_result->draft; }
    bool canUndo() const noexcept { return m_history.canUndo(); }
    bool canRedo() const noexcept { return m_history.canRedo(); }
    QVariantMap nextUndo() const;
    QVariantMap nextRedo() const;
    QVariantList history() const;
    int historyPosition() const noexcept { return static_cast<int>(m_history.position()); }

    QString printerId() const { return m_printerId; }
    QString printerName() const;
    double bedX() const;
    double bedY() const;
    double bedZ() const;
    double nozzle() const;
    QVariantList printers() const;
    /// Chooses the printer; false for an id that is not in the list. Not part of the history:
    /// the printer is a setting of the program, not a change of the model.
    Q_INVOKABLE bool setPrinter(const QString& id);
    double printerLayerHeight() const;
    const services::PrinterProfile& currentPrinter() const;
    double printerMinWall() const;
    int printerColours() const;
    bool printerIsOwn() const;
    /// Where the printers come from (shipped ones plus the person's own). Not owned; must outlive
    /// the model. Without a call only the shipped printers are there and none can be made.
    void setPrinterProfiles(services::PrinterProfiles* profiles);
    /// True when a printer with this id is known (a document names one).
    bool knowsPrinter(const QString& id) const;
    /// Makes an own printer as a copy of the chosen one, named `name`, and chooses it. Returns
    /// its id, empty when it could not be stored. Not part of the history (a program setting).
    Q_INVOKABLE QString createOwnPrinter(const QString& name);
    /// Like createOwnPrinter, but copies the printer `id` and does not choose the copy.
    Q_INVOKABLE QString duplicatePrinter(const QString& id, const QString& name);
    /// Sets one number of an own printer: "bedX", "bedY", "bedZ", "nozzle", "layerHeight",
    /// "minWall", "holeCorrection", "clearance", "colours". False (nothing changes) for a
    /// shipped printer or a value out of range.
    Q_INVOKABLE bool setPrinterNumber(const QString& id, const QString& field, double value);
    /// Renames an own printer.
    Q_INVOKABLE bool renamePrinter(const QString& id, const QString& name);
    /// Deletes an own printer; when it was the chosen one the generic printer takes over.
    Q_INVOKABLE bool removePrinter(const QString& id);
    /// "in" or "mm", what a bare number in this document means (P23b).
    QString unit() const;

    Q_INVOKABLE void selectStep(int index);
    /// Sets the value `name` of step `index` to what was typed (a number or a formula).
    Q_INVOKABLE bool setStepValue(int index, const QString& name, const QString& text);
    Q_INVOKABLE void setBodyVisible(int index, bool visible);
    /// Gives a body a new name (one step of the history). Empty or unchanged names do nothing.
    Q_INVOKABLE bool setBodyName(int index, const QString& name);
    /// Colours the bodies at `indexes` (positions in `bodies`) with `color` ("#rrggbb") in one
    /// step of the history. False for an unknown colour or when nothing changes. Geometry stays
    /// as it is: no recompute.
    Q_INVOKABLE bool setBodiesColor(const QVariantList& indexes, const QString& color);
    /// Colours one face of a body (AP-3.4a): `color` as "#rrggbb", "" takes the colour off again.
    /// One undo step. False when nothing changes, or when the face has no name yet that survives
    /// changes (a colour is never put on a face that could not be found again, rule 6).
    Q_INVOKABLE bool setFaceColor(const QString& bodyId, int faceNumber, const QString& color);
    /// The colour of a face of its own as "#rrggbb"; "" when it has the colour of the body.
    Q_INVOKABLE QString faceColorOf(const QString& bodyId, int faceNumber) const;
    /// Changes the colour of the palette entry `index` ("#rrggbb"). False for a bad index or
    /// colour, or when another entry has this colour: bodies find their filament by its colour, so
    /// there is one filament per colour.
    Q_INVOKABLE bool setPaletteColor(int index, const QString& color);
    /// Adds an own colour to the palette; its position, or -1 for a bad colour. A colour that is
    /// there already is not added twice: the position of the entry that has it.
    Q_INVOKABLE int addPaletteColor(const QString& color);
    /// Takes an own colour out of the palette. Filament colours stay (False for those).
    Q_INVOKABLE bool removePaletteColor(int index);
    /// Puts a filament back to its default colour, name and material. False for an own colour or
    /// one that is unchanged.
    Q_INVOKABLE bool resetPaletteColor(int index);
    /// Names the filament of the palette entry `index` ("Red PLA"); blank takes the name off.
    /// Like the colours of the palette no step of the history, but saved with the project.
    Q_INVOKABLE bool setFilamentName(int index, const QString& name);
    /// What the filament is made of ("plaMatte", "silk", "petg", "clear", "marble", "wood"). It
    /// decides how everything printed with it looks in the view (AP-5.5). False for an unknown
    /// word or when nothing changes.
    Q_INVOKABLE bool setFilamentMaterial(int index, const QString& material);
    /// The position of the filament of exactly this colour, -1 if there is none.
    Q_INVOKABLE int filamentIndexOf(const QString& color) const;
    // --- the recipe as the person edits it (AP-1.9) ---
    /// What deleting the step at `index` would do: { steps: [positions], dependents: [positions] }.
    /// `dependents` are steps that use a body the deleted steps make; they would "need help".
    /// Cuts the program keeps for holes (`auto`) are no dependents: they go with the hole.
    Q_INVOKABLE QVariantMap deletionOfStep(int index) const;
    /// What deleting the bodies would do: the steps that make them and, for a body that is a
    /// result of combining or splitting, the shapes that are only there for it (ADR-0011).
    Q_INVOKABLE QVariantMap deletionOfBodies(const QStringList& bodyIds) const;
    /// Deletes the steps at `indexes` (and with them the bodies they make) as one step of the
    /// history; the cuts of holes follow. False when there is nothing to delete.
    Q_INVOKABLE bool deleteSteps(const QVariantList& indexes);
    /// Whether moving the step at `from` to `to` would be accepted. Checked on a copy of the
    /// document: the step must not land before a step it depends on. False for invalid indexes
    /// or `from == to`.
    Q_INVOKABLE bool canMoveStep(int from, int to) const;
    /// Moves the step at `from` to `to` (its index after the move) as one step of the history.
    /// False when the move is refused or the indexes are invalid or equal.
    Q_INVOKABLE bool moveStep(int from, int to);
    /// Puts the time marker behind the first `count` steps (-1 or the number of steps: at the end).
    /// One step of the history; a new step goes in at the marker and the marker moves behind it.
    Q_INVOKABLE bool moveMarker(int count);
    /// Switches the step at `index` off (hidden, "ausblenden") or on again.
    Q_INVOKABLE bool setStepSuppressed(int index, bool suppressed);
    /// Gives the step at `index` a name of its own; empty takes the name away.
    Q_INVOKABLE bool setStepLabel(int index, const QString& label);
    /// Marks a body as a hole ("Als Loch") or takes the mark away.
    Q_INVOKABLE void setBodyHole(int index, bool hole);
    /// The styles a font has, as names ("regular", "bold", "italic", "boldItalic"); empty if the
    /// font is not on this computer.
    Q_INVOKABLE QStringList fontStyles(const QString& family) const;
    /// Sets a word of step `index` (the text of a lettering, the name of its font).
    Q_INVOKABLE bool setStepText(int index, const QString& name, const QString& text);
    /// A pull of a sketch area (step `index`) that lies on a body goes to the next mode: new body,
    /// joined to the body, cut out of it, new again; the distance changes its sign with it. Returns
    /// the mode now ("new", "merge", "subtract"), empty when the step is no pull on a body.
    Q_INVOKABLE QString cycleExtrudeMode(int index);
    /// True when the step is a pull of a sketch that lies on a body, i.e. its mode can change.
    Q_INVOKABLE bool canCycleExtrudeMode(int index) const;
    /// How far a pull (step `index`) of a sketch on a body goes: `reach` is "distance" (the typed
    /// number), "throughAll" or "toFace" (up to the flat face number `faceNumber` of that body,
    /// parallel to the sketch). One step of the history; false when the step is no such pull or
    /// the face cannot be named.
    /// The faces a pull (step `index`) may stop at: [{ number, distance }], the flat faces of the
    /// body it joins or cuts that are parallel to the sketch, `distance` (mm, signed along the
    /// sketch's normal) from the sketch plane. Empty for a pull on the ground.
    Q_INVOKABLE QVariantList extrudeReachFaces(int index) const;
    /// The axes a turn (step "revolve", AP-2.3d) at `index` can be made about: "auto" (the
    /// vertical axis of the sketch), the main axes "x", "y", "z" that lie in the plane of its
    /// sketch, and each straight line of that sketch as "line:<id>". Each entry is
    /// { value, kind ("auto", "main", "line"), name (the axis letter or the line's id) }.
    Q_INVOKABLE QVariantList revolveAxes(int index) const;
    Q_INVOKABLE bool setExtrudeReach(int index, const QString& reach, int faceNumber);

    // --- parts of the library and groups of the recipe (AP-5.3) ---
    /// The groups in the order they were made: { id, name, part (key, "" for none), steps (their
    /// places in the recipe), kit (key, "" for none), measures (the names of the measures its steps
    /// use) }.
    QVariantList groups() const;
    Q_INVOKABLE bool renameGroup(const QString& id, const QString& name);
    /// Takes the group away; its steps stay.
    Q_INVOKABLE bool dissolveGroup(const QString& id);
    /// What deleting all steps of a group would take along (see `deletionOfStep`).
    Q_INVOKABLE QVariantMap deletionOfGroup(const QString& id) const;
    /// "Put on the nearest tip": the step `dock` at `index`, whose tip is gone, goes to the tip
    /// that is now nearest to where the old one was. Only ever on request (rule 6).
    Q_INVOKABLE bool putOnNearestTip(int index);

    /// A place a part can be put on, as it is now.
    struct DockSpot {
        QString body;
        core::PersistentRef ref;
        core::DockFrame frame;
    };
    std::vector<DockSpot> tipsOfBody(const QString& body) const;
    /// A face or edge of a body (its number in the mesh). Nothing when no part can be put there,
    /// or it could not be found again for sure.
    std::optional<DockSpot> dockSpot(const QString& body, const QString& kind, int number) const;
    std::vector<DockSpot> edgesOfFace(const QString& body, int face) const;
    /// Another step has used it up (the tool of a cut, for example): nothing can go on it.
    bool bodyIsUsedUp(const QString& body) const;
    bool bodyIsFreeForm(const QString& body) const;
    /// How far the part reaches below its docking point (mm, 0 or less).
    double lowestOf(const core::Part& part) const;
    std::pair<double, double> freePlace() const { return freeSpot(); }
    /// Puts a part in, or puts the one in hand somewhere else. It is in hand (`placing`) until
    /// `finishPlacing` or `cancelPlacing`; all of it is one step of the history.
    bool putPart(const core::Part& part, const core::PartPlace& place, const QString& language);
    /// Sets values of the step that places the part in hand.
    bool shiftPart(const std::map<std::string, double>& values);
    /// The group of the part in hand.
    QString placingGroup() const;

    // --- kits (AP-5.8, document_model_kits.cpp) ---
    const core::FeatureRegistry& featureTypes() const { return m_registry; }
    /// The name the messages know a problem by ("kernelFailed").
    static QString issueCode(core::FeatureIssueCode code);
    const core::StepGroup* stepGroup(const QString& id) const;
    std::set<std::string> changedKitRoles(const QString& group) const;
    core::Lettering letteringOf(const std::string& text, const std::string& font,
                                const std::string& style) const;
    /// `core::applyKit` with everything that hangs on a change; one step of the history.
    core::KitOutcome applyKit(const core::Kit& kit, const core::KitTools& tools,
                              const core::KitRequest& request, core::CommandDescription label);

    // --- putting shapes down (AP-1.5) ---
    /// Starts putting a shape of `type` ("sphere", "box" ...) down at (x, y) on the plane z, as
    /// one undo step that is only finished by `finishPlacing`. Returns its step number, or -1
    /// for an unknown type. A shape that is already being put down is taken back first.
    Q_INVOKABLE int startPlacing(const QString& type, bool asHole, double x, double y, double z);
    /// Moves the shape being put down. `surfaceBody` is the body whose top it stands on (empty:
    /// the print bed).
    Q_INVOKABLE void placeAt(double x, double y, double z, const QString& surfaceBody);
    /// Moves the shape being put down onto a face that is not a flat top (AP-1.6b3): its
    /// underside lies on the face at `point`, whose outward direction is `normal`. The step gets
    /// the place and the three angles of the turn as plain values; the work plane stays as it
    /// was. A shape without a turn (or none being put down) is left alone.
    void placeOnFace(const geo::Point3d& point, const geo::Point3d& normal);
    /// Whether the shape being put down lies on a tilted face just now.
    bool placingOnFace() const noexcept { return m_placingOnFace; }
    /// Puts the shape down for good: one step in the history. The surface it stands on becomes
    /// the work plane. False if nothing was being put down.
    Q_INVOKABLE bool finishPlacing();
    /// Takes the shape back; nothing is left in the history.
    Q_INVOKABLE void cancelPlacing();
    /// A shape of `type` on the print bed at the first free place near the middle (a click on
    /// its tile), as one undo step. Returns its step number, or -1.
    Q_INVOKABLE int addShape(const QString& type, bool asHole);

    // --- changing bodies that are already there (AP-1.6e) ---
    // Each of these is one step in the history and writes only the values that change (a formula
    // in a value that stays is kept, ADR-0010). A body whose step has no place (later: results of
    // combining) is left out.
    /// The box that touches the body `bodyId` exactly (mm); nothing when it is not calculated.
    /// Where it is shown (a hole goes with the body it cuts).
    std::optional<geo::Bounds> bodyBounds(const QString& bodyId) const;
    /// The volume of the body (mm³), exact or free-form; nothing when it is not calculated.
    std::optional<double> bodyVolume(const QString& bodyId) const;
    /// Volume, surface and box of a free-form body (AP-4.1); nothing for an exact body, or while
    /// its step has an error.
    std::optional<geo::MeshReport> freeBodyReport(const QString& bodyId) const;
    /// True for a free-form body: it has no exact faces, edges and corners (AP-4.1).
    Q_INVOKABLE bool isFreeForm(const QString& bodyId) const;
    /// The box round the bodies `bodyIds` together: { valid, min: [x, y, z], max: [x, y, z] } (mm).
    /// Not valid when none of them is calculated. For things that float beside a body.
    Q_INVOKABLE QVariantMap boundsOfBodies(const QStringList& bodyIds) const;
    /// Moves each body by its `delta` (mm). `key` names the step ("moveBody", "dropBody" ...).
    /// False when nothing moved.
    bool moveBodiesBy(const std::vector<std::pair<QString, std::array<double, 3>>>& moves,
                      const char* key);
    /// Lets the bodies fall on the print bed (or lifts them out of it): the lowest point of each
    /// ends at z = 0, its x and y stay. False when all of them stand there already.
    Q_INVOKABLE bool dropToBed(const QStringList& bodyIds);
    /// `dropToBed` would move this body: all of it, and no formula would be overwritten.
    bool canDropToBed(const QString& bodyId) const;
    /// The wall of a "Hollow" step that a thin place belongs to.
    struct ShellWall {
        int step = -1; ///< position in the recipe
        QString parameter;
        double thickness = 0.0;
    };
    /// Which "Hollow" step made the thin place of `bodyId` with these faces and this measured
    /// thickness. Nothing unless exactly one step fits and its wall is a plain number: a guess
    /// would change the wrong wall.
    std::optional<ShellWall>
    shellWallAt(const QString& bodyId, const std::set<std::uint32_t>& faces, double measured) const;
    /// Lines the bodies up along `axis` (0 = x, 1 = y, 2 = z): `to` is min | centre | max.
    Q_INVOKABLE bool alignBodies(const QStringList& bodyIds, int axis, const QString& to);
    /// Lays the underside of an existing body on a face (AP-1.6b3 for a body that is already
    /// there): the same turn and foot as when it is put down there.
    bool seatBodyOnFace(const QString& bodyId, const geo::Point3d& point,
                        const geo::Point3d& normal);
    /// Turns an existing body for printing (AP-3.6b): the turn `rotation` (row-major 3x3, as the
    /// print orientation suggestion gives it) is put on top of the turn the body has, about the
    /// middle of its box; then it is lowered or lifted so that its lowest point touches the bed
    /// (`down` and `lift` are the suggestion's). x and y stay. A step with a turn of its own gets
    /// new values rotX, rotY, rotZ and z; after any other step (a drilled, combined, rounded or
    /// free-form body) a step `place` is added that turns the result, so that everything before it
    /// stays as it is. One undo step. Returns the id of the body as it is now (another one after
    /// an added step); empty when there is no such body on show.
    QString orientBody(const QString& bodyId, const std::array<double, 9>& rotation,
                       const std::array<double, 3>& down, double lift);
    /// The body exists and no step has made another one of it.
    bool isShownBody(const QString& bodyId) const;
    /// It is visible and not part of another body: a body, or a hole within reach.
    bool isWithinReach(const QString& bodyId) const;
    /// It has been calculated (a body of a step just added has not, for a moment).
    bool isCalculatedBody(const QString& bodyId) const;
    /// Copies the bodies for pasting. Only bodies of steps that work on nothing (shapes and
    /// lettering) can be copied; false (the clipboard stays as it was) if one cannot.
    Q_INVOKABLE bool copyBodies(const QStringList& bodyIds);
    /// Makes new bodies from the clipboard, 10 mm further to the side and to the back each time
    /// it is pasted, as one step. Returns the ids of the new bodies (empty: nothing to paste).
    Q_INVOKABLE QStringList pasteBodies();
    /// Copies and pastes in one go: the copy lies 10 mm to the side and to the back.
    Q_INVOKABLE QStringList duplicateBodies(const QStringList& bodyIds);
    /// Combines bodies in one step (ADR-0011): `mode` is merge | subtract | intersect, the first
    /// body is the target, the others are the tools. The result has the target's name and colour.
    /// Returns the id of the result; empty when it cannot be done (fewer than two bodies, a body
    /// that does not exist or is part of another result already).
    /// The label "cuts out: ..." of a hole (rule 13): `valid`, where it hangs (`x`, `y`, `z`: the
    /// middle of the top of the ghost) and `targets`, the bodies the hole touches, each as
    /// `{ index, cut }` (the index of the body it started as, and whether the hole cuts it).
    Q_INVOKABLE QVariantMap cutLabel(int bodyIndex) const;
    /// Lets the hole `holeIndex` cut the body `rootIndex` (or not), as one step. False when the
    /// body is no hole or the index is wrong.
    Q_INVOKABLE bool setCutTarget(int holeIndex, int rootIndex, bool cut);
    /// Splits a body in two across its longest side, in the middle (AP-1.7e): a step for the cut
    /// and one step per part to move it. One step to undo. Returns the index of the cut's step
    /// (chosen, so that its arrow shows) or -1 when it cannot be done.
    /// Lets the cut of a split step run across another axis (0 = x, 1 = y, 2 = z): the plane goes
    /// to the middle of the body on that axis. One step.
    Q_INVOKABLE bool setSplitAxis(int stepIndex, int axis);
    /// The cutting plane of the chosen split step, to be drawn as a translucent sheet: `valid` and
    /// `corners`, four points `{x, y, z}` (mm) round the plane, a little larger than the body.
    Q_INVOKABLE QVariantMap splitPlane() const;

    bool repairing() const noexcept { return !m_repairFeature.empty(); }
    /// "face", "edge", or "any" for a part (AP-5.3).
    QString repairKind() const;
    /// Starts picking again for the step at `stepIndex` (it must have a reference that needs
    /// help). False when it has none.
    Q_INVOKABLE bool startRepair(int stepIndex);
    Q_INVOKABLE void cancelRepair();
    /// The pick: face or edge `number` of the body `bodyId` (a `Selection` item). Sets the
    /// reference as one undo step and ends the repair. False (and the repair goes on) when it is
    /// the wrong kind, a body other than the step's, or an element that cannot be found again.
    Q_INVOKABLE bool completeRepair(const QString& bodyId, const QString& kind, int number);
    /// Where the reference used to point, to be drawn as a dashed ghost: `valid`, `kind`, and
    /// `points` (4 corners of a face, 2 ends of an edge) as `{x, y, z}` in mm.
    Q_INVOKABLE QVariantMap repairGhost() const;
    /// "Use the largest value": sets the value named by the step's problem (`subject`) to the
    /// largest that works (`numbers.maxValue`, rounded down to 0.01 mm) as one undo step. False
    /// when the problem names none.
    Q_INVOKABLE bool useMaximum(int stepIndex);
    /// The same for a value that is too small: the smallest one that works.
    Q_INVOKABLE bool useMinimum(int stepIndex);
    /// Lettering on a face that has no room (AP-4.4b): back to the middle of the face, as large as
    /// fits with a border; a bend too tight for the lines is straightened. One undo step. False
    /// when not even small letters fit.
    Q_INVOKABLE bool fitText(int stepIndex);
    /// Lettering on a curved surface that is not where it was any more (AP-4.4d): put where the
    /// surface is nearest now. One undo step. False when there is no such step or place.
    Q_INVOKABLE bool placeTextAnew(int stepIndex);
    /// "Try half the value": halves the main size of the step (its first size value: the radius of
    /// a rounding, the wall of a hollow, the distance of a pull, else its first value) as one undo
    /// step, for a problem that names no largest value. False when the step has no such value or
    /// it is zero.
    Q_INVOKABLE bool halveValue(int stepIndex);
    /// What "Copy details for a bug report" puts on the clipboard: code, the details for the log,
    /// version and kind of step. Empty when the step has no problem. Never sent anywhere.
    Q_INVOKABLE QString problemReport(int stepIndex) const;
    Q_INVOKABLE void copyProblemDetails(int stepIndex);
    /// Rounds ("fillet") or bevels ("chamfer") edges of one body: a new step that takes the body
    /// and carries the edges as references, in a size that fits the shortest edge. The result
    /// keeps the name and colour of the body. Returns the id of the new body, empty when the body
    /// is part of another one, an edge cannot be named again after a change, or the kind is
    /// unknown. A size that does not work is not refused here: the step shows the problem.
    /// Shift+click while a rounding or bevel is chosen in the recipe: takes the clicked edge
    /// into the step, or the clicked rounding out of it; one undo step. `kind` is edge | face.
    /// Returns "added", "removed", "last" (the only edge stays), "ambiguous", "unknown",
    /// "busy", or nothing when the click is not about the step.
    Q_INVOKABLE QString editBlendEdges(const QString& bodyId, const QString& kind, int number);
    Q_INVOKABLE QString blendEdges(const QString& bodyId, const QVariantList& edgeNumbers,
                                   const QString& kind);
    /// Pulls a face of one body out (a flat wall) or changes the radius of a round wall (hole or
    /// pin): a new step that takes the body and carries the face as a reference, 5 mm to start
    /// with, with a grip on the face. The result keeps the name and colour of the body. Returns
    /// the id of the new body, empty when the body is part of another one, the face cannot be
    /// named again after a change, or the kernel cannot move this kind of face.
    Q_INVOKABLE QString pushFace(const QString& bodyId, int faceNumber);
    // --- sketches (AP-2.1b, ADR-0013) ---
    /// Adds an empty sketch step: on the ground plane (`bodyId` empty) or on a flat face of a body
    /// (the step then reads the body and points at the face). Returns the id of the step, empty
    /// when the body is part of another one, the face is not flat or cannot be named again after
    /// a change. A new step of the recipe, one step of the history.
    Q_INVOKABLE QString addSketch(const QString& bodyId, int faceNumber);
    /// Pulls the region `regionId` of the sketch step `sketchStep` (its id) out of the sketch plane
    /// into a new body (AP-2.3b): a step "extrude" of 10 mm. `u`, `v` is a point inside the region
    /// (sketch coordinates); the grip stands there. A sketch on a face of a body pulls into that
    /// body instead: the pull merges into it, a negative distance cuts it. Returns the id of the
    /// new body, or "" when the sketch step has no result. A region that is not there shows as an
    /// error on the step.
    Q_INVOKABLE QString addExtrude(const QString& sketchStep, const QString& regionId, double u,
                                   double v);
    /// A cookie cutter round the region `regionId` of the sketch step `sketchStep` (AP-4.5d): a
    /// step "cookieCutter" whose wall is as thick as two printed lines, 1 mm at least. Returns the
    /// id of the new body, or "" when the sketch step has no result.
    Q_INVOKABLE QString addCookieCutter(const QString& sketchStep, const QString& regionId);
    /// What helps against a cut in the drawing that is too narrow for its cutter, with the numbers
    /// of the hint of the step `index`: "thinner" makes the wall thinner, "larger" the whole
    /// drawing larger. One step of the history. False when it does not work (a drawing that follows
    /// edges of a body has its size from there).
    Q_INVOKABLE bool fixCookieCutter(int index, const QString& way);
    struct ImportedCutters {
        QString asset;    ///< The embedded file; empty when nothing was added.
        QStringList made; ///< The new bodies.
        int left = 0;     ///< Areas that got no cutter because there were too many.
    };
    /// A traced picture as finished cutters: embeds the file, adds the sketch and a cutter round
    /// every separate shape (the largest first), as one step of the history.
    ImportedCutters addImportedCutters(const QString& fileName, std::vector<std::uint8_t> bytes,
                                       core::SketchData sketch);
    /// Turns the region `regionId` of the sketch step `sketchStep` about the vertical axis of the
    /// sketch (through its origin) into a new body (AP-2.3c): a step "revolve" of 360 degrees.
    /// Returns the id of the new body, "" when the sketch step has no result.
    Q_INVOKABLE QString addRevolve(const QString& sketchStep, const QString& regionId, double u,
                                   double v);
    /// Sweeps the region `regionId` of the sketch step `sketchStep` along a path of another sketch
    /// (AP-2.3f, "Entlang Pfad"): one new step "sweep" and one undo step. The path is the first
    /// chain of the sketches before the step that the kernel takes (see `sweepPaths`). Returns the
    /// id of the new body, or "" when there is no sketch step, or no chain that starts in the
    /// plane of the area and does not run along it.
    Q_INVOKABLE QString addSweep(const QString& sketchStep, const QString& regionId, double u,
                                 double v);
    /// True when `addSweep` would find a path for the area: asked before the sketch is left.
    Q_INVOKABLE bool canSweep(const QString& sketchStep, const QString& regionId, double u,
                              double v) const;
    /// The paths the sweep at `index` can follow: [{ sketch, sketchNumber (1 for the first sketch
    /// of the recipe), elements (ids joined by ","), lines (how many), closed, chosen }].
    Q_INVOKABLE QVariantList sweepPaths(int index) const;
    /// Makes the sweep at `index` follow the elements `elements` (ids joined by ",") of the
    /// sketch step `sketch`, which comes before it: one undo step (none when it follows that path
    /// already). False when it is not such a step or no such sketch.
    Q_INVOKABLE bool setSweepPath(int index, const QString& sketch, const QString& elements);
    /// Blends the region `regionId` of the sketch step `sketchStep` with an area of each other
    /// sketch in another plane (AP-2.3g, "Übergang"): one new step "loft" and one undo step. The
    /// profiles follow the order of the sketches in the recipe; every other sketch gives its first
    /// area without a hole, and of several sketches in one plane only the first is taken. Returns
    /// the id of the new body, or "" when the area is not there or no other sketch can be a
    /// partner.
    Q_INVOKABLE QString addLoft(const QString& sketchStep, const QString& regionId, double u,
                                double v);
    /// True when `addLoft` would find a partner for the area: asked before the sketch is left.
    Q_INVOKABLE bool canLoft(const QString& sketchStep, const QString& regionId) const;
    /// The profiles the loft at `index` can blend: [{ sketch, sketchNumber (1 for the first sketch
    /// of the recipe), regionNumber, chosen }], one for every sketch before the step with an area.
    Q_INVOKABLE QVariantList loftProfiles(int index) const;
    /// Takes the sketch step `sketch` into the loft at `index`, or out of it: one undo step (none
    /// when nothing changes). At least two profiles stay. False when it cannot be done.
    Q_INVOKABLE bool setLoftProfile(int index, const QString& sketch, bool on);
    /// True when the face is flat, i.e. a sketch can lie on it.
    /// The name a face keeps when the body is calculated again, and the number it has now (0: it is
    /// gone).
    QString faceNameOf(const QString& bodyId, int faceNumber) const;
    int faceNumberOf(const QString& bodyId, const QString& name) const;
    Q_INVOKABLE bool faceIsFlat(const QString& bodyId, int faceNumber) const;
    /// Whether the face is a cylinder wall (a pin or a hole).
    Q_INVOKABLE bool faceIsRound(const QString& bodyId, int faceNumber) const;
    /// Removes the sketch step when nothing was drawn in it (a normal command, so that undo
    /// brings it back). Returns true when it was removed.
    Q_INVOKABLE bool removeSketchIfEmpty(const QString& stepId);
    /// The sketch step being drawn in (empty: none). While it is set, the other bodies are drawn
    /// pale and the step is marked as active in the recipe.
    Q_PROPERTY(
        QString activeSketch READ activeSketch WRITE setActiveSketch NOTIFY activeSketchChanged)
    QString activeSketch() const;
    void setActiveSketch(const QString& stepId);
    /// The position (0-based) of a step in the recipe, -1 when there is none with that id.
    Q_INVOKABLE int stepIndexOfId(const QString& stepId) const;
    Q_INVOKABLE QString stepIdAt(int index) const;
    /// The calculated sketch of a step: its plane and elements. Nothing when the step has none
    /// (it failed, needs help, or is not calculated yet): the last good result of a step that
    /// needs help is not offered, nobody draws on a plane that may have moved.
    std::optional<core::SketchResult> sketchResult(const QString& stepId) const;
    /// The elements of a sketch as they are in the document now (also before the calculation).
    std::vector<core::SketchElement> sketchElements(const QString& stepId) const;
    /// The measures of a sketch as they are in the document now (AP-2.2b).
    std::vector<core::SketchMeasure> sketchMeasures(const QString& stepId) const;
    /// The rules of a sketch as they are in the document now (AP-2.2c3).
    std::vector<core::SketchRule> sketchRules(const QString& stepId) const;
    /// The curve of a spline through these points (the last equal to the first: closed) as a
    /// chain of short lines within 0.005 mm of it, as the kernel calculates it. Nothing when the
    /// kernel cannot make a curve through them. Quick enough for every move of the pointer.
    std::optional<std::vector<core::SketchPoint>>
    sketchSplineLine(const std::vector<core::SketchPoint>& through) const;
    /// Adds elements that belong together (the four sides of a rectangle) to a sketch as ONE step
    /// of the history; `kind` ("line", "rectangle", "circle", "point") names it in the history.
    /// The ids in `elements` are ignored, the sketch gives them out. False (nothing changed) when
    /// the step has no sketch, `elements` is empty, an element cannot be used or the kernel cannot
    /// make the curve of a spline among them. With `autoRules` the rules the new elements fulfil
    /// exactly are added in the same step of the history (AP-2.2c2).
    bool addSketchElements(const QString& stepId, const std::vector<core::SketchElement>& elements,
                           const QString& kind, bool autoRules = false);
    /// Trims or extends elements of a sketch (AP-2.1e1): the moves, removals and new elements of
    /// `edit` as ONE step of the history, named by `action` ("trimSketch" or "extendSketch"; the
    /// recipe says "… trimmed" / "… extended"). False (nothing changed) when the step has no
    /// sketch, the edit is empty or one of its parts is refused.
    bool applySketchEdit(const QString& stepId, const interaction::SketchEdit& edit,
                         const QString& action);
    /// Adds a rule to the sketch of a step and solves the sketch again (AP-2.2b), as ONE step
    /// of the history. `kind` is the rule word ("horizontal", "fixed", ...), `elements` the
    /// element ids or point references ("L1", "L1.0") it concerns. False (nothing changed) when
    /// there is no solver, the step has no sketch or the command is refused.
    bool addSketchRule(const QString& step, const QString& kind, const QStringList& elements);
    /// Adds a measure to the sketch of a step and solves again (AP-2.2b), as ONE step of the
    /// history. `kind` is the measure word ("length", "angle", ...), `expression` the value as
    /// typed ("30", "2 * Breite"), evaluated with the named measures of the document. The value
    /// must be > 0, except for "angle", "horizontalDistance" and "verticalDistance". False
    /// (nothing changed) when there is no solver, the step has no sketch, the expression cannot
    /// be evaluated or the command is refused.
    bool addSketchMeasure(const QString& step, const QString& kind, const QStringList& elements,
                          const QString& expression);
    /// Changes the value of a measure of the sketch of a step and solves again (AP-2.2b), as ONE
    /// step of the history; `measureId` is the "R" id of the measure. The same checks as in
    /// `addSketchMeasure`. False (nothing changed) when there is no solver, the step has no
    /// sketch or no measure with that id, the expression cannot be evaluated or the command is
    /// refused.
    bool setSketchMeasure(const QString& step, const QString& measureId, const QString& expression);
    /// Removes a rule or a measure ("R1", ...) from the sketch of a step as ONE step of the
    /// history; the coordinates stay as they are. False (nothing changed) when the step has no
    /// sketch or neither a rule nor a measure has that id.
    bool removeSketchConstraint(const QString& step, const QString& id);
    /// The kaleidoscope setting of the sketch step (AP-4.9b); nullopt when it is off.
    std::optional<core::SketchKaleidoscope> sketchKaleidoscope(const QString& stepId) const;
    /// Sets or switches off the kaleidoscope of a sketch step: one undo step. False when the step
    /// is no sketch or the setting is not usable.
    bool setSketchKaleidoscope(const QString& stepId,
                               const std::optional<core::SketchKaleidoscope>& mode);
    /// What `expression` is worth now, in mm (in degrees when `angle`), with the named measures
    /// of the document; nothing when it cannot be evaluated.
    std::optional<double> evaluateSketchValue(const QString& expression, bool angle) const;
    /// The sketch solver the application gave (null when there is none).
    const geo::SketchSolver* sketchSolver() const { return m_sketchSolver.get(); }
    /// The kernel, for the sketch tools that need crossings (trim, extend).
    const geo::GeometryKernel& sketchKernel() const { return *m_kernel; }
    /// For free-form bodies; may be null.
    const geo::MeshKernel* meshKernel() const { return m_meshKernel.get(); }
    /// The same kernel to be kept by a worker thread (the kernel does no state of its own).
    std::shared_ptr<const geo::GeometryKernel> sketchKernelShared() const { return m_kernel; }

    // --- taking over edges (AP-2.1f) ---
    /// What `takeOverEdges` did: how many elements it made, how many edges could not be taken over
    /// exactly (or have no name to be found again by), and how many were taken over before.
    struct EdgesTaken {
        int taken = 0;
        int skipped = 0;
        int already = 0;
    };
    /// The bodies whose edges the sketch step can take over: bodies that are finished before the
    /// step in the recipe (no step after it changes them, so what is seen is what the step sees)
    /// and not used up by another body.
    QStringList takeableBodies(const QString& stepId) const;
    /// Takes over the edge `number` of the body (or, with `wholeFace`, every edge of the border of
    /// the face `number`) into the sketch as linked elements (decisions 45-47), as ONE step of
    /// the history. Nothing when the step, body or element is not usable.
    std::optional<EdgesTaken> takeOverEdges(const QString& stepId, const QString& bodyId,
                                            bool wholeFace, int number);
    /// The same for the face or edge with this name ("F1/box/top", "edge[F1/box/right|F1/box/top]")
    /// on any takeable body (for tests and `--simulate`).
    std::optional<EdgesTaken> takeOverNamed(const QString& stepId, const QString& name);
    /// Lets elements go: they stay as they are but stop following their edges, as ONE step of the
    /// history. False when none of them is linked.
    bool unlinkSketchElements(const QString& stepId, const std::vector<std::string>& elementIds);

    /// Removes faces and lets the body heal (a hole closes, a rounding goes sharp): a new step.
    /// Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString removeFaces(const QString& bodyId, const QVariantList& faceNumbers);
    /// Moves faces by 0.2 mm to start with (a fit): a new step; no faces given means all faces of
    /// the body. Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString offsetFaces(const QString& bodyId, const QVariantList& faceNumbers);
    /// Turns a flat face about its lowest edge, 10 degrees to start with (positive leans it out):
    /// a new step. Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString tiltFace(const QString& bodyId, int faceNumber);
    /// Adds a helper plane 10 mm from the flat face `faceNumber` of the body, or from the ground
    /// plane when `bodyId` is empty (AP-2.12): a step without a body. Returns the id of the step,
    /// empty when nothing can be done.
    Q_INVOKABLE QString addHelperPlane(const QString& bodyId, int faceNumber);
    /// A helper plane half way between two parallel flat faces of one body (AP-2.12d). Empty when
    /// a face is not flat or not there; faces that are not parallel give a step with an error
    /// that says so.
    Q_INVOKABLE QString addMidPlane(const QString& bodyId, int faceA, int faceB);
    /// A helper axis (AP-2.12d): along the axis of a round face, across a flat face through its
    /// middle, or (no face) through two points that are typed. Empty when the face is neither.
    Q_INVOKABLE QString addHelperAxis(const QString& bodyId, int faceNumber);
    /// A helper point: the middle of a flat face, or (no face) at typed coordinates.
    Q_INVOKABLE QString addHelperPoint(const QString& bodyId, int faceNumber);
    /// The lines the view draws for the helper axes (a long line) and points (a small cross), in
    /// mm; hidden ones and ones that do not calculate are left out.
    std::vector<std::array<geo::Point3d, 2>> helperDatumLines() const;
    /// Adds a pattern step for the body (AP-2.8b), one step of the history: `mode` is "linear"
    /// (3 copies along +X, one body width and 5 mm apart) or "circular" (6 copies in a full turn
    /// about the z axis; a body that stands on the axis moves the axis aside by its width and
    /// 5 mm). Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString addPattern(const QString& bodyId, const QString& mode);
    /// Repeats the bodies about one axis (AP-4.9d), one step of the history: 6 segments about the z
    /// axis, not mirrored; bodies that stand on the axis move it aside as `addPattern` does. Every
    /// body is joined with its own copies. Bodies built later are not part of it. Returns the ids
    /// of the new bodies in the order given, empty when nothing can be done.
    Q_INVOKABLE QStringList addKaleidoscope(const QStringList& bodyIds);
    /// Deforms the body (AP-4.3), one step of the history: `kind` is "twist" (a quarter turn about
    /// the upright axis), "bend", "taper", "waves", "bumps", "sphere", "lowPoly" or "distort" (at
    /// 100 %, so nothing changes yet). The result is a free-form body; the numbers fit the size of
    /// the body. Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString addDeform(const QString& bodyId, const QString& kind);
    /// Lets the bodies flow into each other (AP-4.2): `mode` is "union", "subtract" (the others are
    /// taken out of the first) or "intersect". One step of the history with a softness that suits
    /// the smallest body; the new body takes the name and the colour of the first. Returns its id,
    /// empty when there are fewer than two or one of them is part of another body.
    Q_INVOKABLE QString meltBodies(const QStringList& bodyIds, const QString& mode);
    /// The axes the step "deform" at `index` can work along: the main axes and every straight line
    /// of the sketches before it. Each entry is { value, kind ("main", "line"), name, sketch (the
    /// number of the sketch step in the recipe) }. Empty for a kind without an axis.
    Q_INVOKABLE QVariantList deformAxes(int index) const;
    /// The axis in use, as a value of `deformAxes`; empty when the step has none.
    Q_INVOKABLE QString deformAxis(int index) const;
    /// Changes a word of a deform step, one step of the history: "axis" (a value of `deformAxes`)
    /// or "twistBy" ("total" or "perLength": the number is worked out anew, the shape stays).
    Q_INVOKABLE bool setDeformWord(int index, const QString& name, const QString& value);
    /// The axis of the chosen deform step, for drawing it: { valid, ax, ay, az, bx, by, bz } (mm,
    /// from a to b, a little longer than the body).
    Q_INVOKABLE QVariantMap deformAxisLine() const;
    /// Sets the way of the row (`circular` false: dirX/Y/Z) or the axis of the circle (dirs
    /// axisDx/Dy/Dz; also of a kaleidoscope) to the axis 0 = x, 1 = y, 2 = z, `sign` +1 or -1: one
    /// step of the history.
    Q_INVOKABLE bool setPatternDirection(int index, bool circular, int axis, int sign);
    /// Mirrors the body at a plane (AP-2.8c), one step of the history: the plane stands upright
    /// to x on the right side of the body, so that body and mirror image just touch. `mode` is
    /// "copy" (the original stays, the mirror image is a second body), "merge" (one body of both)
    /// or "only" (the mirror image alone). Returns the id of the first body of the step, empty
    /// when nothing can be done. The result kind cannot change later: the step has its bodies.
    Q_INVOKABLE QString addMirror(const QString& bodyId, const QString& mode);
    /// Puts the plane of a mirror step upright to the axis 0 = x, 1 = y, 2 = z, on the far side of
    /// the body along it: one step of the history.
    Q_INVOKABLE bool setMirrorAxis(int index, int axis);
    /// The four corners (mm) of every helper plane that is calculated and shown, for the view.
    std::vector<std::array<geo::Point3d, 4>> helperPlaneCorners() const;
    /// The nearest shown helper plane that the ray meets inside its square (AP-2.12c): the id of
    /// its step and how far along the ray (mm), nothing when it meets none.
    struct HelperPlaneHit {
        QString step;
        double distance = 0.0;
    };
    std::optional<HelperPlaneHit> helperPlaneHit(const geo::Point3d& origin,
                                                 const geo::Point3d& direction) const;
    /// Starts a sketch on the helper plane of the step `stepId` (AP-2.12c): the sketch holds the
    /// step as a reference, no coordinates. Returns the id of the sketch step, empty when that
    /// step is no helper plane that is calculated and switched on.
    Q_INVOKABLE QString addSketchOnHelperPlane(const QString& stepId);
    /// The helper planes a split or mirror step can lie on (AP-2.12c): `planes` (earlier helper
    /// planes: `value` = number of the step, `position` = place in the recipe, 1-based, and
    /// `distance`), `current` (the number of the chosen one, -1 for the axes) and `missing` (a
    /// chosen helper plane that is gone).
    Q_INVOKABLE QVariantMap datumChoices(int index) const;
    /// Puts a split or mirror step on the helper plane with this step number, or back on the axes
    /// (number < 0): one step of the history.
    Q_INVOKABLE bool setDatum(int index, int number);
    /// Drills an M3 hole (3.4 mm, 10 mm deep) into the middle of a flat face: a new step.
    /// Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString drillHole(const QString& bodyId, int faceNumber);
    /// Cuts a real metric thread into a round face (AP-2.7e): the outside of a pin becomes a
    /// bolt, the wall of a hole a nut. The size is the table size nearest to the face, the
    /// clearance 0.2 mm. Empty when the face is not round or the body cannot be used.
    Q_INVOKABLE QString cutThread(const QString& bodyId, int faceNumber);
    /// Puts the lettering "Text" on a flat (AP-4.4b) or evenly round face (AP-4.4c): `mode`
    /// "emboss" raises it by 0.8 mm, "engrave" cuts it in 0.4 mm deep. In the middle of the face,
    /// upright, as large as fits with a border; round the axis of a cylinder where the face was
    /// `clicked` (x, y, z), else in front. On any other face and on a free-form body (AP-4.4d) it
    /// stands at the place that was clicked; the result is free-form. Returns the new body, or ""
    /// (no such face, no room, or the body cannot be used).
    Q_INVOKABLE QString embossFace(const QString& bodyId, int faceNumber, const QString& mode,
                                   const QVariantList& clicked = {});
    /// Whether lettering leaves the body exact: on its flat and evenly round faces.
    Q_INVOKABLE bool textStaysExact(const QString& bodyId, int faceNumber) const;
    /// The same with a logo instead of words (AP-4.4e): the filled areas of an SVG file, which
    /// becomes a part of the project. It is raised by 0.8 mm. Returns the new body, or "".
    QString embossLogo(const QString& fileName, std::vector<std::uint8_t> drawing, double ratio,
                       const QString& bodyId, int faceNumber, const QVariantList& clicked);
    /// Puts a motif (AP-5.9b), an SVG file that `io::readMotif` takes, on a face of a body
    /// (`mode`: "raised", "engraved", "through"; `at` as in `embossFace`), or makes a body of it at
    /// the point `at`: with the mode "body" and whenever there is no body to put it on. The file
    /// becomes a part of the project, its colours those of the faces of each layer. One undo step.
    /// Returns the new body, or "" (no such face, no room, or no motif).
    QString addMotif(const QString& fileName, std::vector<std::uint8_t> drawing,
                     const QString& mode, const QString& bodyId, int faceNumber,
                     const QVariantList& at = {});
    /// Another drawing for the logo of a step; its width and place stay. One undo step.
    bool replaceLogo(const QString& stepId, const QString& fileName,
                     std::vector<std::uint8_t> drawing);
    /// Cuts a pattern of openings ("voronoi", "honeycomb", "circles", "diamonds") through the wall
    /// behind a flat face (AP-4.7b). The bars between them start at twice the thinnest wall of the
    /// chosen printer and never get thinner than that wall. Returns the new body, or "".
    Q_INVOKABLE QString perforateFace(const QString& bodyId, int faceNumber,
                                      const QString& pattern);
    /// Cuts grip grooves ("straight" or "diamond") into the outside of a pin or knob (AP-4.7c).
    /// Returns the new body, or "" when the face does not go all the way round.
    Q_INVOKABLE QString knurlFace(const QString& bodyId, int faceNumber, const QString& style);
    /// Presses a structure ("wood", "leather", "hammered", "waves") into a flat or round face
    /// (AP-4.7d): the body becomes a free-form one. Returns the new body, or "".
    Q_INVOKABLE QString textureFace(const QString& bodyId, int faceNumber, const QString& style);
    /// Whether the face can take a structure: flat or round, on an exact body.
    Q_INVOKABLE bool takesTexture(const QString& bodyId, int faceNumber) const;
    /// A small piece of a structure for a preview tile, as the lines of an SVG path.
    Q_INVOKABLE static QString texturePreview(const QString& style, int seed, double width,
                                              double height);
    /// Another arrangement for a pattern with a random number: one step to undo. The number is
    /// drawn here once and kept in the step.
    Q_INVOKABLE bool rollSeed(int stepIndex);
    /// A small piece of a pattern for a preview tile, as an SVG path in a box of this size.
    Q_INVOKABLE static QString openingsPreview(const QString& pattern, int seed, double width,
                                               double height);
    /// The fit assistant (AP-3.3): gives the chosen faces of the receiving part air for a pair of
    /// parts. `kind` is loose, snap, press or turn; `clearance` the play per side in mm (the
    /// default 0.2 mm when 0 or less). Empty when a face or the kind is unknown.
    /// The standard play of the printer profile in use (mm per side), used by `applyFit`.
    Q_INVOKABLE double printerClearance() const;
    /// The step `index` as a generator (AP-4.8): { valid, type, variants (how many tiles),
    /// limits: [{ name, min, max, step, whole, toggle, choices, active }] }.
    Q_INVOKABLE QVariantMap generatorInfo(int index) const;
    /// The generator that made the part the step `index` puts in its place (a box and its lid are
    /// moved by steps of their own), or -1.
    Q_INVOKABLE int generatorBehind(int index) const;
    /// Throws the dice for the values of a generator, inside its limits: one step in the history.
    /// `seed` < 0: a new one every time.
    Q_INVOKABLE bool surpriseStep(int index, qint64 seed = -1);
    /// Takes over the values of a tile of the gallery: one step in the history.
    Q_INVOKABLE bool applyGeneratorVariant(int index, int variant);
    Q_INVOKABLE QString applyFit(const QString& bodyId, const QVariantList& faceNumbers,
                                 const QString& kind, double clearance);
    /// Adds the calibration part (AP-3.3): a plate with five holes of 10 mm plus 0.10 ... 0.30 mm
    /// play per side, and a comb of five pins of 10 mm in the same order. One step of the history.
    /// Returns the ids of the two bodies.
    Q_INVOKABLE QStringList addFitTestParts();
    /// Sets a drilled hole (step `index`) for a metric screw from the tables: `size` like "M3",
    /// `kind` one of plain (clearance hole), counterbore, countersink, nutTrap, tapDrill. One
    /// step of the history. False when the step is no hole or size or kind are unknown.
    /// {size, kind} of a hole step read back from its values: the table row and kind that give
    /// exactly these numbers (tolerance 1e-6); size is empty for any other numbers.
    Q_INVOKABLE QVariantMap holeScrewOf(int index) const;
    Q_INVOKABLE bool setHoleScrew(int index, const QString& size, const QString& kind);
    /// The faces that belong to the one at `faceNumber` as a feature: for a curved face the curved
    /// faces it runs into and the floor of a blind hole, for a flat face just itself.
    Q_INVOKABLE QVariantList faceFeature(const QString& bodyId, int faceNumber) const;
    /// Hollows a body, 2 mm of wall to start with, inside it: a new step. The faces in `openFaces`
    /// are left open; none given leaves the top open (the most common wish; a body without a flat
    /// top is hollowed closed). Returns the id of the new body, empty when nothing can be done.
    Q_INVOKABLE QString shellBody(const QString& bodyId, const QVariantList& openFaces);
    /// A click on a face while the tool "Hollow out" is on. `target` is the body of the hollowing
    /// step worked on ("" if none yet). A click on that body chooses what is left open: alone the
    /// clicked face, with `extend` it is added or taken away (anywhere on the rim of an opening);
    /// one undo step each. A click on another body hollows it with the top open, a hollowed body
    /// is only taken over. Returns { outcome, body }: `body` is the new target, `outcome` is
    /// "made", "chosen", "set", "added", "removed", "same", "last" (the only opening stays),
    /// "inner" (not a face of the outside), "help" (the step needs help first), "busy" or
    /// "failed".
    /// Gives the chosen faces (numbers on the body `bodyId` that the shell step shown in the panel
    /// made) another wall than the rest (AP-2.6c): the step takes them as `wallFaces` and, when
    /// `wallThickness` was 0, twice the wall to start with. No faces switches it off again. False
    /// when the step shown is no shell, or a face is not one of the outside of the body.
    Q_INVOKABLE bool setShellWallFaces(const QString& bodyId, const QVariantList& faceNumbers);
    Q_INVOKABLE QVariantMap shellToolClick(const QString& target, const QString& bodyId,
                                           int faceNumber, bool extend);
    /// Drafts faces by 3 degrees about a neutral plane at the bottom of the body, the mould pulled
    /// upwards: a new step. No faces given means the sides (flat faces that stand upright and
    /// round walls around the vertical). Returns the id of the new body, empty when nothing can be
    /// done.
    Q_INVOKABLE QString draftFaces(const QString& bodyId, const QVariantList& faceNumbers);
    /// A face was clicked as the neutral plane of the draft step at `index`: the faces then tilt
    /// about that face, the mould pulled square to it into the body (one undo step). Returns
    /// "set", "same", "curved" (not flat), "tilted" (one of the faces the step tilts), "other"
    /// (not a face of the body the step works on), "busy" or "failed".
    Q_INVOKABLE QString setDraftNeutralFace(int index, const QString& bodyId, int faceNumber);
    /// The same with the helper plane made by the step `helperStep`, which must come before the
    /// draft. `setDatum(index, -1)` brings back the plane the step was made with.
    Q_INVOKABLE bool setDraftNeutralPlane(int index, const QString& helperStep);
    /// What the draft step at `index` tilts about: "values" (as made: the bottom of the body),
    /// "face" or "plane"; empty for any other step.
    Q_INVOKABLE QString draftNeutralKind(int index) const;
    /// "Round all vertical edges" of a body. A fresh box (made by a box step, not turned, with
    /// square corners) gets its corner radius set, which keeps it a basic shape; any other body
    /// gets a rounding step on its vertical edges. One undo step either way. Returns the id of
    /// the body that shows the result (empty when the body has no vertical edges or cannot be
    /// changed).
    Q_INVOKABLE QString roundVerticalEdges(const QString& bodyId);
    /// Where the arrow of a face stands: `valid`, a point on the face `x y z` (mm), the way it
    /// looks out of the body `dx dy dz` (unit) and `arrow`: the arrow is offered (the body is not a
    /// basic shape that has measure dots of its own). Not valid for a face that cannot be pulled.
    Q_INVOKABLE QVariantMap faceAnchor(const QString& bodyId, int number) const;
    /// Where the grip of an edge stands: `valid`, the middle of the edge `x y z` (mm) and the way
    /// into the body `dx dy dz` (unit). Not valid for an edge between faces that are not flat.
    Q_INVOKABLE QVariantMap edgeAnchor(const QString& bodyId, int number) const;
    /// The edges to add to a click on edge `number` of a body so that a whole run is taken:
    /// "chain" (the edges that run on tangentially from it), "face" (all edges of the face
    /// `number`), "vertical" (all vertical edges of the body, `number` unused). Numbers as in the
    /// mesh, sorted; empty for an unknown body.
    Q_INVOKABLE QVariantList edgesOf(const QString& bodyId, const QString& which, int number) const;
    Q_INVOKABLE int splitBody(const QString& bodyId);
    /// Splits as often as it takes for every part to fit the bed of the printer, in one undo step;
    /// a body that fits is split across its longest side in the middle. Joined with pegs (AP-3.7):
    /// the pegs grow out of the first part into the second, which gets holes with the play of the
    /// printer. Returns the step like `splitBody`.
    Q_INVOKABLE int splitForPrint(const QString& bodyId);
    /// Into how many parts `splitForPrint` cuts the body. 0: it cannot say, or it would be too
    /// many.
    Q_INVOKABLE int printPartCount(const QString& bodyId) const;
    /// True when the body is larger than the print bed of the printer in use on any side.
    Q_INVOKABLE bool exceedsBed(const QString& bodyId) const;
    Q_INVOKABLE QString combineBodies(const QStringList& bodyIds, const QString& mode);
    bool canPaste() const { return !m_clipboard.empty() || systemClipboardHasBodies(); }
    /// How far (mm) a copy lies from the original, in x and in y.
    static constexpr double kPasteOffset = 10.0;

    Q_INVOKABLE bool undo();
    Q_INVOKABLE bool redo();
    /// Goes to the state after `position` actions (0 = the beginning of this session).
    Q_INVOKABLE bool goToHistory(int position);

    /// A change that takes many small steps (dragging a handle): everything between
    /// `beginChange` and `commitChange` is one step in the history. `field` names what changes.
    Q_INVOKABLE void beginChange(const QString& field);
    Q_INVOKABLE void commitChange();
    /// Takes back everything since `beginChange` (the person pressed Esc).
    Q_INVOKABLE void cancelChange();

    // --- moving bodies (AP-1.6, ADR-0010) ---
    /// Where the chosen step puts its body (its values x, y, z in mm), or nothing when the step
    /// has no position and cannot be moved.
    std::optional<std::array<double, 3>> currentPosition() const;
    /// Starts moving the body of the chosen step: everything until `commitChange` is one step
    /// in the history ("Box moved"); `cancelChange` takes it back. False when it cannot move.
    Q_INVOKABLE bool beginMove();
    /// Puts the body of the chosen step at a new place: the position values that are given
    /// become these numbers; the others stay as they are (a formula typed there is kept).
    /// False when the step cannot move.
    bool moveCurrent(const std::array<std::optional<double>, 3>& position);

    // --- turning bodies (AP-1.6b, ADR-0010) ---
    /// How the chosen step turns its body (its values rotX, rotY, rotZ in degrees), or nothing
    /// when the step has no turn.
    std::optional<geo::Angles> currentTurn() const;
    /// The point the body of the chosen step turns about (mm): the middle of its box as the step
    /// makes it, before the turn. Nothing when the step cannot be turned.
    std::optional<geo::Point3d> currentTurnCentre() const;
    /// Starts turning the body of the chosen step: everything until `commitChange` is one step in
    /// the history ("Box turned"); `cancelChange` takes it back. False when it cannot turn.
    Q_INVOKABLE bool beginTurn();
    /// Gives the body of the chosen step a new turn: the values that differ from the present ones
    /// become these numbers; those that do not stay as they are (a formula typed there is kept).
    bool turnCurrent(const geo::Angles& angles);

    // --- making bodies larger or smaller in all directions alike (AP-1.6b2) ---
    /// The box that touches the body of the chosen step (mm, exactly: a turned cylinder or a
    /// sphere touches it). Nothing when the step has no body, or its body is from an older result.
    std::optional<geo::Bounds> currentBodyBounds() const;

    // Holes whose body was laid down after the cut are shown where the cut is now (AP-3.6e); the
    // values stay those of the step of the hole. For everything else both places are the same.
    /// From where the step puts the body of the current step to where it is shown. Stays as it is
    /// during a drag.
    geo::Transform3 currentShownPlace() const;
    /// The box round the body of the current step where it is shown.
    std::optional<geo::Bounds> currentShownBounds() const;
    /// The point the body of the current step turns about, where it is shown.
    std::optional<geo::Point3d> currentShownTurnCentre() const;
    /// The position values that move the body of the current step by `delta` as seen; only those
    /// that change.
    std::array<std::optional<double>, 3>
    positionAfterShownMove(const std::array<double, 3>& delta) const;
    /// The same for the shape that is being put down (AP-1.6c2: its size is needed to line it up
    /// with other bodies). Nothing while it has not been calculated yet.
    std::optional<geo::Bounds> placingBodyBounds() const;
    /// Starts making the body of the chosen step larger or smaller: everything until
    /// `commitChange` is one step in the history ("Box made larger to 150 %"); `cancelChange`
    /// takes it back. False when the step has no sizes or no place.
    Q_INVOKABLE bool beginScale();
    /// Has the current step sizes that can grow together? A gear has not (AP-4.8).
    bool canScale() const;
    /// Would the shape still be possible with every size times `factor` (from where `beginScale`
    /// started; checked without geometry)? Sizes stay between `kSmallestSize` and `kLargestSize`.
    bool acceptsScale(double factor) const;
    /// Every size of the step times `factor` (from where `beginScale` started; a formula is kept
    /// as `(formula) * factor`), and the place moved so that the body grows about `anchor` (mm):
    /// that point stays where it is. A place value that does not move keeps what was typed.
    bool scaleCurrent(double factor, const geo::Point3d& anchor);

    static constexpr double kSmallestSize = 0.01;
    static constexpr double kLargestSize = 2000.0;

    /// How finely bodies are tessellated for the screen (0 = basic, see render/detail.h). The
    /// view asks for more when the person zooms in; finer meshes are made in the background and
    /// replace the coarse ones when they are ready.
    Q_INVOKABLE void setDetailLevel(int level);
    int detailLevel() const { return m_detailLevel; }
    /// The level of the meshes that are on screen now (for tests and the log).
    int shownDetailLevel() const { return m_shownDetailLevel; }

    /// The view shows these triangles instead of the bodies they were made from (AP-3.8, see
    /// ExportController::setShowNet); an empty map: the bodies as always. A net whose body has
    /// another shape by now is not shown (rule 6). Nothing in the document changes.
    void setExportNets(std::map<core::BodyId, ExportNet> nets);
    /// The nets shown are about to be replaced: their lines become pale until then.
    void fadeExportNets();

signals:
    void recipeChanged();
    void measuresChanged();
    void variantsChanged();
    void bodiesChanged();
    void currentStepChanged();
    void stepValuesChanged();
    void calculatingChanged();
    void roughChanged();
    void repairChanged();
    void activeSketchChanged();
    void fontsChanged();
    void placingChanged();
    /// A shape was put down for good (dragged in or clicked): its step number and type.
    void shapePlaced(int step, const QString& type);
    void workplaneChanged();
    void clipboardChanged();
    /// A tool was not used on a hole because it would not cut any more: "holeGoesThrough" or
    /// "holeCannotCut" (`holeNotice` in MessageCatalog.qml).
    void bodyEditRefused(const QString& code);
    void historyChanged();
    void printerChanged();
    void printersChanged();
    void paletteChanged();
    /// The document's display unit for lengths changed (a new or opened document, P23b).
    void unitChanged();
    /// The document was replaced as a whole (a file was opened, a new project started): whatever
    /// was chosen or in progress is gone.
    void documentReplaced();
    /// A new result arrived: the names of the elements may be different now.
    void elementsChanged();
    /// A new scene for the 3D view.
    void sceneReady(std::shared_ptr<const fission::render::RenderScene> scene);

private:
    /// The step `index` and its type, if it is a generator.
    std::pair<const core::Feature*, const core::GeneratorType*> generatorAt(int index) const;
    /// The values of a step as they are worked out now, its defaults where there are none.
    core::ResolvedParams generatorParams(const core::Feature& step,
                                         const core::GeneratorType& type) const;
    bool setGeneratorValues(core::FeatureId id, const core::GeneratorValues& values,
                            const char* historyKey);
    QString addHelperDatum(const char* typeName, const QString& bodyId, int faceNumber,
                           const char* faceMode);
    void onEngineEvent(const core::RecomputeEvent& event);
    void applyResult(std::shared_ptr<const core::RecomputeResult> result);
    void requestRecompute();
    /// After the document changed by a command, undo or redo: show it, and calculate again
    /// unless `geometryChanged` is false (only a look changed).
    void documentChanged(bool geometryChanged = true);
    /// The named measures of the document as the number fields and the sketch formulas see them:
    /// the length measures of the last result, by name.
    core::NamedMeasures namedMeasureValues() const;
    void rebuildVariants();
    /// Runs one change of the variants; false when it was refused or something is being dragged.
    bool changeVariants(std::unique_ptr<core::Command> command);
    int stepIndexOf(const core::FeatureId& id) const;
    /// A step that works on faces of one body (AP-2.4): the faces become references in `slot`,
    /// `values` set parameters (as plain digits), the result takes over name and colour of the
    /// body. One transaction, one undo step. Empty when the body or a face cannot be used.
    int splitBodyWith(const QString& bodyId, const std::string& connector,
                      const std::vector<features::PrintCut>& cuts);
    std::vector<features::PrintCut> printCuts(const QString& bodyId) const;
    /// A file a new step brings into the project; it is named in the word `asset` of the step.
    struct ProjectFile {
        std::string name;
        std::vector<std::uint8_t> bytes;
    };
    /// What else belongs to the same undo step.
    using StepExtras = std::function<void(const core::Feature& step, const core::BodyId& body)>;
    QString addFaceStep(const QString& bodyId, const std::string& type,
                        const std::vector<std::uint32_t>& faceNumbers, const char* slot,
                        const std::map<std::string, double>& values, const std::string& transaction,
                        bool allowNone = false,
                        const std::map<std::string, std::string>& texts = {}, ProjectFile file = {},
                        const StepExtras& extras = {});
    /// The colours of the layers, as colours of their faces.
    void paintMotif(const core::Feature& step, const core::BodyId& body,
                    const std::vector<core::Color>& layers);
    /// The values of a new lettering step on the face: upright and as large as there is room.
    /// Empty when the face takes none.
    std::optional<std::map<std::string, double>> letteringValues(const QString& bodyId,
                                                                 int faceNumber, bool engrave,
                                                                 geo::LetteringSpec lettering,
                                                                 const QVariantList& clicked) const;
    void setCalculating(bool calculating);
    core::ShownPlace shownPlace(const core::BodyId& body) const;
    void holdPlace(const core::BodyId& body);
    void holdCurrentPlace();
    std::optional<geo::Bounds> shownBounds(const core::BodyId& body) const;
    /// The handles of `buildStepHandles` where the body is shown.
    QVariantList shownHandles(QVariantList handles) const;
    /// Ends the open transaction. Cuts that holes need are updated first, so that they are part
    /// of the same step (ADR-0011).
    void finishTransaction();
    // Steps that work on a body (document_model_edits.cpp, core/body_edit.h).
    bool usedUp(const core::BodyId& body) const;
    // Closes the transaction of a step on `edited`, with the cuts of holes. A hole that cuts and
    // could not cut any more afterwards: everything is taken back, `bodyEditRefused` says why.
    bool finishBodyEdit(const std::vector<core::BodyId>& edited);
    QVariantList dockHandles(const core::Feature& feature, const core::FeatureState& state) const;
    bool carryOntoPlace(const core::BodyId& from, const std::optional<core::FeatureId>& place);
    bool resultIsHole(const std::vector<core::BodyId>& bodies, const QString& mode) const;
    /// True when a body is marked as hole or a cut for a hole exists.
    bool hasCuttingParts() const;
    /// Runs one command and the cuts it needs as one step, described by `label`.
    bool executeWithCuts(std::unique_ptr<core::Command> command, core::CommandDescription label);
    void rebuildLists();
    void rebuildMeasures();
    void rebuildScene();
    /// Brings `m_unit` and the numbers (the QML singleton) to the unit of the document (P23b).
    void syncUnit();
    QVariantList buildStepValues() const;
    QVariantList buildStepTexts() const;
    QVariantList buildStepHandles() const;
    /// The arc grip for the angle of a draft step, placed on the first face it tilts.
    QVariantList draftHandles(const core::Feature& feature, const core::FeatureState& state) const;
    /// The arc for the angle of a tilted face (AP-2.4): centred on the hinge, its zero along the
    /// face, rising the way a growing angle takes the face.
    QVariantList tiltHandles(const core::Feature& feature, const core::FeatureState& state) const;
    /// The handles of a relief on a face: place, width and depth. They follow the face.
    QVariantList reliefHandles(const core::Feature& feature, const core::FeatureState& state) const;
    /// The box round a body of the last result; nothing when there is none.
    std::optional<geo::Bounds> boundsOfResult(const core::BodyId& id) const;
    /// The arrow for the softness of a step "smoothCombine" (AP-4.2).
    QVariantList meltHandles(const core::Feature& feature, const core::FeatureState& state) const;
    /// The grips of a deform step (AP-4.3): a ring for a twist, an arc for a bend, arrows else.
    QVariantList deformHandles(const core::Feature& feature, const core::FeatureState& state) const;
    /// Axis, side and reach of the body a deform step works on; nothing when they are not known.
    struct DeformPlace;
    std::optional<DeformPlace> deformPlace(const core::Feature& feature, double sideDegrees) const;
    void followBlendEdge(const core::Feature& feature, const core::FeatureState& state,
                         core::ResolvedParams& params) const;
    const core::BodyResult* dockableBody(const QString& body) const;
    bool repairsDock() const;
    void describeDock(const core::Feature& step, QVariantMap& entry) const;
    QVariantMap deletionOf(const std::vector<core::FeatureId>& steps) const;
    bool setValueQuietly(const core::FeatureId& id, const char* name, double value);
    /// Sets a value of a step, also one that its file is too old to have.
    std::unique_ptr<core::Command> valueCommand(const core::FeatureId& id, const std::string& name,
                                                std::string expression) const;
    /// A `place` step that does not turn yet gets the middle of its body to turn about.
    void anchorPlace(const core::FeatureId& id);
    bool isUnturnedPlace(const core::Feature& feature) const;
    std::pair<double, double> freeSpot() const;
    static std::uint64_t meshKey(const core::BodyResult& body) noexcept;

    std::shared_ptr<const geo::GeometryKernel> m_kernel;
    /// The one sketch solver of the application (null when there is none); the engine and the
    /// sketch commands hold a pointer to it.
    std::shared_ptr<const geo::SketchSolver> m_sketchSolver;
    std::shared_ptr<const geo::MeshKernel> m_meshKernel; ///< For free-form bodies; may be null.
    core::FeatureRegistry m_registry;
    // The reference being picked again (empty feature id = none).
    core::FeatureId m_repairFeature;
    core::FeatureId m_activeSketch; ///< empty = not sketching
    std::string m_repairSlot;
    std::size_t m_repairIndex = 0;
    core::ElementKind m_repairElementKind = core::ElementKind::face;
    // The values of the step when making it larger or smaller began (`beginScale`).
    struct ScaleStart {
        core::FeatureId id;
        std::vector<std::pair<std::string, core::Value>> sizes; ///< as typed
        std::array<core::Value, 3> place;                       ///< x, y, z as typed
        std::array<double, 3> placeValue{};
        core::ResolvedParams params;
    };
    std::optional<ScaleStart> m_scale;
    /// A combined body is made larger as all the parts it is made of (the first one is `m_scale`).
    std::vector<ScaleStart> m_scaleGroup;
    // The parts of a combined body when it is turned, as they were when the turn began.
    struct TurnStart {
        core::FeatureId id;
        std::array<core::Value, 3> place; ///< x, y, z as typed
        std::array<double, 3> placeValue{};
        std::array<core::Value, 3> turn; ///< rotX, rotY, rotZ as typed
        geo::Angles turnValue;
        geo::Point3d centreOffset; ///< the middle of the part before its turn, minus its foot
    };
    std::vector<TurnStart> m_turnGroup;
    geo::Point3d m_turnGroupCentre; ///< what the whole turns about: the middle of its box
    /// The parts of the chosen combined body can all turn / be made larger (each has the values
    /// for it); false for a part of a split (it has only a place).
    bool groupCanTurn(const core::Feature& step) const;
    std::optional<ScaleStart> scaleStartOf(const core::Feature& feature) const;
    bool acceptsScaleOf(const ScaleStart& start, double factor) const;
    bool applyScale(const ScaleStart& start, double factor, const geo::Point3d& anchor);
    core::History m_history;
    /// Takes the palette over from the settings of the document.
    void loadPalette();
    /// Another document is shown: what was chosen or in progress is over, everybody is told.
    void announceReplaced();
    /// Goes through the history with `move`; a restored version in between changes the document as
    /// a whole. False when `move` did nothing.
    template <class Move> bool travel(Move move);
    /// The hole that is being changed and where it is shown until the change is over.
    std::optional<std::pair<core::BodyId, geo::Transform3>> m_heldPlace;
    std::unique_ptr<ShownMeshes> m_shownMeshes;
    core::RecomputeCache m_cutCache; ///< for the cuts of holes (own memory: a separate calculation)
    std::shared_ptr<const core::RecomputeResult> m_result;
    std::optional<geo::Bounds> boundsOfFeature(const core::Feature& feature) const;
    /// The numbers x, y and z of a step, if it has a place. For a combined body the place of the
    /// first form it is made of (the target comes first).
    std::optional<std::array<double, 3>> positionOfFeature(const core::Feature& feature) const;
    /// The steps that put a body in its place: the step itself, or for a combined body all the
    /// steps of its parts, holes included (ADR-0011, they move together).
    std::optional<std::array<double, 3>> liveValues(const core::Feature& step) const;
    void collectForms(const core::Feature& step, std::vector<const core::Feature*>& out) const;
    /// Writes the turn and the foot of a seat into the step (one value after the other).
    void writeSeat(const core::FeatureId& id, const geo::Seat& seat);
    /// Pflege P8: re-seats the shape that was just put down on a wall with its sizes as they are
    /// now, so that its underside stays on the wall. Called inside the open step of a change, so
    /// that the re-seat is part of the same undo step. False (and nothing written) when there is
    /// no fresh seat, another command happened since, or a value cannot be worked out without the
    /// named measures: never seated with guessed sizes.
    bool reseatFresh();
    const core::Body* findBody(const QString& bodyId) const;

    // What was copied (also on the system clipboard, see clipboard_payload.h).
    using ClipboardEntry = ClipboardPart;
    /// Takes over what another Fission359 (or an earlier copy) left on the system clipboard.
    void takeSystemClipboard();
    bool systemClipboardHasBodies() const;
    std::string m_publishedClipboard; ///< what this model put there last
    std::vector<ClipboardEntry> m_clipboard;
    int m_pasted = 0; ///< how often this clipboard was pasted: the next copy lies further off
    std::shared_ptr<const render::RenderScene> m_scene;
    std::shared_ptr<const ElementNameMap> m_elementNames = std::make_shared<ElementNameMap>();
    Numbers* m_numbers = nullptr;
    QString m_unit = QStringLiteral("mm"); ///< the unit last pushed to the numbers (P23b)

    QVariantList m_recipe;
    QVariantList m_measureList;
    QVariantList m_variantList;
    QVariantList m_bodies;
    QVariantList m_stepValues;
    QVariantList m_stepTexts;
    QVariantList m_stepHandles;
    QStringList m_fontFamilies;
    bool m_placing = false;
    core::FeatureId m_placingFeature;
    double m_placingZ = 0.0;
    QString m_placingSurface;
    geo::Point3d m_placingCentre; ///< middle of the shape's box minus its foot (before a turn)
    bool m_placingOnFace = false; ///< the shape lies on a tilted face (it has a turn)
    /// The wall a shape was put down on (pflege P8): while nothing else happened since (same
    /// revision), a typed size keeps its underside on the wall.
    struct FreshSeat {
        core::FeatureId feature;
        geo::Point3d point;
        geo::Point3d normal;
        std::uint64_t revision = 0;
    };
    std::optional<FreshSeat> m_freshSeat;
    geo::Point3d m_placingSeatPoint;         ///< the last wall point of the shape being placed
    geo::Point3d m_placingSeatNormal;        ///< and the wall's outward direction
    std::uint64_t m_changeStartRevision = 0; ///< the revision when `beginChange` opened its step
    double m_workplaneZ = 0.0;
    QString m_workplaneBody;
    int m_currentStep = -1;
    core::FeatureId m_currentFeature; // the chosen step, by id so that undo cannot shift it
    bool m_calculating = false;
    std::uint64_t m_askedRevision = 0; ///< the revision the last calculation was asked for
    static QVariantMap textRing(const core::FeatureState& state);
    /// The size of a lettering that fits on a face with a border (0: none), and where: in the
    /// middle or, when that is taken, where the most room is.
    geo::TextRoom textRoomOn(const geo::Solid& solid, std::uint32_t faceId,
                             const geo::LetteringSpec& lettering, double degrees, double around,
                             double upright) const;
    geo::TextRoom textRoomOn(const features::InkGround& ground, const geo::SketchFrame& frame,
                             const geo::LetteringSpec& lettering, double degrees) const;
    /// The surface for lettering when the face is neither flat nor evenly round, or the body is
    /// free-form; nothing for the other faces.
    std::optional<features::InkGround> inkGroundOn(const core::BodyId& id,
                                                   std::uint32_t faceId) const;
    std::vector<std::uint32_t> letteringFaces(const QString& bodyId, int faceNumber) const;
    /// The facts of the face when it is a cylinder.
    std::optional<geo::RoundFace> roundFaceOn(const geo::Solid& solid, std::uint32_t faceId) const;
    std::string m_changeStartMode; ///< lettering: raised or engraved when `beginChange` came
    bool m_dragging = false;       // between the begin and the end of a drag
    bool m_draftAsked = false;     // the newest calculation asked for is a coarse one

    // Tessellations by result, made on the worker thread, read when the scene is put together.
    mutable std::mutex m_meshMutex;
    std::map<std::uint64_t, std::shared_ptr<const geo::TriangleMesh>> m_meshes;
    std::map<std::uint64_t, std::shared_ptr<const std::vector<geo::SnapPointGal>>>
        m_snapPoints; ///< by mesh key, guarded by m_meshMutex

    // Finer tessellations for the current zoom, by mesh key; made by a pool thread, used on the
    // interface thread only.
    void startDetailJob();
    void applyDetail(std::uint64_t generation, int level,
                     std::map<std::uint64_t, std::shared_ptr<const geo::TriangleMesh>> meshes);
    services::PrinterProfiles m_shippedProfiles; ///< used until setPrinterProfiles
    services::PrinterProfiles* m_profiles = &m_shippedProfiles;
    QString m_printerId{QStringLiteral("generic")};
    struct PaletteEntry {
        QString key; ///< "black" … for the filament colours, "custom" for the person's own
        QColor color;
        bool custom = false;
        QString name{}; ///< given by the person; empty: called after colour and material
        core::FilamentMaterial material = core::FilamentMaterial::plaMatte;
    };
    /// The filament of exactly this colour (the first one), or null.
    const PaletteEntry* filamentOf(const QColor& color) const;
    std::vector<PaletteEntry> m_palette;
    bool m_paletteDirty = false;
    std::uint64_t m_paletteStamp = 0;
    void paletteEdited();
    std::map<core::BodyId, ExportNet> m_exportNets;
    bool m_netsPale = false;
    std::uint64_t m_netSerial = 0; ///< tells the nets of one body with other values apart
    int m_detailLevel = 0;
    int m_shownDetailLevel = 0;
    std::uint64_t m_detailGeneration = 0;
    std::shared_ptr<std::atomic<std::uint64_t>> m_detailCurrent =
        std::make_shared<std::atomic<std::uint64_t>>(0);
    std::map<std::uint64_t, std::shared_ptr<const geo::TriangleMesh>> m_detailMeshes;
    QTimer m_detailTimer;
    // While a drag goes on, cuts of holes are looked at every so often (not at every move of the
    // mouse): a hole pulled onto or off a body cuts it live (rule 13).
    QTimer m_liveCutTimer;
    void scheduleLiveCuts();
    void liveCuts();
    QThreadPool m_detailPool;

    // Last: its thread must be stopped before the rest goes away.
    std::unique_ptr<core::RecomputeEngine> m_engine;
};

} // namespace fission::ui
