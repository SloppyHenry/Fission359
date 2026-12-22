// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "fission/core/sketch.h"
#include "fission/core/sketch_solve.h"
#include "fission/features/sketch_regions.h"
#include "fission/interaction/sketch_edit.h"
#include "fission/interaction/sketch_offset.h"
#include "fission/interaction/sketch_pattern.h"
#include "fission/interaction/sketch_snap.h"
#include "fission/interaction/sketch_tool.h"
#include "fission/render/camera.h"
#include "fission/ui/sketch_region_worker.h"

namespace fission::render {
struct HandleGraphics;
}

namespace fission::ui {

class DocumentModel;
class SelectionController;
class Viewport3D;

/// The sketch mode (AP-2.1b, ADR-0013): choosing the plane to draw on, being in the sketch, and
/// leaving it again.
///
///  - `start()` (the button "Sketch"): the next click on a flat face, or on the bed, makes a new
///    sketch step on it. A click on a curved face makes no step and says why (`notice`).
///  - In the sketch: the view looks squarely at the plane, the other bodies are pale, a grid lies
///    on the plane and the pointer catches on the sketch (a marker shows where). The drawing
///    tools (AP-2.1c1: line, rectangle, circle, point, helper line) are `chooseTool`; the logic of
///    each is `interaction::SketchTool`, this class wires it to the view and the document.
///  - `finish()` (the button "Done", Esc): an empty sketch is removed again (a normal command), the
///    view returns to where it was.
/// The controller changes the document only through `DocumentModel` (commands).
class SketchController : public QObject {
    Q_OBJECT
    /// Waiting for the click that chooses the plane.
    Q_PROPERTY(bool picking READ picking NOTIFY stateChanged)
    /// In a sketch (the plane may still be being calculated, see `planeReady`).
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    /// Picking or in a sketch: Esc, the hint line and the view belong to the sketch mode.
    Q_PROPERTY(bool engaged READ engaged NOTIFY stateChanged)
    /// A drawing tool is on; Esc ends it before it ends the sketch.
    Q_PROPERTY(bool toolActive READ toolActive NOTIFY toolChanged)
    /// The tool: "" (none), "line", "rectangle", "circle", "point", "arc", "slot", "polygon",
    /// "spline" (the curve), "trim" or "extend" (AP-2.1e1), "offset" or "fillet" (AP-2.1e2:
    /// variant 0 rounds a corner, 1 chamfers it), "mirror" or "pattern" (AP-2.1e3: variant 0 a row,
    /// 1 round a point); and
    /// its variant (rectangle: 0 two corners, 1 middle and corner; circle: 0 middle and radius,
    /// 1 three points; arc: 0 three points, 1 middle, start and end; polygon: 0 corner, 1 middle
    /// of a side).
    Q_PROPERTY(QString tool READ toolName NOTIFY toolChanged)
    Q_PROPERTY(int toolVariant READ toolVariant NOTIFY toolChanged)
    /// The switch "Helper line": what is drawn is an aid (dashed). Alt does the same while held.
    Q_PROPERTY(bool helperLine READ helperLine WRITE setHelperLine NOTIFY toolChanged)
    /// An element is being pulled (the first click was made).
    /// The kaleidoscope mode of the sketch (AP-4.9b): on, number of segments, mirrored.
    Q_PROPERTY(bool kaleidoscopeOn READ kaleidoscopeOn NOTIFY kaleidoscopeChanged)
    Q_PROPERTY(int kaleidoN READ kaleidoN NOTIFY kaleidoscopeChanged)
    Q_PROPERTY(bool kaleidoMirror READ kaleidoMirror NOTIFY kaleidoscopeChanged)
    /// Its centre on the sketch plane (mm).
    Q_PROPERTY(double kaleidoU READ kaleidoU NOTIFY kaleidoscopeChanged)
    Q_PROPERTY(double kaleidoV READ kaleidoV NOTIFY kaleidoscopeChanged)
    Q_PROPERTY(bool drawing READ drawing NOTIFY draftChanged)
    /// How many clicks of the element being pulled are made (0 when none): the hint line.
    Q_PROPERTY(int placed READ placed NOTIFY draftChanged)
    /// An arc is being pulled from the end of the last line (AP-2.1c2): the hint line.
    Q_PROPERTY(bool pullingArc READ pullingArc NOTIFY draftChanged)
    /// The numbers of the element being pulled: { valid, x, y (item pixels, where they belong),
    /// fields: [{ name, value, typed }] } with the names "length", "angle", "width", "height",
    /// "radius", "sides"; just { valid: false } when nothing is pulled.
    Q_PROPERTY(QVariantMap readout READ readout NOTIFY draftChanged)
    /// The plane of the sketch is known, grid and catching work.
    Q_PROPERTY(bool planeReady READ planeReady NOTIFY stateChanged)
    /// The id of the step being sketched in, empty when none.
    Q_PROPERTY(QString step READ step NOTIFY stateChanged)
    /// Where the pointer catches: { valid, u, v, kind (none | point | middle | alignment | grid),
    /// element, guides }; just { valid: false } when it is not over the plane.
    Q_PROPERTY(QVariantMap snap READ snap NOTIFY snapChanged)
    /// The distance (mm) of the grid lines now, 0 without a plane.
    Q_PROPERTY(double gridStep READ gridStep NOTIFY snapChanged)
    Q_PROPERTY(QColor gridColour MEMBER m_gridColour NOTIFY coloursChanged)
    Q_PROPERTY(QColor gridMajorColour MEMBER m_gridMajorColour NOTIFY coloursChanged)
    Q_PROPERTY(QColor elementColour MEMBER m_elementColour NOTIFY coloursChanged)
    /// The colour of the elements that can still move (AP-2.2c1).
    Q_PROPERTY(QColor freeColour MEMBER m_freeColour NOTIFY coloursChanged)
    Q_PROPERTY(QColor guideColour MEMBER m_guideColour NOTIFY coloursChanged)
    Q_PROPERTY(QColor markerColour MEMBER m_markerColour NOTIFY coloursChanged)
    Q_PROPERTY(QColor draftColour MEMBER m_draftColour NOTIFY coloursChanged)
    /// The piece that trimming would take away (AP-2.1e1).
    Q_PROPERTY(QColor trimColour MEMBER m_trimColour NOTIFY coloursChanged)
    /// Elements that follow an edge of a body (AP-2.1f).
    Q_PROPERTY(QColor linkedColour MEMBER m_linkedColour NOTIFY coloursChanged)
    /// The last edit was refused because it touches elements that follow an edge: the hint offers
    /// "Let go of the link" (`releaseLinks`).
    Q_PROPERTY(bool linkedBlocked READ linkedBlocked NOTIFY blockedChanged)
    /// The regions of the sketch (AP-2.1g): closed areas, calculated in the background (the old
    /// ones stay until the new ones are there). The one under the pointer (no tool on) is
    /// `hoveredRegion`, the one a click chose is `selectedRegion` (ids, see
    /// `features::SketchRegionInfo`; empty: none). Choosing is a state of the view, not a step.
    Q_PROPERTY(int regionCount READ regionCount NOTIFY regionsChanged)
    Q_PROPERTY(QString selectedRegion READ selectedRegion NOTIFY regionsChanged)
    Q_PROPERTY(QString hoveredRegion READ hoveredRegion NOTIFY regionsChanged)
    /// The shading of the regions (the accent; the controller sets the see-through).
    Q_PROPERTY(QColor regionColour MEMBER m_regionColour NOTIFY coloursChanged)
    /// A number that belongs to the last `notice` (the biggest radius that fits, in mm).
    Q_PROPERTY(double noticeNumber READ noticeNumber NOTIFY noticeNumberChanged)
    /// The ids of the chosen elements (no tool on; at most two, for a measure, AP-2.2b).
    Q_PROPERTY(QStringList selectedElements READ selectedElements NOTIFY selectionChanged)
    /// The labels of the measures of the sketch for the view: one map per measure with
    /// { id, kind, expression (as typed), text, x, y, z (the anchor in space), conflict }.
    Q_PROPERTY(QVariantList measureLabels READ measureLabels NOTIFY measuresChanged)
    /// The marks of the rules of the sketch for the view (AP-2.2c3): one map per rule with
    /// { id, kind, x, y, z (the anchor in space), slot (how many earlier marks share the same
    /// anchor element, so the view can place them side by side), conflict, doubled }.
    Q_PROPERTY(QVariantList ruleMarks READ ruleMarks NOTIFY measuresChanged)
    /// How many elements can still move (AP-2.2c1); drawn in `freeColour`.
    Q_PROPERTY(int freeCount READ freeCount NOTIFY freedomChanged)
    /// True when the sketch has elements and nothing can move any more (AP-2.2c1).
    Q_PROPERTY(bool fullyFixed READ fullyFixed NOTIFY freedomChanged)
    /// The rules and measures that contradict each other (AP-2.2d), in the solver's order: one
    /// map per entry with { id, kind, measure (true for a measure), text (the measure's label) }.
    Q_PROPERTY(QVariantList conflicts READ conflicts NOTIFY solveStateChanged)
    /// The rules and measures that follow from the others already, the same maps (AP-2.2d).
    Q_PROPERTY(QVariantList doubled READ doubled NOTIFY solveStateChanged)
    /// The solver found no solution for another reason, no contradiction named (AP-2.2d).
    Q_PROPERTY(bool solveFailed READ solveFailed NOTIFY solveStateChanged)

public:
    SketchController(DocumentModel* model, SelectionController* selection,
                     QObject* parent = nullptr);

