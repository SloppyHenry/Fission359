// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// "My combinations" (AP-5.8d): the options the person kept for this kit. A click takes one, the
// pencil renames it, the cross deletes it; a deleted one can come back.
Column {
    id: root

    readonly property var kept: Kits.combinations
    property string renaming: ""

    spacing: 6

    Repeater {
        model: root.kept.length

        delegate: Item {
            id: row

            required property int index
            readonly property var entry: index < root.kept.length ? root.kept[index] : ({ id: "", name: "" })
            readonly property bool editing: root.renaming !== "" && root.renaming === entry.id

            width: root.width
            height: Theme.controlHeight

            Btn {
                objectName: "kitCombination_" + row.index
                visible: !row.editing
                width: parent.width - 60
                small: true
                height: parent.height
                text: row.entry.name
                onClicked: Kits.useCombination(row.entry.id)
            }

            WordField {
                id: field

                objectName: "kitCombinationName_" + row.index
                visible: row.editing
                width: parent.width - 60
                value: row.entry.name
                onVisibleChanged: if (visible) focusAndSelect()
                onCommitted: text => {
                    if (!Kits.renameCombination(row.entry.id, text)) {
                        refresh()
                    }
                }

                Connections {
                    target: field.input
                    function onActiveFocusChanged() {
                        if (!field.input.activeFocus && row.editing) {
                            root.renaming = ""
                        }
                    }
                    function onAccepted() {
                        root.renaming = ""
                    }
                }
            }

            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter

                IconBtn {
                    buttonSize: 28
                    iconName: "pencil"
                    iconSize: 14
                    tip: qsTr("Rename “%1”").arg(row.entry.name)
                    onClicked: root.renaming = row.entry.id
                }

                IconBtn {
                    objectName: "kitCombinationRemove_" + row.index
                    buttonSize: 28
                    iconName: "x"
                    iconSize: 14
                    tip: qsTr("Delete “%1”").arg(row.entry.name)
                    onClicked: Kits.removeCombination(row.entry.id)
                }
            }
        }
    }

    Item {
        visible: Kits.removedCombination !== ""
        width: root.width
        height: Theme.controlHeight

        Txt {
            objectName: "kitCombinationGone"
            anchors.left: parent.left
            anchors.right: back.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("“%1” deleted").arg(Kits.removedCombination)
            color: Theme.fg3
        }

        Btn {
            id: back

            objectName: "kitCombinationBack"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            small: true
            text: qsTr("Undo")
            onClicked: Kits.bringBackCombination()
        }
    }

    Txt {
        visible: root.kept.length === 0 && Kits.removedCombination === ""
        width: root.width
        text: qsTr("Keep what you have chosen and use it for the next one. Your words are not part of it.")
        color: Theme.fg3
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    Btn {
        objectName: "kitCombinationKeep"
        small: true
        iconName: "plus"
        text: qsTr("Keep this combination")
        onClicked: {
            if (Kits.keepCombination(qsTr("Combination %1").arg(root.kept.length + 1))) {
                root.renaming = root.kept[root.kept.length - 1].id // its name can be typed at once
            }
        }
    }
}
