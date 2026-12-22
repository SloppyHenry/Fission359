// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// The generators (AP-4.8): steps that make something finished from a few values. Each has a name, a
// sentence for its tooltip, a hint and the words the command search finds it by.
QtObject {
    id: root

    readonly property var generators: [
        { type: "starGenerator", name: qsTr("Ornament star"), icon: "star",
          tip: qsTr("A star for the tree or the window: choose the number of points and the sizes; pointed ridges or flat."),
          hint: qsTr("Try the tiles, the sliders or “Surprise me” in the panel."),
          synonyms: { de: ["stern", "zierstern", "weihnachtsstern", "weihnachten", "zacken", "deko", "christbaum", "generator"],
                      en: ["star", "ornament star", "christmas star", "christmas", "points", "decoration", "tree", "generator"] } }
    ]

    function find(type) {
        return root.generators.find(g => g.type === type) ?? null
    }
    function nameOf(type) {
        return find(type)?.name ?? ""
    }
}