    void attach(Viewport3D* viewport);

    bool picking() const noexcept { return m_mode == Mode::picking; }
    bool active() const noexcept { return m_mode == Mode::sketching; }
    bool engaged() const noexcept { return m_mode != Mode::idle; }
    bool toolActive() const noexcept {
        return m_mode == Mode::sketching && m_tool.kind() != interaction::SketchToolKind::none;
    }
    QString toolName() const;
    int toolVariant() const noexcept { return m_tool.variant(); }
    bool helperLine() const noexcept { return m_tool.helperLine(); }
    void setHelperLine(bool on);
    bool drawing() const noexcept { return toolActive() && (m_tool.busy() || editDrafting()); }
    int placed() const noexcept {
        if (copyTool()) {
            return copyPlaced();
        }
        return editDrafting() && m_tool.kind() == interaction::SketchToolKind::offset
                   ? 1
                   : static_cast<int>(m_tool.placedCount());
    }
    double noticeNumber() const noexcept { return m_noticeNumber; }
    bool linkedBlocked() const noexcept { return !m_blocked.empty(); }
    bool pullingArc() const noexcept { return drawing() && m_tool.dragging(); }
    QVariantMap readout() const { return m_readout; }
    bool planeReady() const noexcept { return m_mode == Mode::sketching && m_planeReady; }
    QString step() const { return m_step; }
    /// A point of the sketch is being dragged live (no tool on, AP-2.2c4).
    bool draggingPoint() const noexcept { return m_pointDrag != nullptr; }
    /// The centre of the kaleidoscope is being dragged (no tool on, AP-4.9e).
    bool draggingCentre() const noexcept { return m_centreDragBefore.has_value(); }
    QVariantMap snap() const { return m_snapMap; }
    double gridStep() const noexcept { return m_gridStep; }

