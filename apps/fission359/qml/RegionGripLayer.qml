// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui
import Fission359.View

// The arrow over the chosen area of a sketch (AP-2.3, UX §2.2): press it and pull, and the area
// becomes a body at once, the pull going on at the arrow of the new step (no tool to choose
// first). A click without pulling pulls it by the usual 10 mm. The tool "Pull" and the button
// "Pull" do the same.
Item {
    id: root

    property Viewport3D viewport
    /// The `HandleLayer`: a pull that starts on the arrow goes on as a pull of the step's handle.
    property var handleLayer: null
    /// Chosen area present and the sketch open.
    property bool active: false

    signal requested

    // The arrow is held: it stays, although the sketch closes under it.
    property bool engaged: false

    // Follows the camera: read the values so that the binding is evaluated again.
    readonly property var spot: {
        if (!viewport || !active) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        const chosen = Sketch.selectedRegion
        const grip = Sketch.regionGrip()
        if (grip.x === undefined) {
            return null
        }
        // A fixed length on the screen, however far the camera is.
        const reach = 36 / Math.max(viewport.pixelsPerMillimetre, 0.001)
        const base = viewport.project(grip.x, grip.y, grip.z)
        const tip = viewport.project(grip.x + grip.dx * reach, grip.y + grip.dy * reach, grip.z + grip.dz * reach)
        return { base: base, tip: tip }
    }
    property var held: null

    objectName: "regionGrip"
    visible: engaged || spot !== null

    readonly property var shown: engaged && held ? held : spot

    onSpotChanged: if (spot !== null && !engaged) { held = spot }

    Rectangle {
        id: shaft

        visible: root.shown !== null
        x: root.shown ? root.shown.base.x : 0
        y: root.shown ? root.shown.base.y - 1.5 : 0
        width: root.shown ? Math.hypot(root.shown.tip.x - root.shown.base.x, root.shown.tip.y - root.shown.base.y) : 0
        height: 3
        color: Theme.accent
        transformOrigin: Item.Left
        rotation: root.shown ? Math.atan2(root.shown.tip.y - root.shown.base.y, root.shown.tip.x - root.shown.base.x) * 180 / Math.PI : 0
        opacity: root.engaged ? 0 : 1
    }

    Rectangle {
        id: head

        objectName: "regionGripKnob"
        x: root.shown ? root.shown.tip.x - width / 2 : 0
        y: root.shown ? root.shown.tip.y - height / 2 : 0
        width: 22
        height: 22
        radius: 11
        color: area.pressed || area.containsMouse ? Theme.accent : Theme.raise
        border.width: 2
        border.color: Theme.accent
        opacity: root.engaged ? 0 : 1
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Pull this area into a body")

        Txt {
            anchors.centerIn: parent
            text: "↑"
            color: area.pressed || area.containsMouse ? "white" : Theme.accent
            font.pixelSize: 13
        }

        MouseArea {
            id: area

            property point pressAt
            property point lastAt
            property bool pulling: false
            property bool grabbed: false

            function tryGrab() {
                if (root.handleLayer && !grabbed) {
                    grabbed = root.handleLayer.beginExternalDrag("distance", lastAt.x, lastAt.y)
                }
            }
            function finish() {
                if (grabbed && root.handleLayer) {
                    root.handleLayer.endExternalDrag()
                }
                pulling = false
                grabbed = false
                root.engaged = false
            }

            anchors.fill: parent
            anchors.margins: -5
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.PointingHandCursor
            onPressed: mouse => {
                pressAt = mapToItem(root, mouse.x, mouse.y)
                lastAt = pressAt
                pulling = false
                grabbed = false
                root.held = root.spot
                root.engaged = true
            }
            onPositionChanged: mouse => {
                if (!pressed) {
                    return
                }
                lastAt = mapToItem(root, mouse.x, mouse.y)
                if (!pulling && Math.hypot(lastAt.x - pressAt.x, lastAt.y - pressAt.y) > 5) {
                    pulling = true
                    root.requested()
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
                if (!pulling) {
                    root.requested()
                }
                finish()
            }
            onCanceled: finish()
        }

        // The handle of the new step shows up a moment after the step is made.
        Connections {
            target: Handles

            function onHandlesChanged() {
                if (area.pulling && !area.grabbed && area.pressed) {
                    area.tryGrab()
                }
            }
        }
    }
}
