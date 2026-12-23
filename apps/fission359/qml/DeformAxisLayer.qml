// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import Fission359.Ui
import Fission359.View

// The axis the chosen deform step works along, as a dashed line with an arrow head (AP-4.3). Only a
// guide: the axis is chosen in the panel, the ring or arrow beside it is the handle.
Item {
    id: root

    property Viewport3D viewport
    /// What `DocumentModel.deformAxisLine` says (`valid: false` when there is no axis).
    property var line: ({ valid: false })

    // Follows the camera: read its values so that the binding is evaluated again.
    readonly property var ends: {
        if (!viewport || !line.valid) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        return { a: viewport.project(line.ax, line.ay, line.az),
                 b: viewport.project(line.bx, line.by, line.bz) }
    }
    readonly property real angle: ends ? Math.atan2(ends.b.y - ends.a.y, ends.b.x - ends.a.x) : 0

    objectName: "deformAxis"
    visible: ends !== null
    enabled: false // nothing to click on

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 1.5
            strokeStyle: ShapePath.DashLine
            dashPattern: [6, 4]
            fillColor: "transparent"
            startX: root.ends ? root.ends.a.x : 0
            startY: root.ends ? root.ends.a.y : 0

            PathLine {
                x: root.ends ? root.ends.b.x : 0
                y: root.ends ? root.ends.b.y : 0
            }
        }

        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            startX: root.ends ? root.ends.b.x - 10 * Math.cos(root.angle - 0.45) : 0
            startY: root.ends ? root.ends.b.y - 10 * Math.sin(root.angle - 0.45) : 0

            PathLine {
                x: root.ends ? root.ends.b.x : 0
                y: root.ends ? root.ends.b.y : 0
            }

            PathLine {
                x: root.ends ? root.ends.b.x - 10 * Math.cos(root.angle + 0.45) : 0
                y: root.ends ? root.ends.b.y - 10 * Math.sin(root.angle + 0.45) : 0
            }
        }
    }
}