    bool kaleidoscopeOn() const noexcept { return m_kaleido.has_value(); }
    int kaleidoN() const noexcept { return m_kaleido ? m_kaleido->n : 6; }
    bool kaleidoMirror() const noexcept { return m_kaleido && m_kaleido->mirror; }
    double kaleidoU() const noexcept { return m_kaleido ? m_kaleido->centre.u : 0.0; }
    double kaleidoV() const noexcept { return m_kaleido ? m_kaleido->centre.v : 0.0; }
    /// Switches the kaleidoscope mode of the open sketch on (6 segments, or the last setting) or
    /// off: one undo step.
    Q_INVOKABLE void toggleKaleidoscope();
    /// A way of the kaleidoscope in the tool's menu: 0..5 the number of segments (3, 4, 5, 6, 8,
    /// 12), 6 turns "mirrored" on or off. Switches the mode on if it is off. One undo step.
    Q_INVOKABLE void chooseKaleidoscopeWay(int way);
    /// Sets the mode as typed: `n` segments (2 to 32), mirrored or not. False when `n` is out of
    /// range (a hint tells why).
    Q_INVOKABLE bool setKaleidoscope(int n, bool mirror);
    /// Puts the centre of the kaleidoscope at (u, v), mm on the sketch plane: one undo step. The
    /// elements stay. False when the mode is off. With no tool on the centre can be dragged, too.
    Q_INVOKABLE bool setKaleidoscopeCentre(double u, double v);

