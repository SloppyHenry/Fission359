// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The head of a group in the recipe (AP-5.3): a click folds its steps in and out, a double click
// renames it or opens its kit. Folded out it shows the measures its steps use, each as a field and a slider.
Rectangle {
    id: root

    /// { id, name, part, steps, measures } of `DocumentModel.groups`.
    property var group: ({ id: "", name: "", part: "", steps: [], measures: [] })
    property int position: 0
    property bool open: false
    /// "warning" or "fails" when one of its steps has a problem, else "ok".
    property string state: "ok"
    readonly property var measures: DocumentModel.measures.filter(m => root.group.measures.indexOf(m.name) >= 0)
    /// Made by a kit that is there: a double click opens it (AP-5.8), F2 and the menu rename.
    readonly property bool ofKit: (group.kit ?? "") !== "" && Kits.knows(group.kit)
    signal openRequested(bool open)
    signal kitRequested
    signal renamed(string text)
    signal menuRequested(real x, real y)

    function startRename() {
        nameInput.text = root.group.name
        nameInput.visible = true
        nameInput.forceActiveFocus()
        nameInput.selectAll()
    }

    objectName: "group_" + position
    height: column.implicitHeight
    radius: 6
    color: head.hovered ? Theme.field : "transparent"
    activeFocusOnTab: true
    Accessible.role: Accessible.ListItem
    Accessible.name: qsTr("Group %1").arg(group.name)
    Keys.onPressed: event => {
        if (event.key === Qt.Key_F2) {
            root.startRename()
            event.accepted = true
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Space) {
            root.openRequested(!root.open)
            event.accepted = true
        }
    }

    Focusring {
        visible: root.activeFocus
    }

    Column {
        id: column

        width: parent.width

        Item {
            id: headRow

            objectName: "groupHead_" + root.position
            width: parent.width
            height: 32

            HoverHandler {
                id: head
            }

            TapHandler {
                acceptedButtons: Qt.LeftButton
                gesturePolicy: TapHandler.ReleaseWithinBounds
                // Folding out moves the row: the second click of a double click would miss it.
                exclusiveSignals: root.ofKit ? TapHandler.SingleTap | TapHandler.DoubleTap : TapHandler.NotExclusive
                onSingleTapped: if (!nameInput.visible) { root.openRequested(!root.open) }
                onDoubleTapped: root.ofKit ? root.kitRequested() : Qt.callLater(root.startRename)
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: point => root.menuRequested(point.position.x, point.position.y)
            }

            Icon {
                id: arrow

                x: 8
                anchors.verticalCenter: parent.verticalCenter
                name: "chev"
                rotation: root.open ? 0 : -90
                size: 13
                color: Theme.fg3
            }

            Icon {
                id: symbol

                anchors.left: arrow.right
                anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                name: root.ofKit ? "kit" : "folder"
                size: 14
                color: Theme.fg3
            }

            Txt {
                anchors.left: symbol.right
                anchors.leftMargin: 8
                anchors.right: count.left
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                visible: !nameInput.visible
                text: root.group.name
                color: Theme.fg
                font.weight: Font.DemiBold
            }

            TextInput {
                id: nameInput

                anchors.left: symbol.right
                anchors.leftMargin: 8
                anchors.right: count.left
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                visible: false
                color: Theme.fg
                font.family: Theme.fontFamilies[0]
                font.pixelSize: Theme.fontSize
                font.weight: Font.DemiBold
                selectionColor: Theme.accent
                selectedTextColor: Theme.accentFg
                clip: true
                Accessible.name: qsTr("Name of the group")
                onAccepted: {
                    visible = false
                    root.renamed(text)
                }
                Keys.onEscapePressed: visible = false
                onActiveFocusChanged: if (!activeFocus && visible) { visible = false }
            }

            Txt {
                id: count

                anchors.right: parent.right
                anchors.rightMargin: root.state === "ok" ? 10 : 30
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%n step(s)", "", root.group.steps.length)
                color: Theme.fg4
                font.pixelSize: Theme.fontSizeSmall
                elide: Text.ElideNone
            }

            Icon {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: root.state !== "ok"
                name: root.state === "fails" ? "x" : "warn"
                size: 13
                strokeWidth: 2.4
                color: root.state === "fails" ? Theme.bad : Theme.amber
                Accessible.name: qsTr("A step of this group needs help")
            }
        }

        Repeater {
            // The rows stay while their values change: one of them may be in use.
            model: root.open ? root.measures.length : 0

            delegate: MeasureRow {
                required property int index

                x: 29
                width: column.width - 39
                measure: index < root.measures.length ? root.measures[index] : none
                nameSuffix: root.position + "_" + index
            }
        }
    }
}
