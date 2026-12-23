// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// A building block of the library: its picture and name. Drag it onto a body, or click it.
FocusScope {
    id: root

    /// { key, name, description, picture }
    property var part: ({ key: "", name: "", description: "", picture: "" })
    readonly property bool dragging: area.moved
    signal chosen
    /// The pointer while the tile is dragged, in the coordinates of the window.
    signal dragged(real x, real y)
    signal dropped
    signal dragCancelled
    /// One of the person's own: it can be renamed, deleted and saved as a file.
    property bool own: false
    property bool menuOpen: false
    signal menuRequested(real x, real y)
    signal renamed(string text)

    function startRename() {
        nameInput.text = root.part.name
        nameInput.visible = true
        nameInput.forceActiveFocus()
        nameInput.selectAll()
    }

    objectName: "part_" + part.key
    height: 112
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: part.name
    Accessible.description: part.description
    Accessible.onPressAction: root.chosen()
    Keys.onReturnPressed: root.chosen()
    Keys.onEnterPressed: root.chosen()
    Keys.onSpacePressed: root.chosen()

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: area.pressed ? Theme.accentSoft : Theme.raise
        border.width: 1
        border.color: area.containsMouse || root.activeFocus ? Theme.accentLine : Theme.line
        opacity: root.dragging ? 0.6 : 1.0

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 8
            width: 78
            height: 65
            fillMode: Image.PreserveAspectFit
            smooth: true
            source: root.part.picture
        }

        Txt {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 84
            visible: !nameInput.visible
            width: parent.width - 8
            horizontalAlignment: Text.AlignHCenter
            text: root.part.name
            color: area.containsMouse ? Theme.fg : Theme.fg2
            font.pixelSize: Theme.fontSizeSmall
        }

        Focusring {
            visible: root.activeFocus
            ringRadius: 8
        }
    }

    MouseArea {
        id: area

        property point pressPoint
        property bool moved: false

        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true // the list must not scroll away under the hand
        cursorShape: Qt.PointingHandCursor
        onPressed: mouse => {
            root.forceActiveFocus()
            pressPoint = Qt.point(mouse.x, mouse.y)
        }
        onPositionChanged: mouse => {
            if (!pressed) {
                return
            }
            if (!moved && Math.hypot(mouse.x - pressPoint.x, mouse.y - pressPoint.y) > 6) {
                moved = true
            }
            if (moved) {
                const spot = area.mapToItem(null, mouse.x, mouse.y)
                root.dragged(spot.x, spot.y)
            }
        }
        onReleased: {
            const wasMoved = moved
            moved = false
            if (wasMoved) {
                root.dropped()
            } else if (containsMouse) {
                root.chosen()
            }
        }
        onCanceled: {
            moved = false
            root.dragCancelled()
        }
    }

    TextInput {
        id: nameInput

        objectName: "partNameInput"
        visible: false
        x: 6
        y: 84
        width: parent.width - 12
        horizontalAlignment: Text.AlignHCenter
        color: Theme.fg
        font.family: Theme.fontFamilies[0]
        font.pixelSize: Theme.fontSizeSmall
        selectionColor: Theme.accent
        selectedTextColor: Theme.accentFg
        clip: true
        Accessible.name: qsTr("Name")
        onAccepted: {
            visible = false
            root.renamed(text)
        }
        Keys.onEscapePressed: visible = false
        onActiveFocusChanged: if (!activeFocus && visible) { visible = false }
    }

    TapHandler {
        enabled: root.own
        acceptedButtons: Qt.RightButton
        onTapped: point => root.menuRequested(point.position.x, point.position.y)
    }

    TooltipCard {
        visible: !nameInput.visible && !root.menuOpen && area.containsMouse && !area.pressed && !root.dragging
        x: 0
        y: root.height + 6
        title: root.part.name
        sentence: (root.part.description !== "" ? root.part.description + " " : "") + qsTr("Drag it onto a body: it catches where it fits. A click puts it on the chosen face or edge, or on a free place.") + (root.own ? " " + qsTr("A right click renames, deletes or saves it as a file.") : "")
    }
}
