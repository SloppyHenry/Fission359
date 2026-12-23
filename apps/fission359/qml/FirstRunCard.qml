// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The first start, in small steps: language, printer, mouse, and "Are you new here?". A card above the empty view,
// not a dialog: it can be skipped at any time ("Later") and everything stays changeable in the
// settings. Its last question starts the first mission (AP-5.1) or leaves it at that.
Float {
    id: root

    property int step: 0
    readonly property int lastStep: 3

    signal finished
    /// "Start a mission": the first one begins.
    signal missionRequested
    /// "Another printer": an own printer was made and the printer tab should open.
    signal otherPrinterRequested

    width: Math.min(520, parent.width - 32)
    height: content.implicitHeight + 36
    Accessible.name: qsTr("Welcome")

    function done() {
        Preferences.firstRunDone = true
        root.finished()
    }

    Column {
        id: content

        x: 20
        y: 18
        width: parent.width - 40
        spacing: 12

        Txt {
            text: root.step === 0 ? qsTr("Welcome to Fission359! Which language do you prefer?")
                : root.step === 1 ? qsTr("Which printer do you have?")
                : root.step === 2 ? qsTr("Which mouse controls are you used to?")
                : qsTr("Are you new here?")
            color: Theme.fg
            font.pixelSize: Theme.fontSizeTitle
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            width: parent.width
        }

        Segmented {
            visible: root.step === 0
            accessibleName: qsTr("Language")
            // Only the two languages; until one is picked, the one of the computer is shown.
            current: Preferences.language === "de" || Preferences.language === "en"
                ? Preferences.language
                : (Qt.locale().name.startsWith("de") ? "de" : "en")
            model: [{ value: "de", text: "Deutsch" }, { value: "en", text: "English" }]
            onActivated: value => Preferences.language = value
        }

        Flow {
            visible: root.step === 1
            width: parent.width
            spacing: 6

            // Only real printers: the unnamed entry ("My printer") is the blank one that is set up
            // by hand in the settings, not something to pick here.
            Repeater {
                model: DocumentModel.printers.filter(printer => printer.name !== "")

                Btn {
                    required property var modelData

                    text: modelData.name
                    small: true
                    variant: DocumentModel.printerId === modelData.id ? "primary" : "default"
                    onClicked: {
                        DocumentModel.setPrinter(modelData.id)
                        Preferences.printerId = modelData.id
                    }
                }
            }

            // The last tile: not in the list? Makes an own printer (a copy of the chosen one,
            // numbers to type) and opens the same place as Settings > Printer.
            Btn {
                objectName: "firstRunOtherPrinter"
                text: qsTr("Another printer")
                small: true
                onClicked: {
                    const id = DocumentModel.createOwnPrinter(qsTr("My printer"))
                    if (id !== "") {
                        Preferences.printerId = id
                        root.otherPrinterRequested()
                    }
                }
            }
        }

        Segmented {
            visible: root.step === 2
            accessibleName: qsTr("Mouse")
            current: Preferences.mouseStyle
            model: [{ value: "fission", text: "Fission359" }, { value: "fusion", text: "Fusion" }, { value: "tinkercad", text: "Tinkercad" }, { value: "blender", text: "Blender" }, { value: "sketchup", text: "SketchUp" }]
            onActivated: value => Preferences.mouseStyle = value
        }

        Txt {
            visible: root.step === 2
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: Preferences.mouseStyle === "fusion" || Preferences.mouseStyle === "blender" || Preferences.mouseStyle === "sketchup"
                ? qsTr("Middle mouse button: turn and move the view. Wheel: zoom.")
                : qsTr("Right mouse button: turn the view. Middle button: move it. Wheel: zoom.")
        }

        Txt {
            visible: root.step === 3
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: qsTr("In the first mission you build a keychain with your name. The guide shows every step. All missions are on the start page.")
        }

        Txt {
            visible: root.step < 2
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontSizeSmall
            text: qsTr("You can change all of this later in the settings.")
        }

        Row {
            spacing: 8

            Btn {
                objectName: "firstRunMission"
                visible: root.step === root.lastStep
                text: qsTr("Start a mission")
                variant: "primary"
                onClicked: {
                    root.done()
                    root.missionRequested()
                }
            }

            Btn {
                objectName: "firstRunNext"
                text: root.step === root.lastStep ? qsTr("Just get going") : qsTr("Next")
                variant: root.step === root.lastStep ? "default" : "primary"
                onClicked: root.step === root.lastStep ? root.done() : root.step += 1
            }

            Btn {
                objectName: "firstRunLater"
                visible: root.step < root.lastStep
                text: qsTr("Later")
                onClicked: root.done()
            }
        }
    }
}
