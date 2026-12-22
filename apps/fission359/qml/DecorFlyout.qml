// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The gallery of the group "Decorate", next to its button in the palette (AP-4.7). A tile works on
// the chosen face at once; without one it waits (`waiting`) for the next face that is clicked.
Float {
    id: root

    readonly property alias catalog: decorCatalog
    property string waiting: ""
    /// Why the tools cannot work on the chosen body (a free-form one), or "".
    property string reason: ""
    signal decorChosen(string id)

    width: 4 * 84 + 3 * 6 + 24
    height: content.implicitHeight + 20
    z: 5

    DecorCatalog {
        id: decorCatalog
    }

    Column {
        id: content

        x: 12
        y: 10
        width: parent.width - 24
        spacing: 8

        Txt {
            text: qsTr("Hole pattern for a flat face")
            color: Theme.fg2
        }

        Flow {
            width: parent.width
            spacing: 6

            Repeater {
                model: root.visible ? decorCatalog.patterns : []
                delegate: tileComponent
            }
        }

        Txt {
            text: qsTr("Grip for a pin or a knob")
            color: Theme.fg2
        }

        Flow {
            width: parent.width
            spacing: 6

            Repeater {
                model: root.visible ? decorCatalog.grooves : []
                delegate: tileComponent
            }
        }

        Txt {
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: root.reason !== "" ? Theme.fg : Theme.fg2
            text: root.reason !== "" ? root.reason
                : root.waiting !== "" ? qsTr("Now click the face in the view.")
                : qsTr("Choose a pattern, then click the face – or the other way round.")
        }
    }

    Component {
        id: tileComponent

        DecorTile {
            required property var modelData

            objectName: "decor_" + modelData.id
            width: modelData.step === "knurl" ? 2 * 84 + 6 : 84
            text: modelData.name
            tipText: root.reason === "" ? modelData.tip : ""
            path: decorCatalog.picture(modelData, 1)
            lines: modelData.step === "knurl"
            enabled: root.reason === ""
            opacity: enabled ? 1.0 : 0.45
            checked: root.waiting === modelData.id
            onClicked: root.decorChosen(modelData.id)
        }
    }
}
