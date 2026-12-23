// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// A building block on its way from the library into the 3D view (AP-5.3): its picture follows the
// pointer until it is over the view; there the part itself is shown where it would go.
Item {
    id: root

    /// The 3D view.
    property Item view
    property string key: ""
    property string picture: ""
    property bool cancelled: false
    property bool wasIn: false
    readonly property bool active: key !== ""
    /// It was let go over the view: the id of the group it became.
    signal placed(string group)
    /// It was let go while the bodies were still being calculated: nothing was put down.
    signal tooEarly

    function moveTo(part, x, y) {
        if (root.key !== part.key) {
            root.key = part.key
            root.picture = part.picture
            root.cancelled = false
            root.wasIn = false
        }
        const here = root.mapFromItem(null, x, y)
        ghost.x = here.x - ghost.width / 2
        ghost.y = here.y - ghost.height / 2
        if (root.wasIn && !Parts.active) {
            root.cancelled = true // Esc took it back; the tile has to be taken again
        }
        if (root.cancelled) {
            return
        }
        const at = root.view.mapFromItem(null, x, y)
        const inside = at.x >= 0 && at.y >= 0 && at.x < root.view.width && at.y < root.view.height
        if (inside) {
            Parts.dragTo(root.key, at.x, at.y)
            root.wasIn = Parts.active
        } else {
            root.wasIn = false
            Parts.cancel()
        }
    }

    function drop() {
        const early = Parts.waiting
        const group = Parts.active || early ? Parts.drop() : ""
        root.key = ""
        if (group !== "") {
            root.placed(group)
        } else if (early) {
            root.tooEarly()
        }
    }

    function cancel() {
        root.key = ""
        Parts.cancel()
    }

    Image {
        id: ghost

        visible: root.active && !root.cancelled && Parts.target === ""
        width: 78
        height: 65
        opacity: 0.85
        source: root.picture
    }

    // Before the part is in the view. In the view the Esc of the shape gallery takes it back.
    Shortcut {
        sequence: "Escape"
        enabled: root.active && !root.cancelled && !Placement.active
        onActivated: {
            Parts.cancel()
            root.cancelled = true
        }
    }
}
