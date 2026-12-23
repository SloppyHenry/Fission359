// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The bar of a kit in place of the left side bar (docs/07-baukaesten.md, AP-5.8): its steps, the
// options of the one shown as tiles, measures behind "More". Everything comes from `Kits`.
Rectangle {
    id: root

    property bool moreOpen: false
    readonly property var steps: Kits.steps
    readonly property var current: Kits.step < steps.length ? steps[Kits.step] : ({ key: "", name: "", tip: "" })
    readonly property var choices: Kits.choices
    readonly property var texts: Kits.texts
    readonly property var measures: DocumentModel.measures.filter(m => Kits.measures.indexOf(m.name) >= 0)
    readonly property bool last: Kits.step >= steps.length - 1

    color: Theme.panel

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
                                                                      : ({ name: "", changed: false })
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

            Txt {
                objectName: "kitTip"
                width: parent.width
                text: root.current.tip
                color: Theme.fg3
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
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
            Rectangle {
                visible: Kits.question.name !== undefined
                width: parent.width
                height: asked.implicitHeight + 20
                radius: 8
                color: Theme.field
                border.width: 1
                border.color: Theme.amber

                Column {
                    id: asked

                    x: 12
                    y: 10
                    width: parent.width - 24
                    spacing: 10

                    Row {
                        width: parent.width
                        spacing: 8

                        Icon {
                            id: warning

                            name: "pencil"
                            size: 14
                            color: Theme.amber
                        }

                        Txt {
                            objectName: "kitQuestion"
                            width: parent.width - warning.width - 8
                            text: qsTr("You have adapted this yourself. “%1” would replace your changes.").arg(Kits.question.name ?? "")
                            color: Theme.fg
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: 8

                        Btn {
                            objectName: "kitKeep"
                            small: true
                            text: qsTr("Keep mine")
                            onClicked: Kits.keepMine()
                        }

                        Btn {
                            objectName: "kitTakeOver"
                            small: true
                            text: qsTr("Take it over")
                            onClicked: Kits.takeOver()
                        }
                    }
                }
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
                                    : ({ key: "", name: "", tip: "", picture: "", chosen: false, changed: false })

                                objectName: "kitOption_" + choice.entry.key + "_" + option.key
                                width: (choice.width - 2 * tiles.spacing) / 3
                                text: option.name
                                tip: option.tip
                                picture: option.picture
                                chosen: option.chosen
                                adapted: option.changed
                                onClicked: Kits.choose(choice.entry.key, option.key)
                            }
                        }
                    }
                }
            }

            AbstractButton {
                id: more

                objectName: "kitMore"
                visible: root.measures.length > 0
                width: parent.width
                height: Theme.smallControlHeight
                hoverEnabled: true
                Accessible.name: qsTr("More")
                onClicked: root.moreOpen = !root.moreOpen

                background: Focusring {
                    visible: more.visualFocus
                }

                contentItem: Item {
                    Icon {
                        id: chevron

                        anchors.verticalCenter: parent.verticalCenter
                        name: "chev"
                        rotation: root.moreOpen ? 0 : -90
                        size: 13
                        color: Theme.fg3
                    }

                    Txt {
                        anchors.left: chevron.right
                        anchors.leftMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("More")
                        color: more.hovered ? Theme.fg : Theme.fg2
                        elide: Text.ElideNone
                    }
                }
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
