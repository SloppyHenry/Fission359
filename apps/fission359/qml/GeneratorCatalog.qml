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
                      en: ["star", "ornament star", "christmas star", "christmas", "points", "decoration", "tree", "generator"] } },
        { type: "gear", name: qsTr("Gear"), icon: "gear",
          tip: qsTr("A real gear with involute teeth: gears with the same module turn in each other. Set the teeth, module, bore and hub."),
          hint: qsTr("Two gears fit when their axles stand half of both pitch circles apart; the recipe says how large the pitch circle is."),
          synonyms: { de: ["zahnrad", "ritzel", "getriebe", "evolvente", "modul", "zähne", "stirnrad", "generator"],
                      en: ["gear", "cog", "cogwheel", "pinion", "transmission", "involute", "module", "teeth", "generator"] } },
        { type: "boxWithLid", name: qsTr("Box with lid"), icon: "boxlid",
          tip: qsTr("A box with a lid that fits: put on or sliding. Set the outside sizes, the wall and the corners."),
          hint: qsTr("Box and lid lie side by side, ready to print. The play comes from your printer; “Sliding lid” is in the panel."),
          synonyms: { de: ["box", "schachtel", "dose", "kiste", "deckel", "schiebedeckel", "steckdeckel", "schatulle", "behälter", "generator"],
                      en: ["box", "lid", "container", "case", "sliding lid", "casket", "crate", "generator"] } },
        { type: "vase", name: qsTr("Vase"), icon: "vase",
          tip: qsTr("A vase with a smooth profile: choose widths and heights, make it round or angular, let it end in waves, and twist it."),
          hint: qsTr("Pull the dots at the foot, belly, neck and rim; the ones between them move belly and neck up and down. Switch “Hollow” off for the vase mode of your slicer."),
          synonyms: { de: ["vase", "gefäß", "blumenvase", "topf", "becher", "vasenmodus", "blumen", "generator"],
                      en: ["vase", "vessel", "pot", "cup", "flowers", "vase mode", "spiral", "generator"] } },
        { type: "bauble", name: qsTr("Bauble"), icon: "bauble",
          tip: qsTr("A hollow ball for the tree in two halves that are plugged together, with a hole for the thread."),
          hint: qsTr("Print both halves as they lie, then plug or glue them together."),
          synonyms: { de: ["christbaumkugel", "weihnachtskugel", "kugel", "baumschmuck", "weihnachten", "christbaumschmuck", "generator"],
                      en: ["bauble", "christmas ball", "ornament", "ball", "tree", "christmas", "generator"] } },
        { type: "snowflake", name: qsTr("Snowflake"), icon: "snowflake",
          tip: qsTr("A flake with six equal arms. Every pattern number gives another one."),
          hint: qsTr("Every pattern number is another flake; “Surprise me” finds new ones."),
          synonyms: { de: ["schneeflocke", "flocke", "eiskristall", "kristall", "winter", "weihnachten", "schnee", "generator"],
                      en: ["snowflake", "flake", "ice crystal", "crystal", "winter", "christmas", "snow", "generator"] } }
    ]

    function find(type) {
        return root.generators.find(g => g.type === type) ?? null
    }
    function nameOf(type) {
        return find(type)?.name ?? ""
    }
}
