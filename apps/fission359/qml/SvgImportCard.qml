// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The card that opens when an SVG file is brought in (AP-4.5a): one number, the width of the
// drawing; the height follows the aspect ratio. No dialog, nothing is changed until "Import".
Float {
    id: root

    property string fileName: ""
    property real naturalWidth: 0
    property real naturalHeight: 0
    property real targetWidth: 0

    readonly property real aspect: naturalWidth > 0 ? naturalHeight / naturalWidth : 1

    signal importRequested(real widthMm)
    signal closeRequested

    function open(name, width, height) {
        fileName = name
        naturalWidth = width
        naturalHeight = height
        targetWidth = width > 0 ? Math.round(width * 100) / 100 : 50
    }

    width: 320
    height: content.implicitHeight + 32
    Accessible.name: qsTr("Import a drawing")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
        spacing: 12

        Txt {
            width: parent.width
            text: qsTr("Import a drawing")
            color: Theme.fg
            font.weight: Font.DemiBold
        }

        Txt {
            width: parent.width
            text: root.fileName
            color: Theme.fg2
            font.pixelSize: Theme.fontSizeSmall
        }

        NumberField {
            width: parent.width
            label: qsTr("Width")
            kind: "length"
            decimals: 2
            value: root.targetWidth
            onTextCommitted: text => {
                const typed = Numbers.evaluate(text, "length")
                if (!isNaN(typed) && typed > 0) {
                    root.targetWidth = typed
                }
            }
        }

        Txt {
            width: parent.width
            text: qsTr("Height %1 mm. The shape is never stretched.")
                  .arg((root.targetWidth * root.aspect).toFixed(2))
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Txt {
            width: parent.width
            text: qsTr("The drawing becomes a sketch on the bed. Curves stay curves.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Row {
            spacing: 8

            Btn {
                text: qsTr("Import")
                variant: "primary"
                onClicked: root.importRequested(root.targetWidth)
            }

            Btn {
                text: qsTr("Cancel")
                onClicked: root.closeRequested()
            }
        }
    }
}
