// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// Tips for measuring a broken part before it is drawn (start page, "Spare part", AP-5.4). Lies over
// the view, does not keep anything from being done, and closes with a click.
Float {
    id: root

    signal closeRequested

    width: Math.min(320, parent.width - 32)
    height: content.implicitHeight + 32
    Accessible.name: heading.text

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 10

        Txt {
            id: heading

            width: parent.width
            text: qsTr("Measure first, then draw")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        Repeater {
            model: [
                qsTr("Lay the part on squared paper and draw its outline: that shows which lines you need."),
                qsTr("Measure with a caliper: first the outside, then holes and their distance from the edge."),
                qsTr("Draw roughly and type each size: the drawing follows. Then pull the area up."),
                qsTr("Holes come out a little tight when printed. Add 0.2 mm where something has to fit.")
            ]

            Row {
                required property string modelData
                required property int index

                width: content.width
                spacing: 8

                Txt {
                    width: 14
                    text: (parent.index + 1) + "."
                    color: Theme.accentText
                    font.weight: Font.DemiBold
                }
                Txt {
                    width: parent.width - 22
                    text: parent.modelData
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }
        }

        Btn {
            objectName: "measureTipsClose"
            anchors.right: parent.right
            small: true
            text: qsTr("Got it")
            onClicked: root.closeRequested()
        }
    }
}