    /// Starts choosing the plane. Does nothing while a sketch mode is on.
    Q_INVOKABLE void start();
    /// The click on a flat face of a body (`body`, face `number`) or on the bed. Return true when a
    /// sketch step was made and the sketch mode is on.
    Q_INVOKABLE bool pickFace(const QString& body, int number);
    Q_INVOKABLE bool pickGround();
    /// The click on a helper plane (AP-2.12c): the sketch lies on the plane of the helper plane
    /// step `step` (an id) and follows it when it moves.
    Q_INVOKABLE bool pickHelperPlane(const QString& step);
    /// "Done": ends the sketch mode. An empty sketch disappears.
    Q_INVOKABLE void finish();
    /// Esc: ends a tool, else the sketch, else the choosing of the plane.
    Q_INVOKABLE void escape();
    /// Double click on a sketch step in the recipe: opens the sketch mode on it. False (with a
    /// `notice`) when the step has no plane, e.g. because its face cannot be found any more.
    Q_INVOKABLE bool reopen(int stepIndex);

    /// The pointer is over the plane along this line of sight; `pixelsPerMillimetre` is the zoom.
    /// What the pointer catches shows as the marker and the aid lines. (The view calls this when
    /// the pointer moves; tests call it directly.)
    void pointAt(const interaction::PlaneRay& ray, double pixelsPerMillimetre);
    /// The pointer left the plane.
    void pointerGone();

