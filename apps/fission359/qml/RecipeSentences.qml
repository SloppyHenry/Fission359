// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Fission359.Ui

// The sentences of the recipe: one short line for every kind of step ("Box 50 × 20 × 4 mm").
// `scripts/tools/check_sentences.py` checks that every kind of step the program registers has one
// here (pflege.md P15).
QtObject {
    id: root

    /// function (style) -> the words for a font style, set by the window.
    property var styleLabel: style => style
    /// function (type) -> the name of a kind of step ("Box"), set by the window.
    property var typeLabel: type => type
    /// function (type) -> true if the shape catalogue knows that kind of step, set by the window.
    property var knownShape: type => true

    /// One sentence for a step of the recipe ("Box 50 × 20 × 4 mm").
    function text(step) {
        const words = sentence(step)
        return Numbers.unit === "in" ? words.replace(/(\d) mm\b/g, "$1 in") : words
    }

    /// The sentence with the lengths in millimetres; `text` swaps the unit word when in inches.
    function sentence(step) {
        const n = value => Numbers.format(value, 2)
        const len = value => Numbers.formatLength(value, 2)
        const v = step.values
        if (step.type === "box" && v.length === 3) {
            return qsTr("Box %1 × %2 × %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "cylinder" && v.length === 2) {
            return qsTr("Cylinder, radius %1 mm, height %2 mm").arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "sphere" && v.length === 1) {
            return qsTr("Sphere, radius %1 mm").arg(len(v[0]))
        }
        if (step.type === "hemisphere" && v.length === 1) {
            return qsTr("Hemisphere, radius %1 mm").arg(len(v[0]))
        }
        if (step.type === "cone" && v.length === 3) {
            return v[1] > 0
                ? qsTr("Cone, radius %1 mm at the bottom, %2 mm at the top, height %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
                : qsTr("Cone, radius %1 mm, height %2 mm").arg(len(v[0])).arg(len(v[2]))
        }
        if (step.type === "torus" && v.length === 2) {
            return qsTr("Torus, ring radius %1 mm, tube radius %2 mm").arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "tube" && v.length === 3) {
            return qsTr("Tube, radius %1 mm, wall %2 mm, height %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "prism" && v.length === 3) {
            return qsTr("Prism with %1 sides, radius %2 mm, height %3 mm").arg(n(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "pyramid" && v.length === 3) {
            return qsTr("Pyramid %1 × %2 × %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "wedge" && v.length === 3) {
            return qsTr("Wedge %1 × %2 × %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "star" && v.length === 3) {
            return qsTr("Star with %1 points, radius %2 mm, height %3 mm").arg(n(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "starGenerator" && v.length === 3) {
            return qsTr("Ornament star with %1 points, %2 mm across, height %3 mm").arg(n(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "gear" && v.length === 3) {
            return qsTr("Gear with %1 teeth, module %2, pitch circle %3 mm").arg(n(v[0])).arg(n(v[1])).arg(len(v[2]))
        }
        if (step.type === "boxWithLid" && v.length === 4) {
            return (v[3] >= 0.5 ? qsTr("Box %1 × %2 × %3 mm with a sliding lid") : qsTr("Box %1 × %2 × %3 mm with a lid"))
                .arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "vase" && v.length === 4) {
            // -1: the outline at the top is another one than at the foot.
            const shape = v[2] < 0 ? qsTr("Vase that changes its outline, height %1 mm, %2 mm wide").arg(len(v[0])).arg(len(v[1]))
                        : v[2] >= 3 ? qsTr("Vase with %1 corners, height %2 mm, %3 mm wide").arg(n(v[2])).arg(len(v[0])).arg(len(v[1]))
                                    : qsTr("Round vase, height %1 mm, %2 mm wide").arg(len(v[0])).arg(len(v[1]))
            return v[3] >= 0.5 ? shape : qsTr("%1, for the vase mode").arg(shape)
        }
        if (step.type === "bauble" && v.length === 2) {
            return qsTr("Bauble %1 mm across, wall %2 mm, in two halves").arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "snowflake" && v.length === 3) {
            return qsTr("Snowflake number %1, %2 mm across, height %3 mm").arg(n(v[2])).arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "cookieCutter" && v.length === 3) {
            return qsTr("Cookie cutter, %1 mm tall, blade %2 mm, rim %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "text" && v.length === 2) {
            const style = step.texts.style
            return style !== undefined && style !== "regular"
                ? qsTr("Text “%1” (%2), letters %3 mm, height %4 mm").arg(step.texts.text).arg(root.styleLabel(style)).arg(len(v[0])).arg(len(v[1]))
                : qsTr("Text “%1”, letters %2 mm, height %3 mm").arg(step.texts.text).arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "heightmap" && v.length > 0) {
            const litho = step.texts.use === "lithophane"
            if (step.onFace === true) {
                return (step.texts.side === "engraved" ? qsTr("Picture “%1” sunk into a face, %2 mm wide")
                                                       : qsTr("Picture “%1” raised on a face, %2 mm wide"))
                    .arg(step.texts.asset).arg(len(v[0]))
            }
            if (step.texts.shape === "cylinder") {
                return (litho ? qsTr("Lithophane from “%1”, radius %2 mm") : qsTr("Relief from “%1”, radius %2 mm"))
                    .arg(step.texts.asset).arg(len(v[0]))
            }
            return (litho ? qsTr("Lithophane from “%1”, %2 mm wide") : qsTr("Relief from “%1”, %2 mm wide"))
                .arg(step.texts.asset).arg(len(v[0]))
        }
        if (step.helperPlane !== undefined && step.helperPlane >= 0
                && (step.type === "split" || step.type === "mirror" || step.type === "sketch")) {
            // On a helper plane (AP-2.12c); 0 means the helper plane is gone.
            const plane = step.helperPlane > 0 ? qsTr("helper plane %1").arg(step.helperPlane)
                                               : qsTr("a helper plane that is gone")
            if (step.type === "split") {
                return qsTr("Split at %1").arg(plane)
            }
            if (step.type === "sketch") {
                return qsTr("Sketch on %1").arg(plane)
            }
            switch (step.texts.mode) {
            case "merge": return qsTr("Mirrored at %1 and joined with the original").arg(plane)
            case "only": return qsTr("Mirrored at %1, only the mirror image kept").arg(plane)
            default: return qsTr("Mirrored at %1, the original stays").arg(plane)
            }
        }
        if (step.type === "split" && v.length === 2) {
            const joined = step.texts && step.texts.connector
            const without = step.texts && step.texts.without ? qsTr(", without %1").arg(step.texts.without) : ""
            if (joined === "pegs") {
                return qsTr("Split across %1 at %2 mm, joined with pegs").arg(["X", "Y", "Z"][Math.round(v[0])]).arg(len(v[1])) + without
            }
            if (joined === "dovetail") {
                return qsTr("Split across %1 at %2 mm, joined with dovetails").arg(["X", "Y", "Z"][Math.round(v[0])]).arg(len(v[1])) + without
            }
            if (joined === "pinHoles") {
                return qsTr("Split across %1 at %2 mm, with holes for pins").arg(["X", "Y", "Z"][Math.round(v[0])]).arg(len(v[1])) + without
            }
            return qsTr("Split across %1 at %2 mm").arg(["X", "Y", "Z"][Math.round(v[0])]).arg(len(v[1]))
        }
        if (step.type === "fillet" && v.length === 2) {
            return qsTr("Rounded %n edge(s), radius %1 mm", "", v[0]).arg(len(v[1]))
        }
        if (step.type === "chamfer" && v.length === 2) {
            return qsTr("Bevelled %n edge(s), distance %1 mm", "", v[0]).arg(len(v[1]))
        }
        if (step.type === "pushFace" && v.length === 1) {
            return v[0] >= 0 ? qsTr("Face pulled out by %1 mm").arg(len(v[0]))
                             : qsTr("Face pushed in by %1 mm").arg(len(-v[0]))
        }
        if (step.type === "extrude" && v.length === 1) {
            // The reach decides what the typed distance means (AP-2.3): through everything and up
            // to a face ignore it; a symmetric pull counts it in total, half to each side.
            const cut = step.texts.mode === "subtract"
            switch (step.texts.extent) {
            case "throughAll":
                return cut ? qsTr("Cut all the way through the body") : qsTr("Pulled all the way through the body")
            case "toFace":
                return cut ? qsTr("Cut up to a face of the body") : qsTr("Pulled up to a face of the body")
            case "symmetric":
                return cut ? qsTr("Cut %1 mm deep in total, half to each side").arg(len(Math.abs(v[0])))
                           : qsTr("Pulled %1 mm in total, half to each side").arg(len(Math.abs(v[0])))
            }
            switch (step.texts.mode) {
            case "merge": return qsTr("Pulled %1 mm onto the body").arg(len(v[0]))
            case "subtract": return qsTr("Cut %1 mm deep").arg(len(Math.abs(v[0])))
            default: return qsTr("Pulled %1 mm").arg(len(v[0]))
            }
        }
        if (step.type === "revolve" && v.length === 1) {
            const axis = step.texts.axis ?? "auto"
            const about = axis.startsWith("line:") ? " " + qsTr("about the line %1").arg(axis.substring(5))
                          : (axis === "x" || axis === "y" || axis === "z") ? " " + qsTr("about the %1 axis").arg(axis.toUpperCase())
                          : ""
            switch (step.texts.mode) {
            case "merge": return qsTr("Turned and joined with the body (%1°)").arg(n(v[0])) + about
            case "subtract": return qsTr("Turned and cut out of the body (%1°)").arg(n(v[0])) + about
            default: return qsTr("Turned an area into a body (%1°)").arg(n(v[0])) + about
            }
        }
        if (step.type === "sweep") {
            switch (step.texts.mode) {
            case "merge": return qsTr("Swept along a path and joined with the body")
            case "subtract": return qsTr("Swept along a path and cut out of the body")
            default: return qsTr("Swept an area along a path into a body")
            }
        }
        if (step.type === "loft") {
            switch (step.texts.mode) {
            case "merge": return qsTr("Blended between areas and joined with the body")
            case "subtract": return qsTr("Blended between areas and cut out of the body")
            default: return qsTr("Blended between areas into a body")
            }
        }
        if (step.type === "stretch" && v.length === 2) {
            return v[0] >= 0 ? qsTr("Stretched by %1 mm").arg(len(v[0])) : qsTr("Shortened by %1 mm").arg(len(-v[0]))
        }
        if (step.type === "removeFaces" && v.length === 1) {
            return qsTr("Removed %n face(s)", "", v[0])
        }
        if (step.type === "fit" && v.length === 1) {
            const kind = step.texts && step.texts.fitKind ? step.texts.fitKind : "snap"
            const names = { loose: qsTr("Loose fit"), snap: qsTr("Snap fit"), press: qsTr("Press fit"), turn: qsTr("Turn fit") }
            return qsTr("%1: play %2 mm").arg(names[kind] || kind).arg(len(v[0]))
        }
        if (step.type === "offsetFaces" && v.length === 2) {
            return v[1] >= 0 ? qsTr("Moved %n face(s) out by %1 mm", "", v[0]).arg(len(v[1]))
                             : qsTr("Moved %n face(s) in by %1 mm", "", v[0]).arg(len(-v[1]))
        }
        if (step.type === "hole" && v.length === 2) {
            return qsTr("Drilled a hole, Ø %1 mm, %2 mm deep").arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "thread" && v.length === 1) {
            const size = step.texts && step.texts.threadSize ? step.texts.threadSize : "M8"
            return qsTr("Thread %1, %2 mm play for printing").arg(size).arg(len(v[0]))
        }
        if (step.type === "perforate" && v.length === 2) {
            const words = { voronoi: qsTr("Cells"), honeycomb: qsTr("Honeycomb"), circles: qsTr("Circles"), diamonds: qsTr("Diamonds") }
            const word = step.texts && step.texts.pattern ? step.texts.pattern : "voronoi"
            return qsTr("Hole pattern “%1”, %2 mm, bars %3 mm").arg(words[word] || word).arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "knurl" && v.length === 2) {
            return step.texts && step.texts.knurlStyle === "diamond"
                ? qsTr("Crossed grip grooves, %1 each way, %2 mm deep").arg(n(v[0])).arg(len(v[1]))
                : qsTr("%1 grip grooves, %2 mm deep").arg(n(v[0])).arg(len(v[1]))
        }
        if (step.type === "texture" && v.length === 2) {
            const words = { wood: qsTr("Wood"), leather: qsTr("Leather"), hammered: qsTr("Hammered"), waves: qsTr("Ripples") }
            const word = step.texts && step.texts.textureStyle ? step.texts.textureStyle : "wood"
            return qsTr("Structure “%1”, %2 mm deep, size %3 mm").arg(words[word] || word).arg(len(v[0])).arg(len(v[1]))
        }
        if (step.type === "emboss" && v.length === 2 && step.texts && step.texts.asset) {
            const file = step.texts.asset
            return step.texts.mode === "engrave"
                ? qsTr("Logo “%1” engraved, %2 mm deep").arg(file).arg(len(v[0]))
                : qsTr("Logo “%1” embossed, %2 mm high").arg(file).arg(len(v[0]))
        }
        if (step.type === "emboss" && v.length === 2) {
            const words = (step.texts && step.texts.text !== undefined ? step.texts.text : "Text").replace(/\s+/g, " ")
            return step.texts && step.texts.mode === "engrave"
                ? qsTr("Text “%1” engraved, %2 mm deep").arg(words).arg(len(v[0]))
                : qsTr("Text “%1” embossed, %2 mm high").arg(words).arg(len(v[0]))
        }
        if (step.type === "motif" && v.length === 1) {
            const german = Preferences.language === "de"
                || (Preferences.language !== "en" && Qt.locale().name.startsWith("de"))
            const name = step.texts ? (german ? step.texts.nameDe : step.texts.nameEn) || step.texts.asset : ""
            switch (step.texts ? step.texts.mode : "") {
            case "engraved": return qsTr("Motif “%1” engraved, %2 mm wide").arg(name).arg(len(v[0]))
            case "through": return qsTr("Motif “%1” cut through, %2 mm wide").arg(name).arg(len(v[0]))
            case "body": return qsTr("Motif “%1”, %2 mm wide").arg(name).arg(len(v[0]))
            default: return qsTr("Motif “%1” raised, %2 mm wide").arg(name).arg(len(v[0]))
            }
        }
        if (step.type === "tiltFace" && v.length === 1) {
            return qsTr("Face tilted by %1°").arg(n(v[0]))
        }
        if (step.type === "shell" && v.length === 2) {
            const outside = step.texts !== undefined && step.texts.side === "outside"
            return outside ? qsTr("Wall of %1 mm added around the body, %n face(s) left open", "", v[0]).arg(len(v[1]))
                           : qsTr("Hollowed out with a wall of %1 mm, %n face(s) left open", "", v[0]).arg(len(v[1]))
        }
        if (step.type === "draft" && v.length === 2) {
            return qsTr("Draft of %1° on %n face(s)", "", v[0]).arg(n(v[1]))
        }
        if (step.type === "place" && v.length === 3) {
            return qsTr("Part placed, moved by %1, %2, %3 mm").arg(len(v[0])).arg(len(v[1])).arg(len(v[2]))
        }
        if (step.type === "place" && v.length === 6) {
            return qsTr("Body turned by %1°, %2°, %3° and moved by %4, %5, %6 mm").arg(n(v[0])).arg(n(v[1])).arg(n(v[2])).arg(len(v[3])).arg(len(v[4])).arg(len(v[5]))
        }
        if (step.type === "dock" && v.length === 2) {
            const turned = Math.abs(v[1]) > 1e-9 ? qsTr(", turned by %1°").arg(n(v[1])) : ""
            switch (step.dockOn) {
            case "tip": return qsTr("Put on a tip") + turned
            case "edge": return qsTr("Put on an edge") + turned
            default: return qsTr("Put on a face") + turned
            }
        }
        if (step.type === "import" && v.length === 1) {
            return qsTr("Imported from “%1”, part %2").arg(step.texts.asset).arg(n(v[0]))
        }
        if (step.type === "importMesh") {
            return qsTr("Free-form body from “%1”").arg(step.texts.asset.replace(/\.fmesh$/, ""))
        }
        if (step.type === "sketch") {
            return qsTr("Sketch")
        }
        if (step.type === "helperAxis") {
            return qsTr("Helper axis")
        }
        if (step.type === "helperPoint") {
            return qsTr("Helper point")
        }
        if (step.type === "helperPlane") {
            switch (step.texts && step.texts.mode) {
            case "angle": return v.length === 1 ? qsTr("Helper plane, turned by %1°").arg(n(v[0])) : qsTr("Helper plane, turned")
            case "threePoints": return qsTr("Helper plane through three points")
            case "midPlane": return qsTr("Helper plane half way between two faces")
            case "tangent": return qsTr("Helper plane touching a round face")
            default: if (v.length === 1) { return qsTr("Helper plane, %1 mm offset").arg(len(v[0])) }
            }
        }
        if (step.type === "combine" && v.length === 1) {
            switch (step.texts.mode) {
            case "subtract": return qsTr("Cut out %n body(ies)", "", v[0])
            case "intersect": return qsTr("Overlap kept with %n body(ies)", "", v[0])
            default: return qsTr("Merged with %n body(ies)", "", v[0])
            }
        }
        if (step.type === "smoothCombine" && v.length === 1) {
            switch (step.texts.mode) {
            case "subtract": return qsTr("Softly cut out, softness %1 mm").arg(len(v[0]))
            case "intersect": return qsTr("Overlap softly kept, softness %1 mm").arg(len(v[0]))
            default: return qsTr("Melted together, softness %1 mm").arg(len(v[0]))
            }
        }
        if (step.type === "mirror" && v.length === 6) {
            const n = [v[3], v[4], v[5]]
            let axis = 0
            for (let i = 1; i < 3; ++i) {
                if (Math.abs(n[i]) > Math.abs(n[axis])) { axis = i }
            }
            const norm = Math.hypot(n[0], n[1], n[2])
            if (!(norm > 1e-9) || Math.abs(n[axis]) < norm - 1e-9) {
                return qsTr("Mirrored at a slanted plane")
            }
            const letter = ["x", "y", "z"][axis]
            const place = len(v[axis])
            switch (step.texts.mode) {
            case "merge": return qsTr("Mirrored at %1 = %2 mm and joined with the original").arg(letter).arg(place)
            case "only": return qsTr("Mirrored at %1 = %2 mm, only the mirror image kept").arg(letter).arg(place)
            default: return qsTr("Mirrored at %1 = %2 mm, the original stays").arg(letter).arg(place)
            }
        }
        if (step.type === "kaleidoscope" && v.length === 1) {
            return step.texts.mirrored === "yes" ? qsTr("Kaleidoscope with %1 segments, mirrored").arg(n(v[0]))
                                                 : qsTr("Kaleidoscope with %1 segments").arg(n(v[0]))
        }
        if (step.type === "deform" && v.length > 0) {
            switch (step.texts.kind) {
            case "bend": return qsTr("Bent by %1°").arg(Numbers.format(v[0], 1))
            case "taper": return qsTr("Tapered to %1 %").arg(n(v[0]))
            case "waves": return qsTr("Waves %1 mm high, %2 mm long").arg(len(v[0])).arg(len(v[1]))
            case "bumps": return qsTr("Roughened, bumps %1 mm high").arg(len(v[0]))
            case "sphere": return qsTr("Rounded out by %1 %").arg(n(v[0]))
            case "lowPoly": return qsTr("Low-poly with %1 facets").arg(n(v[0]))
            case "distort": return qsTr("Distorted: %1 × %2 × %3 %").arg(n(v[0])).arg(n(v[1])).arg(n(v[2]))
            default: return step.texts.twistBy === "perLength"
                ? qsTr("Twisted by %1° for each mm").arg(Numbers.format(v[0], 2))
                : qsTr("Twisted by %1°").arg(Numbers.format(v[0], 1))
            }
        }
        if (step.type === "pattern" && v.length >= 2) {
            const left = String(step.texts.skip === undefined ? "" : step.texts.skip)
                .split(",").map(t => parseInt(t.trim())).filter(k => !isNaN(k) && k > 0 && k < v[0])
                .map(k => k + 1)
            const without = left.length > 0 ? qsTr(", without %1").arg(left.join(", ")) : ""
            switch (step.texts.mode) {
            case "circular": return qsTr("Circle of %n copy(ies), %1° in all", "", v[0]).arg(n(v[1])) + without
            case "grid": return qsTr("Grid of %1 × %2 copies, %3 and %4 mm apart").arg(n(v[0])).arg(n(v[2])).arg(len(v[1])).arg(len(v[3])) + without
            default: return qsTr("Row of %n copy(ies), %1 mm apart", "", v[0]).arg(len(v[1])) + without
            }
        }
        // A kind of step this version does not know (a file from a later version).
        if (!root.knownShape(step.type) && ["combine", "split", "place", "dock", "import", "importMesh", "heightmap", "sketch", "fillet", "chamfer", "pushFace", "stretch", "removeFaces", "offsetFaces", "fit", "hole", "thread", "perforate", "knurl", "texture", "emboss", "motif", "smoothCombine", "tiltFace", "shell", "draft", "helperPlane", "helperAxis", "helperPoint", "pattern", "mirror", "kaleidoscope", "revolve", "sweep", "loft", "deform"].indexOf(step.type) < 0) {
            return qsTr("Step %1 (unknown kind)").arg(step.index + 1)
        }
        return root.typeLabel(step.type)
    }
}
