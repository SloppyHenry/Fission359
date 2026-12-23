// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The 3D view as a Qt Quick item: draws the print bed and the bodies with the RHI renderer and
// takes mouse, trackpad and wheel input (docs/02-ux-konzept.md §10).

#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QQuickRhiItem>
#include <QString>
#include <QTimer>
#include <QVariantAnimation>
#include <QVariantList>

#include <array>
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "fission/core/selection.h"
#include "fission/render/camera.h"
#include "fission/render/navigation.h"
#include "fission/render/picking.h"
#include "fission/render/scene.h"
#include "fission/render/scene_renderer.h"

namespace fission::ui {

class Viewport3D : public QQuickRhiItem {
    Q_OBJECT
    Q_PROPERTY(QColor viewCenter MEMBER m_viewCenter NOTIFY paletteChanged)
    Q_PROPERTY(QColor viewEdge MEMBER m_viewEdge NOTIFY paletteChanged)
    Q_PROPERTY(QColor bedColor MEMBER m_bed NOTIFY paletteChanged)
    Q_PROPERTY(QColor bedEdgeColor MEMBER m_bedEdge NOTIFY paletteChanged)
    Q_PROPERTY(QColor gridColor MEMBER m_grid NOTIFY paletteChanged)
    Q_PROPERTY(QColor gridMajorColor MEMBER m_gridMajor NOTIFY paletteChanged)
    Q_PROPERTY(QColor axisXColor MEMBER m_axisX NOTIFY paletteChanged)
    Q_PROPERTY(QColor axisYColor MEMBER m_axisY NOTIFY paletteChanged)
    Q_PROPERTY(QColor originColor MEMBER m_origin NOTIFY paletteChanged)
    Q_PROPERTY(QColor edgeColor MEMBER m_edgeLine NOTIFY paletteChanged)
    Q_PROPERTY(QColor shadowColor MEMBER m_shadow NOTIFY paletteChanged)
    /// The colour of hover and selection highlights.
    Q_PROPERTY(QColor accentColor MEMBER m_accent NOTIFY highlightsChanged)
    Q_PROPERTY(bool bedVisible READ bedVisible WRITE setBedVisible NOTIFY bedVisibleChanged)
    /// While a body is dragged, fine lines on the bed show the grid it snaps to (a view setting).
    Q_PROPERTY(
        bool snapGridShown READ snapGridShown WRITE setSnapGridShown NOTIFY snapGridShownChanged)
    Q_PROPERTY(bool orthographic READ orthographic WRITE setOrthographic NOTIFY orthographicChanged)
    Q_PROPERTY(QString displayMode READ displayMode WRITE setDisplayMode NOTIFY displayModeChanged)
    Q_PROPERTY(bool animated MEMBER m_animated)
    /// Soft shadows in corners ("Weiche Schatten"). Turns itself off when the graphics card
    /// cannot keep 60 frames per second with it (then `ambientOcclusionTurnedOff` is emitted).
    Q_PROPERTY(bool ambientOcclusion READ ambientOcclusion WRITE setAmbientOcclusion NOTIFY
                   ambientOcclusionChanged)
    /// Lithophanes are shown as if light came through them from behind (AP-4.6c). Only the view.
    Q_PROPERTY(bool againstLight READ againstLight WRITE setAgainstLight NOTIFY againstLightChanged)
    /// "fission", "fusion", "tinkercad", "blender" or "sketchup": which gestures move the view.
    Q_PROPERTY(QString mouseStyle READ mouseStyle WRITE setMouseStyle NOTIFY mouseStyleChanged)
    Q_PROPERTY(double cameraYaw READ cameraYaw NOTIFY cameraChanged)
    Q_PROPERTY(double cameraPitch READ cameraPitch NOTIFY cameraChanged)
    Q_PROPERTY(double cameraDistance READ cameraDistance NOTIFY cameraChanged)
    Q_PROPERTY(double pixelsPerMillimetre READ pixelsPerMillimetre NOTIFY cameraChanged)
    /// The step (mm) a dragged length snaps to now: the one chosen in `fixedSnapStep`, or the one
    /// of the zoom (shown in the status bar).
    Q_PROPERTY(double snapStep READ snapStep NOTIFY snapStepChanged)
    /// The step (mm) chosen by the user, from 10 mm down to 0.01 mm; 0 = automatic: whole
    /// millimetres, finer when zoomed in (`interaction::snapStep`).
    Q_PROPERTY(
        double fixedSnapStep READ fixedSnapStep WRITE setFixedSnapStep NOTIFY snapStepChanged)
    Q_PROPERTY(QString backendName READ backendName NOTIFY backendNameChanged)
    Q_PROPERTY(int triangleCount READ triangleCount NOTIFY sceneChanged)
    Q_PROPERTY(double bedSizeX READ bedSizeX NOTIFY sceneChanged)
    Q_PROPERTY(double bedSizeY READ bedSizeY NOTIFY sceneChanged)
    /// A body can be moved by pressing on it and dragging (AP-1.6; every tool but "Select").
    /// Then a drag with the left button that starts on a body moves it, and the rectangle for
    /// choosing several things is only drawn from empty ground.
    Q_PROPERTY(
        bool bodiesMovable READ bodiesMovable WRITE setBodiesMovable NOTIFY bodiesMovableChanged)

public:
    explicit Viewport3D(QQuickItem* parent = nullptr);