    // --- drawing (AP-2.1c1) ---
    /// Chooses a tool by its name ("line", "rectangle", "circle", "point"; "" for none) and
    /// variant (-1: the one used last with that tool). Does nothing outside a sketch. Choosing
    /// the tool that is on drops the element being pulled. The tool stays on after each element.
    Q_INVOKABLE void chooseTool(const QString& name, int variant = -1);
    Q_INVOKABLE void toggleHelperLine();
    /// A click on the plane along this line of sight (`alt`: the key that makes a helper line is
    /// held, `add`: Shift is held, the click adds to the chosen elements). The point is the one the
    /// pointer catches (Shift off). The view calls this for each click; tests call it directly.
    void clickAt(const interaction::PlaneRay& ray, double pixelsPerMillimetre, bool alt = false,
                 bool add = false);
    /// A double click: ends a chain of lines.
    Q_INVOKABLE void doubleClick();
    /// The left button goes down / the pointer moves with it held / it goes up (AP-2.1c2). Pressed
    /// on the end of the last line of a chain and pulled on (more than 6 pixels), the line gets a
    /// tangential arc; letting go sets it. The view calls these; tests call them directly.
    void pressAt(const interaction::PlaneRay& ray, double pixelsPerMillimetre);
    void dragTo(const interaction::PlaneRay& ray, double pixelsPerMillimetre);
    /// `dragged` = the pointer moved far enough to count as a drag (else a click follows).
    void releaseAt(const interaction::PlaneRay& ray, double pixelsPerMillimetre, bool alt = false,
                   bool dragged = true);
    /// A number typed for field 0 or 1 of the element being pulled (millimetres, or degrees for
    /// the angle); the element follows at once. NaN takes the number back.
    Q_INVOKABLE void setTyped(int field, double value);
    /// Enter in the mirror and pattern tools (the button "Continue" of the hint line): goes on from
    /// choosing the elements to the second step. Nothing without a choice (AP-2.1e3).
    Q_INVOKABLE void proceed();
    // --- taking over edges (AP-2.1f) ---
    /// With the tool "takeover": a click on an edge of a body takes it over (a line, circle or arc
    /// that follows the edge), a click on a face away from its edges takes over every edge of its
    /// border. `kind` is a `core::SelectableKind` (edge or face). One step of the history. Says
    /// why when nothing was taken ("cannotTake", "edgeTaken", "edgesSome"). The view calls this
    /// for the click of the pick pass; tests call it directly.
    Q_INVOKABLE bool takeOver(const QString& body, int kind, int number);
    /// The same for the face or edge with this name ("F1/box/top"), for tests and `--simulate`.
    Q_INVOKABLE bool takeOverNamed(const QString& name);
    /// "Let go of the link": the elements the last refused edit touched stop following their edges
    /// (one step of the history). False when there are none.
    Q_INVOKABLE bool releaseLinks();
    /// Backspace: takes the last point of the curve being drawn back (AP-2.1d).
    Q_INVOKABLE void removeLastPoint();
    /// Takes all typed numbers back (the element follows the pointer again).
    Q_INVOKABLE void clearTyped();
    /// Enter: sets the element as the typed numbers and the pointer make it.
    Q_INVOKABLE void acceptTyped();
    /// How many numbers can be typed now (0 when nothing is pulled).
    Q_INVOKABLE int fieldCount() const {
        return editDrafting() ? (patternReadout() ? 2 : 1) : drawing() ? m_tool.fieldCount() : 0;
    }
    // --- regions (AP-2.1g) ---
    int regionCount() const noexcept {
        return static_cast<int>(m_regionWorker.regions().regions.size());
    }
    QString selectedRegion() const { return QString::fromStdString(m_selectedRegion); }
    QString hoveredRegion() const { return QString::fromStdString(m_hoverRegion); }
    const features::SketchRegionSet& regions() const noexcept { return m_regionWorker.regions(); }
    /// The regions are being worked out.
    bool regionsBusy() const noexcept { return m_regionWorker.busy(); }
    /// Waits for the background calculation (tests, `--simulate`); true when it is done.
    bool waitForRegions(int milliseconds) { return m_regionWorker.waitUntilIdle(milliseconds); }
    double regionMilliseconds() const noexcept { return m_regionWorker.lastMilliseconds(); }
    /// Esc with no tool, or a click beside every region: lets go of the chosen region.
    void clearRegionSelection();
    /// For "Pull" (AP-2.3b2): the chosen region with the step and the point on the sketch plane
    /// (u, v in mm) where the click chose it, as { "step", "region", "u", "v" } for
    /// `DocumentModel::addExtrude`. An empty map when no region is chosen.
    Q_INVOKABLE QVariantMap regionPull() const;
    /// Where the arrow over the chosen area stands (AP-2.3): a point of the area (x, y, z in mm)
    /// and the way out of the sketch plane (dx, dy, dz, unit vector). Empty while no area is
    /// chosen. Follows `regionsChanged`.
    Q_INVOKABLE QVariantMap regionGrip() const;
    /// The elements of the sketch as the controller knows them (the document's; for tests).
    const std::vector<core::SketchElement>& elements() const noexcept { return m_elements; }
    /// The ids of the chosen elements (no tool on, in the order they were chosen).
    QStringList selectedElements() const;
    /// The labels of the measures of the sketch, one map per measure (see the property).
    QVariantList measureLabels() const;
    /// The marks of the rules of the sketch, one map per rule (see the property, AP-2.2c3).
    QVariantList ruleMarks() const;
    /// The contradicting rules and measures, one map per entry (see the property, AP-2.2d).
    QVariantList conflicts() const;
    /// The doubled (redundant) rules and measures, one map per entry (see the property, AP-2.2d).
    QVariantList doubled() const;
    /// True when the solver found no solution for another reason (AP-2.2d).
    bool solveFailed() const noexcept { return m_solveFailed; }
    /// How many elements can still move (AP-2.2c1).
    int freeCount() const noexcept { return static_cast<int>(m_movable.size()); }
    /// True when the sketch has elements and nothing can move any more (AP-2.2c1).
    bool fullyFixed() const noexcept {
        return !m_elements.empty() && m_dof == 0 && m_movable.empty();
    }
    /// The measure kind for the chosen elements (AP-2.2b): "length" for one line, "diameter" for
    /// one circle, "radius" for one arc; for two lines "distance" when they are parallel, else
    /// "angle"; "" otherwise.
    Q_INVOKABLE QString measureKindForSelection() const;
    /// Adds a measure of that kind for the chosen elements and solves the sketch again; on success
    /// the choice stays. False when nothing is chosen or the model refuses.
    Q_INVOKABLE bool setMeasureForSelection(const QString& expression);
    /// The rule kinds that fit the chosen elements, in order: one line → "horizontal", "vertical",
    /// "fixed"; one circle or arc → "fixed"; two lines → "parallel", "perpendicular", "equal";
    /// a line and a circle/arc → "tangent"; two circles/arcs → "equal", "concentric", "tangent";
    /// empty for anything else (points, splines, nothing chosen).
    Q_INVOKABLE QStringList rulesForSelection() const;
    /// Adds a rule of that kind for the chosen elements and solves the sketch again; on success
    /// the choice stays. The elements go in the order they were chosen, the line first for
    /// "tangent" (the solver takes {line, circle|arc}). False when the kind does not fit the
    /// choice or the model refuses.
    Q_INVOKABLE bool addRuleForSelection(const QString& kind);
    /// Changes the value of the measure with this "R" id and solves again.
    Q_INVOKABLE bool changeMeasure(const QString& id, const QString& expression);
    /// Removes the rule or measure with this "R" id.
    Q_INVOKABLE bool removeMeasure(const QString& id);
    /// Removes the rule with this "R" id (AP-2.2c3); one step of the history.
    Q_INVOKABLE bool removeRule(const QString& id);

signals:
    void stateChanged();
    void kaleidoscopeChanged();
    void snapChanged();
    void coloursChanged();
    /// The tool, its variant or the helper switch changed.
    void toolChanged();
    /// The element being pulled (or its numbers) changed.
    void draftChanged();
    /// An element was finished and is in the document; typing ends.
    void elementDone();
    /// A sentence to tell the person, as a hint (never a dialog): "curvedFace" (sketches only go
    /// on flat faces), "faceUnusable" (this face cannot be drawn on), "needsHelp" (the sketch has
    /// no plane at the moment), "collinear" (three points on one line make no circle), "tooSmall"
    /// (shorter than 0.01 mm: nothing was drawn), "badSides" (the polygon has 3 to 64 sides),
    /// "kaleidoFolded" (a point outside the first segment was turned back into it; once per
    /// session), "kaleidoBadN" (the number of segments is 2 to 32), "curveFailed" (the kernel could
    /// make no curve through the points; nothing was added), "curvePartial" (a curve that is
    /// crossed cannot be trimmed in part yet), "nothingToExtend" (no curve in the way of the end),
    /// "editFailed" (the crossings could not be calculated). AP-2.1e2: "curveOffset",
    /// "offsetTooBig", "offsetCrossing" (offsetting), "curveCorner", "noCorner" (nothing near),
    /// "notACorner" (they go on smoothly), "cornerTooBig" and "chamferTooBig" (with `noticeNumber`:
    /// the biggest that fits).
    void notice(const QString& code);
    void noticeNumberChanged();
    void blockedChanged();
    /// The regions, the chosen one or the one under the pointer changed.
    void regionsChanged();
    /// The chosen elements changed (AP-2.2b).
    void selectionChanged();
    /// The measures of the sketch changed (AP-2.2b).
    void measuresChanged();
    /// The elements that can still move changed (AP-2.2c1).
    void freedomChanged();
    /// The contradicting or doubled rules and measures, or the failure, changed (AP-2.2d).
    void solveStateChanged();

private:
    /// What a bare number means in this document: 1 for millimetres, 25.4 for inches.
    double documentUnitMillimetres() const;
    enum class Mode { idle, picking, sketching };

