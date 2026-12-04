// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import Fission359.Ui
import Fission359.View

// The quarter-circle grip over an edge the pointer rests on (AP-2.5, UX §2.2): a click rounds the
// edge, with Alt/⌥ held it bevels it. The grip stays a moment after the pointer leaves the edge so
// that it can be reached. It only offers; the rounding itself is a step like any other.
Item {
    id: root

    property Viewport3D viewport
    /// What `Selection.hover` says: { kind, bodyIndex, number } (empty when nothing is hovered).
    property var hover: ({})
    /// Edges can be hovered and chosen at all (the filter of the view).
    property bool active: true
    /// The `HandleLayer`: a pull that starts on the grip goes on as a pull of the new step's handle.
    property var handleLayer: null

    signal requested(string bodyId, int number, bool bevel)

    property string bodyId: ""
    property int number: 0
    property var anchor: ({ valid: false })
    // The grip is held (pressed): it stays where it is until it is let go.
    property bool engaged: false

    readonly property var spot: {
        if (!viewport || !anchor.valid) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        // A little way into the body, so that the grip does not sit on the edge it belongs to.
        const reach = 18 / Math.max(viewport.pixelsPerMillimetre, 0.001)
        return viewport.project(anchor.x + anchor.dx * reach, anchor.y + anchor.dy * reach, anchor.z + anchor.dz * reach)
    }

    objectName: "edgeGrip"
    visible: engaged || (active && spot !== null)

    onHoverChanged: {
        if (engaged) {
            return
        }
        if (active && hover.kind === "edge") {
            const id = DocumentModel.bodyIdAt(hover.bodyIndex)
            bodyId = id
            number = hover.number
            anchor = DocumentModel.edgeAnchor(id, hover.number)
            hideTimer.stop()
        } else if (!grip.containsMouse) {
            hideTimer.restart()
        }
    }

    Timer {
        id: hideTimer

        interval: 700
        onTriggered: if (!grip.containsMouse && !root.engaged) { root.anchor = ({ valid: false }) }
    }

    Rectangle {
        id: dot

        objectName: "edgeGripKnob"
        opacity: root.engaged ? 0 : 1
        x: root.spot ? root.spot.x - width / 2 : 0
        y: root.spot ? root.spot.y - height / 2 : 0
        width: 22
        height: 22
        radius: 11
        color: grip.containsMouse ? Theme.accent : Theme.raise
        border.width: 1.5
        border.color: Theme.accent

        // The quarter circle that says "round".
        Shape {
            anchors.centerIn: parent
            width: 12
            height: 12
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: grip.containsMouse ? "white" : Theme.accent
                strokeWidth: 2
                fillColor: "transparent"
                startX: 1
                startY: 11
                PathArc { x: 11; y: 1; radiusX: 10; radiusY: 10; direction: PathArc.Clockwise }
            }
        }

        MouseArea {
            id: grip

            // A click rounds the edge (Alt/⌥: bevels it). Pressing and pulling does that and goes
            // on pulling the radius (the distance), so one move makes and sizes the rounding.
            property point pressAt
            property point lastAt
            property bool bevelNow: false
            property bool pulling: false
            property bool grabbed: false
            // The button went up before the handle of the new step was there (a slow machine):
            // the pull waits a moment for the handle, takes it where the pointer was let go and
            // ends there.
            property bool releasedEarly: false

            function tryGrab() {
                if (root.handleLayer && !grabbed) {
                    grabbed = root.handleLayer.beginExternalDrag(bevelNow ? "distance" : "radius", lastAt.x, lastAt.y)
                    console.warn("DIAG edge grip: grab " + grabbed + ", handles " + Handles.handles.length + ", editing " + Handles.editing)
                }
            }
            function finish() {
                if (grabbed && root.handleLayer) {
                    root.handleLayer.endExternalDrag()
                }
                releasedEarly = false
                lateTimer.stop()
                pulling = false
                grabbed = false
                root.engaged = false
                root.anchor = ({ valid: false })
            }
            function takeLate() {
                tryGrab()
                if (grabbed) {
                    root.handleLayer.moveExternalDrag(lastAt.x, lastAt.y)
                    finish()
                }
            }

            anchors.fill: parent
            anchors.margins: -4
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.PointingHandCursor
            onPressed: mouse => {
                pressAt = mapToItem(root, mouse.x, mouse.y)
                lastAt = pressAt
                bevelNow = (mouse.modifiers & Qt.AltModifier) !== 0
                pulling = false
                grabbed = false
                root.engaged = true
            }
            onPositionChanged: mouse => {
                if (!pressed) {
                    return
                }
                lastAt = mapToItem(root, mouse.x, mouse.y)
                if (!pulling && Math.hypot(lastAt.x - pressAt.x, lastAt.y - pressAt.y) > 5) {
                    pulling = true
                    console.warn("DIAG edge grip: pulling starts")
                    root.requested(root.bodyId, root.number, bevelNow)
                }
                if (pulling) {
                    if (grabbed) {
                        root.handleLayer.moveExternalDrag(lastAt.x, lastAt.y)
                    } else {
                        tryGrab()
                    }
                }
            }
            onReleased: {
                console.warn("DIAG edge grip: released, pulling " + pulling + ", grabbed " + grabbed)
                if (!pulling) {
                    root.requested(root.bodyId, root.number, bevelNow)
                } else if (!grabbed) {
                    takeLate()
                    if (!grabbed) {
                        releasedEarly = true
                        lateTimer.restart()
                        return
                    }
                }
                finish()
            }
            onCanceled: finish()
            onExited: if (!root.engaged) hideTimer.restart()
        }

        Timer {
            id: lateTimer

            interval: 2000
            onTriggered: grip.finish()
        }

        // The handle of the new step shows up a moment after the step is made.
        Connections {
            target: Handles

            function onHandlesChanged() {
                if (grip.pulling && !grip.grabbed && grip.pressed) {
                    grip.tryGrab()
                } else if (grip.releasedEarly) {
                    grip.takeLate()
                }
            }
        }
    }
}
