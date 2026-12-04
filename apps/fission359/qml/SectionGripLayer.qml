// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui
import Fission359.View

// The grip of the section view (AP-2.11): a dot with an arrow on the cutting plane, in the middle of
// the bodies. Dragging it moves the plane along its axis; the pointer goes the way the arrow points,
// so a pixel of drag is what the arrow shows. The card has the number field for typing instead.
Item {
    id: root

    property Viewport3D viewport

    // Follows the camera and the plane: read the values so that the binding is evaluated again.
    readonly property var geometry: {
        if (!viewport || !SectionView.enabled) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
                       + SectionView.position + (SectionView.axis === "x" ? 1 : SectionView.axis === "y" ? 2 : 3)
        const p = SectionView.gripPoint()
        const a = SectionView.gripAxis()
        if (p.x === undefined) {
            return null
        }
        const here = viewport.project(p.x, p.y, p.z)
        const ahead = viewport.project(p.x + a.x, p.y + a.y, p.z + a.z)
        const dx = ahead.x - here.x
        const dy = ahead.y - here.y
        const length = Math.hypot(dx, dy)
        return { here: here, ux: length > 0.001 ? dx / length : 1, uy: length > 0.001 ? dy / length : 0, pxPerMm: length }
    }

    objectName: "sectionGrip"
    visible: geometry !== null

    Rectangle {
        id: stem

        readonly property real reach: 44

        visible: root.geometry !== null && root.geometry.pxPerMm > 0.01
        x: root.geometry ? root.geometry.here.x : 0
        y: root.geometry ? root.geometry.here.y - 1 : 0
        width: reach
        height: 2
        color: Theme.accent
        transformOrigin: Item.Left
        rotation: root.geometry ? Math.atan2(root.geometry.uy, root.geometry.ux) * 180 / Math.PI : 0
    }

    Rectangle {
        id: knob

        objectName: "sectionGripKnob"
        x: root.geometry ? root.geometry.here.x + root.geometry.ux * stem.reach - width / 2 : 0
        y: root.geometry ? root.geometry.here.y + root.geometry.uy * stem.reach - height / 2 : 0
        width: 20
        height: 20
        radius: 10
        color: area.pressed || area.containsMouse ? Theme.accent : Theme.raise
        border.width: 2
        border.color: Theme.accent
        Accessible.role: Accessible.Slider
        Accessible.name: qsTr("Section plane")

        Txt {
            anchors.centerIn: parent
            text: "↔"
            color: area.pressed || area.containsMouse ? "white" : Theme.accent
            font.pixelSize: 12
        }

        MouseArea {
            id: area

            property real startPosition: 0
            property point startAt

            anchors.fill: parent
            anchors.margins: -6
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SizeAllCursor
            onPressed: mouse => {
                startPosition = SectionView.position
                startAt = mapToItem(root, mouse.x, mouse.y)
            }
            onPositionChanged: mouse => {
                if (!pressed || !root.geometry || root.geometry.pxPerMm < 0.01) {
                    return
                }
                const at = mapToItem(root, mouse.x, mouse.y)
                const along = (at.x - startAt.x) * root.geometry.ux + (at.y - startAt.y) * root.geometry.uy
                SectionView.position = startPosition + along / root.geometry.pxPerMm
            }
        }
    }
}
