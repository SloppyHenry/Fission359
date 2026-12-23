// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The colour of a body: the palette of the project as swatches (the filament colours, then the
// own colours). A click chooses a colour, a double click adjusts the filament of the swatch for this
// project: its colour, its name and what it is made of (AP-5.5). "Own colour…" adds a new swatch. `current` is the colour now
// ("#rrggbb"), empty if the chosen bodies differ.
Item {
    id: root

    property string current: ""
    signal chosen(string color)

    FilamentWords {
        id: words
    }

    // The filament of the colour now, or null (the chosen bodies differ, or a colour of its own).
    readonly property int currentIndex: {
        DocumentModel.palette // looked up again when the palette changes
        return root.current === "" ? -1 : DocumentModel.filamentIndexOf(root.current)
    }

    function sameColor(a, b) {
        return a !== "" && b !== "" && Qt.colorEqual(a, b)
    }

    // Opens the editor for the swatch at `index`, or for a new one (-1).
    function edit(index) {
        ownPopup.editIndex = index
        ownPopup.picked = index >= 0 ? DocumentModel.palette[index].color
                                     : (root.current !== "" ? root.current : "#D93F36")
        ownPopup.material = index >= 0 ? DocumentModel.palette[index].material : "plaMatte"
        ownPopup.name = index >= 0 ? DocumentModel.palette[index].name : ""
        filamentName.refresh()
        ownPopup.open()
    }

    width: parent ? parent.width : 272
    implicitHeight: buttons.y + buttons.height
    height: implicitHeight

    Flow {
        id: swatches

        width: parent.width
        spacing: 8

        Repeater {
            model: DocumentModel.palette

            delegate: Rectangle {
                id: swatch

                required property var modelData
                required property int index
                readonly property bool selected: root.sameColor(root.current, modelData.color)

                objectName: "swatch_" + modelData.key
                width: 28
                height: 28
                radius: 7
                color: modelData.color
                border.width: selected ? 2 : 1
                border.color: selected ? Theme.accent : Theme.edge
                Accessible.name: words.filamentName(modelData)
                Accessible.role: Accessible.Button
                Accessible.onPressAction: root.chosen(modelData.color)

                // A click waits for the double click interval: a double click only adjusts.
                Timer {
                    id: clickTimer

                    interval: Qt.styleHints.mouseDoubleClickInterval
                    onTriggered: root.chosen(swatch.modelData.color)
                }

                MouseArea {
                    id: area

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: clickTimer.restart()
                    onDoubleClicked: {
                        clickTimer.stop()
                        root.edit(swatch.index)
                    }
                }

                ToolTip.visible: area.containsMouse
                ToolTip.delay: 500
                ToolTip.text: words.filamentName(modelData) + " · " + qsTr("Double-click to adjust")
            }
        }
    }

    // What the colour now is printed with.
    Txt {
        id: filamentLine

        objectName: "filamentLine"
        visible: root.currentIndex >= 0
        anchors.top: swatches.bottom
        anchors.topMargin: 8
        width: parent.width
        text: visible ? qsTr("Filament: %1").arg(words.filamentName(DocumentModel.palette[root.currentIndex])) : ""
        color: Theme.fg3
        font.pixelSize: Theme.fontSizeSmall
    }

    Flow {
        id: buttons

        anchors.top: filamentLine.visible ? filamentLine.bottom : swatches.bottom
        anchors.topMargin: 8
        width: parent.width
        spacing: 8

        Btn {
            objectName: "filamentEdit"
            visible: root.currentIndex >= 0
            small: true
            text: qsTr("Filament…")
            onClicked: root.edit(root.currentIndex)
        }

        Btn {
            objectName: "ownColour"
            small: true
            text: qsTr("Own colour…")
            onClicked: root.edit(-1)
        }
    }

    // Not a dialog: a small popover that stays out of the way and closes with Esc or a click beside.
    Popup {
        id: ownPopup

        property int editIndex: -1 // the swatch that is adjusted, -1 for a new colour
        property color picked: "#D93F36"
        property string material: "plaMatte"
        property string name: ""
        property bool mixed: false // a slider was moved; else the colour stays exactly as it is
        readonly property color result: mixed ? Qt.hsva(hue.value, sat.value, val.value, 1) : picked
        // Bodies find their filament by its colour: one filament per colour.
        readonly property bool taken: {
            const found = DocumentModel.filamentIndexOf(result.toString())
            return found >= 0 && found !== editIndex
        }
        readonly property bool editingOwn: editIndex >= 0 && DocumentModel.palette[editIndex]?.custom === true

        y: buttons.y + buttons.height + 6
        width: parent.width
        padding: 12
        margins: 8 // stays inside the window, also when it opens far down
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onAboutToShow: {
            mixed = false
            hue.value = Math.max(0, picked.hsvHue)
            sat.value = picked.hsvSaturation
            val.value = picked.hsvValue
        }

        background: Rectangle {
            radius: Theme.radiusFloat
            color: Theme.raise
            border.width: 1
            border.color: Theme.line2
        }

        contentItem: Column {
            spacing: 10

            Rectangle {
                width: parent.width
                height: 28
                radius: 7
                color: ownPopup.result
                border.width: 1
                border.color: Theme.edge
            }

            Repeater {
                model: [
                    { id: "hue", label: qsTr("Tone") },
                    { id: "sat", label: qsTr("Strength") },
                    { id: "val", label: qsTr("Brightness") }
                ]

                delegate: Row {
                    required property var modelData

                    spacing: 8

                    Txt {
                        width: 72
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: Theme.fg3
                    }

                    Slider {
                        id: slider

                        objectName: "own_" + modelData.id
                        width: ownPopup.availableWidth - 80
                        from: 0
                        to: 1
                        value: modelData.id === "hue" ? hue.value : modelData.id === "sat" ? sat.value : val.value
                        onMoved: {
                            ownPopup.mixed = true
                            if (modelData.id === "hue") hue.value = value
                            else if (modelData.id === "sat") sat.value = value
                            else val.value = value
                        }
                        Accessible.name: modelData.label
                        height: 22
                        hoverEnabled: true

                        // Slim like the other sliders of the interface: a thin rail, a small dot.
                        background: Rectangle {
                            x: slider.leftPadding
                            y: slider.topPadding + slider.availableHeight / 2 - height / 2
                            width: slider.availableWidth
                            height: 4
                            radius: 2
                            color: Theme.field2

                            Rectangle {
                                width: slider.visualPosition * parent.width
                                height: parent.height
                                radius: 2
                                color: Theme.accent
                            }
                        }

                        handle: Rectangle {
                            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
                            y: slider.topPadding + slider.availableHeight / 2 - height / 2
                            implicitWidth: 14
                            implicitHeight: 14
                            radius: 7
                            color: slider.pressed ? Theme.accent : Theme.fg
                            border.width: slider.visualFocus ? 2 : 1
                            border.color: slider.visualFocus ? Theme.accentLine : Theme.line2
                        }
                    }
                }
            }

            WordField {
                id: filamentName

                objectName: "filamentName"
                width: parent.width
                label: qsTr("Name of the filament")
                value: ownPopup.name
                onCommitted: text => ownPopup.name = text
            }

            Txt {
                text: qsTr("Material")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: words.materials

                    delegate: Btn {
                        required property string modelData

                        objectName: "material_" + modelData
                        small: true
                        variant: ownPopup.material === modelData ? "primary" : "default"
                        text: words.materialWord(modelData)
                        Accessible.checkable: true
                        Accessible.checked: ownPopup.material === modelData
                        onClicked: ownPopup.material = modelData
                    }
                }
            }

            Txt {
                visible: text !== ""
                width: parent.width
                text: ownPopup.taken ? qsTr("Another filament has exactly this colour. Change the tone a little.")
                    : ownPopup.editIndex >= 0 && ownPopup.mixed ? qsTr("Bodies that have the old colour keep it. Choose the new colour for them again.")
                    : ""
                color: Theme.amber
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            // Wraps when the words are long (German): the buttons stay inside the frame.
            Flow {
                width: parent.width
                spacing: 8

                Btn {
                    objectName: "ownApply"
                    variant: "primary"
                    small: true
                    enabled: !ownPopup.taken
                    text: ownPopup.editIndex >= 0 ? qsTr("Keep this filament") : qsTr("Add this filament")
                    onClicked: {
                        filamentName.commit()
                        const color = ownPopup.result.toString()
                        const added = ownPopup.editIndex < 0
                        const index = added ? DocumentModel.addPaletteColor(color) : ownPopup.editIndex
                        if (!added && ownPopup.mixed) {
                            DocumentModel.setPaletteColor(index, color)
                        }
                        DocumentModel.setFilamentName(index, ownPopup.name)
                        DocumentModel.setFilamentMaterial(index, ownPopup.material)
                        ownPopup.close()
                        if (added) {
                            root.chosen(color)
                        }
                    }
                }

                Btn {
                    objectName: "ownReset"
                    visible: ownPopup.editIndex >= 0 && !ownPopup.editingOwn
                    small: true
                    text: qsTr("Back to standard")
                    onClicked: {
                        DocumentModel.resetPaletteColor(ownPopup.editIndex)
                        ownPopup.close()
                    }
                }

                Btn {
                    objectName: "ownRemove"
                    visible: ownPopup.editingOwn
                    small: true
                    text: qsTr("Remove")
                    onClicked: {
                        DocumentModel.removePaletteColor(ownPopup.editIndex)
                        ownPopup.close()
                    }
                }
            }
        }

        QtObject { id: hue; property real value: 0 }
        QtObject { id: sat; property real value: 1 }
        QtObject { id: val; property real value: 1 }
    }
}
