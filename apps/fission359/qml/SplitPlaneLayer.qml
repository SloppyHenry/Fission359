// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import Fission359.Ui
import Fission359.View

// The cutting plane of the chosen split as a translucent sheet with a frame (AP-1.7e). The
// sheet is only a guide: the arrow on it is the handle. A knob on every connector leaves it out and
// brings it back (AP-3.7).
Item {
    id: root

    property Viewport3D viewport
    /// What `DocumentModel.splitPlane` says (`valid: false` when no split is chosen).
    property var plane: ({ valid: false })

    // Follows the camera: read its values so that the binding is evaluated again.
    readonly property var points: {
        if (!viewport || !plane.valid) {
            return []
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        return plane.corners.map(corner => viewport.project(corner.x, corner.y, corner.z))
    }

    visible: plane.valid && points.length === 4

    signal connectorToggled(int number)

    readonly property var connectors: plane.valid && plane.connectors ? plane.connectors : []
    // Where the knobs stand: on their connectors, or beside the arrow of the plane when one lies there.
    readonly property var knobPlaces: {
        if (!viewport || connectors.length === 0) {
            return []
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        const arrow = viewport.project(plane.anchor.x, plane.anchor.y, plane.anchor.z)
        return connectors.map(spot => {
            const at = viewport.project(spot.x, spot.y, spot.z)
            const near = Math.abs(at.x - arrow.x) < 26 && Math.abs(at.y - arrow.y) < 26
            return { x: at.x, y: at.y + (near ? 30 : 0) }
        })
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.9)
            strokeWidth: 1.5
            fillColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.16)
            joinStyle: ShapePath.RoundJoin

            PathPolyline {
                path: root.points.length === 4
                      ? [root.points[0], root.points[1], root.points[2], root.points[3], root.points[0]]
                      : []
            }
        }
    }

    Repeater {
        model: root.connectors.length

        delegate: Rectangle {
            id: knob

            required property int index
            readonly property var spot: root.connectors[index] ?? ({ x: 0, y: 0, z: 0, number: 0, on: true, fits: true })
            readonly property var place: root.knobPlaces[index] ?? ({ x: 0, y: 0 })

            objectName: "connectorKnob" + spot.number
            x: place.x - width / 2
            y: place.y - height / 2
            width: 22
            height: 22
            radius: 11
            color: spot.on ? (area.containsMouse ? Theme.accentSoft : Theme.raise) : Theme.field
            border.width: 1.5
            border.color: !spot.on ? Theme.line3 : spot.fits ? Theme.accent : Theme.amber
            Accessible.role: Accessible.CheckBox
            Accessible.checked: spot.on
            Accessible.name: qsTr("Connector %1").arg(spot.number)

            Txt {
                anchors.centerIn: parent
                text: knob.spot.number
                color: knob.spot.on ? Theme.fg : Theme.fg3
                font.strikeout: !knob.spot.on || !knob.spot.fits
            }

            MouseArea {
                id: area

                anchors.fill: parent
                anchors.margins: -3
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.connectorToggled(knob.spot.number)
            }
        }
    }
}