    /// The scene to show; the item keeps it alive. Safe to call from the GUI thread at any time.
    void setScene(std::shared_ptr<const render::RenderScene> scene);

    bool bedVisible() const { return m_bedVisible; }
    /// Cuts bodies away for display only (section view, AP-2.11b): what the plane's normal points
    /// to is not drawn and cannot be picked. Nothing is stored; nullopt turns the cut off.
    void setClipPlane(const std::optional<render::ClipPlane>& plane);
    const std::optional<render::ClipPlane>& clipPlane() const { return m_clip; }
    /// The cut faces drawn on the section plane (null: none). Not stored, not pickable.
    void setSectionCaps(std::shared_ptr<const render::CapSet> caps);
    const std::shared_ptr<const render::CapSet>& sectionCaps() const { return m_caps; }
    /// The heat map of the print check. While `on` without colours that fit the shapes on screen
    /// (a check is running, a body is being changed), all bodies are drawn in one neutral colour:
    /// never old colours on a new shape.
    void setHeatmap(bool on, std::shared_ptr<const render::HeatSet> heat);
    /// The colours are on screen now.
    bool heatmapShown() const;
    bool snapGridShown() const { return m_snapGridShown; }
    void setSnapGridShown(bool shown);
    /// The step (mm) of the grid a drag in progress snaps to; 0 when none. Shown on the bed when
    /// `snapGridShown` is on.
    void setSnapGridStep(double millimetres);
    double snapGridStep() const { return m_snapGridStep; }
    void setBedVisible(bool visible);
    bool orthographic() const { return m_camera.orthographic(); }
    void setOrthographic(bool orthographic);
    bool ambientOcclusion() const { return m_ambientOcclusion; }
    void setAmbientOcclusion(bool on);
    bool againstLight() const { return m_againstLight; }
    void setAgainstLight(bool on);
    /// Frame times since `startFrameStatistics` (developer option --benchmark).
    struct FrameStatistics {
        int frames = 0;
        double gpuAverageMs = 0.0; ///< 0 when the graphics interface gives no times
        double gpuP95Ms = 0.0;
        double cpuAverageMs = 0.0; ///< time to record a frame on the render thread
    };
    void startFrameStatistics();
    FrameStatistics finishFrameStatistics();
    /// Called by the renderer (render thread) for every frame.
    void recordFrame(double gpuMilliseconds, double cpuMilliseconds);
    /// Called by the renderer (render thread) when frames take too long with occlusion on.
    void reportSlowFrames(double averageMilliseconds);
    QString mouseStyle() const;
    void setMouseStyle(const QString& name);
    QString displayMode() const { return m_displayMode; }
    void setDisplayMode(const QString& mode);
    double cameraYaw() const { return m_camera.pose().yaw; }
    double cameraPitch() const { return m_camera.pose().pitch; }
    double cameraDistance() const { return m_camera.pose().distance; }
    double pixelsPerMillimetre() const { return m_camera.pixelsPerMillimetre(); }
    /// For the sketch mode: the drag with the left button that is going on is a drawing drag (no
    /// rubber band, no body moves). Ended by the release.
    void setDrawDrag(bool on) noexcept { m_drawDrag = on; }
    double snapStep() const;
    double fixedSnapStep() const { return m_fixedSnapStep; }
    void setFixedSnapStep(double millimetres);
    /// The step for a length seen at `pixelsPerMillimetre`: the chosen one, or that of the zoom.
    double snapStepFor(double pixelsPerMillimetre) const;
    QString backendName() const { return m_backendName; }
    int triangleCount() const;
    bool bodiesMovable() const { return m_bodiesMovable; }
    void setBodiesMovable(bool movable);
    double bedSizeX() const;
    double bedSizeY() const;

