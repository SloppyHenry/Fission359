// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// What the group "Decorate" can do with a face (AP-4.7): names, explanations and little pictures
// of the hole patterns and the grip grooves, in one place for the gallery and the right panel.
QtObject {
    id: root

    // `word`: what the step stores. `path`: the picture, 64 x 40; the hole patterns are drawn by
    // the same calculation that cuts them.
    readonly property var patterns: [
        { id: "voronoi", step: "perforate", word: "voronoi", name: qsTr("Cells"),
          tip: qsTr("Irregular cells like in a leaf or a sponge (Voronoi). The dice arranges them anew.") },
        { id: "honeycomb", step: "perforate", word: "honeycomb", name: qsTr("Honeycomb"),
          tip: qsTr("Six-sided holes side by side: light and very stiff.") },
        { id: "circles", step: "perforate", word: "circles", name: qsTr("Circles"),
          tip: qsTr("Round holes in staggered rows, like a sieve.") },
        { id: "diamonds", step: "perforate", word: "diamonds", name: qsTr("Diamonds"),
          tip: qsTr("Tall diamonds in staggered rows, like a lattice.") }
    ]
    readonly property var grooves: [
        { id: "knurlStraight", step: "knurl", word: "straight", name: qsTr("Grip grooves"),
          tip: qsTr("Straight grooves around a pin or a knob, so that fingers do not slip (knurling).") },
        { id: "knurlDiamond", step: "knurl", word: "diamond", name: qsTr("Crossed grooves"),
          tip: qsTr("Two sets of grooves that cross and leave small diamonds: the best grip.") }
    ]
    readonly property var all: patterns.concat(grooves)

    /// The group of the gallery "Decorate" with all of them. `reasonOf(step)`: why the step cannot
    /// work on the chosen body, or "".
    function galleryGroup(reasonOf) {
        const tiles = all.map(entry => ({
            id: entry.id, objectName: "decor_" + entry.id, name: entry.name, tip: entry.tip,
            path: picture(entry, 1), lines: entry.step === "knurl", span: entry.step === "knurl" ? 2 : 1,
            reason: reasonOf(entry.step)
        }))
        return { id: "face", heading: qsTr("Patterns and grooves"),
                 note: qsTr("Click a tile, then the face – or the other way round."),
                 waitingNote: qsTr("Now click the face in the view."), tiles: tiles }
    }

    function picture(entry, seed) {
        if (entry.step === "perforate") {
            return DocumentModel.openingsPreview(entry.word, seed, 64, 40)
        }
        let path = ""
        for (let x = -24; x <= 88; x += 8) {
            if (entry.word === "straight") {
                if (x > 0 && x < 64) { path += "M" + x + " 3V37" }
                continue
            }
            for (const lean of [20, -20]) { // cut to the width of the picture
                const at = y => x + lean * (y - 20) / 34
                const yOf = px => 20 + (px - x) * 34 / lean
                const from = Math.max(3, Math.min(yOf(2), yOf(62)))
                const to = Math.min(37, Math.max(yOf(2), yOf(62)))
                if (to > from + 1) {
                    path += "M" + at(from) + " " + from + "L" + at(to) + " " + to
                }
            }
        }
        return path
    }
}
