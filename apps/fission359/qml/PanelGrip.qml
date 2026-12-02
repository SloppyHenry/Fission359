// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The drag grip on the inner edge of a side column (pflege P24): drag to change the width,
// double click for the standard width again. `fromRight` is true for the right column, whose
// width grows when the grip moves to the left.
Item {
    id: grip

    property int value
    property int low
    property int high
    property bool fromRight: false

    signal resized(int width)
    signal resetRequested

    width: 8
    Accessible.role: Accessible.Separator
    Accessible.name: qsTr("Drag to change the width of the column")

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: 2
        height: parent.height
        color: Theme.accent
        opacity: area.containsMouse || area.pressed ? 0.8 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    MouseArea {
        id: area

        property real startX
        property int startWidth

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.SizeHorCursor
        onPressed: mouse => {
            startX = mapToItem(null, mouse.x, 0).x
            startWidth = grip.value
        }
        onPositionChanged: mouse => {
            if (!pressed)
                return
            const moved = mapToItem(null, mouse.x, 0).x - startX
            const wanted = startWidth + (grip.fromRight ? -moved : moved)
            grip.resized(Math.round(Math.max(grip.low, Math.min(grip.high, wanted))))
        }
        onDoubleClicked: grip.resetRequested()
    }

    ToolTip.visible: area.containsMouse && !area.pressed
    ToolTip.delay: 900
    ToolTip.text: qsTr("Drag to change the width. Double click: standard width.")
}
