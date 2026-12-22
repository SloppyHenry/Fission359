// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The group "Generators" of the palette (AP-4.8): a heading and a tile for each. They put something
// new on the bed, so they need no chosen body.
Column {
    id: root

    /// Entries of `CommandCatalog.generatorCommands`.
    property var commands: []
    signal chosen(string type)

    spacing: 6

    Txt {
        text: qsTr("Generators")
        color: Theme.fg2
        font.pixelSize: Theme.fontSizeSmall
    }

    Grid {
        columns: 4
        spacing: 4

        Repeater {
            model: root.commands

            delegate: ToolButton3D {
                required property var modelData

                objectName: "generator_" + modelData.run.id
                width: 96
                text: modelData.name
                iconName: modelData.icon
                tipTitle: modelData.name
                tipText: modelData.tip
                onClicked: root.chosen(modelData.run.id)
            }
        }
    }
}