    void beginOn(const QString& stepId);
    void leave(bool removeIfEmpty);
    void onModelChanged();
    void onPicked(int intent, bool extend, const QString& body, int kind, int number);
    void onPointerMoved(double x, double y);
    void refresh();
    const std::vector<core::SketchPoint>* curveOf(const core::SketchElement& element);
    double baseStep() const;
    void applyStep(const interaction::SketchToolStep& step);
    void updateDraft();
    // trimming and extending (AP-2.1e1)
    bool editingTool() const noexcept;
    const interaction::SketchTrimmer* trimmer();
    void updateEditHover(const core::SketchPoint& raw);
    void markAlong(const core::SketchPoint& from, const core::SketchPoint& to);
    void commitTrim();
    void commitExtend();
    bool applyEdit(const interaction::SketchEdit& edit, const QString& action);
    // offsetting and rounding or chamfering corners (AP-2.1e2)
    bool offsetTool() const noexcept {
        return toolActive() && m_tool.kind() == interaction::SketchToolKind::offset;
    }
    bool cornerTool() const noexcept {
        return toolActive() && m_tool.kind() == interaction::SketchToolKind::fillet;
    }
    bool chamfering() const noexcept { return cornerTool() && m_tool.variant() == 1; }
    /// A chain is picked, or a corner is under the pointer: a number can be typed.
    bool editDrafting() const noexcept {
        return (offsetTool() && m_chain) || patternReadout() ||
               (cornerTool() && (m_pressedCorner || (m_hoverCorner && !m_hoverCorner->curve)));
    }
    // mirroring and patterns (AP-2.1e3)
    bool copyTool() const noexcept {
        return toolActive() && (m_tool.kind() == interaction::SketchToolKind::mirror ||
                                m_tool.kind() == interaction::SketchToolKind::pattern);
    }
    bool patternTool() const noexcept {
        return toolActive() && m_tool.kind() == interaction::SketchToolKind::pattern;
    }
    /// The pattern's second step with its start (or middle) set: count and distance can be typed.
    bool patternReadout() const noexcept { return patternTool() && m_second && m_anchor; }
    /// For the hint line: 0 nothing chosen, 1 something chosen (Enter goes on), 2 second step, 3
    /// second step with the start (middle) of the pattern set.
    int copyPlaced() const noexcept {
        return !m_second ? (m_picked.empty() ? 0 : 1) : (m_anchor ? 3 : 2);
    }
    // taking over edges (AP-2.1f)
    bool takeOverActive() const noexcept {
        return toolActive() && m_tool.kind() == interaction::SketchToolKind::takeOver;
    }
    void applyPickFilter();
    /// The ids among the moved and removed elements of `edit` that follow an edge.
    std::vector<std::string> linkedIn(const interaction::SketchEdit& edit) const;
    std::vector<std::string> chainIds(const std::string& id) const;
    void updateCopyHover(const core::SketchPoint& raw);
    interaction::SketchCopyResult patternResult(const core::SketchPoint& pointer);
    std::optional<std::string> axisNear(const core::SketchPoint& raw) const;
    void commitCopy();
    void applyCopy(const interaction::SketchCopyResult& result, const QString& action);
    void forgetCopy();
    void updateOffsetHover(const core::SketchPoint& raw);
    void updateCornerHover(const core::SketchPoint& raw);
    double cornerValue(const interaction::SketchCorner& corner, const core::SketchPoint& raw);
    void commitOffset();
    void commitCorner();
    void say(const QString& code, double number = 0.0);
    // regions (AP-2.1g)
    void onRegionsChanged();
    void hoverRegionAt(const core::SketchPoint& at);
    void clickRegion(const interaction::PlaneRay& ray, double pixelsPerMillimetre);
    void drawRegions(render::HandleGraphics& out, double lift) const;
    // choosing elements for a measure (AP-2.2b)
    bool elementSelected(const std::string& id) const noexcept;
    void clearElementSelection();
    std::optional<core::SketchPoint> measureAnchor(const core::SketchMeasure& measure) const;
    /// The anchor of a rule on the plane (AP-2.2c3): its first element (a point reference
    /// "L1.0" gives that point, else the element's own anchor point). Nothing when the element
    /// is not found.
    std::optional<core::SketchPoint>
    ruleAnchor(const core::SketchRule& rule,
               const std::vector<core::SketchElement>& elements) const;
    /// The entries of `ids` (rule and measure ids) as maps for the view (AP-2.2d): each id is
    /// looked up in the rules and measures of the step; an unknown id gets no entry.
    QVariantList constraintEntries(const std::vector<std::string>& ids) const;
    void forgetEdit();
    void onClicked(double x, double y);
    void onPressed(double x, double y);
    void onDragged(double x, double y);
    void onReleased(double x, double y, bool dragged);
    void onDoubleClicked(double x, double y);
    // a live drag of sketch points with no tool on (AP-2.2c4)
    /// What a press at `at` holds, as solver point ids ("L1.1"): the nearest point of a movable
    /// element within the catch radius, else a whole line or the rim point of a circle near the
    /// pointer, else nothing.
    std::vector<std::string> dragPointsAt(const core::SketchPoint& at,
                                          double pixelsPerMillimetre) const;
    /// Ends a point drag: the state goes and the elements go back to before the drag.
    void resetPointDrag();

