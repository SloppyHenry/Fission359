// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The drawing tools of the group "Sketch", next to its button in the palette (AP-2.1c1): Line,
// Rectangle, Circle, Point and the switch Helper line. A tool with several ways to draw it has a
// small arrow that opens a menu of them; the first way is the standard.
Float {
    id: root

    property var catalog: null
    property string tool: ""      // the tool that is on
    property int variant: 0       // its way
    property bool helper: false   // the switch "Helper line"
    property bool kaleidoscope: false // the switch "Kaleidoscope" (AP-4.9b)
    property int kaleidoN: 6
    property bool kaleidoMirror: false
    property real kaleidoU: 0             // its centre (mm)
    property real kaleidoV: 0
    signal kaleidoNumberTyped(int n)
    signal kaleidoCentreTyped(real u, real v)
    signal kaleidoscopeToggled
    signal kaleidoscopeWayChosen(int way)
    signal toolChosen(string id, int variant)  // variant -1: the way used last
    signal helperToggled

    // The tool whose menu of ways is open.
    property string menuFor: ""
    property real menuY: 0

    width: 176
    height: column.implicitHeight + 16
    z: 5

    Column {
        id: column

        x: 8
        y: 8
        width: parent.width - 16
        spacing: 2

        Repeater {
            model: root.catalog ? root.catalog.tools.filter(tool => tool.listed !== false) : []

            delegate: AbstractButton {
                id: row

                required property var modelData
                readonly property bool isSwitch: modelData.id === "helper" || modelData.id === "kaleidoscope"
                readonly property bool on: modelData.id === "kaleidoscope" ? root.kaleidoscope : isSwitch ? root.helper : root.tool === modelData.id

                objectName: "sketchTool_" + modelData.id
                width: column.width
                height: 34
                hoverEnabled: true
                text: modelData.name
                Accessible.name: modelData.name
                Accessible.checkable: true
                Accessible.checked: on
                onClicked: {
                    root.menuFor = ""
                    if (modelData.id === "kaleidoscope") {
                        root.kaleidoscopeToggled()
                    } else if (isSwitch) {
                        root.helperToggled()
                    } else {
                        root.toolChosen(modelData.id, -1)
                    }
                }

                TooltipCard {
                    visible: row.hovered && !row.pressed
                    x: row.width + 22
                    y: 0
                    title: row.modelData.name
                    sentence: row.modelData.tip
                    shortcut: row.modelData.key
                }

                background: Rectangle {
                    radius: 7
                    color: row.on ? Theme.accent : row.hovered ? Theme.field : "transparent"

                    Focusring {
                        visible: row.visualFocus
                    }
                }

                contentItem: Row {
                    spacing: 8
                    leftPadding: 8

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: row.modelData.icon
                        size: 18
                        color: nameText.color
                    }

                    Txt {
                        id: nameText

                        anchors.verticalCenter: parent.verticalCenter
                        width: 78
                        text: row.modelData.name
                        color: row.on ? "#FFFFFF" : Theme.fg2
                        elide: Text.ElideRight
                    }

                    Txt {
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.key
                        mono: true
                        color: row.on ? "#FFFFFF" : Theme.fg4
                        font.pixelSize: Theme.fontSizeSmall
                    }
                }

                // The arrow at the right: the ways to draw this tool.
                AbstractButton {
                    id: ways

                    visible: row.modelData.variants.length > 0
                    objectName: "sketchWays_" + row.modelData.id
                    x: row.width - width - 4
                    y: Math.round((row.height - height) / 2)
                    width: 24
                    height: 24
                    hoverEnabled: true
                    Accessible.name: qsTr("Ways to draw %1").arg(row.modelData.name)
                    onClicked: {
                        root.menuY = row.y + 8 + row.height
                        root.menuFor = root.menuFor === row.modelData.id ? "" : row.modelData.id
                    }

                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            name: "chev"
                            size: 14
                            color: row.on ? "#FFFFFF" : Theme.fg3
                        }
                    }
                    background: Rectangle {
                        radius: 6
                        color: ways.hovered ? Theme.line : "transparent"
                    }
                }
            }
        }
    }

    // The menu of ways, at the row of its tool.
    Float {
        id: waysMenu

        readonly property var entry: root.catalog && root.menuFor !== "" ? root.catalog.find(root.menuFor) : null

        visible: entry !== null
        // Under the row; where the window ends before the menu does, beside the tools and moved up.
        readonly property real lowest: root.parent ? root.parent.height - root.y - height - 8 : 0
        readonly property bool fits: root.menuY <= lowest

        x: fits ? 24 : root.width + 4
        y: fits ? root.menuY : Math.max(lowest, -root.y + 8)
        width: 168
        height: waysColumn.implicitHeight + 12
        z: 6

        Column {
            id: waysColumn

            x: 6
            y: 6
            width: parent.width - 12

            Repeater {
                model: waysMenu.entry ? waysMenu.entry.variants : []

                delegate: AbstractButton {
                    id: way

                    required property int index
                    required property string modelData
                    readonly property bool current: root.menuFor === "kaleidoscope"
                                                    ? (root.kaleidoscope && (index < 6 ? root.kaleidoN === [3, 4, 5, 6, 8, 12][index] : root.kaleidoMirror))
                                                    : root.tool === root.menuFor && root.variant === index

                    objectName: "sketchWay_" + root.menuFor + "_" + index
                    width: waysColumn.width
                    height: 30
                    hoverEnabled: true
                    text: modelData
                    Accessible.name: modelData
                    onClicked: {
                        // Closing the menu takes this entry away: it comes last.
                        if (root.menuFor === "kaleidoscope") {
                            root.kaleidoscopeWayChosen(index)
                        } else {
                            root.toolChosen(root.menuFor, index)
                        }
                        root.menuFor = ""
                    }

                    background: Rectangle {
                        radius: 6
                        color: way.current ? Theme.accentSoft : way.hovered ? Theme.field : "transparent"
                    }
                    contentItem: Txt {
                        leftPadding: 8
                        verticalAlignment: Text.AlignVCenter
                        text: way.modelData
                        color: way.current ? Theme.accentText : Theme.fg2
                    }
                }
            }

            // Any number of segments and the place of the centre (AP-4.9e): typed here; the centre
            // can be dragged in the view, too.
            Column {
                visible: root.menuFor === "kaleidoscope"
                width: parent.width
                topPadding: 6
                bottomPadding: 4
                spacing: 6

                NumberField {
                    id: numberField

                    objectName: "kaleidoNumber"
                    width: parent.width
                    label: qsTr("Number of segments")
                    kind: "plain"
                    unit: ""
                    value: root.kaleidoN
                    onEdited: newValue => {
                        // a number that is no whole one is refused with the same hint as 1 or 40
                        root.kaleidoNumberTyped(Number.isInteger(newValue) ? newValue : 0)
                        // the field shows what counts now, also after a refusal
                        numberField.value = Qt.binding(() => root.kaleidoN)
                    }
                }

                NumberField {
                    id: centreU

                    objectName: "kaleidoCentreU"
                    width: parent.width
                    visible: root.kaleidoscope
                    label: qsTr("Centre, across")
                    value: root.kaleidoU
                    onEdited: newValue => {
                        root.kaleidoCentreTyped(newValue, root.kaleidoV)
                        centreU.value = Qt.binding(() => root.kaleidoU)
                    }
                }

                NumberField {
                    id: centreV

                    objectName: "kaleidoCentreV"
                    width: parent.width
                    visible: root.kaleidoscope
                    label: qsTr("Centre, up")
                    value: root.kaleidoV
                    onEdited: newValue => {
                        root.kaleidoCentreTyped(root.kaleidoU, newValue)
                        centreV.value = Qt.binding(() => root.kaleidoV)
                    }
                }
            }
        }
    }
}
