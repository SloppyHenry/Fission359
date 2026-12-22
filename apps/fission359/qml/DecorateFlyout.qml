// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The tools of the group "Decorate", next to its button in the palette (AP-4.3): the ways to deform
// the chosen body. Names and tooltips come from the list of commands.
Float {
    id: root

    /// Entries of `CommandCatalog` with an `icon`.
    property var commands: []
    /// How many bodies are chosen.
    property int chosen: 0
    signal commandChosen(string id)
    /// The generators (AP-4.8), a group of their own below.
    property alias generators: generatorTiles.commands
    signal generatorChosen(string type)

    width: grid.implicitWidth + 16
    height: generatorTiles.y + generatorTiles.implicitHeight + 8
    z: 5

    GeneratorTiles {
        id: generatorTiles

        x: 8
        y: grid.y + grid.implicitHeight + 10
        onChosen: type => root.generatorChosen(type)
    }

    Grid {
        id: grid

        x: 8
        y: 8
        columns: 4
        spacing: 4

        Repeater {
            model: root.commands

            delegate: ToolButton3D {
                required property var modelData

                objectName: "decorate_" + modelData.run.id
                width: 96
                text: modelData.name
                iconName: modelData.icon
                enabled: root.chosen === 1
                opacity: enabled ? 1.0 : 0.45
                tipTitle: modelData.name
                tipText: enabled ? modelData.tip : qsTr("Choose one body first.")
                onClicked: root.commandChosen(modelData.run.id)
            }
        }
    }
}
