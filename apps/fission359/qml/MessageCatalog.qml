// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick

// What the program says when a step has a problem (rule 5: errors are help): for every code of
// the core (`FeatureIssueCode` in feature_type.h) what happened, where, and what can be done
// about it in one click. No raw kernel text ever reaches the person. `scripts/tools/
// check_messages.py` checks that every code has an entry; AP-2.14 grows the catalogue.
//
// The same goes for problems with files and with exporting (`fileEntries`, `exportEntries`, the
// codes of `FileController::fileProblem` and `ExportController::finished`): `fileNotice` and
// `exportNotice` give the sentence and the buttons of the card, or only the sentence for a hint.
//
// Every message answers three questions (UX §9): what happened (`title`), why and where (`text`,
// with the numbers of `problem.numbers` in it), and what to do (`actionsFor`). The buttons:
// "editValue" (shows the values of the step so that the wrong one can be changed), "hideStep"
// (switches the step off, the rest goes on), "pickAgain" (choose the face or edge again),
// "useMaximum" (the largest value that works), "useMinimum" (the smallest one), "makeFlush" (closes tiny gaps when combining) and
// "copyDetails" (for a bug report: only for faults of the program, never sent anywhere).
// The raw `detail` of a problem is used nowhere here but in "copyDetails" (checked by
// tests/unit/ui/test_messages.cpp).
QtObject {
    id: root

    /// function (name) -> the words for a value ("Width"), set by the window.
    property var valueLabel: name => name
    /// function (style) -> the words for a font style, set by the window.
    property var styleLabel: style => style

    readonly property var entries: ({
        "unknownType": { actions: ["hideStep"] },
        "parameterInvalid": { actions: ["editValue", "hideStep"] },
        "parameterOutOfRange": { actions: ["editValue", "hideStep"] },
        "inputMissing": { actions: ["hideStep"] },
        "inputFailed": { actions: ["hideStep"] },
        "inputFreeForm": { actions: ["hideStep"] },
        "namingContractViolated": { actions: ["hideStep"] },
        "kernelRejected": { actions: ["editValue", "hideStep"] },
        "kernelResultInvalid": { actions: ["editValue", "hideStep"] },
        "kernelFailed": { actions: ["editValue", "hideStep"] },
        "cancelled": { actions: [] },
        "textGlyphsMissing": { actions: ["editValue", "hideStep"] },
        "fontNotFound": { actions: ["editValue", "hideStep"] },
        "fontStyleMissing": { actions: ["editValue", "hideStep"] },
        "combineEmpty": { actions: ["hideStep"] },
        "combineNoOverlap": { actions: ["hideStep"] },
        "importFileUnreadable": { actions: ["hideStep"] },
        "importFileEmpty": { actions: ["hideStep"] },
        "pictureEmpty": { actions: ["editValue", "hideStep"] },
        "detailReduced": { actions: [] },
        "transitionUnsure": { actions: [] },
        "connectorsLeftOut": { actions: [] },
        "cutterNarrow": { actions: [] },
        "cutterBlunt": { actions: [] },
        "referenceNeedsHelp": { actions: ["pickAgain", "hideStep"] }
    })

    /// Problems with files: "card" is shown as a card with buttons, else as a hint line. The
    /// buttons are ids of `buttonLabel`; the first is the main one.
    readonly property var fileEntries: ({
        "damaged": { card: true, buttons: ["openanyway", "cancel"] },
        "cannotWrite": { card: true, buttons: ["saveas", "ok"] },
        "newerFormat": { card: true, buttons: ["saveas", "ok"] },
        "printerMissing": { card: false, buttons: [] },
        "unsavedWork": { card: true, buttons: ["save", "notnow"] },
        "notAFissionFile": { card: false, buttons: [] },
        "notAPart": { card: false, buttons: [] },
        "newerPart": { card: false, buttons: [] },
        "partDamaged": { card: false, buttons: [] },
        "partTooLarge": { card: false, buttons: [] },
        "partNotKept": { card: true, buttons: ["ok"] },
        "partNotRemoved": { card: true, buttons: ["ok"] },
        "partNotSaved": { card: true, buttons: ["ok"] },
        "documentUnreadable": { card: false, buttons: [] },
        "versionUnreadable": { card: false, buttons: [] },
        "versionsNotRemoved": { card: false, buttons: [] },
        "cannotRead": { card: false, buttons: [] }
    })

    /// What the export says when it did not end well (the code "" is success, no problem).
    readonly property var exportEntries: ({
        "cancelled": { card: false, buttons: [] },
        "nothing": { card: false, buttons: [] },
        "needsHelp": { card: true, buttons: ["ok"] },
        "notFlat": { card: false, buttons: [] },
        "freeForm": { card: false, buttons: [] },
        "onlyFreeForm": { card: true, buttons: ["ok"] },
        "cannotWrite": { card: true, buttons: ["ok"] }
    })

    /// The hint of the sketch mode (AP-2.1b) for a code of `Sketch.notice`: shown as a hint line,
    /// never as a dialog.
    function sketchNotice(code, number) {
        switch (code) {
        case "curvedFace": return qsTr("Sketches only go on flat faces. Tip: a helper plane gives you any plane you need.")
        case "faceUnusable": return qsTr("This face cannot be drawn on. Choose another flat face or the ground plane.")
        case "needsHelp": return qsTr("This sketch has no plane at the moment. Its face may be gone: choose it again in the recipe.")
        case "collinear": return qsTr("These points lie on one straight line, so no circle or arc fits through them. Click another point.")
        case "tooSmall": return qsTr("That is too small to draw (under 0.01 mm). Pull a little further.")
        case "badSides": return qsTr("A polygon has a whole number of sides from 3 to 64. The number before stays.")
        case "curveFailed": return qsTr("No smooth curve goes through these points. Move a point a little, or draw fewer.")
        case "curvePartial": return qsTr("Curves cannot be trimmed in part yet. Only a curve that nothing crosses can be taken away whole.")
        case "nothingToExtend": return qsTr("There is nothing to extend to here: no line, circle or curve lies in the way.")
        case "editFailed": return qsTr("That could not be worked out. Nothing was changed.")
        case "kaleidoFolded": return qsTr("That point was outside the first segment, so it was turned back into it. Draw inside the first segment: the others follow.")
        case "kaleidoBadN": return qsTr("A kaleidoscope has 2 to 32 segments.")
        case "curveOffset": return qsTr("Curves cannot be offset yet. Lines, arcs and circles can.")
        case "offsetTooBig": return qsTr("The distance is bigger than the rounding. Nothing was added: choose a smaller distance.")
        case "offsetCrossing": return qsTr("The copy would cross itself at this distance. Nothing was added: choose a smaller distance.")
        case "curveCorner": return qsTr("Corners at curves cannot be rounded or chamfered yet.")
        case "noCorner": return qsTr("There is no corner here. Click where two lines or arcs meet.")
        case "notACorner": return qsTr("These two go on smoothly, so there is no corner to round.")
        case "cornerTooBig": return qsTr("The radius is too big for this corner. The biggest that fits is %1 mm.").arg(mm(number))
        case "chamferTooBig": return qsTr("The distance is too big for this corner. The biggest that fits is %1 mm.").arg(mm(number))
        case "cannotTake": return qsTr("This edge cannot be taken over yet. Straight edges, and circles and arcs seen from straight above, can.")
        case "edgeTaken": return qsTr("This edge is taken over already.")
        case "edgesSome": return qsTr("Some edges of this face cannot be taken over yet. The others are in the sketch.")
        case "linked": return qsTr("This edge follows the body. Let go of the link to change it.")
        case "noSweepPath": return qsTr("No path fits this area yet. In another sketch, draw lines, arcs or a curve that start in the plane of the area and leave it at an angle, then use “Along Path”.")
        case "cutterNoSketch": return qsTr("A cookie cutter needs a drawing: draw a closed shape with “Sketch”, or drop a picture into the window.")
        case "cutterChoose": return qsTr("Click the closed area the cookie should have.")
        case "cutterOpen": return qsTr("This sketch has no closed area yet: the outline is open somewhere. Join its ends, then click the area.")
        case "noLoftPartner": return qsTr("In another plane, draw a second closed shape, then use “Blend Between”.")
        case "loftKeepTwo": return qsTr("A blend needs at least two areas. Switch on another one first.")
        case "loftNoArea": return qsTr("This sketch has no closed area without a hole to blend.")
        case "regionsFailed": return qsTr("The closed areas of this sketch could not be worked out. Move a point a little, or take away the last element. You can keep drawing.")
        case "mirrorAxis": return qsTr("Click a line or a helper line as the mirror axis.")
        case "copiesNone": return qsTr("Nothing was added: the copies would lie exactly on elements that are there already.")
        case "patternTooMany": return qsTr("At most 200 copies. Nothing was added: choose a smaller number.")
        case "patternNothing": return qsTr("Nothing was added: a pattern needs at least 2 pieces and a distance or an angle above 0.")
        default: return ""
        }
    }

    /// A length in mm as people write it: "3,1" in German, "3.1" in English, no needless zeros.
    /// Why the handle of `parameter` goes no further (AP-5.11): the first reason that fits, in the
    /// order in which the step checks them. `generator`: `DocumentModel.generatorInfo`, `values`:
    /// `DocumentModel.stepValues`.
    function stopReason(generator, parameter, values) {
        if (!generator || generator.valid !== true || generator.type !== "vase") {
            return ""
        }
        const limitOf = name => generator.limits.find(limit => limit.name === name)
        const valueOf = name => {
            const entry = values.find(value => value.name === name)
            return entry !== undefined ? entry.value : 0
        }
        // A handle rests on whole millimetres, a little before the limit itself.
        const near = name => {
            const limit = limitOf(name)
            return valueOf(name) - limit.min < 1.01 || limit.max - valueOf(name) < 1.01
        }
        const value = valueOf(parameter)
        const widths = ["footDiameter", "bellyDiameter", "neckDiameter", "rimDiameter"]
        const place = widths.indexOf(parameter)
        const most = parameter === "footDiameter" ? 150 : 200
        if (place >= 0 && (value < 26 || value > most - 1)) {
            return qsTr("This is as far as it goes: a vase is 25 to %1 mm wide here.").arg(most)
        }
        if (parameter === "height" && (value < 41 || value > 249)) {
            return qsTr("This is as far as it goes: a vase is 40 to 250 mm high.")
        }
        if ((parameter === "bellyHeight" || parameter === "neckHeight")
                && (near("neckHeight") || (parameter === "bellyHeight" && near("bellyHeight")))) {
            return qsTr("This is as far as it goes: foot, belly, neck and rim need some way between them for a smooth curve.")
        }
        const steep = place >= 0 ? near(parameter) || (place < 3 && near(widths[place + 1]))
                                 : widths.slice(1).some(near)
        const twist = limitOf("twist")
        if (!steep && twist.active && Math.abs(valueOf("twist")) > 0.9 * twist.max) {
            return qsTr("This is as far as it goes: the twisted edges would lean too much to be printed. Less twist gives room.")
        }
        if (!steep && valueOf("topOwn") >= 0.5) {
            return qsTr("This is as far as it goes: from one outline to the other the wall would lean too much to be printed.")
        }
        return qsTr("This is as far as it goes: the wall would lean too much, and the printer would print into thin air. A higher vase gives room.")
    }

    function mm(value) {
        const text = Number(value).toLocaleString(Qt.locale(), "f", 2)
        const point = Qt.locale().decimalPoint
        return text.indexOf(point) < 0 ? text : text.replace(new RegExp("0+$"), "").replace(new RegExp("\\" + point + "$"), "")
    }

    function buttonLabel(id) {
        switch (id) {
        case "inches": return qsTr("It was inches")
        case "metres": return qsTr("It was metres")
        case "smaller": return qsTr("Make it 1000 times smaller")
        case "keep": return qsTr("Keep it")
        case "openanyway": return qsTr("Open anyway")
        case "cancel": return qsTr("Cancel")
        case "saveas": return qsTr("Save as…")
        case "save": return qsTr("Save…")
        case "notnow": return qsTr("Not now")
        default: return qsTr("OK")
        }
    }

    // The id of a button is what the card reports back: "ok" and "notnow" only close it, "save"
    // asks for a name like "saveas".
    function buttonsOf(entry) {
        return entry.buttons.map((id, i) => ({
            id: id === "ok" || id === "notnow" ? "cancel" : id === "save" ? "saveas" : id,
            text: buttonLabel(id),
            primary: i === 0
        }))
    }

    /// { card, text, buttons } for a problem with a file; an unknown code reads like cannotRead.
    function fileNotice(code) {
        const known = fileEntries[code] !== undefined
        const entry = known ? fileEntries[code] : fileEntries["cannotRead"]
        return { card: entry.card, text: fileText(known ? code : "cannotRead"), buttons: buttonsOf(entry) }
    }

    function fileText(code) {
        switch (code) {
        case "damaged":
            return qsTr("This file is damaged: it does not match what was saved. It can probably still be read.")
        case "cannotWrite":
            return qsTr("The project could not be saved. Your work is still open. Is the folder writable and the disk not full?")
        case "newerFormat":
            return qsTr("This file was made with a newer Fission359 and is opened as far as this version understands it. To keep the original safe, save it under a new name.")
        case "printerMissing":
            return qsTr("The printer this project was made for is not on this computer. The print bed of your chosen printer is shown.")
        case "unsavedWork":
            return qsTr("This project has not been saved yet. Save it first, then your work is safe.")
        case "notAFissionFile":
            return qsTr("This is not a Fission359 file.")
        case "notAPart":
            return qsTr("This is not a building block, or it comes from a newer Fission359.")
        case "newerPart":
            return qsTr("This building block was made with a newer Fission359 and cannot be read by this version.")
        case "partDamaged":
            return qsTr("This building block is damaged: it does not match what was saved. It was not taken in.")
        case "partTooLarge":
            return qsTr("This building block is too large: at most 64 MB, 500 steps and texts of ordinary length.")
        case "partNotKept":
            return qsTr("The building block could not be saved. Your project is unchanged. Is the disk full?")
        case "partNotRemoved":
            return qsTr("The building block could not be deleted. It is still there.")
        case "partNotSaved":
            return qsTr("The file could not be saved. The building block is still in the library. Is the folder writable and the disk not full?")
        case "documentUnreadable":
            return qsTr("This file is damaged and could not be opened.")
        case "versionUnreadable":
            return qsTr("This version is damaged and cannot be opened. Your project is unchanged.")
        case "versionsNotRemoved":
            return qsTr("The versions could not be removed. Is the folder writable and the disk not full?")
        case "cannotRead":
        default:
            return qsTr("The file could not be read.")
        }
    }

    /// Why a body cannot be saved as a building block (AP-5.3d), and what helps.
    function partNotice(code) {
        switch (code) {
        case "partBroken": return qsTr("A step of this body needs help. Put that right first, then save it.")
        case "partHelperPlane": return qsTr("This body lies on a helper that belongs to this project only. Put it on one of its own faces or on the ground plane first.")
        case "partOnOtherBody": return qsTr("This body holds on to another body that would not come along. Combine the two, or put this one down by itself.")
        case "partSketchOnOther": return qsTr("The sketch lies on another body or takes over its edges. Put it on another plane or let go of the link first.")
        case "partSeveralBodies": return qsTr("The steps of this body make more than one body. A building block is one body: combine them first.")
        case "partSideGone": return qsTr("This body has no flat side to stand on here. Choose a flat face in the view.")
        case "partNotTheSame": return qsTr("By itself this body would not turn out the same, so it was not saved. Something in it depends on the rest of the project.")
        case "partNoBody":
        default: return qsTr("There is no body to save any more.")
        }
    }

    /// The words for a mistake in the formula of a named measure: { code, subject, path }.
    function measureErrorText(error) {
        switch (error.code) {
        case "cycle":
            return qsTr("These measures use each other: %1.").arg(error.path.join(" → "))
        case "unknownName":
            return qsTr("I don’t know “%1”.").arg(error.subject)
        case "brokenDependency":
            return qsTr("“%1” has a problem itself.").arg(error.subject)
        case "divisionByZero":
            return qsTr("That divides by zero.")
        case "unknownUnit":
            return qsTr("I don’t know the unit “%1”.").arg(error.subject)
        case "wrongKind":
            return qsTr("The result is not the right kind of value (a length, an angle or a plain number).")
        default:
            return qsTr("This formula cannot be calculated.")
        }
    }

    /// What an import says when it did not work.
    readonly property var importEntries: ({
        "unsupported": { card: false, buttons: [] },
        "cannotRead": { card: false, buttons: [] },
        "unreadable": { card: false, buttons: [] },
        "empty": { card: false, buttons: [] },
        "nothingTraced": { card: false, buttons: [] },
        "meshOpen": { card: true, buttons: ["ok"] },
        "meshTangled": { card: true, buttons: ["ok"] },
        "meshTooLarge": { card: true, buttons: ["ok"] },
        "logoEmpty": { card: false, buttons: [] },
        "logoDetailed": { card: false, buttons: [] },
        "logoNoRoom": { card: false, buttons: [] },
        "cancelled": { card: false, buttons: [] }
    })

    /// { card, text, buttons } for an import that did not work (not for the code "").
    /// `count`: how many places the problem has, for the codes that say it.
    function importNotice(code, count) {
        const known = importEntries[code] !== undefined
        const entry = importEntries[known ? code : "unreadable"]
        return { card: entry.card, text: importText(known ? code : "unreadable", count || 0), buttons: buttonsOf(entry) }
    }

    function importText(code, count) {
        switch (code) {
        case "unsupported":
            return qsTr("This kind of file cannot be imported. Fission359 reads STEP, IGES, STL, OBJ, 3MF, SVG and DXF files and pictures (PNG, JPG).")
        case "cannotRead":
            return qsTr("The file could not be read. Is it still there?")
        case "nothingTraced":
            return qsTr("No outline was found in the picture. Try another threshold.")
        case "logoEmpty":
            return qsTr("This drawing has no filled or closed shape that could be raised. Open lines and texts do not count: fill the shapes or turn texts into paths in your drawing program.")
        case "logoDetailed":
            return qsTr("This drawing has too many curves for a logo. Make it simpler in your drawing program.")
        case "logoNoRoom":
            return qsTr("A logo needs a face with room for it, on a body that is not part of another body yet.")
        case "empty":
            return qsTr("This file has no solid body in it, only surfaces or lines. Fission359 can only use solid bodies.")
        case "meshOpen":
            return qsTr("The surface of this body has %n gap(s) too large to close, so nobody can say what is inside. Nothing was imported. Tip: repair the file with the program it comes from or with a slicer.", "", count)
        case "meshTangled":
            return qsTr("At %n edge(s) of this body it is not clear what is inside and what is outside. Nothing was imported. Tip: repair the file with the program it comes from or with a slicer.", "", count)
        case "meshTooLarge":
            return qsTr("This file is too large: Fission359 reads meshes of up to 10 million triangles. Tip: make it simpler with the program it comes from.")
        case "cancelled":
            return qsTr("Import cancelled. Nothing was changed.")
        case "unreadable":
        default:
            return qsTr("This file could not be read. It is damaged or cut off, or its content does not match its ending. Try getting it again.")
        }
    }

    /// { card, text, buttons } for a good import that has something to say (a repair, parts
    /// left out, an assembly, an unknown unit); `card` is false when it has nothing to say.
    function importedNotice(notes) {
        if (notes.mesh) {
            return importedMeshNotice(notes)
        }
        const lines = []
        if (notes.repaired > 0) {
            lines.push(qsTr("%n body(ies) had small flaws in the file and was repaired.", "", notes.repaired))
        }
        if (notes.joined > 0) {
            lines.push(qsTr("%n body(ies) was put together from loose surfaces.", "", notes.joined))
        }
        if (notes.skipped > 0) {
            lines.push(qsTr("%n thing(s) in the file are no solid bodies and were left out.", "", notes.skipped))
        }
        if (notes.assembly) {
            lines.push(qsTr("The file is an assembly. Its parts came in as separate bodies."))
        }
        if (notes.unitAssumed) {
            lines.push(qsTr("The file does not say which unit it uses. Millimetres were assumed."))
        }
        return {
            card: lines.length > 0,
            text: lines.join(" "),
            buttons: notes.unitAssumed
                ? [{ id: "inches", text: buttonLabel("inches"), primary: true }, { id: "cancel", text: buttonLabel("ok") }]
                : [{ id: "cancel", text: buttonLabel("ok"), primary: true }]
        }
    }

    /// The same for a mesh file: its size may show that the file meant another unit.
    function importedMeshNotice(notes) {
        const lines = []
        const fixes = []
        if (notes.closedGaps > 0) {
            fixes.push(qsTr("%n small gap(s) closed", "", notes.closedGaps))
        }
        if (notes.turned > 0) {
            fixes.push(qsTr("%n triangle(s) turned the right way round", "", notes.turned))
        }
        if (notes.removed > 0) {
            fixes.push(qsTr("%n superfluous triangle(s) removed", "", notes.removed))
        }
        if (notes.joinedPoints > 0) {
            fixes.push(qsTr("%n loose point(s) joined", "", notes.joinedPoints))
        }
        if (notes.merged > 0) {
            fixes.push(qsTr("parts that ran through each other made into one in %n body(ies)", "", notes.merged))
        }
        if (fixes.length > 0) {
            lines.push(qsTr("The file had flaws and was repaired: %1.").arg(fixes.join(", ")))
        }
        if (notes.leftOut > 0) {
            lines.push(qsTr("%n body(ies) could not be repaired and was left out.", "", notes.leftOut))
        }
        if (notes.skipped > 0) {
            lines.push(qsTr("%n thing(s) in the file are no solid bodies and were left out.", "", notes.skipped))
        }
        if (notes.colorsReduced) {
            lines.push(qsTr("A body here has one colour: the most used one of the file was taken."))
        }
        let buttons = ["ok"]
        if (notes.suspect !== "") {
            const size = qsTr("%1 × %2 × %3 mm").arg(mm(notes.sizeX)).arg(mm(notes.sizeY)).arg(mm(notes.sizeZ))
            if (notes.suspect === "tiny") {
                lines.push(qsTr("This is only %1 in size. Was that inches or metres? The file does not say; millimetres were assumed.").arg(size))
                buttons = ["inches", "metres", "keep"]
            } else {
                lines.push(qsTr("This is %1 in size. That is very large for a print. The file does not say its unit; millimetres were assumed.").arg(size))
                buttons = ["smaller", "keep"]
            }
        }
        return {
            card: lines.length > 0,
            text: lines.join(" "),
            buttons: buttons.map((id, i) => ({ id: id === "keep" || id === "ok" ? "cancel" : id, text: buttonLabel(id), primary: i === 0 }))
        }
    }

    /// { card, text, buttons } for an export that did not end well (not for the code "").
    function exportNotice(code) {
        const known = exportEntries[code] !== undefined
        const entry = known ? exportEntries[code] : exportEntries["cannotWrite"]
        return { card: entry.card, text: exportText(known ? code : "cannotWrite"), buttons: buttonsOf(entry) }
    }

    function exportText(code) {
        switch (code) {
        case "cancelled":
            return qsTr("Export cancelled.")
        case "nothing":
            return qsTr("There is nothing to export: no visible body.")
        case "needsHelp":
            return qsTr("A body has a problem in its recipe, so it is not exported: the file would not show what you see. Fix the steps marked with a warning first.")
        case "notFlat":
            return qsTr("This face is curved, so it has no flat outline. Choose a flat face.")
        case "freeForm":
            return qsTr("An outline needs an exact flat face. This body is free-form.")
        case "onlyFreeForm":
            return qsTr("STEP only takes exact shapes, and all bodies here are free-form. Export them as 3MF instead.")
        case "cannotWrite":
        default:
            return qsTr("The file could not be written. Is the folder writable and the disk not full?")
        }
    }

    /// The buttons for a problem of `step`: [{ id, label }].
    function actionsFor(problem, step) {
        if (!problem) {
            return []
        }
        const entry = entries[problem.code]
        // A helper plane that is gone is replaced in the panel of the step, not by a click.
        const ids = problem.field === "datum" ? ["hideStep"]
                  : problem.field === "place" ? ["placeTextAnew", "hideStep"] : entry ? entry.actions : ["hideStep"]
        const largest = problem.numbers ? problem.numbers.maxValue : undefined
        const extra = []
        if (largest !== undefined && largest > 0 && problem.field !== "") {
            extra.push("useMaximum")
        }
        const least = problem.numbers ? problem.numbers.minValue : undefined
        if (least !== undefined && least > 0) {
            extra.push("useMinimum")
        }
        if (step && step.type === "emboss" && problem.code === "kernelRejected"
                && ["size", "outside", "textBend"].indexOf(problem.field) >= 0) {
            extra.push("fitText")
        }
        if (step && step.type === "motif" && problem.code === "kernelRejected" && problem.field === "outside") {
            extra.push("fitText")
        }
        if (problem.code === "kernelResultInvalid" && step && step.type === "combine"
                && !(step.texts && step.texts.fuzzy === "yes")) {
            extra.push("makeFlush")
        }
        if (step && step.type === "dock" && problem.code === "referenceNeedsHelp" && step.otherTip === true) {
            extra.push("nextTip")
        }
        if (halvable(problem, step)) {
            extra.push("halveValue")
        }
        if (isFault(problem)) {
            extra.push("copyDetails")
        }
        return extra.concat(ids).map(id => ({
            id: id,
            label: actionLabel(id, id === "useMinimum" ? least : largest, problem.field)
        }))
    }

    /// A rounding, bevel, hollow or face step that failed without naming a largest value: half
    /// the size is worth a try with one click.
    function halvable(problem, step) {
        if (!problem || !step || (problem.numbers && problem.numbers.maxValue !== undefined)) {
            return false
        }
        const sizeSteps = ["fillet", "chamfer", "shell", "pushFace", "offsetFaces", "tiltFace", "stretch", "draft"]
        return sizeSteps.indexOf(step.type) >= 0
                && (problem.code === "kernelRejected" || problem.code === "kernelResultInvalid")
                && problem.field !== "position" && problem.field !== "neutral" && problem.field !== "plane"
    }

    function actionLabel(id, largest, field) {
        switch (id) {
        case "useMinimum": {
            const least = mm(Math.ceil(largest * 100 - 1e-6) / 100)
            return field === "web" ? qsTr("Set the bars to %1 mm").arg(least)
                 : field === "structureSize" ? qsTr("Set the size to %1 mm").arg(least)
                 : field === "pointSpacing" ? qsTr("Set the point spacing to %1 mm").arg(least)
                 : field === "margin" ? qsTr("Set the border to %1 mm").arg(least)
                 : qsTr("Set the cell size to %1 mm").arg(least)
        }
        case "placeTextAnew": return qsTr("Put it at the nearest place")
        case "fitText": return qsTr("Fit into the middle")
        case "nextTip": return qsTr("Put on the nearest tip")
        case "halveValue": return qsTr("Try half the value")
        case "editValue": return qsTr("Change value")
        case "pickAgain": return qsTr("Choose again")
        case "useMaximum": return qsTr("Use the largest value (%1 mm)").arg(mm(Math.floor(largest * 100) / 100))
        case "makeFlush": return qsTr("Make flush")
        case "copyDetails": return qsTr("Copy details for a bug report")
        default: return qsTr("Hide this step")
        }
    }

    /// A fault of the program rather than of the person: the code is one nobody can fix by
    /// changing a value, or one this catalogue does not know.
    function isFault(problem) {
        return !problem || entries[problem.code] === undefined
            || problem.code === "kernelFailed" || problem.code === "namingContractViolated"
    }

    // Why there is less room on a curved surface than one would think.
    function leaning(step) {
        return step.onCurve ? " " + qsTr("Where the surface leans away too far, it would be distorted.") : ""
    }

    // Lettering that stands up from its face, not cut into it.
    function raisedLetters(step) {
        return !(step.texts && step.texts.mode === "engrave")
    }

    // A drawing instead of words (AP-4.4e).
    function isLogo(step) {
        return !!(step.texts && step.texts.asset)
    }

    // What was done to a drawing so that it could be raised, and what is missing of it.
    function logoNotes(numbers) {
        const notes = []
        if (numbers.closed > 0) {
            notes.push(qsTr("%n open outline(s) of the logo were closed with a straight line.", "", numbers.closed))
        }
        if (numbers.lines > 0) {
            notes.push(qsTr("%n shape(s) of the logo are only drawn as a line: the area inside was filled.", "", numbers.lines))
        }
        if (numbers.crossed > 0) {
            notes.push(qsTr("%n outline(s) of the logo cross. Check whether it still looks right there.", "", numbers.crossed))
        }
        if (numbers.leftOut > 0) {
            notes.push(qsTr("%n part(s) of the logo are missing: open lines, texts and pictures have no area. Turn them into filled paths in your drawing program.", "", numbers.leftOut))
        }
        if (numbers.stroke !== undefined) {
            notes.push(qsTr("The finest parts of the logo are only about %1 mm wide, thinner than your nozzle (%2 mm). A wider logo prints better.").arg(mm(numbers.stroke)).arg(mm(numbers.nozzle)))
        }
        return notes.join(" ")
    }

    // A motif is narrower than it can be printed, or parts of the body come loose (AP-5.9b).
    function motifNotes(numbers) {
        const notes = []
        if (numbers.looseParts !== undefined) {
            notes.push(qsTr("The hole cuts the body into %n separate part(s). They fall apart when printed. Make the motif smaller or move it.", "", numbers.looseParts))
        }
        if (numbers.oneColour !== undefined) {
            notes.push(qsTr("On this surface the motif stays in one colour."))
        }
        if (numbers.leastWidth !== undefined) {
            notes.push(qsTr("The finest parts of this motif print well from a width of %1 mm.").arg(mm(numbers.leastWidth)))
        }
        return notes.join(" ")
    }

    /// A quiet line about a step that works (`hint` in the recipe of the model), "" for none.
    function stepHint(hint) {
        if (hint && hint.type === "motif") {
            return motifNotes(hint.numbers)
        }
        if (hint && hint.type === "emboss" && hint.logo) {
            return logoNotes(hint.numbers)
        }
        if (hint && hint.code === "connectorsLeftOut") {
            return qsTr("%n connector(s) left out: there is not enough material around the place on both sides of the cut. Make the pegs thinner or shorter, or move the cut.", "", hint.numbers.missing)
        }
        if (hint && hint.code === "cutterNarrow") {
            return qsTr("At the ring in the view the drawing has a cut of only %1 mm. The walls on both sides grow together there, so the cookie will not show it.").arg(mm(hint.numbers.gap))
                + (hint.numbers.blade > 0 || hint.numbers.factor > 0 ? "" : " " + qsTr("Make the cut wider in the sketch if you need it."))
        }
        if (hint && hint.code === "cutterBlunt") {
            return qsTr("This outline is too fine to sharpen the blade: it stays as thick as below. It cuts all the same.")
        }
        if (hint && hint.type === "emboss" && hint.numbers.stroke !== undefined) {
            return qsTr("The strokes of the letters are only about %1 mm wide, thinner than your nozzle (%2 mm). Larger or bold letters print better.").arg(mm(hint.numbers.stroke)).arg(mm(hint.numbers.nozzle))
        }
        if (hint && hint.code === "transitionUnsure") {
            return qsTr("Where the bodies are thin or almost touch, this transition may have tiny gaps or bridges. Look at it closely, or change the softness a little.")
        }
        if (hint && hint.code === "detailReduced" && hint.numbers.facets !== undefined) {
            return qsTr("This body needs at least %1 facets: every hole and every separate part takes some.").arg(hint.numbers.facets)
        }
        if (hint && hint.code === "detailReduced" && hint.type === "deform") {
            return qsTr("This body is so big that its points lie up to %1 mm apart, otherwise the file would get too big. Make it smaller to get more detail.").arg(mm(hint.numbers.spacing))
        }
        if (hint && hint.code === "detailReduced" && hint.type === "smoothCombine") {
            return qsTr("This transition is so big that its points lie %1 mm apart, otherwise it would take too long. Less softness gives more detail.").arg(mm(hint.numbers.spacing))
        }
        if (hint && hint.code === "detailReduced") {
            return qsTr("This relief is so big that its points lie %1 mm apart, otherwise the file would get too big. Make it smaller to get more detail.").arg(mm(hint.numbers.spacing))
        }
        return ""
    }

    /// What happened, in one short line.
    function title(problem, step) {
        if (!problem) {
            return ""
        }
        switch (problem.code) {
        case "referenceNeedsHelp":
            if (problem.field === "datum") {
                return qsTr("The helper plane is gone.")
            }
            if (problem.kind === "tip") {
                return qsTr("This tip does not exist any more.")
            }
            if (problem.field === "place") {
                return qsTr("The place on the surface has changed.")
            }
            switch (problem.reason) {
            case "consumed":
                return problem.step !== undefined
                    ? qsTr("This does not exist after step %1.").arg(problem.step)
                    : qsTr("This was used up by an earlier step.")
            case "split": return qsTr("The surface was split.")
            case "turned": return qsTr("This has turned a lot.")
            case "swapped": return qsTr("Two equal ones changed places.")
            default: return qsTr("This has lost its reference.")
            }
        case "parameterOutOfRange":
        case "kernelRejected":
            if (step && step.type === "cookieCutter") {
                switch (problem.field) {
                case "region":
                case "sketch": return qsTr("The outline is not closed any more.")
                case "rim": return qsTr("The rim is too narrow.")
                case "height": return qsTr("The cutter is too low.")
                }
            }
            if (step && step.type === "perforate") {
                switch (problem.field) {
                case "web": return qsTr("The bars are too thin.")
                case "margin": return qsTr("The border is too thin.")
                case "cellSize": return qsTr("The cells are too small.")
                case "tooManyOpenings": return qsTr("Too many holes.")
                case "noOpenings": return qsTr("No hole fits on this face.")
                }
            }
            if (step && step.type === "texture") {
                switch (problem.field) {
                case "depth": if (problem.code === "kernelRejected") { return qsTr("The structure is too deep.") } break
                case "structureSize": return qsTr("The structure is too fine.")
                case "pointSpacing": return qsTr("Too many points.")
                case "surface": return qsTr("This face cannot take a structure.")
                }
            }
            if (step && step.type === "motif" && problem.code === "kernelRejected") {
                switch (problem.field) {
                case "width":
                case "outside": return qsTr("The motif sticks out of the face.")
                case "motifUnreadable":
                case "motifLayers": return qsTr("The motif cannot be read.")
                }
                if (problem.field.startsWith("layer")) {
                    return step.texts && step.texts.mode === "engraved" ? qsTr("The motif is deeper than the wall.")
                                                                        : qsTr("The motif is too high for this place.")
                }
            }
            if (step && step.type === "emboss" && problem.code === "kernelRejected") {
                if (isLogo(step)) {
                    switch (problem.field) {
                    case "size":
                    case "outside": return qsTr("The logo sticks out of the face.")
                    case "height": return raisedLetters(step) ? qsTr("The logo is too high for this hole.")
                                                              : qsTr("The logo is deeper than the wall.")
                    case "logoEmpty": return qsTr("The logo has no filled shape.")
                    case "logoDetailed": return qsTr("The logo has too many curves.")
                    case "logoUnreadable": return qsTr("The logo cannot be read.")
                    }
                }
                switch (problem.field) {
                case "size":
                case "outside": return qsTr("The text sticks out of the face.")
                case "height": return raisedLetters(step) ? qsTr("The letters are too high for this hole.")
                                                          : qsTr("The text is deeper than the wall.")
                case "textBend": return qsTr("The arch is too tight.")
                }
            }
            if (step && step.type === "knurl" && problem.field === "round") {
                return qsTr("Grip grooves need a round outside.")
            }
            if (problem.field === "threadSize") {
                return qsTr("The thread size does not fit the face.")
            }
            if (problem.field === "round") {
                return qsTr("A thread needs a round face.")
            }
            if (problem.field === "unsure") {
                return qsTr("Hollowing did not work for sure.")
            }
            if (problem.field === "datum") {
                return qsTr("The helper plane does not cut the body.")
            }
            if (problem.field === "neutral") {
                return qsTr("The neutral plane is not flat.")
            }
            if (problem.field === "basePlane" || problem.field === "plane" || problem.field === "sketch") {
                return qsTr("This sketch has no plane.")
            }
            if (problem.field === "edges") {
                return qsTr("An edge of this sketch cannot be followed.")
            }
            if (problem.field === "pathMissing") {
                return qsTr("A line of the path is gone.")
            }
            if (problem.field === "pathBroken") {
                return qsTr("The path is not one connected line.")
            }
            if (problem.field === "pathStart") {
                return qsTr("The path does not start at the area.")
            }
            if (problem.field === "pathParallel") {
                return qsTr("The path runs along the area.")
            }
            if (problem.field === "pathSelfCross") {
                return qsTr("The body would cut itself.")
            }
            if (problem.field === "regionHole") {
                return qsTr("This area has a hole.")
            }
            if (problem.field === "region" && step && step.type === "loft") {
                return qsTr("An area of the blend is gone.")
            }
            if (problem.field === "loftSamePlane") {
                return qsTr("Two areas lie in the same plane.")
            }
            if (problem.field === "loftFailed") {
                return qsTr("These shapes cannot be joined cleanly.")
            }
            if (problem.field === "loftTooFew" || problem.field === "sections") {
                return qsTr("There are not enough areas to blend.")
            }
            if (problem.field === "axisMissing") {
                return qsTr("The line to turn about is gone.")
            }
            if (problem.field === "axisOutOfPlane") {
                return qsTr("This axis does not lie in the sketch.")
            }
            if (problem.code === "kernelRejected" && problem.field === "axis") {
                return qsTr("The area lies on both sides of the axis.")
            }
            return problem.numbers && problem.numbers.maxValue !== undefined && problem.field !== ""
                ? qsTr("%1 does not work here.").arg(valueLabel(problem.field))
                : qsTr("These values do not work.")
        case "parameterInvalid": return qsTr("A value cannot be calculated.")
        case "kernelResultInvalid": return qsTr("The result is not clean.")
        case "combineEmpty": return qsTr("Nothing is left.")
        case "combineNoOverlap": return qsTr("The cutter misses the body.")
        case "inputFreeForm": return qsTr("This body is free-form.")
        case "inputFailed":
        case "inputMissing": return qsTr("An earlier step has a problem.")
        case "textGlyphsMissing":
        case "fontNotFound":
        case "fontStyleMissing": return qsTr("The font does not fit.")
        case "unknownType": return qsTr("This step is not known here.")
        case "cancelled": return qsTr("Calculation replaced.")
        default: return qsTr("That did not work.")
        }
    }

    /// Why a tool left a hole as it was (`DocumentModel.bodyEditRefused`): shown as a hint line.
    function holeNotice(code) {
        return code === "holeGoesThrough"
                ? qsTr("Nothing was changed: this hole goes through the whole body, but its shape is shorter. Make the hole long enough or switch “Goes all the way through” off, then try again.")
                : qsTr("Nothing was changed: with this tool the hole would not cut its body any more.")
    }

    /// What the badge "free-form" means (AP-4.1, UX §6).
    readonly property string freeFormTip: qsTr("This body is made of many small triangles and has no exact edges. You can still move, turn, resize, colour and combine it.")

    /// Why a tool that needs exact edges or faces cannot work on a free-form body, and what to do
    /// instead; empty for a tool that can. `since`: the recipe number of the step before which the
    /// body was exact (0: never, it came from a file).
    function freeFormReason(tool, since) {
        let what = ""
        switch (tool) {
        case "round":
        case "roundVertical": what = qsTr("Rounding needs exact edges."); break
        case "bevel": what = qsTr("Bevelling needs exact edges."); break
        case "pushFace": what = qsTr("Pulling a face needs exact faces."); break
        case "tiltFace": what = qsTr("Tilting a face needs exact faces."); break
        case "removeFaces": what = qsTr("Removing a face needs exact faces."); break
        case "offsetFaces": what = qsTr("Offsetting faces needs exact faces."); break
        case "fit": what = qsTr("A fit needs exact faces."); break
        case "shell": what = qsTr("Hollowing out needs exact faces."); break
        case "draft": what = qsTr("A draft needs exact faces."); break
        case "facerelief": what = qsTr("A relief needs an exact flat face."); break
        case "drillHole": what = qsTr("Drilling needs an exact face."); break
        case "perforate": what = qsTr("A hole pattern needs an exact face."); break
        case "knurl": what = qsTr("Grip grooves need an exact round face."); break
        case "texture": what = qsTr("A structure needs an exact face."); break
        case "cutThread": what = qsTr("A thread needs an exact round face."); break
        case "split":
        case "splitForPrint": what = qsTr("Splitting needs exact faces."); break
        case "patternLinear":
        case "patternCircular": what = qsTr("A pattern needs an exact body."); break
        case "mirror": what = qsTr("Mirroring needs an exact body."); break
        case "kaleidoscope": what = qsTr("The kaleidoscope needs an exact body."); break
        default: return ""
        }
        what += " " + qsTr("This body is free-form.")
        if (tool === "drillHole") {
            return what + " " + qsTr("Tip: put a cylinder there and choose “As hole”.")
        }
        return since > 0 ? what + " " + qsTr("Tip: do it before the bodies are combined (step %1).").arg(since) : what
    }

    /// The sentence for a problem of a step: what happened, and what to do.
    function text(problem, step) {
        if (!problem) {
            return ""
        }
        // The reasons a formula is wrong come first: they say exactly where.
        if (problem.detail === "unknownName") {
            return qsTr("I don’t know “%1”.").arg(problem.subject)
        }
        if (problem.detail === "brokenDependency") {
            return qsTr("“%1” has a problem itself.").arg(problem.subject)
        }
        if (problem.detail === "divisionByZero") {
            return qsTr("That divides by zero.")
        }
        const largest = problem.numbers ? problem.numbers.maxValue : undefined
        if (problem.code === "kernelRejected" && problem.field === "thickness"
                && problem.numbers && problem.numbers.thinnest !== undefined) {
            const thin = qsTr("The wall is thicker than the body at its thinnest place (%1 mm).").arg(mm(problem.numbers.thinnest))
            return largest !== undefined
                ? thin + " " + qsTr("The largest wall that works is %1 mm.").arg(mm(largest))
                : thin
        }
        if (problem.code === "kernelRejected" && problem.field === "unsure") {
            return qsTr("Hollowing did not work here for sure, so nothing was made. Try another wall thickness or leave other faces open.")
        }
        if (step && step.type === "dock" && problem.field === "target" && problem.code !== "referenceNeedsHelp") {
            return qsTr("A building block can be put on a flat face, a straight edge or a tip. Choose such a place again.")
        }
        if (problem.code === "referenceNeedsHelp" && problem.kind === "tip") {
            return qsTr("What was put on this tip stays where it was. Put it on another tip, or choose a new place.")
        }
        if (step && step.type === "texture") {
            const needed = problem.numbers && problem.numbers.minValue !== undefined ? mm(problem.numbers.minValue) : ""
            switch (problem.field) {
            case "depth":
                if (problem.code === "kernelRejected") {
                    return largest !== undefined
                        ? qsTr("The structure may go at most half through the wall behind the face. At the thinnest place that is %1 mm.").arg(mm(Math.floor(largest * 100) / 100))
                        : qsTr("The wall behind this face is too thin for a structure. Choose another face.")
                }
                break
            case "structureSize": if (needed !== "") { return qsTr("The points lie too far apart for so fine a structure. It needs at least %1 mm.").arg(needed) } break
            case "pointSpacing": if (needed !== "") { return qsTr("The face is so big that the file would get too large. From a point spacing of %1 mm it works; the structure gets a little less sharp.").arg(needed) } break
            case "direction": return qsTr("Use an angle from -360 to 360 degrees.")
            case "seed": return qsTr("Use a whole number from 0 to 999999.")
            case "surface": return qsTr("A structure needs a flat or an evenly round face. Choose such a face again.")
            }
        }
        if (step && step.type === "motif" && problem.code === "kernelRejected") {
            const most = largest !== undefined ? mm(Math.floor(largest * 100) / 100) : ""
            switch (problem.field) {
            case "width": return qsTr("Here the motif fits up to a width of %1 mm.").arg(most) + leaning(step)
            case "outside": return qsTr("At this place the motif has no room. Move it or make it smaller.") + leaning(step)
            case "motifUnreadable": return qsTr("The file in the project is damaged. Choose the motif again.")
            case "motifLayers": return qsTr("This motif has more than 12 colours. Choose another one.")
            }
            if (problem.field.startsWith("layer")) {
                const engraved = step.texts && step.texts.mode === "engraved"
                const layer = parseInt(problem.field.slice(5))
                return most === "" ? qsTr("Behind the motif there is a hollow. Make it less deep or move it.")
                     : engraved ? qsTr("Layer %1 would go through the wall behind the face. Up to %2 mm deep it works.").arg(layer).arg(most)
                     : qsTr("Here the parts of layer %1 would run into each other. Up to %2 mm high it works.").arg(layer).arg(most)
            }
        }
        if (step && step.type === "emboss" && problem.code === "kernelRejected") {
            const most = largest !== undefined ? mm(Math.floor(largest * 100) / 100) : ""
            if (isLogo(step)) {
                switch (problem.field) {
                case "size": return qsTr("Here the logo fits up to a width of %1 mm.").arg(most) + leaning(step)
                case "outside": return qsTr("At this place the logo has no room. Move it or make it smaller.") + leaning(step)
                case "height": return raisedLetters(step)
                    ? qsTr("In the middle of the hole the parts of the logo would run into each other. Up to %1 mm high it works.").arg(most)
                    : most !== ""
                    ? qsTr("The logo would go through the wall behind the face. Up to %1 mm deep it works.").arg(most)
                    : qsTr("Behind the logo there is a hollow. Engrave less deep or move the logo.")
                case "logoEmpty": return qsTr("Open lines and texts have no area. Fill the shapes in your drawing program and choose the file again.")
                case "logoDetailed": return qsTr("Make the drawing simpler in your drawing program and choose the file again.")
                case "logoUnreadable": return qsTr("The file in the project is damaged. Choose the logo again.")
                }
            }
            switch (problem.field) {
            case "size": return qsTr("Here the letters fit up to a size of %1 mm.").arg(most) + leaning(step)
            case "outside": return qsTr("At this place the text has no room. Move it, make it smaller or shorten it.") + leaning(step)
            case "height": return raisedLetters(step) && step.onCurve
                ? qsTr("In this hollow the letters would run into each other. Up to %1 mm high it works.").arg(most)
                : raisedLetters(step)
                ? qsTr("In the middle of the hole the letters would run into each other. Up to %1 mm high it works.").arg(most)
                : most !== ""
                ? qsTr("The letters would go through the wall behind the face. Up to %1 mm deep it works.").arg(most)
                : qsTr("Behind the letters there is a hollow. Engrave less deep or move the text.")
            case "textBend": return qsTr("The lines have no room inside so tight an arch. Use a smaller angle or fewer lines.")
            }
        }
        if (largest !== undefined && problem.field !== ""
                && (problem.code === "parameterOutOfRange" || problem.code === "kernelRejected")) {
            const given = problem.numbers.given
            return given !== undefined
                ? qsTr("%1 with %2 mm does not work here. The largest value that works is %3 mm.")
                      .arg(valueLabel(problem.field)).arg(mm(given)).arg(mm(largest))
                : qsTr("This value does not work here. The largest value that works is %1 mm.").arg(mm(largest))
        }
        if (step && step.type === "perforate") {
            const least = problem.numbers && problem.numbers.minValue !== undefined ? mm(problem.numbers.minValue) : ""
            switch (problem.field) {
            case "web": if (least !== "") { return qsTr("The bars between the holes are too thin for your printer. They need at least %1 mm.").arg(least) } break
            case "margin": if (least !== "") { return qsTr("The border around the holes is too thin for your printer. It needs at least %1 mm.").arg(least) } break
            case "cellSize": if (least !== "") { return qsTr("With these bars nothing is left open. The cells need at least %1 mm.").arg(least) } break
            case "tooManyOpenings": return qsTr("That would be more than 1000 holes, which takes too long. From a cell size of %1 mm it works.").arg(least)
            case "noOpenings": return qsTr("Between the borders there is no room for a hole. Make the cells or the border smaller, or choose a bigger face.")
            case "seed": return qsTr("Use a whole number from 0 to 999999.")
            case "flat": return qsTr("A hole pattern needs a flat face. Choose such a face again.")
            }
        }
        if (step && step.type === "knurl") {
            switch (problem.field) {
            case "count": return qsTr("Use a whole number from 3 to 500.")
            case "round": return qsTr("Grip grooves need the whole outside of a pin or a knob. Choose such a face again.")
            }
        }
        switch (problem.code) {
        case "textGlyphsMissing":
            return qsTr("This font has no character for %1. Choose another font or remove it.").arg(problem.field)
        case "fontStyleMissing":
            return qsTr("“%1” has no %2 style. Choose another font or style.")
                .arg(problem.field).arg(styleLabel(step && step.texts ? step.texts.style : "regular"))
        case "fontNotFound":
            return qsTr("The font “%1” is not on this computer. Choose another font.").arg(problem.field)
        case "parameterOutOfRange":
            if (step && step.type === "chamfer" && problem.field === "angle") {
                return problem.numbers && problem.numbers.secondDistance !== undefined
                    ? qsTr("A bevel takes either a second distance or an angle. Set one of the two to 0.")
                    : qsTr("The angle of a bevel lies between 0 and 90 degrees. 0 means: no angle.")
            }
            if (step && (step.type === "deform" || step.type === "emboss" || step.type === "motif" || step.type === "smoothCombine") && problem.numbers && problem.numbers.highest !== undefined) {
                return qsTr("“%1” lies between %2 and %3.").arg(valueLabel(problem.field))
                    .arg(problem.numbers.lowest).arg(problem.numbers.highest)
            }
            if (problem.numbers && problem.numbers.lowest !== undefined) { // a generator (AP-4.8)
                if (problem.field === "module") {
                    return qsTr("Gears come in the modules 0.5, 0.75, 1, 1.25, 1.5, 2, 2.5 and 3. Two gears need the same one.")
                }
                if (problem.field === "topCorners") {
                    return qsTr("This outline does not work at the top: possible are 0, 4, 5, 6, 8, 10, 12, 16 or 20 corners, and the way there must not lean too much. A higher or a narrower vase gives room.")
                }
                const low = problem.numbers.lowest
                const high = problem.numbers.highest
                if (problem.numbers.whole !== undefined) {
                    return qsTr("“%1” is a whole number from %2 to %3 here.").arg(valueLabel(problem.field)).arg(low).arg(high)
                }
                return problem.numbers.length !== undefined
                    ? qsTr("“%1” lies between %2 and %3 mm here.").arg(valueLabel(problem.field))
                          .arg(mm(Math.ceil(low * 100) / 100)).arg(mm(Math.floor(high * 100) / 100))
                    : qsTr("“%1” lies between %2 and %3.").arg(valueLabel(problem.field)).arg(low).arg(high)
            }
            if (step && step.type === "heightmap") {
                switch (problem.field) {
                case "radius":
                    if (problem.numbers && problem.numbers.minRadius !== undefined) {
                        return qsTr("The picture does not fit round this bend. Use a radius of at least %1 mm, or make it less wide.").arg(mm(Math.ceil(problem.numbers.minRadius * 10) / 10))
                    }
                    break
                case "minThickness": return qsTr("“Thinnest” cannot be negative.")
                case "maxThickness": return qsTr("“Thickest” must be bigger than zero and at least as much as “Thinnest”.")
                case "frameWidth": return qsTr("The frame leaves no room for the picture. Make it narrower, or 0 for no frame.")
                }
            }
            switch (problem.field) {
            case "text": return qsTr("Type some text.")
            case "endRadius": return qsTr("The end radius cannot be negative. 0 means: the radius stays the same all along.")
            case "cornerRadius": return qsTr("The corners are too round for this size.")
            case "sides":
            case "points": return qsTr("Use a whole number from 3 to 64.")
            case "wall": return qsTr("The wall must be thinner than the radius.")
            case "clearance": return qsTr("The play of a thread or a fit lies between 0 and 0.5 mm.")
            case "pegCount": return qsTr("Use 1 to 4 pegs.")
            case "pegDiameter": return qsTr("The peg diameter must be bigger than zero.")
            case "pegLength": return qsTr("The peg length must be bigger than zero.")
            case "tubeRadius": return qsTr("The tube must be thinner than the ring radius.")
            case "innerRadius": return qsTr("The notches must lie closer to the middle than the tips.")
            case "topRadius": return qsTr("The top radius cannot be negative.")
            case "normalX": return qsTr("The mirror plane needs a direction: choose X, Y or Z.")
            case "distance":
            case "angle": return qsTr("Type a value that is not zero.")
            default: return qsTr("%1 must be bigger than zero.").arg(valueLabel(problem.field))
            }
        case "kernelRejected":
            if (problem.field === "threadSize") {
                const nums = problem.numbers || {}
                const across = nums.diameter !== undefined ? Number(nums.diameter).toLocaleString(Qt.locale(), "f", 2) : "?"
                const better = nums.suggestedNominal !== undefined ? "M" + Number(nums.suggestedNominal).toLocaleString(Qt.locale("C"), "g", 3) : ""
                if (nums.fits === 1) {
                    return nums.nut === 1
                        ? qsTr("This hole is %1 mm wide. That suits a nut thread %2: choose %2 in the panel.").arg(across).arg(better)
                        : qsTr("This pin is %1 mm thick. That suits a bolt thread %2: choose %2 in the panel.").arg(across).arg(better)
                }
                return nums.nut === 1
                    ? qsTr("This hole is %1 mm wide, no size from M2 to M12 fits. The nearest is %2: make the hole as wide as its core hole.").arg(across).arg(better)
                    : qsTr("This pin is %1 mm thick, no size from M2 to M12 fits. The nearest is %2: make the pin as thick as %2.").arg(across).arg(better)
            }
            if (problem.field === "reliefOffFace") {
                return qsTr("The picture lies beside the face, so there is nothing to see. Set “Across” and “Along” back to 0, or make it bigger.")
            }
            if (problem.field === "pegDiameter") {
                return qsTr("The pegs do not fit into the cut: make them thinner or move the cut to a thicker place.")
            }
            if (problem.field === "connector") {
                return qsTr("This kind of connector is not known. Choose pegs, pin holes or none in the panel.")
            }
            if (problem.field === "fitKind") {
                return qsTr("This kind of fit is not known. Choose loose, snap fit, press fit or turn fit in the panel.")
            }
            if (problem.field === "round") {
                return qsTr("A thread can only be cut into a round face: the outside of a pin or the wall of a hole. Choose such a face again.")
            }
            if (problem.field === "pathMissing") {
                return qsTr("A line of the path was removed from its sketch, or the sketch is gone. Choose the path again.")
            }
            if (problem.field === "pathBroken") {
                return qsTr("The lines of the path do not form one chain: they must meet end to end, without a fork. Join them or leave one out.")
            }
            if (problem.field === "pathStart") {
                return qsTr("The path has to start in the plane of the area, and it is not moved for you. Move the start of the path onto the plane of the area.")
            }
            if (problem.field === "pathParallel") {
                return qsTr("At its start the path runs along the plane of the area, so there is nothing to sweep. Let the path leave the area at an angle.")
            }
            if (problem.field === "pathSelfCross") {
                return qsTr("Along this path the body would run into itself. Make the area smaller, or the bends wider or further apart.")
            }
            if (problem.field === "regionHole") {
                return step && step.type === "loft"
                    ? qsTr("An area with a hole cannot be blended yet. Choose areas without a hole.")
                    : qsTr("An area with a hole cannot be swept yet. Choose an area without a hole.")
            }
            if (step && step.type === "cookieCutter") {
                switch (problem.field) {
                case "region":
                case "sketch": return qsTr("The area of this cookie cutter is no longer in its sketch. Open the sketch and close the outline again, or make a new cutter from another area.")
                case "rim": return qsTr("The rim has to be wider than the blade, so that you can press on it. Use at least %1 mm.").arg(mm(problem.numbers.minValue))
                case "height": return qsTr("The cutter has to be taller than its rim, otherwise nothing cuts. Use at least %1 mm.").arg(mm(problem.numbers.minValue))
                }
            }
            if (problem.field === "region" && step && step.type === "loft") {
                return qsTr("A closed area of this blend is no longer in its sketch. Close the shape again, or switch to the areas of other sketches.")
            }
            if (problem.field === "loftSamePlane") {
                return qsTr("Two areas that follow each other lie in the same plane, so there is nothing between them. Move one sketch to another plane or switch it off.")
            }
            if (problem.field === "loftFailed") {
                return qsTr("The shapes cannot be joined cleanly; try shapes with the same number of corners.")
            }
            if (problem.field === "loftTooFew" || problem.field === "sections") {
                return qsTr("A blend needs at least two areas. Switch on another one.")
            }
            switch (step && step.type === "deform" ? problem.field : "") {
            case "axisMissing": return qsTr("The line this works along was removed from the sketch. Choose another line or an axis.")
            case "selfCut": return qsTr("With this value the surface would run through itself. Use a smaller one.")
            case "facetsSelfCut": return qsTr("With so few facets the surface would run through itself. Use more facets.")
            case "wavesTooHigh": return qsTr("The waves are higher than the body is thick. Make them lower.")
            case "twistTooFar": return qsTr("That is more than ten turns. Use fewer degrees for each mm.")
            case "bendTooFar": return qsTr("Bent this far, the inner side would fold over. At most %1° work here; a longer part to bend allows more.").arg(problem.numbers.largestAngle)
            }
            if (problem.field === "axisMissing") {
                return qsTr("The line this turn is about was removed from the sketch. Choose another line or an axis.")
            }
            if (problem.field === "axisOutOfPlane") {
                return qsTr("This axis stands across the sketch. Choose a line of the sketch or an axis that lies in it.")
            }
            if (problem.field === "axis") {
                return qsTr("The area lies on both sides of the axis. Put the area on one side of the axis, or choose another axis.")
            }
            if (problem.field === "datum") {
                return qsTr("The helper plane does not touch the body, so there is nothing to split. Change its distance in the panel so that it passes through the body, or choose another plane.")
            }
            if (problem.field === "position") {
                return step && step.type === "stretch"
                    ? qsTr("There is no place here without a rounding or a hole. Choose the place yourself: move the cutting plane to a flat stretch.")
                    : qsTr("The cutting plane does not touch the body. Move it into the body.")
            }
            if (problem.field === "face") {
                return qsTr("This face cannot be moved this way. Choose another face or another tool.")
            }
            if (problem.field === "neutral") {
                return qsTr("Choose a flat face or a helper plane as the neutral plane in the panel of this step.")
            }
            if (problem.field === "plane") {
                return qsTr("Sketches only go on flat faces. Choose a flat face or the ground plane.")
            }
            if (problem.field === "basePlane" || problem.field === "sketch") {
                return qsTr("The plane of this sketch cannot be used. Hide the step and draw a new sketch.")
            }
            if (problem.field === "edges") {
                return qsTr("A taken-over edge is no straight line, circle or arc seen from straight above any more, so the sketch cannot follow it exactly. Undo the change to the body, or open the sketch and let go of the link.")
            }
            if (step && (step.type === "fillet" || step.type === "chamfer")) {
                return qsTr("The edges cannot be %1 with this size. A smaller value usually works; so does choosing fewer edges.")
                    .arg(step.type === "fillet" ? qsTr("rounded") : qsTr("beveled"))
            }
            return qsTr("The shape cannot be built with these values. Try changing a value a little.")
        case "referenceNeedsHelp": {
            if (problem.field === "datum") {
                return qsTr("The helper plane this step lies on is gone or switched off. Switch it on again, undo its removal, or choose another plane in the panel of this step.")
            }
            if (problem.field === "place") {
                return qsTr("The surface is not where it was when you put this on it, so I cannot tell the place safely. Put it at the nearest place and check it, or undo the change.")
            }
            const what = problem.kind === "edge" ? qsTr("edge") : qsTr("face")
            switch (problem.reason) {
            case "split": return qsTr("The %1 was split into pieces, so I cannot tell which one you meant. Choose it again.").arg(what)
            case "consumed":
                return problem.step !== undefined
                    ? qsTr("This %1 does not exist any more after step %2. Choose another one.").arg(what).arg(problem.step)
                    : qsTr("An earlier step used up this %1. Choose another one.").arg(what)
            case "turned": return qsTr("This %1 has turned a lot. Choose it again to be sure.").arg(what)
            case "swapped": return qsTr("Two equal ones seem to have changed places. Choose the %1 you meant.").arg(what)
            default: return qsTr("I cannot find this %1 any more. Choose it again.").arg(what)
            }
        }
        case "combineNoOverlap":
            return qsTr("A cutter does not touch the body, so nothing is cut out. Move it onto the body.")
        case "kernelResultInvalid":
            if (step && (step.type === "fillet" || step.type === "chamfer")) {
                return step.type === "fillet"
                    ? qsTr("This rounding does not give a clean shape here, for example where edges meet at odd angles. Try a smaller radius, or choose fewer edges.")
                    : qsTr("This bevel does not give a clean shape here. Try a smaller distance, or choose fewer edges.")
            }
            if (step && step.type === "shell") {
                return qsTr("Hollowing gave no clean shape. Try a thinner wall or leave other faces open.")
            }
            if (step && ["pushFace", "offsetFaces", "tiltFace", "stretch"].indexOf(step.type) >= 0) {
                return qsTr("Moving the face gave no clean shape. Try a smaller value, or choose another face.")
            }
            if (step && step.type === "combine") {
                return qsTr("These bodies cannot be combined cleanly. Move one of them a little, or switch on “Make flush” in the panel of this step.")
            }
            return qsTr("The result is not a clean solid. Try changing a value a little.")
        case "combineEmpty":
            return qsTr("The bodies do not overlap, so nothing is left. Move them so that they touch.")
        case "importFileUnreadable":
            return qsTr("This file could not be read. Is it a STEP, IGES, SVG or DXF file or a picture that is not damaged?")
        case "importFileEmpty":
            return qsTr("This file has no solid body in it, only surfaces or lines. Fission359 can only use solid bodies.")
        case "pictureEmpty":
            return qsTr("Nothing is left of this relief: every place has the thickness 0. Raise “Thinnest”, or turn bright and dark round.")
        case "connectorsLeftOut":
        case "cutterNarrow":
        case "cutterBlunt":
        case "detailReduced":
        case "transitionUnsure":
            return stepHint(problem)
        case "inputFreeForm":
            return qsTr("This step needs exact edges and faces, and a free-form body has none. Use it on a body you made with shapes instead.")
        case "inputFailed":
        case "inputMissing":
            return qsTr("An earlier step has a problem.")
        case "parameterInvalid":
            return qsTr("%1 cannot be calculated.").arg(valueLabel(problem.field))
        case "unknownType":
            return qsTr("This kind of step is not known to this version of the program.")
        case "cancelled":
            return qsTr("The calculation was replaced by a newer change.")
        case "kernelFailed":
        case "namingContractViolated":
        default:
            return qsTr("This is a fault in the program, not yours. If you copy the details, you can report it.")
        }
    }
}