    /// "home", "top", "bottom", "front", "back", "left" or "right".
    Q_INVOKABLE void setStandardView(const QString& name);
    /// Looks at the target from the side the vector points to (x, y, z in the world, any
    /// length): the edges and corners of the view cube.
    Q_INVOKABLE void setViewDirection(double x, double y, double z);
    /// Turns the view to look squarely at the surface under the point (x, y) in item pixels and
    /// makes the face the new centre. Returns false if there is nothing under the pointer.
    Q_INVOKABLE bool lookAtSurface(double x, double y);
    /// Turns the view to look squarely at a face of a body (by `RenderBody::id` and face number)
    /// and makes the face the new centre. Returns false if the body or face is not shown.
    Q_INVOKABLE bool lookAtFace(const QString& body, int face);
    /// The outward direction of a face of a shown body (by `RenderBody::id` and face number), as
    /// {x, y, z}; empty when the body or face is not shown.
    QVariantList faceNormal(const QString& body, int face) const;
    /// Turns the view to look squarely at a plane (its normal points to the viewer) and puts
    /// the point `centre` (mm) in the middle; the sketch mode (AP-2.1b). Animated.
    void lookAtPlane(const QVector3D& normal, const QVector3D& centre);
    /// Takes the camera to a pose that was saved with `cameraPose`, animated.
    void goToPose(const render::CameraPose& pose);
    /// Moves the face under the point to the middle and zooms to fit it, without turning the
    /// view (Smart Zoom of the trackpad).
    Q_INVOKABLE bool zoomToSurface(double x, double y);
    /// Where the camera stands now, and the pose it started with (the view of a new project).
    render::CameraPose cameraPose() const { return m_camera.pose(); }
    render::CameraPose defaultCameraPose() const { return m_defaultPose; }
    /// Puts the camera at once (no animation, no command) at a pose, e.g. when a tab comes back.
    void restoreCameraPose(const render::CameraPose& pose);
    /// Puts the camera at once (no animation) at the given angles and distance from its target.
    Q_INVOKABLE void setCamera(double yaw, double pitch, double distance);
    /// Shows or hides one body of the scene (the eye in the body list).
    Q_INVOKABLE void setBodyVisible(int index, bool visible);
    /// Frames the scene again (key F).
    Q_INVOKABLE void frameAll();
    /// Zoom by `factor` (< 1 moves closer) towards the point (x, y) in item pixels.
    Q_INVOKABLE void zoomBy(double factor, double x = -1.0, double y = -1.0);
    /// Pan by pixels, like the pan button.
    Q_INVOKABLE void panBy(double dx, double dy);
    /// Orbit by pixels, like the rotate button.
    Q_INVOKABLE void orbitBy(double dx, double dy);
    /// Where a shape put down at the point (x, y) in item pixels would land: on the print bed,
    /// on the flat top of a body, on any other face of a body (`onFaces`: a wall, a slope, a
    /// curve) or - over anything else, and over a tilted face when `onFaces` is off - on the
    /// plane `planeZ`. `ignoreBody` (a `RenderBody::id`) is looked through. Nothing if the ray
    /// misses every plane.
    struct Landing {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        QString surface; ///< id of the body whose face it is; empty: the bed or the plane
        /// Outward direction of the face (unit length). Straight up for the bed, the plane and a
        /// flat top; `tilted` says it is any other face of a body.
        double nx = 0.0;
        double ny = 0.0;
        double nz = 1.0;
        bool tilted = false;
    };
    std::optional<Landing> landingAt(double x, double y, const QString& ignoreBody, double planeZ,
                                     bool onFaces = false) const;
    /// Where the eye is in the world (mm): handles are shown on the side that faces it.
    QVector3D eyePosition() const { return m_camera.eye(); }
    /// The ray from the eye through a point of the view (item pixels), in the world (mm).
    struct WorldRay {
        QVector3D origin;
        QVector3D direction; ///< unit length
    };
    std::optional<WorldRay> rayAt(double x, double y) const;
    /// The point of a body under (x, y) in item pixels and the `RenderBody::id` of that body;
    /// nothing over the bed or empty space.
    struct BodyPoint {
        QString body;
        QVector3D point;
    };
    std::optional<BodyPoint> bodyPointAt(double x, double y) const;
    /// Position of a world point in item pixels (for labels that float in the 3D view).
    Q_INVOKABLE QPointF project(double x, double y, double z) const;