    QPointer<DocumentModel> m_model;
    QPointer<SelectionController> m_selection;
    QPointer<Viewport3D> m_viewport;
    Mode m_mode = Mode::idle;
    QString m_step;
    bool m_planeReady = false;
    bool m_cameraTurned = false;
    /// The kaleidoscope setting of the open sketch (AP-4.9b), the one used last, and whether the
    /// hint about a point that was turned back has been shown (once per session).
    std::optional<core::SketchKaleidoscope> m_kaleido;
    core::SketchKaleidoscope m_kaleidoLast;
    bool m_foldNoticed = false;
    /// The points of `batch` turned back into the first segment; true when one moved.
    bool foldIntoSegment(interaction::SketchBatch& batch) const;
    core::SketchPlane m_plane;
    std::vector<core::SketchElement> m_elements;
    std::vector<std::string> m_movable; ///< the elements that can still move (AP-2.2c1)
    int m_dof = -1;                     ///< directions the sketch can still move in (-1: unknown)
    /// The rules and measures that contradict each other, after solving (AP-2.2d).
    std::vector<std::string> m_conflicting;
    /// The rules and measures that follow from the others already (AP-2.2d).
    std::vector<std::string> m_redundant;
    /// The solver found no solution for another reason (AP-2.2d).
    bool m_solveFailed = false;
    std::optional<render::CameraPose> m_previousPose;
    double m_gridStep = 0.0;
    double m_pixelsPerMillimetre = 2.0;
    std::optional<interaction::SketchSnap> m_caught;
    QVariantMap m_snapMap;
    interaction::SketchTool m_tool;
    std::array<int, 16> m_variants{}; ///< the variant last used with each tool
    struct CachedCurve {
        std::vector<core::SketchPoint> through;
        std::vector<core::SketchPoint> line; ///< empty: the kernel refused
    };
    std::vector<CachedCurve> m_curves; ///< the curves of splines drawn lately
    interaction::SketchDraft m_draft;
    QVariantMap m_readout;
    // trimming and extending (AP-2.1e1)
    std::optional<interaction::SketchTrimmer> m_trimmer; ///< of the elements as they are now
    std::optional<interaction::SketchPiece> m_hoverPiece;
    std::vector<interaction::SketchPiece> m_marked; ///< the pieces a stroke has gone over
    std::optional<interaction::SketchExtension> m_hoverExtension;
    std::optional<core::SketchPoint> m_rawPointer; ///< the pointer on the plane, not caught
    bool m_stroking = false;
    // offsetting and corners (AP-2.1e2)
    std::optional<interaction::SketchChain> m_chain; ///< the chain picked to offset
    std::vector<std::string> m_hoverIds;             ///< the elements to show under the pointer
    std::optional<interaction::SketchCorner> m_hoverCorner;
    std::optional<interaction::SketchCorner> m_pressedCorner;
    std::optional<core::SketchPoint> m_pressAt;
    bool m_cornerDragged = false;
    std::optional<double> m_typedValue;         ///< the number typed (distance, radius)
    double m_editValue = 0.0;                   ///< the number shown in the bubble
    double m_lastRadius = 2.0;                  ///< the radius used last (mm)
    double m_lastChamfer = 2.0;                 ///< the chamfer distance used last (mm)
    std::vector<core::SketchElement> m_preview; ///< what the edit would add
    // mirroring and patterns (AP-2.1e3)
    std::vector<std::string> m_picked;         ///< the elements to copy
    bool m_second = false;                     ///< the second step (the axis, the row, the circle)
    std::optional<core::SketchPoint> m_anchor; ///< pattern: the start of the row, the middle
    std::optional<double> m_patTyped[2];       ///< count, then distance (row) or angle (circle)
    std::array<int, 2> m_patCount{3, 6};       ///< the count used last: row, circle
    int m_shownCount = 0;
    double m_noticeNumber = 0.0;
    std::vector<std::string> m_blocked; ///< linked elements the last refused edit touched

