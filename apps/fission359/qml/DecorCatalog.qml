// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// What the group "Decorate" can do with a face (AP-4.7): names, explanations and little pictures
// of the lettering, the hole patterns, the grip grooves and the surface structures, in one place
// for the gallery and the right panel.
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
    readonly property var structures: [
        { id: "textureWood", step: "texture", word: "wood", name: qsTr("Wood"),
          tip: qsTr("Grain lines like in a board. The body becomes free-form: its measures can still be changed in the earlier steps.") },
        { id: "textureLeather", step: "texture", word: "leather", name: qsTr("Leather"),
          tip: qsTr("Irregular pads with fine wrinkles between them. The body becomes free-form: its measures can still be changed in the earlier steps.") },
        { id: "textureHammered", step: "texture", word: "hammered", name: qsTr("Hammered"),
          tip: qsTr("Soft dents side by side, like in beaten copper. The body becomes free-form: its measures can still be changed in the earlier steps.") },
        { id: "textureWaves", step: "texture", word: "waves", name: qsTr("Ripples"),
          tip: qsTr("Even, soft ripples like in sand. The body becomes free-form: its measures can still be changed in the earlier steps.") }
    ]
    readonly property var letterings: [
        { id: "textEmboss", step: "emboss", word: "emboss", name: qsTr("Emboss text"),
          tip: qsTr("Raised letters where you click. On a flat or evenly round face the body stays exact, on others it becomes free-form. Type the words and choose the font in the panel.") },
        { id: "textEngrave", step: "emboss", word: "engrave", name: qsTr("Engrave text"),
          tip: qsTr("Letters cut in where you click. On a flat or evenly round face the body stays exact, on others it becomes free-form. Type the words and choose the font in the panel.") },
        { id: "logoEmboss", step: "emboss", word: "logo", name: qsTr("Emboss logo"),
          tip: qsTr("Raises the filled shapes of an SVG file where you click. On a flat or evenly round face the body stays exact, on others it becomes free-form. In the panel you can engrave it instead.") }
    ]
    readonly property var all: letterings.concat(patterns, grooves, structures)

    /// The group of the gallery "Decorate" with all of them. `reasonOf(step)`: why the step cannot
    /// work on the chosen body, or "".
    function galleryGroup(reasonOf) {
        const tiles = all.map(entry => ({
            id: entry.id, objectName: "decor_" + entry.id, name: entry.name, tip: entry.tip,
            path: picture(entry, 1), lines: entry.step !== "perforate", span: entry.step === "knurl" || entry.word === "emboss" || entry.word === "engrave" ? 2 : 1,
            reason: reasonOf(entry.step)
        }))
        return { id: "face", heading: qsTr("Text, logo, patterns, grooves, structures"),
                 note: qsTr("Click a tile, then the face – or the other way round."),
                 waitingNote: qsTr("Now click the face in the view."), tiles: tiles }
    }

    function picture(entry, seed) {
        if (entry.step === "perforate") {
            return DocumentModel.openingsPreview(entry.word, seed, 64, 40)
        }
        if (entry.step === "emboss") { // an A: standing on the face, or in a frame around it
            if (entry.word === "logo") { // a star
                return "M32 4L37 15L49 16L40 24L43 36L32 29.5L21 36L24 24L15 16L27 15Z"
            }
            const letter = "M20 34L30 6H34L44 34M24 24H40"
            return entry.word === "emboss" ? letter + "M34 6L38 3L48 31L44 34" : letter + "M6 3H58V37H6Z"
        }
        if (entry.step === "texture") {
            return DocumentModel.texturePreview(entry.word, seed, 64, 40)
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
