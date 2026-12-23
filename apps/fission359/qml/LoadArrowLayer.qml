// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import Fission359.Ui
import Fission359.View

// The load on a face as an arrow in the 3D view (AP-3.6c). A click on its head turns it round, the
// small cross beside it takes the load away. Only the line it lies on counts for the suggestions.
Item {
    id: root

    property Viewport3D viewport
    /// `PrintOrientation.load`: { valid, x, y, z, dx, dy, dz }.
    property var load: ({ valid: false })

    signal flipRequested()
    signal removeRequested()

    // On the screen: the arrow always stands outside the body, whichever way it points.
    readonly property var line: {
        if (!viewport || !load.valid) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        const reach = 64 / Math.max(viewport.pixelsPerMillimetre, 0.001)
        const way = outwards ? 1 : -1
        const foot = viewport.project(load.x, load.y, load.z)
        const far = viewport.project(load.x + way * load.dx * reach, load.y + way * load.dy * reach, load.z + way * load.dz * reach)
        let dx = far.x - foot.x
        let dy = far.y - foot.y
        const length = Math.sqrt(dx * dx + dy * dy)
        if (length < 30) { // looked at along the arrow: it leans aside instead of vanishing
            dx = length > 1 ? dx / length * 30 : 0
            dy = length > 1 ? dy / length * 30 : -30
        }
        const near = { x: foot.x + dx * 0.12, y: foot.y + dy * 0.12 }
        const end = { x: foot.x + dx, y: foot.y + dy }
        return outwards ? { from: near, to: end } : { from: end, to: near }
    }
    /// Which way the arrow points, seen from the face: told by the layer that owns the load.
    property bool outwards: true
    readonly property real angle: line ? Math.atan2(line.to.y - line.from.y, line.to.x - line.from.x) : 0

    /// The place it takes on the screen, for what has to keep clear of it.
    readonly property rect obstacle: {
        if (!visible || line === null) {
            return Qt.rect(0, 0, 0, 0)
        }
        const x = Math.min(line.from.x, line.to.x)
        const y = Math.min(line.from.y, line.to.y)
        return Qt.rect(x - 20, y - 20, Math.abs(line.to.x - line.from.x) + 70, Math.abs(line.to.y - line.from.y) + 40)
    }

    objectName: "loadArrow"
    visible: line !== null

    Shape {
        anchors.fill: parent
        visible: root.line !== null
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.raise
            strokeWidth: 8
            capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            startX: root.line ? root.line.from.x : 0
            startY: root.line ? root.line.from.y : 0
            PathLine { x: root.line ? root.line.to.x : 0; y: root.line ? root.line.to.y : 0 }
        }
        ShapePath {
            strokeColor: Theme.amber
            strokeWidth: 4
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            fillColor: "transparent"
            startX: root.line ? root.line.from.x : 0
            startY: root.line ? root.line.from.y : 0
            PathLine { x: root.line ? root.line.to.x : 0; y: root.line ? root.line.to.y : 0 }
            PathLine {
                x: root.line ? root.line.to.x - 14 * Math.cos(root.angle - 0.5) : 0
                y: root.line ? root.line.to.y - 14 * Math.sin(root.angle - 0.5) : 0
            }
            PathMove { x: root.line ? root.line.to.x : 0; y: root.line ? root.line.to.y : 0 }
            PathLine {
                x: root.line ? root.line.to.x - 14 * Math.cos(root.angle + 0.5) : 0
                y: root.line ? root.line.to.y - 14 * Math.sin(root.angle + 0.5) : 0
            }
        }
    }

    Rectangle { // the part to click: around the middle of the arrow
        objectName: "loadArrowFlip"
        x: root.line ? (root.line.from.x + root.line.to.x) / 2 - width / 2 : 0
        y: root.line ? (root.line.from.y + root.line.to.y) / 2 - height / 2 : 0
        width: 36
        height: 36
        radius: 18
        color: "transparent"
        border.width: flip.containsMouse ? 2 : 0
        border.color: Theme.amber
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Turn the load round")

        MouseArea {
            id: flip

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.flipRequested()
        }
    }

    Rectangle {
        objectName: "loadArrowRemove"
        x: root.line ? (root.line.from.x + root.line.to.x) / 2 + 22 : 0
        y: root.line ? (root.line.from.y + root.line.to.y) / 2 - height / 2 : 0
        width: 22
        height: 22
        radius: 11
        color: remove.containsMouse ? Theme.accentSoft : Theme.raise
        border.width: 1
        border.color: Theme.line3
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Remove the load")

        Txt {
            anchors.centerIn: parent
            text: "×"
            color: Theme.fg
        }

        MouseArea {
            id: remove

            anchors.fill: parent
            anchors.margins: -3
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.removeRequested()
        }
    }
}