    // --- selection (AP-1.4) ---
    enum class PickIntent {
        hover,       ///< the pointer moved
        click,       ///< a click without dragging
        doubleClick, ///< a double click
        region       ///< a rectangle was dragged: what is in it
    };
    struct PickRequest {
        quint64 id = 0;
        PickIntent intent = PickIntent::hover;
        QPointF position; ///< in item pixels
        QRectF area;      ///< for a region
        bool extend = false;
        core::SelectionFilter filter;
    };
    /// What the pick pass found for one request. `body` is empty when nothing was found.
    struct PickResult {
        PickRequest request;
        QString body; ///< `RenderBody::id` of the body
        core::SelectableKind kind = core::SelectableKind::body;
        std::uint32_t number = 0;
        bool hit() const { return !body.isEmpty(); }
        struct Element {
            QString body;
            core::SelectableKind kind = core::SelectableKind::body;
            std::uint32_t number = 0;
        };
        std::vector<Element> elements; ///< for a region: everything found in it
        double workMilliseconds = 0.0; ///< drawing the picture and getting it back
    };

    /// Which kinds of things can be hovered and chosen right now.
    void setSelectionFilter(core::SelectionFilter filter);
    core::SelectionFilter selectionFilter() const { return m_filter; }
    /// Only these bodies (`RenderBody::id`) can be hovered and chosen; the others count as not
    /// there for the pointer (AP-2.1f: the sketch tool "take over an edge" takes edges only of
    /// bodies that come before the sketch). `std::nullopt`: every body, as usual.
    void setPickableBodies(std::optional<QStringList> bodies);
    /// The chosen elements, drawn highlighted. The hovered one is added by the view itself.
    void setSelectionHighlights(std::vector<render::Highlight> highlights);
    /// Who draws handles into the scene: the size handles (`HandleController`) and the gizmo
    /// (`GizmoController`), the rings of the tool "Rotate" (`RotateController`), the corners of the
    /// tool "Size" (`ScaleController`), the marks of a shape being put down
    /// (`PlacementController`) the distance measures (`DistanceController`) and the points that
    /// align several bodies
    /// (`AlignController`). Each one hands in
    /// its own drawing; the view shows them together.
    enum class HandleSource {
        size = 0,
        gizmo = 1,
        rings = 2,
        corners = 3,
        placement = 4,
        distances = 5,
        align = 6,
        measure = 7,
        sketch = 8, ///< the grid, the elements and the catch marker of the sketch mode (AP-2.1b)
        datum = 9   ///< the helper planes (AP-2.12c)
    };
    void setHandleGraphics(render::HandleGraphics graphics,
                           HandleSource source = HandleSource::size);
    const render::HandleGraphics& handleGraphics(HandleSource source = HandleSource::size) const {
        return m_handleGraphics[static_cast<std::size_t>(source)];
    }
    /// What is under the pointer now (empty: nothing).
    std::optional<render::Highlight> hovered() const { return m_hover; }
    /// Asks what is at a point (item pixels); the answer comes as `picked`. For tests and the
    /// input handlers.
    void requestPick(PickIntent intent, const QPointF& position, bool extend = false);
    /// The pointer is at a point of the view (item pixels), as if it had moved there.
    Q_INVOKABLE void hoverAt(double x, double y);
    /// While set, the mouse events being delivered come from --simulate: their hover counts as
    /// played (like `hoverAt`). Once the pointer is played, real hover moves are ignored, so
    /// that the pointer of the machine (e.g. the middle of a virtual screen) cannot take over.
    void setPlayedInput(bool played) noexcept { m_playedInput = played; }
    /// Lights up whole bodies as if the pointer were over them (the pointer is over a row of the
    /// recipe or of the body list). An empty list takes the light away.
    Q_INVOKABLE void lightUpBodies(const QStringList& bodyIds);
    /// Keeps one face drawn as chosen until told otherwise, whatever is chosen besides. An empty
    /// body or number 0 takes that away.
    Q_INVOKABLE void markFace(const QString& bodyId, int number);
    std::optional<render::Highlight> markedFace() const { return m_marked; }
    /// Asks what can be seen inside a rectangle (item pixels); the answer comes as `regionPicked`.
    void requestRegionPick(const QRectF& area, bool extend);

