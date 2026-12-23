// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The head of a group in the recipe (AP-5.3): a click folds its steps in and out, a double click
// renames it. Folded out it shows the measures its steps use, each as a field and a slider.
Rectangle {
    id: root

    /// { id, name, part, steps, measures } of `DocumentModel.groups`.
    property var group: ({ id: "", name: "", part: "", steps: [], measures: [] })
    property int position: 0
    property bool open: false
    /// "warning" or "fails" when one of its steps has a problem, else "ok".
    property string state: "ok"
    readonly property var measures: DocumentModel.measures.filter(m => root.group.measures.indexOf(m.name) >= 0)
    signal openRequested(bool open)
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
                onSingleTapped: if (!nameInput.visible) { root.openRequested(!root.open) }
                onDoubleTapped: Qt.callLater(root.startRename)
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
                name: "folder"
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
                color: root.state === "fails" ? Theme.bad : Theme.amberFg
                Accessible.name: qsTr("A step of this group needs help")
            }
        }

        Repeater {
            // The rows stay while their values change: one of them may be in use.
            model: root.open ? root.measures.length : 0

            delegate: Column {
                id: row

                required property int index
                readonly property var measure: index < root.measures.length ? root.measures[index]
                                                                            : ({ name: "", expression: "", kind: "length", unit: "", comment: "" })
                readonly property bool plainNumber: !isNaN(Numbers.evaluate(measure.expression, "plain"))

                x: 29
                width: column.width - 39
                bottomPadding: 6

                Row {
                    width: parent.width
                    spacing: 8

                    Txt {
                        width: parent.width - field.width - 8
                        height: field.height
                        verticalAlignment: Text.AlignVCenter
                        text: row.measure.name.replace(/_/g, " ")
                        color: Theme.fg2
                        font.pixelSize: Theme.fontSizeSmall

                        HoverHandler {
                            id: over
                        }

                        ToolTip.visible: over.hovered && row.measure.comment !== ""
                        ToolTip.delay: 600
                        ToolTip.text: row.measure.comment
                    }

                    NumberField {
                        id: field

                        objectName: "groupMeasure_" + root.position + "_" + row.index
                        width: 92
                        kind: row.measure.kind
                        unit: row.measure.unit
                        decimals: 2
                        value: row.measure.value !== undefined ? row.measure.value : 0
                        expression: row.plainNumber ? "" : row.measure.expression
                        invalid: row.measure.error !== undefined
                        onTextCommitted: text => DocumentModel.setMeasureExpression(row.measure.name, text)
                    }
                }

                SliderBar {
                    id: slider

                    objectName: "groupSlider_" + root.position + "_" + row.index
                    width: parent.width
                    visible: row.measure.slider !== undefined
                    from: row.measure.slider !== undefined ? row.measure.slider.min : 0
                    to: row.measure.slider !== undefined ? row.measure.slider.max : 1
                    stepSize: row.measure.slider !== undefined ? row.measure.slider.step : 1
                    snapMode: Slider.SnapAlways
                    Accessible.name: row.measure.name
                    // One pull is one step to undo; the arrow keys change it at once.
                    onPressedChanged: pressed ? DocumentModel.beginChange(row.measure.name)
                                              : DocumentModel.commitChange()
                    onMoved: DocumentModel.setMeasureExpression(row.measure.name, String(Number(value.toFixed(6))))

                    Binding on value {
                        when: !slider.pressed
                        restoreMode: Binding.RestoreNone
                        value: row.measure.value !== undefined ? row.measure.value : 0
                    }
                }
            }
        }
    }
}
