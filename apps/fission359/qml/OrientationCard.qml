// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// Print orientation (AP-3.6b): better ways to lay the body on the bed, each with its reasons and
// one button that turns the body (one undo step). Nothing changes until the button is pressed.
// A face can be named as carrying a load; the layers should then run along it.
Float {
    id: root

    signal closeRequested

    property real maxHeight: 560

    readonly property var current: PrintOrientation.current
    /// The chosen face belongs to a free-form body: it is no exact face with one direction.
    readonly property bool faceFreeForm: Selection.singleFaceChosen && DocumentModel.isFreeForm(Selection.items[0].body)

    function reasonText(code, s) {
        const n = (v, d) => Numbers.format(v, d)
        switch (code) {
        case "lessOverhang":
            return qsTr("Less overhang: %1 % instead of %2 %").arg(n(s.overhang, 0)).arg(n(current.overhang, 0))
        case "bigBase":
            return qsTr("Bigger base: %1 mm² instead of %2 mm²").arg(n(s.base, 0)).arg(n(current.base, 0))
        case "stronger":
            return qsTr("Stronger: the layers lie along the load, not across it.")
        case "lower":
            return qsTr("Lower: %1 mm instead of %2 mm").arg(n(s.height, 0)).arg(n(current.height, 0))
        }
        return ""
    }

    width: 340
    height: Math.min(content.implicitHeight + closeButton.height + 44, maxHeight)
    Accessible.name: qsTr("Print orientation")

    Flickable {
        id: scroller

        x: 16
        y: 16
        width: parent.width - 32
        height: parent.height - closeButton.height - 44
        contentHeight: content.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: content

            width: scroller.width
            spacing: 10

            Txt {
                text: qsTr("Print orientation")
                color: Theme.fg
                font.weight: Font.DemiBold
            }

            Txt {
                width: parent.width
                text: qsTr("Better ways to lay the body on the bed. Nothing changes until you press the button.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                visible: PrintOrientation.state === "checking"
                text: qsTr("Looking for better positions…")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
            }

            Txt {
                objectName: "orientationFine"
                visible: PrintOrientation.state === "done" && PrintOrientation.suggestions.length === 0
                width: parent.width
                text: qsTr("It lies well as it is: none of the other positions is clearly better.")
                color: Theme.fg2
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                objectName: "orientationCannotTurn"
                visible: PrintOrientation.cannotTurn
                width: parent.width
                text: qsTr("This body cannot be turned here. Turn the step it is made from instead.")
                color: Theme.bad
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Repeater {
                model: PrintOrientation.suggestions

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    width: content.width
                    height: Math.max(col.implicitHeight, picture.height) + 16
                    radius: Theme.radiusFloat
                    color: "transparent"
                    border.width: 1
                    border.color: Theme.line2

                    Image {
                        id: picture

                        objectName: "orientationPicture" + index
                        x: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 88
                        height: 66
                        source: modelData.picture
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        Accessible.role: Accessible.Graphic
                        Accessible.name: qsTr("The body in this position on the bed")
                    }

                    Column {
                        id: col

                        x: picture.x + picture.width + 10
                        y: 8
                        width: parent.width - x - 8
                        spacing: 4

                        Repeater {
                            model: modelData.reasons

                            delegate: Txt {
                                required property string modelData

                                width: col.width
                                text: root.reasonText(modelData, parent.parent.modelData)
                                color: Theme.fg
                                font.pixelSize: Theme.fontSizeSmall
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                            }
                        }

                        Btn {
                            objectName: "orientationApply" + index
                            text: qsTr("Lay it this way")
                            variant: index === 0 ? "primary" : ""
                            onClicked: PrintOrientation.apply(index)
                        }
                    }
                }
            }

            Txt {
                objectName: "orientationLoadText"
                width: parent.width
                text: root.faceFreeForm
                    ? qsTr("A load needs an exact face. This body is free-form, so the suggestions go without one.")
                    : PrintOrientation.hasLoad
                    ? qsTr("The arrow in the view shows the load; the layers should run along it. Click the arrow to turn it round.")
                    : qsTr("Does something hang on this body? Choose that flat face and press the button: the layers should then run along the load.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Row {
                spacing: 8

                Btn {
                    objectName: "orientationSetLoad"
                    text: qsTr("A load hangs on this face")
                    enabled: Selection.singleFaceChosen && !root.faceFreeForm && DocumentModel.faceIsFlat(Selection.items[0].body, Selection.items[0].number)
                    onClicked: PrintOrientation.setLoadFromFace(Selection.items[0].body, Selection.items[0].number)
                }

                Btn {
                    objectName: "orientationClearLoad"
                    visible: PrintOrientation.hasLoad
                    text: qsTr("No load")
                    onClicked: PrintOrientation.clearLoad()
                }
            }
        }
    }

    Btn {
        id: closeButton

        objectName: "orientationClose"
        x: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        text: qsTr("Close")
        variant: "primary"
        onClicked: root.closeRequested()
    }
}