    // --- pictures for sharing (AP-5.5) ---
    /// Pictures that are drawn beside the screen, one per frame of the view.
    struct PictureJob {
        struct Shot {
            QMatrix4x4 view;
            QMatrix4x4 projection;
        };
        quint64 id = 0; ///< given by `startPictures`
        std::shared_ptr<const render::RenderScene> scene;
        std::vector<Shot> shots;
        QSize size;
        std::optional<QColor> background; ///< nothing: transparent
        std::optional<render::ClipPlane> clip;
        std::shared_ptr<const render::CapSet> caps;
        /// Called on the interface thread for each picture, in order. A null picture: the graphics
        /// card could not draw it, and no more follow.
        std::function<void(int index, const QImage& picture)> done;
    };
    /// Starts drawing; a job that still runs is dropped.
    void startPictures(PictureJob job);
    void cancelPictures();
    /// The visible bodies with the bed (never null).
    std::shared_ptr<const render::RenderScene> shownScene() const;
    const std::shared_ptr<const render::CapSet>& caps() const noexcept { return m_caps; }
    const render::OrbitCamera& camera() const noexcept { return m_camera; }

    // --- used by the renderer (render thread while the GUI thread waits in synchronize) ---
    struct Snapshot {
        std::shared_ptr<const render::RenderScene> scene;
        bool heatmap = false;
        std::shared_ptr<const render::HeatSet> heat;
        render::ViewPalette palette;
        QMatrix4x4 view;
        QMatrix4x4 projection;
        float pixelsPerMillimetre = 2.0F;
        bool bedVisible = true;
        float snapGridStep = 0.0F; ///< 0: not shown
        render::DisplayMode displayMode = render::DisplayMode::colors;
        bool ambientOcclusion = true;
        bool againstLight = false;
        std::optional<render::ClipPlane> clip;
        std::shared_ptr<const render::CapSet> caps;
        quint64 sceneVersion = 0;
        quint64 paletteVersion = 0;
        std::vector<render::Highlight> highlights;
        render::HandleGraphics handles;
        QColor accent;
        QSizeF itemSize;
        std::optional<PickRequest> pick; ///< to be answered with this frame
        std::shared_ptr<const PictureJob> pictures;
    };
    /// `pickIdle`: the renderer can take a new pick request.
    Snapshot takeSnapshot(float aspect, bool pickIdle = false);
    /// Called by the renderer (render thread): the answer to a pick request.
    void reportPicked(PickResult result);
    /// Called by the renderer (render thread): one picture of a job.
    void reportPicture(quint64 job, int index, QImage picture);
    void reportRendered(const QString& backendName);

signals:
    void paletteChanged();
    void bedVisibleChanged();
    void snapGridShownChanged();
    /// The step of the snapping changed: the user chose another, or the zoom changed it.
    void snapStepChanged();
    void orthographicChanged();
    void mouseStyleChanged();
    void ambientOcclusionChanged();
    void againstLightChanged();
    /// The soft shadows were switched off because the frames took too long.
    void ambientOcclusionTurnedOff(double averageMilliseconds);
    /// The view needs finer (or may use coarser) tessellation at the current zoom.
    void detailLevelWanted(int level);
    void displayModeChanged();
    void cameraChanged();
    void sceneChanged();
    void backendNameChanged();
    /// The first frame with the 3D view has been handed to the display.
    void firstFrameShown();
    /// The answer to `requestPick`. `body` is empty when the pointer was over nothing.
    void picked(int intent, bool extend, const QString& body, int kind, int number);
    /// How long the graphics card needed for the last answer (developer option --benchmark).
    void pickTimed(double milliseconds);
    /// The element under the pointer changed (`body` empty: none).
    void hoverChanged(const QString& body, int kind, int number);
    /// The pointer moved over the view (no button pressed) to (x, y) in item pixels; also when
    /// `hoverAt` put it there. For the sketch mode, which catches it on the sketch.
    void pointerMoved(double x, double y);
    /// A click with the left button (no drag) at (x, y) in item pixels, at once and without the
    /// pick pass; and a double click. For the drawing tools of the sketch mode, which need the
    /// point on the plane and not the thing under the pointer.
    void leftClicked(double x, double y);
    void leftDoubleClicked(double x, double y);
    /// The left button went down at (x, y); and, while `setDrawDrag(true)` was asked for in
    /// answer, the pointer moved with it held (beyond a click) and the button went up. For the
    /// arc that is pulled from the end of a line in the sketch mode (AP-2.1c2).
    void leftPressed(double x, double y);
    void leftDragged(double x, double y);
    void leftReleased(double x, double y, bool dragged);
    void highlightsChanged();
    /// A drag with the left button ended: everything in the rectangle (item pixels).
    void rubberBandFinished(const QRectF& area, bool extend);
    /// The answer to `requestRegionPick`: [{ body, kind, number }].
    void regionPicked(const QVariantList& elements, bool extend);
    /// The rectangle of a drag in progress (empty when none).
    void rubberBandChanged(const QRectF& area);
    void bodiesMovableChanged();
    /// A drag with the left button began on a body (`bodiesMovable`): it is to be moved.
    /// (x, y) is where the button went down, in item pixels.
    void bodyDragStarted(const QString& body, double x, double y);
    /// The pointer moved on while a body is dragged (item pixels).
    void bodyDragMoved(double x, double y);
    /// The button was let go: the body stays where it was dragged.
    void bodyDragFinished();

protected:
    QQuickRhiItemRenderer* createRenderer() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    bool event(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    render::ViewPalette palette() const;
    void animateTo(const render::CameraPose& target);
    void cameraMoved();

    void rebuildVisibleScene();

    std::shared_ptr<const render::RenderScene> m_scene; // everything
    std::shared_ptr<const render::RenderScene> m_shown; // without hidden bodies
    std::vector<bool> m_bodyVisible;
    void applyNavigation(render::NavigationAction action, double dx, double dy);
    std::optional<render::SurfaceHit> surfaceAt(double x, double y) const;

    void setHover(std::optional<render::Highlight> hover);
    void finishPick(const PickResult& result);
    void hoverAgain();

    core::SelectionFilter m_filter;
    std::optional<QStringList> m_pickable; ///< see `setPickableBodies`
    std::vector<render::Highlight> m_selectionHighlights;
    std::array<render::HandleGraphics, 10> m_handleGraphics;
    std::optional<render::Highlight> m_hover;
    std::vector<render::Highlight> m_listHover; ///< lit up from a list, see `lightUpBodies`
    std::optional<render::Highlight> m_marked;  ///< see `markFace`
    std::deque<PickRequest> m_pickQueue;
    QTimer m_pickTimer;
    std::atomic<int> m_picksInFlight{0}; ///< asked of the renderer, answer not yet here
    quint64 m_nextPickId = 1;
    std::shared_ptr<const PictureJob> m_pictures;
    quint64 m_nextPictureJob = 1;
    std::optional<QPointF> m_hoverPosition; ///< where the pointer is (no button pressed)
    bool m_hoverSimulated = false;          ///< `hoverAt` put it there, not a real pointer
    bool m_playedInput = false;             ///< a mouse event of --simulate is being delivered
    QPointF m_pressPosition;
    Qt::MouseButton m_pressButton = Qt::NoButton;
    Qt::KeyboardModifiers m_pressModifiers;
    bool m_dragged = false;       ///< moved too far for a click
    bool m_rubberBanding = false; ///< a drag with the left button is a rubber band
    bool m_bodiesMovable = false;
    QString m_pressBody;         ///< the body the left button went down on (to move it)
    bool m_bodyDragging = false; ///< a drag with the left button moves `m_pressBody`
    bool m_drawDrag = false;     ///< a drag with the left button is for the sketch tools
    QColor m_accent{0x4C, 0x8D, 0xFF};

    std::mutex m_statisticsMutex;
    bool m_collecting = false;
    std::vector<double> m_gpuTimes;
    std::vector<double> m_cpuTimes;
    bool m_ambientOcclusion = true;
    bool m_againstLight = false;
    int m_detailLevel = 0;
    render::MouseStyle m_mouseStyle = render::MouseStyle::fission;
    QString m_displayMode{QStringLiteral("color")};
    quint64 m_sceneVersion = 1;
    quint64 m_paletteVersion = 1;
    render::OrbitCamera m_camera;
    render::CameraPose m_defaultPose;
    QPointF m_lastMouse;
    bool m_bedVisible = true;
    std::optional<render::ClipPlane> m_clip;
    std::shared_ptr<const render::CapSet> m_caps;
    bool m_heatOn = false;
    std::shared_ptr<const render::HeatSet> m_heat;
    bool m_snapGridShown = true;
    double m_snapGridStep = 0.0;
    double m_fixedSnapStep = 0.0;
    bool m_animated = true;
    bool m_firstFrameReported = false;
    QString m_backendName;
    QVariantAnimation m_animation;
    render::CameraPose m_animationFrom;
    render::CameraPose m_animationTo;

    QColor m_viewCenter{0x2B, 0x2D, 0x31};
    QColor m_viewEdge{0x23, 0x25, 0x28};
    QColor m_bed{0x25, 0x27, 0x2B};
    QColor m_bedEdge{0x44, 0x47, 0x4E};
    QColor m_grid{0x30, 0x32, 0x37};
    QColor m_gridMajor{0x3A, 0x3D, 0x43};
    QColor m_axisX{0xE5, 0x53, 0x4B};
    QColor m_axisY{0x57, 0xAB, 0x5A};
    QColor m_origin{0xA4, 0xA8, 0xB0};
    QColor m_edgeLine{10, 11, 13, 140};
    QColor m_shadow{0, 0, 0, 153};
};

/// Makes the QML type "Viewport3D" (import Fission359.View) available.
void registerViewportTypes();

} // namespace fission::ui
