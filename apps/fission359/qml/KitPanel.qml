// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The bar of a kit in place of the left side bar (docs/07-baukaesten.md, AP-5.8): its steps, the
// options of the one shown as tiles, measures behind "More". Everything comes from `Kits`.
Rectangle {
    id: root

    /// function (problem, step) -> the sentence of the message catalogue, set by the window.
    property var problemText: (problem, step) => ""
    property bool moreOpen: false
    property bool combinationsOpen: false
    readonly property var pictures: Kits.pictures
    readonly property bool locked: current.locked === true || current.changed === true
    readonly property var steps: Kits.steps
    readonly property var current: Kits.step < steps.length ? steps[Kits.step] : ({ key: "", name: "", tip: "", changed: false, locked: false, note: "" })
    readonly property var choices: Kits.choices
    readonly property var texts: Kits.texts
    readonly property var measures: DocumentModel.measures.filter(m => Kits.measures.indexOf(m.name) >= 0)
    readonly property bool last: Kits.step >= steps.length - 1

    color: Theme.panel

    function mm(value) {
        return Number(value).toLocaleString(Qt.locale(), "f", 1).replace(new RegExp("\\" + Qt.locale().decimalPoint + "0$"), "")
    }

    /// Whether the finished thing fits the vase mode, and what to do then.
    function vaseModeText(found) {
        switch (found.problem) {
        case "inside": return qsTr("Does not fit the vase mode: %1 mm up there is a second outline inside the first, a wall or a hole.").arg(mm(found.height))
        case "islands": return qsTr("Does not fit the vase mode: %1 mm up there are separate parts beside each other.").arg(mm(found.height))
        case "flatRoof": return qsTr("Does not fit the vase mode: %1 mm up a surface is so flat that the line would hang in the air.").arg(mm(found.height))
        default: return qsTr("Fits the vase mode: one outline at every height and nothing hangs in the air. After exporting, switch on “vase mode” in your slicer (also called “spiral mode”).")
        }
    }

    /// What the printer does not have for an option, as a sentence.
    function lacking(missing, printer) {
        const words = missing.map(what => {
            switch (what) {
            case "bed": return qsTr("Does not fit on your bed (%1 × %2 mm).").arg(mm(printer.bedX)).arg(mm(printer.bedY))
            case "height": return qsTr("Is taller than your printer can print (%1 mm).").arg(mm(printer.bedZ))
            case "nozzle": return qsTr("Is too fine for your nozzle (%1 mm).").arg(mm(printer.nozzle))
            default: return qsTr("Needs more colours than your printer has.")
            }
        })
        return words.join(" ")
    }

    // --- head: the name, and the steps -------------------------------------------------------
    Item {
        id: head

        width: parent.width
        height: 46

        Icon {
            id: sign

            x: 14
            anchors.verticalCenter: parent.verticalCenter
            name: "kit"
            size: 16
            color: Theme.accentText
        }

        Txt {
            objectName: "kitName"
            anchors.left: sign.right
            anchors.leftMargin: 8
            anchors.right: closeButton.left
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            text: Kits.name
            color: Theme.fg
            font.weight: Font.DemiBold
            font.pixelSize: Theme.fontSizeTitle
        }

        IconBtn {
            id: closeButton

            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            buttonSize: 26
            iconName: "x"
            tip: qsTr("Close the kit; everything stays as it is")
            onClicked: Kits.close()
        }
    }

    Flow {
        id: way

        anchors.top: head.bottom
        x: 14
        width: parent.width - 28
        spacing: 4

        Repeater {
            model: root.steps.length

            delegate: AbstractButton {
                id: stop

                required property int index
                readonly property var step: index < root.steps.length ? root.steps[index]
                                                                      : ({ name: "", changed: false, locked: false })
                readonly property bool here: Kits.step === index

                objectName: "kitStep_" + index
                height: Theme.smallControlHeight
                width: stopRow.implicitWidth + 18
                hoverEnabled: true
                Accessible.name: qsTr("Step %1: %2").arg(index + 1).arg(step.name)
                Accessible.description: step.changed ? qsTr("Adapted by you") : ""
                onClicked: Kits.step = index

                ToolTip.visible: hovered && step.changed
                ToolTip.delay: 400
                ToolTip.text: qsTr("You have adapted this yourself.")

                background: Rectangle {
                    radius: height / 2
                    color: stop.here ? Theme.accent : stop.hovered ? Theme.field2 : Theme.field
                    border.width: 1
                    border.color: stop.here ? Theme.accent : Theme.line

                    Focusring {
                        visible: stop.visualFocus
                    }
                }

                contentItem: Item {
                    Row {
                        id: stopRow

                        anchors.centerIn: parent
                        spacing: 5

                        Txt {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (stop.index + 1) + "  " + stop.step.name
                            color: stop.here ? Theme.accentFg : Theme.fg2
                            font.pixelSize: Theme.fontSizeSmall
                            font.weight: stop.here ? Font.DemiBold : Font.Normal
                            elide: Text.ElideNone
                        }

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: stop.step.locked
                            name: "lock"
                            size: 11
                            color: stop.here ? Theme.accentFg : Theme.fg3
                        }

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: stop.step.changed
                            name: "pencil"
                            size: 11
                            color: stop.here ? Theme.accentFg : Theme.fg3
                        }
                    }
                }
            }
        }
    }

    // --- the step ----------------------------------------------------------------------------
    Flickable {
        id: scroller

        anchors.top: way.bottom
        anchors.topMargin: 14
        anchors.bottom: foot.top
        width: parent.width
        contentHeight: body.implicitHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: body

            x: 14
            width: parent.width - 28
            spacing: 10

            Item {
                width: parent.width
                height: surprise.height

                Btn {
                    id: surprise

                    objectName: "kitSurprise"
                    small: true
                    iconName: "dice"
                    text: qsTr("Surprise me")
                    onClicked: Kits.surprise()
                }

                IconBtn {
                    objectName: "kitLock"
                    anchors.right: parent.right
                    buttonSize: surprise.height
                    iconName: "lock"
                    framed: root.locked
                    enabled: !root.current.changed
                    tip: root.current.changed ? qsTr("You have adapted this step: the dice leave it alone.")
                       : root.locked ? qsTr("The dice leave “%1” alone. Click to let them choose again.").arg(root.current.name)
                                     : qsTr("Keep “%1” when the dice are thrown").arg(root.current.name)
                    onClicked: Kits.setLocked(root.current.key, !root.locked)
                }
            }

            KitNote {
                visible: Kits.tooLarge.x !== undefined
                width: parent.width
                textName: "kitTooLarge"
                text: visible ? qsTr("With %1 × %2 × %3 mm this is larger than your printer can print (%4 × %5 × %6 mm). You change its size in the steps, under “More”.")
                                .arg(root.mm(Kits.tooLarge.x)).arg(root.mm(Kits.tooLarge.y)).arg(root.mm(Kits.tooLarge.z))
                                .arg(root.mm(Kits.tooLarge.bedX)).arg(root.mm(Kits.tooLarge.bedY)).arg(root.mm(Kits.tooLarge.bedZ)) : ""
            }

            Txt {
                objectName: "kitTip"
                width: parent.width
                text: root.current.tip
                color: Theme.fg3
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            KitNote {
                visible: (root.current.note ?? "") !== ""
                width: parent.width
                textName: "kitStepNote"
                text: root.current.note ?? ""
            }

            Repeater {
                model: root.texts.length

                delegate: WordField {
                    required property int index
                    readonly property var entry: index < root.texts.length ? root.texts[index]
                                                                           : ({ key: "", label: "", value: "" })

                    objectName: "kitText_" + index
                    width: body.width
                    label: entry.label
                    value: entry.value
                    onCommitted: text => Kits.setText(entry.key, text)
                }
            }

            // The option would replace what the person changed: asked here, never in a dialog.
            KitNote {
                visible: Kits.question.name !== undefined
                width: parent.width
                iconName: "pencil"
                textName: "kitQuestion"
                text: qsTr("You have adapted this yourself. “%1” would replace your changes.").arg(Kits.question.name ?? "")
                first: qsTr("Keep mine")
                firstName: "kitKeep"
                second: qsTr("Take it over")
                secondName: "kitTakeOver"
                onFirstChosen: Kits.keepMine()
                onSecondChosen: Kits.takeOver()
            }

            // It does not suit the printer: said, never refused.
            KitNote {
                visible: Kits.doubt.name !== undefined
                width: parent.width
                iconName: "printer"
                textName: "kitDoubt"
                text: visible ? qsTr("“%1”: %2 Tip: %3").arg(Kits.doubt.name).arg(root.lacking(Kits.doubt.missing, Kits.doubt)).arg(Kits.doubt.advice) : ""
                first: qsTr("Rather not")
                firstName: "kitRatherNot"
                second: qsTr("Take it anyway")
                secondName: "kitTakeAnyway"
                onFirstChosen: Kits.ratherNot()
                onSecondChosen: Kits.takeAnyway()
            }

            Repeater {
                // The tiles stay while their marks change: one of them has the keyboard.
                model: root.choices.length

                delegate: Column {
                    id: choice

                    required property int index
                    readonly property var entry: index < root.choices.length ? root.choices[index]
                                                                             : ({ key: "", name: "", options: [] })

                    width: body.width
                    spacing: 6

                    Txt {
                        visible: root.choices.length > 1
                        width: parent.width
                        text: choice.entry.name
                        color: Theme.fg
                        font.weight: Font.DemiBold
                    }

                    Grid {
                        id: tiles

                        columns: 3
                        spacing: 6

                        Repeater {
                            model: choice.entry.options.length

                            delegate: KitTile {
                                required property int index
                                readonly property var option: index < choice.entry.options.length
                                    ? choice.entry.options[index]
                                    : ({ key: "", name: "", tip: "", picture: "", chosen: false, changed: false, missing: [], advice: "" })
                                readonly property var shown: root.pictures[choice.entry.key + "/" + option.key]
                                                             ?? ({ url: "", waiting: true, failed: false, type: "", problem: {} })

                                objectName: "kitOption_" + choice.entry.key + "_" + option.key
                                width: (choice.width - 2 * tiles.spacing) / 3
                                text: option.name
                                tip: option.tip
                                picture: option.picture
                                chosen: option.chosen
                                adapted: option.changed
                                live: shown.url
                                waiting: shown.waiting
                                unsuited: option.missing.length > 0
                                obstacle: option.missing.length > 0
                                    ? root.lacking(option.missing, DocumentModel) + " " + qsTr("Tip: %1").arg(option.advice)
                                    : !shown.failed ? ""
                                    : shown.type !== "" ? qsTr("Not possible with your model as it is: %1").arg(root.problemText(shown.problem, { type: shown.type }))
                                                        : qsTr("Does not go with your changes.")
                                onClicked: Kits.choose(choice.entry.key, option.key)
                            }
                        }
                    }
                }
            }

            KitNote {
                visible: Kits.vaseMode.step === Kits.step
                width: parent.width
                iconName: Kits.vaseMode.fits ? "check" : "warn"
                good: Kits.vaseMode.fits === true
                textName: "kitVaseMode"
                text: visible ? root.vaseModeText(Kits.vaseMode) : ""
            }

            FoldButton {
                objectName: "kitMore"
                width: parent.width
                text: qsTr("More")
                open: root.moreOpen
                onClicked: root.moreOpen = !root.moreOpen
            }

            Repeater {
                model: root.moreOpen ? root.measures.length : 0

                delegate: MeasureRow {
                    required property int index

                    width: body.width
                    measure: index < root.measures.length ? root.measures[index] : none
                    nameSuffix: "kit_" + index
                }
            }

            // The seed: the same one gives the same options again.
            Item {
                visible: root.moreOpen
                width: parent.width
                height: seedField.height

                WordField {
                    id: seedField

                    objectName: "kitSeed"
                    width: parent.width - copy.width - 8
                    label: qsTr("Dice code (can be typed)")
                    value: Kits.seed
                    onCommitted: text => {
                        if (text.trim() === "" || !Kits.surpriseWith(text)) {
                            refresh()
                        }
                    }
                }

                Btn {
                    id: copy

                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    enabled: Kits.seed !== ""
                    text: qsTr("Copy")
                    onClicked: {
                        clipboard.text = Kits.seed
                        clipboard.selectAll()
                        clipboard.copy()
                    }
                }

                TextEdit {
                    id: clipboard

                    visible: false
                }
            }

            FoldButton {
                objectName: "kitCombinations"
                width: parent.width
                text: qsTr("My combinations")
                open: root.combinationsOpen
                onClicked: root.combinationsOpen = !root.combinationsOpen
            }

            KitCombinations {
                visible: root.combinationsOpen
                width: parent.width
            }
        }
    }

    // --- foot --------------------------------------------------------------------------------
    Item {
        id: foot

        anchors.bottom: parent.bottom
        width: parent.width
        height: 56

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.line
        }

        Btn {
            objectName: "kitFree"
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Go on freely")
            visible: !root.last
            onClicked: Kits.close()
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Btn {
                objectName: "kitBack"
                text: qsTr("Back")
                enabled: Kits.step > 0
                onClicked: Kits.step = Kits.step - 1
            }

            Btn {
                objectName: "kitNext"
                variant: "primary"
                text: root.last ? qsTr("Done") : qsTr("Next")
                onClicked: {
                    if (root.last) {
                        Kits.close()
                    } else {
                        Kits.step = Kits.step + 1
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.line
    }
}
