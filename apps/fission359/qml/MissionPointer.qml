// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui
import Fission359.View

// What the guide points at (AP-5.1): an amber frame around a button or a field, or a ring at a place
// of the model. The first thing of the list that can be seen counts, so a mission can name the tile
// in the gallery and, for as long as that is closed, the button that opens it. It lies over
// everything and cannot be clicked.
Item {
    id: root

    property Viewport3D viewport
    /// The item the names are looked for in (the whole window).
    property Item scope
    property bool busy: false
    property rect frame: Qt.rect(0, 0, 0, 0)
    property var spot: null

    enabled: false
    visible: Missions.active && Missions.guideShown && !Missions.finished

    function look() {
        let frame = Qt.rect(0, 0, 0, 0)
        let spot = null
        for (const target of Missions.highlights) {
            if (target.item !== undefined) {
                const found = Missions.frameOf(root.scope, target.item)
                if (found.width > 0) {
                    frame = found
                    break
                }
            } else {
                const place = Missions.placeOf(target.step, target.at)
                if (place.valid) {
                    spot = place
                    break
                }
            }
        }
        root.frame = frame
        root.spot = spot
    }

    Timer {
        interval: 200
        repeat: true
        triggeredOnStart: true
        running: root.visible
        onTriggered: root.look()
    }

    Rectangle {
        objectName: "missionFrame"
        visible: root.frame.width > 0
        x: root.frame.x - 4
        y: root.frame.y - 4
        width: root.frame.width + 8
        height: root.frame.height + 8
        radius: Theme.radius + 3
        color: "transparent"
        border.width: 2.5
        border.color: Theme.amber
    }

    // The place in the model, in the coordinates of the window.
    readonly property var point: {
        if (!viewport || !spot) {
            return null
        }
        const follow = viewport.cameraYaw + viewport.cameraPitch + viewport.pixelsPerMillimetre
        const at = viewport.project(spot.x, spot.y, spot.z)
        if (at.x < 0 || at.y < 0 || at.x > viewport.width || at.y > viewport.height) {
            return null
        }
        return viewport.mapToItem(root, at.x, at.y)
    }

    Rectangle {
        objectName: "missionRing"
        visible: root.point !== null && !root.busy
        x: root.point ? root.point.x - width / 2 : 0
        y: root.point ? root.point.y - height / 2 : 0
        width: 34
        height: 34
        radius: 17
        color: "transparent"
        border.width: 2.5
        border.color: Theme.amber
    }
}