    QColor m_gridColour{0x3A, 0x3D, 0x43};
    QColor m_gridMajorColour{0x55, 0x59, 0x61};
    QColor m_elementColour{0xE8, 0xEA, 0xED};
    QColor m_freeColour{0x4C, 0x8D, 0xF6};
    QColor m_guideColour{0x4C, 0x8D, 0xFF};
    QColor m_markerColour{0x4C, 0x8D, 0xFF};
    QColor m_draftColour{0x4C, 0x8D, 0xFF};
    QColor m_trimColour{0xF0, 0x5A, 0x5A};
    QColor m_linkedColour{0x7F, 0xB0, 0xFF};
    QColor m_regionColour{0x4C, 0x8D, 0xFF};
    SketchRegionWorker m_regionWorker;
    std::string m_selectedRegion;
    std::string m_hoverRegion;
    double m_selectedRegionU = 0.0; ///< where the click chose the region (u on the plane, mm)
    double m_selectedRegionV = 0.0; ///< where the click chose the region (v on the plane, mm)
    bool m_regionsFailedSaid = false;
    std::vector<std::string> m_selectedElements; ///< the chosen elements (no tool on, AP-2.2b)
    // a live drag of points with no tool on (AP-2.2c4)
    std::unique_ptr<core::SketchDragging> m_pointDrag;
    /// Where the held points were at the press, in the order of `m_pointDrag->held()`.
    std::vector<core::SketchPoint> m_pointDragStart;
    core::SketchPoint m_pointDragFrom;                    ///< the pointer on the plane at the press
    std::vector<core::SketchElement> m_pointDragElements; ///< the elements before the drag
    bool m_pointDragMoved = false;
    /// The kaleidoscope before a drag of its centre (AP-4.9e); set while it is dragged.
    std::optional<core::SketchKaleidoscope> m_centreDragBefore;
};

} // namespace fission::ui
