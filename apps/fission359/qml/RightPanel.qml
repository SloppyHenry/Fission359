// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// Right side bar: properties of the selection ("Object") and the printer.
Rectangle {
    id: root

    signal collapseRequested

    property string stepTitle: ""
    // What is chosen: none | body (one body, or a step picked in the recipe) | bodies | part
    // (a face, an edge or a corner of one body). Each has its own set of sections.
    property string mode: "none"
    property string bodyName: ""
    /// The body is free-form (a mesh), and what that means (shown on its badge).
    property bool freeForm: false
    property string freeFormTip: ""
    property bool renamable: false
    property string partText: ""        // "Face of Box 1"
    // The body whose facts are shown (one body chosen), or "".
    property string factsBodyId: ""
    // What the weight is worked out with (kept while the program runs).
    property string material: "pla"
    property real filamentDiameter: 1.75
    property real density: 1.24
    property var facts: ({ valid: false })
    function refreshFacts() {
        facts = factsBodyId !== "" ? Measure.bodyFacts(factsBodyId) : ({ valid: false })
    }
    onFactsBodyIdChanged: refreshFacts()
    Connections {
        target: DocumentModel
        function onSceneReady() { root.refreshFacts() }
    }
    readonly property var weight: facts.valid ? Measure.weightOf(facts.volume, density, filamentDiameter)
                                              : ({ grams: 0, filamentMetres: 0 })
    function chooseMaterial(id) {
        material = id
        const all = Measure.materials()
        for (let i = 0; i < all.length; ++i) {
            if (all[i].id === id) {
                density = all[i].density
            }
        }
    }
    property int bodyCount: 0
    property bool canCombine: false
    signal nameCommitted(string name)
    signal combineRequested(string way)
    // The colour of the chosen bodies ("#rrggbb"; empty if they differ) and a new choice.
    property string bodyColor: ""
    signal colorChosen(string color)
    // One face chosen (AP-3.4a): its own colour ("" = the colour of the body).
    property bool faceChosen: false
    property string faceColor: ""
    signal faceColorChosen(string color)
    signal faceColorCleared
    // The values of one step: shown for one body and for a part of it.
    // A step with only switches counts as well (a loft has no number, only "straight edges").
    readonly property bool showsStep: tab === "object" && (mode === "body" || mode === "part")
                                      && (stepValues.length > 0 || isLoft)
    // "More": what is rarely changed stays folded away until asked for.
    property bool moreOpen: false
    property var stepValues: []        // [{ name, label, group, expression, value, kind, error }]
    property var stepTexts: []         // [{ name, value, kind }] kind: text | font
    property var fonts: []             // names of the fonts lettering can use
    property var fontStyles: []        // the styles the chosen font has: regular | bold | italic | boldItalic
    readonly property string currentStyle: {
        const entry = stepTexts.find(t => t.kind === "style")
        return entry ? entry.value : "regular"
    }
    readonly property bool isBold: currentStyle === "bold" || currentStyle === "boldItalic"
    readonly property bool isItalic: currentStyle === "italic" || currentStyle === "boldItalic"
    function styleWith(bold, italic) {
        return bold ? (italic ? "boldItalic" : "bold") : (italic ? "italic" : "regular")
    }
    signal valueCommitted(string name, string text)
    // "Save as named measure" at the field `name` of the step.
    signal saveMeasureRequested(string name, string suggestedName)
    // Dragging the name of a field changes its value as one step of the history.
    signal dragStarted(string name)
    signal dragFinished(bool accepted)
    signal textCommitted(string name, string text)
    // The cursor goes into the field of the value `name` (or the first value field when there is
    // none of that name), its text selected.
    function focusValue(name) {
        const wanted = "field_" + name
        let first = null
        const find = item => {
            for (const child of item.children) {
                if (child.objectName === wanted) {
                    return child
                }
                if (first === null && child.objectName.startsWith("field_") && child.focusAndSelect !== undefined) {
                    first = child
                }
                const found = find(child)
                if (found !== null) {
                    return found
                }
            }
            return null
        }
        const field = find(root) ?? first
        field?.focusAndSelect()
    }
    signal holeScrewChosen(string size, string kind)
    // A shell (AP-2.6c): the chosen faces get their own wall; "off" gives them the same wall again.
    signal wallFacesRequested(bool on)
    readonly property bool isShell: stepValues.some(v => v.name === "wallThickness")
    readonly property bool wallFacesOn: stepValues.some(v => v.name === "wallThickness" && v.group === "size")
    property bool facesChosenForWall: false
    // A drilled hole (AP-2.7c): the screw it is for, and what the hole is to take.
    readonly property bool isDrill: !isDeform && stepTexts.some(t => t.name === "kind")
    // A thread step (AP-2.7e): its size is chosen with buttons, like the size of a hole.
    readonly property var threadSizeText: stepTexts.find(t => t.name === "threadSize")
    readonly property bool isThread: threadSizeText !== undefined
    // A generator (AP-4.8): see `DocumentModel.generatorInfo` and GeneratorPanel.
    property var generator: ({ valid: false })
    readonly property bool isGenerator: generator.valid === true
    signal variantChosen(int index)
    signal surpriseRequested
    /// The generator that made the chosen part (a box and its lid are moved by steps of their own),
    /// or -1.
    property int generatorBehind: -1
    signal generatorStepRequested(int step)
    // Hole pattern and grip grooves (AP-4.7): chosen in a gallery, like in the group "Decorate".
    signal seedRolled
    readonly property var holePatternText: stepTexts.find(t => t.name === "pattern")
    readonly property bool isHolePattern: holePatternText !== undefined
    readonly property var cutThroughText: stepTexts.find(t => t.name === "cutThrough")
    readonly property var knurlText: stepTexts.find(t => t.name === "knurlStyle")
    readonly property bool isKnurl: knurlText !== undefined
    readonly property var textureText: stepTexts.find(t => t.name === "textureStyle")
    readonly property bool isTexture: textureText !== undefined
    // Lettering on a face (AP-4.4b).
    readonly property var alignText: stepTexts.find(t => t.name === "align")
    readonly property bool isLettering: alignText !== undefined
    // A logo instead of words (AP-4.4e): its file name.
    readonly property string logoFile: stepTexts.find(t => t.kind === "file")?.value ?? ""
    signal otherLogoRequested
    readonly property bool hasWords: isLettering && logoFile === ""
    readonly property var wordsText: hasWords ? stepTexts.find(t => t.kind === "text") : undefined
    property int wordsStep: -1 // the step they belong to
    signal wordsCommitted(int step, string text)
    readonly property bool isEngraved: isLettering && stepTexts.some(t => t.name === "mode" && t.value === "engrave")
    readonly property int patternSeed: {
        const entry = stepValues.find(v => v.name === "seed")
        return entry ? Math.max(0, Math.round(entry.value)) : 1
    }
    // A relief from a picture (AP-4.6): shape and "dark is thick" are chosen here, contrast and the
    // middle tones have a slider next to their number.
    signal reliefWordChosen(string name, string value)
    property string reliefHint: ""
    readonly property var reliefShapeText: stepTexts.find(t => t.name === "shape")
    readonly property bool isRelief: reliefShapeText !== undefined
    // On a face of a body it is raised or sunk in instead (AP-4.6d).
    readonly property var reliefSideText: stepTexts.find(t => t.name === "side")
    readonly property bool reliefOnFace: isRelief && reliefSideText !== undefined
    readonly property var reliefSides: [
        { word: "raised", label: qsTr("Raised") },
        { word: "engraved", label: qsTr("Sunk in") }
    ]
    readonly property var reliefShapes: [
        { word: "flat", label: qsTr("Flat") },
        { word: "curved", label: qsTr("Curved") },
        { word: "cylinder", label: qsTr("Cylinder") },
        { word: "sphere", label: qsTr("Dome") }
    ]
    // A deform step (AP-4.3): its axis (see DocumentModel.deformAxes) and, for a twist, whether the
    // angle is the whole one or for each millimetre.
    signal deformWordChosen(string name, string value)
    property var deformAxes: []
    property string deformAxis: ""
    readonly property var twistByText: stepTexts.find(t => t.name === "twistBy")
    readonly property bool isDeform: twistByText !== undefined
    readonly property bool isTwist: isDeform && stepTexts.some(t => t.name === "kind" && t.value === "twist")
    // Melting together (AP-4.2): the way is chosen here, the softness has a slider.
    readonly property var softnessValue: stepValues.find(v => v.group === "soft")
    readonly property bool isMelt: softnessValue !== undefined
    // Right after melting the slider is what comes next: it is scrolled into view (the facts of the
    // body above it fill a small window). They appear only once the body is calculated and push the
    // slider down again, so the panel follows until someone scrolls or takes the slider.
    property bool followsMelt: false
    function showMelt() {
        followsMelt = true
        meltScroll.restart()
    }
    Timer {
        id: meltScroll

        interval: 50 // the sections of the new step are laid out by then
        onTriggered: if (root.followsMelt && meltSection.visible)
            scroller.contentY = Math.max(0, Math.min(meltSection.y, scroller.contentHeight - scroller.height))
    }
    // A fit step (AP-3.3): the kind of fit is chosen with buttons.
    readonly property var fitKindText: stepTexts.find(t => t.name === "fitKind")
    readonly property bool isFit: fitKindText !== undefined
    readonly property var fitKinds: [
        { word: "loose", label: qsTr("Loose") },
        { word: "snap", label: qsTr("Snap fit") },
        { word: "press", label: qsTr("Press fit") },
        { word: "turn", label: qsTr("Turn fit") }
    ]
    // A split step (AP-3.7): how the parts are joined is chosen with buttons.
    readonly property var connectorText: stepTexts.find(t => t.name === "connector")
    readonly property bool isSplitConnector: connectorText !== undefined
    // The connectors left out one by one (numbers from 1).
    readonly property string withoutText: stepTexts.find(t => t.name === "without")?.value ?? ""
    readonly property var withoutNumbers: withoutText.split(",").map(t => parseInt(t.trim())).filter(n => !isNaN(n))
    function toggleConnector(number) {
        const list = withoutNumbers.filter(n => n !== number)
        if (list.length === withoutNumbers.length) { list.push(number) }
        list.sort((a, b) => a - b)
        textCommitted("without", list.join(", "))
    }
    readonly property var connectorKinds: [
        { word: "none", label: qsTr("No connector") },
        { word: "pegs", label: qsTr("Pegs") },
        { word: "dovetail", label: qsTr("Dovetail") },
        { word: "pinHoles", label: qsTr("Pin holes") }
    ]
    // A helper plane (AP-2.12d): how it is made is chosen with buttons. The middle plane is made
    // with a command that takes two faces, so it has no button of its own to turn into.
    readonly property var helperModeText: shownText !== undefined ? stepTexts.find(t => t.name === "mode") : undefined
    readonly property string helperKind: stepValues.some(v => v.name === "p1x") ? "plane"
        : stepValues.some(v => v.name === "ax") ? "axis" : "point"
    readonly property var helperModes: {
        if (helperKind === "axis") {
            return [
                { word: "twoPoints", label: qsTr("Two points") },
                { word: "round", label: qsTr("Round face") },
                { word: "faceNormal", label: qsTr("Across a face") }
            ]
        }
        if (helperKind === "point") {
            return [
                { word: "coordinates", label: qsTr("Typed place") },
                { word: "faceCentre", label: qsTr("Middle of a face") }
            ]
        }
        const modes = [
            { word: "offset", label: qsTr("Offset") },
            { word: "angle", label: qsTr("Angle") },
            { word: "threePoints", label: qsTr("Three points") },
            { word: "tangent", label: qsTr("Touching a round face") }
        ]
        if (helperModeText !== undefined && helperModeText.value === "midPlane") {
            modes.push({ word: "midPlane", label: qsTr("Between faces") })
        }
        return modes
    }
    // What the numbers of the step say: { size, kind }, size is "" when they match no table row.
    property var holeScrew: ({ size: "", kind: "plain" })
    readonly property string drillKind: holeScrew.kind
    readonly property string drillSize: holeScrew.size
    readonly property var drillSizes: ["M2", "M2.5", "M3", "M4", "M5", "M6", "M8", "M10", "M12"]
    signal modeCycleRequested()
    signal reachChosen(string reach)
    signal reachFaceChosen(int number)
    property var reachFaces: []        // [{ number, distance }] faces a pull may stop at
    property int reachFaceNumber: 0    // the face number a "toFace" pull stops at (0: unknown)
    readonly property string pullReach: {
        const entry = stepTexts.find(t => t.name === "extent")
        return entry !== undefined ? entry.value : "distance"
    }
    // A turn (AP-2.3d): the axes to choose from ([{ value, kind, name }], see
    // DocumentModel.revolveAxes) and the one that is chosen ("auto", "x", "line:L3" ...).
    signal revolveAxisChosen(string axis)
    property var revolveAxes: []
    // The helper planes a split or mirror can lie on (AP-2.12c): see `DocumentModel.datumChoices`.
    property var datumChoices: ({ current: -1, missing: false, planes: [] })
    readonly property bool datumInUse: datumChoices.current >= 0 || datumChoices.missing
    signal datumChosen(int number)
    // The neutral plane of a draft (AP-2.6b): "" (no draft), "values", "face" or "plane".
    property string neutralKind: ""
    property bool pickingNeutral: false
    signal neutralPickRequested()
    signal neutralReset()
    readonly property bool isRevolve: !isDeform && stepTexts.some(t => t.name === "axis")
    readonly property string revolveAxis: stepTexts.find(t => t.name === "axis")?.value ?? "auto"
    function revolveAxisLabel(entry) {
        if (entry.kind === "main") {
            return entry.name
        }
        if (entry.kind === "line") {
            return qsTr("Line %1").arg(entry.name)
        }
        return qsTr("Upright")
    }
    // A sweep (AP-2.3f): the paths to choose from (see DocumentModel.sweepPaths).
    signal sweepPathChosen(string sketch, string elements)
    property var sweepPaths: []        // [{ sketch, sketchNumber, elements, lines, closed, chosen }]
    property string noSweepPathText: ""
    readonly property bool isSweep: stepTexts.some(t => t.name === "pathElements")
    function sweepPathLabel(entry) {
        const words = qsTr("Sketch %1 – %n line(s)", "", entry.lines).arg(entry.sketchNumber)
        return entry.closed ? qsTr("%1, closed").arg(words) : words
    }
    // A loft (AP-2.3g): the areas to blend (see DocumentModel.loftProfiles).
    signal loftProfileToggled(string sketch, bool on)
    property var loftProfiles: []      // [{ sketch, sketchNumber, regionNumber, chosen }]
    readonly property bool isLoft: stepTexts.some(t => t.name === "sections")
    readonly property bool loftRuled: stepTexts.some(t => t.name === "ruled" && t.value === "true")
    function loftProfileLabel(entry) {
        return entry.regionNumber > 0
            ? qsTr("Sketch %1 – area %2").arg(entry.sketchNumber).arg(entry.regionNumber)
            : qsTr("Sketch %1 – area gone").arg(entry.sketchNumber)
    }
    // A cookie cutter (AP-4.5d): two switches, and what helps against cuts that are too narrow.
    signal cutterFixRequested(string way)
    readonly property var switchValues: stepValues.filter(v => v.group === "switch")
    readonly property bool isCutter: switchValues.some(v => v.name === "sharpen")
    property var cutterHint: null
    // The pull of a sketch area (AP-2.3): what it does with the body the sketch lies on.
    readonly property bool isPull: !isSweep && !isCutter && stepTexts.some(t => t.name === "region")
    readonly property string pullMode: {
        const entry = stepTexts.find(t => t.name === "mode")
        return entry !== undefined ? entry.value : "new"
    }
    // A button with a few words, as wide as they are.
    component WordButton: AbstractButton {
        id: wordButton

        height: 30
        implicitWidth: wordButtonLabel.implicitWidth + 24
        hoverEnabled: true
        Accessible.name: text

        contentItem: Txt {
            id: wordButtonLabel

            text: wordButton.text
            color: wordButton.checked ? Theme.accentFg : Theme.fg
            font.weight: Font.Medium
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideNone
        }
        background: Rectangle {
            radius: Theme.radius
            color: wordButton.checked ? Theme.accent : wordButton.hovered ? Theme.field2 : Theme.field
            border.width: 1
            border.color: wordButton.checked ? Theme.accent : Theme.line

            Focusring {
                visible: wordButton.visualFocus
            }
        }
    }

    // What a pull, a sweep or a loft does with the body (new, joined, cut): a click goes round.
    component ModeButton: AbstractButton {
        id: pullModeButton

        // An inline component sees nothing of the panel: the mode comes in, the click goes out.
        property string mode: "new"

        height: 30
        implicitWidth: pullModeLabel.implicitWidth + 24
        hoverEnabled: true
        Accessible.name: qsTr("What the pull does")
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Click to change: new body, joined to the body, or cut out of it.")

        contentItem: Txt {
            id: pullModeLabel

            text: pullModeButton.mode === "merge" ? qsTr("Joins the body")
                  : pullModeButton.mode === "subtract" ? qsTr("Cuts out of the body")
                  : qsTr("Makes a new body")
            color: Theme.fg
            font.weight: Font.Medium
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
        }

        background: Rectangle {
            radius: 6
            color: pullModeButton.hovered ? Theme.field : Theme.raise
            border.width: 1
            border.color: Theme.line2

            Focusring {
                visible: pullModeButton.visualFocus
            }
        }
    }
    function focusText() {
        (isLettering ? linesField : wordRepeater.itemAt(0))?.focusAndSelect()
    }
    readonly property var sizeValues: stepValues.filter(v => v.group === "size" && !v.advanced)
    readonly property var advancedSizeValues: stepValues.filter(v => v.group === "size" && v.advanced)
    readonly property var positionValues: stepValues.filter(v => v.group === "position")
    readonly property var rotationValues: stepValues.filter(v => v.group === "rotation")
    // "Go all the way through": a switch for a hole whose shape runs straight (a value 0 or 1).
    readonly property var throughValue: stepValues.find(v => v.group === "through")
    property bool isHole: false
    // A helper plane (AP-2.12c): the square drawn for it can be hidden.
    readonly property var shownText: stepTexts.find(t => t.name === "shown")
    // A split: the axis it cuts across (0 = x, 1 = y, 2 = z) and where.
    readonly property var axisValue: stepValues.find(v => v.group === "axis")
    readonly property var cutValues: stepValues.filter(v => v.group === "cut")
    signal axisChosen(int axis)
    // A mirror (AP-2.8c): the plane stands upright to one axis; one number says where.
    signal mirrorAxisChosen(int axis)
    readonly property bool isMirror: stepValues.some(v => v.name === "planeX")
    readonly property int mirrorAxis: {
        const n = [valueNamed("normalX").value, valueNamed("normalY").value, valueNamed("normalZ").value]
        let best = 0
        for (let i = 1; i < 3; ++i) {
            if (Math.abs(n[i]) > Math.abs(n[best])) { best = i }
        }
        return best
    }
    // A kaleidoscope of bodies (AP-4.9d): the axis and the switch "Mirrored".
    readonly property var mirroredText: stepTexts.find(t => t.name === "mirrored")
    readonly property bool isKaleidoscope: mirroredText !== undefined
    // A pattern (AP-2.8b): a row or a circle of copies, its way or axis, and the copies left out.
    signal patternDirectionChosen(bool circular, int axis, int sign)
    readonly property bool isPattern: stepTexts.some(t => t.name === "skip")
    readonly property string patternMode: stepTexts.find(t => t.name === "mode")?.value ?? "linear"
    readonly property bool patternCircular: patternMode === "circular"
    readonly property string skipText: stepTexts.find(t => t.name === "skip")?.value ?? ""
    readonly property int patternCount: Math.max(0, Math.round(valueNamed("count").value))
    readonly property var skippedIndexes: skipText.split(",").map(t => parseInt(t.trim())).filter(n => !isNaN(n))
    // The way of the row or the axis of the circle as "x+", "y-" ... (from the three numbers).
    function patternWay(prefix) {
        const parts = [valueNamed(prefix + (prefix === "dir" ? "X" : "x")).value,
                       valueNamed(prefix + (prefix === "dir" ? "Y" : "y")).value,
                       valueNamed(prefix + (prefix === "dir" ? "Z" : "z")).value]
        let best = 0
        for (let i = 1; i < 3; ++i) {
            if (Math.abs(parts[i]) > Math.abs(parts[best])) { best = i }
        }
        return "xyz"[best] + (parts[best] < 0 ? "-" : "+")
    }
    function skipWith(index, on) {
        const list = skippedIndexes.filter(n => n !== index)
        if (on) { list.push(index) }
        list.sort((a, b) => a - b)
        return list.join(", ")
    }
    // The fields stay when only their numbers change (a field being dragged or stepped with the
    // arrow keys must not be rebuilt under the hand): the repeaters get the names, which differ
    // only when the shape has other fields.
    function valueNamed(name) {
        return stepValues.find(v => v.name === name)
            ?? ({ name: name, label: "", kind: "length", axis: "", value: 0, expression: "", error: false })
    }
    readonly property string sizeKey: sizeValues.map(v => v.name).join("|")
    readonly property string advancedSizeKey: advancedSizeValues.map(v => v.name).join("|")
    readonly property var advancedSizeNames: advancedSizeKey === "" ? [] : advancedSizeKey.split("|")
    readonly property string positionKey: positionValues.map(v => v.name).join("|")
    readonly property string rotationKey: rotationValues.map(v => v.name).join("|")
    readonly property string cutKey: cutValues.map(v => v.name).join("|")
    readonly property var sizeNames: sizeKey === "" ? [] : sizeKey.split("|")
    readonly property var positionNames: positionKey === "" ? [] : positionKey.split("|")
    readonly property var rotationNames: rotationKey === "" ? [] : rotationKey.split("|")
    readonly property var cutNames: cutKey === "" ? [] : cutKey.split("|")
    // The switch "keep the tools" of a combine step.
    readonly property var keepToolsText: stepTexts.find(t => t.name === "keepTools")
    readonly property var fuzzyText: stepTexts.find(t => t.name === "fuzzy")
    readonly property bool subtracts: stepTexts.some(t => t.name === "mode" && t.value === "subtract")
    readonly property bool hasMore: advancedSizeValues.length > 0 || (isHole && throughValue !== undefined)
                                    || fuzzyText !== undefined
    property string tab: "object"      // object | printer
    property string printerName: ""
    property string bedText: ""
    property string nozzleText: ""
    property string printerId: ""
    property var printers: []          // [{ id, name, bedX, bedY, bedZ, nozzle }]
    signal tabRequested(string tab)
    signal printerChosen(string id)

    color: Theme.panel

    CombineCatalog {
        id: combineCatalog
    }
    clip: true

    Rectangle {
        anchors.left: parent.left
        width: 1
        height: parent.height
        color: Theme.line
    }

    Item {
        id: tabs

        width: parent.width
        height: 46

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 6
            height: parent.height
            spacing: 2

            Repeater {
                model: [
                    { value: "object", text: qsTr("Object") },
                    { value: "printer", text: qsTr("Printer") }
                ]

                delegate: AbstractButton {
                    id: tabButton

                    required property var modelData
                    readonly property bool selected: root.tab === modelData.value

                    height: 46
                    implicitWidth: label.implicitWidth + 20
                    hoverEnabled: true
                    Accessible.name: modelData.text
                    onClicked: root.tabRequested(modelData.value)

                    contentItem: Txt {
                        id: label

                        text: tabButton.modelData.text
                        color: tabButton.selected ? Theme.fg : Theme.fg3
                        font.weight: tabButton.selected ? Font.DemiBold : Font.Medium
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideNone
                    }

                    background: Rectangle {
                        color: "transparent"

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: tabButton.selected ? Theme.fg : "transparent"
                        }

                        Focusring {
                            visible: tabButton.visualFocus
                        }
                    }
                }
            }
        }

        IconBtn {
            objectName: "rightPanelCollapse"
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            iconName: "right"
            tip: qsTr("Fold the right column away (%1)").arg(Qt.platform.os === "osx" ? "⌥⌘P" : qsTr("Ctrl+Alt+P"))
            onClicked: root.collapseRequested()
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.line
        }
    }

    Flickable {
        id: scroller

        anchors.top: tabs.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentHeight: content.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        onMovementStarted: root.followsMelt = false

        Column {
            id: content

            width: parent.width

            // header: what is selected
            PanelHeader {
                visible: root.tab === "object" && root.mode === "none"
                iconName: "select"
                title: qsTr("Nothing selected")
                subtitle: qsTr("Click a body to change it.")
            }

            BodyHeader {
                visible: root.tab === "object" && (root.mode === "body" || root.mode === "part")
                name: root.renamable ? root.bodyName : root.stepTitle
                typeName: root.renamable ? root.stepTitle : ""
                freeForm: root.freeForm
                freeFormTip: root.freeFormTip
                renamable: root.renamable
                subtitle: root.mode === "part" ? root.partText : qsTr("Change a value or type a formula.")
                onRenamed: name => root.nameCommitted(name)
            }

            PanelHeader {
                visible: root.tab === "object" && root.mode === "bodies"
                iconName: "cube"
                title: qsTr("%n body(ies) selected", "", root.bodyCount)
                subtitle: qsTr("Changes here apply to all of them.")
            }

            Section {
                visible: root.tab === "object" && root.mode === "bodies" && root.canCombine
                heading: qsTr("Combine")

                Flow {
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: combineCatalog.ways.filter(way => way.needs === undefined)

                        delegate: ToolButton3D {
                            required property var modelData

                            text: modelData.label
                            width: (parent.width - 16) / 3
                            iconName: modelData.icon
                            onClicked: root.combineRequested(modelData.id)
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.generatorBehind >= 0
                heading: qsTr("Sizes")

                Btn {
                    objectName: "toGenerator"
                    iconName: "scale"
                    text: qsTr("Change the sizes")
                    onClicked: root.generatorStepRequested(root.generatorBehind)
                }
            }

            Section {
                visible: root.showsStep && root.isGenerator
                heading: qsTr("Suggestions")

                GeneratorPanel {
                    objectName: "generatorPanel"
                    width: parent.width
                    generator: root.generator
                    valueNamed: name => root.valueNamed(name)
                    onValueCommitted: (name, text) => root.valueCommitted(name, text)
                    onDragStarted: name => root.dragStarted(name)
                    onDragFinished: accepted => root.dragFinished(accepted)
                    onSaveMeasureRequested: (name, suggested) => root.saveMeasureRequested(name, suggested)
                    onVariantChosen: index => root.variantChosen(index)
                    onSurpriseRequested: root.surpriseRequested()
                }
            }

            Section {
                visible: root.tab === "object" && (root.mode === "bodies" || (root.mode === "body" && root.renamable))
                heading: qsTr("Colour")

                ColorField {
                    objectName: "bodyColor"
                    current: root.bodyColor
                    onChosen: color => root.colorChosen(color)
                }
            }

            Section {
                visible: root.tab === "object" && root.faceChosen
                heading: qsTr("Colour of this face")

                ColorField {
                    objectName: "faceColor"
                    current: root.faceColor !== "" ? root.faceColor : root.bodyColor
                    onChosen: color => root.faceColorChosen(color)
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.faceColor !== ""
                          ? qsTr("This face has a colour of its own. The slicer prints it with that filament.")
                          : qsTr("This face has the colour of the body.")
                    color: Theme.fg2
                }

                ToolButton3D {
                    objectName: "faceColorClear"
                    visible: root.faceColor !== ""
                    width: parent.width
                    text: qsTr("Like the body")
                    iconName: "undo"
                    tipTitle: qsTr("Like the body")
                    tipText: qsTr("Takes the colour of this face off again: it has the colour of the body.")
                    onClicked: root.faceColorCleared()
                }
            }

            Section {
                visible: root.tab === "object" && root.mode === "body" && root.facts.valid === true
                heading: qsTr("Facts")

                InfoRow {
                    label: qsTr("Volume")
                    value: Numbers.format(root.facts.volume / 1000.0, 2) + " cm³"
                }

                InfoRow {
                    label: qsTr("Surface")
                    value: Numbers.format(root.facts.area / 100.0, 2) + " cm²"
                }

                InfoRow {
                    label: qsTr("Size")
                    value: Numbers.format(root.facts.sizeX, 2) + " × " + Numbers.format(root.facts.sizeY, 2) + " × " + Numbers.format(root.facts.sizeZ, 2) + " mm"
                }

                Segmented {
                    accessibleName: qsTr("Material")
                    current: root.material
                    model: [{ value: "pla", text: "PLA" }, { value: "petg", text: "PETG" }, { value: "abs", text: "ABS" }, { value: "asa", text: "ASA" }, { value: "tpu", text: "TPU" }]
                    onActivated: value => root.chooseMaterial(value)
                }

                Segmented {
                    accessibleName: qsTr("Filament")
                    current: root.filamentDiameter
                    model: [{ value: 1.75, text: qsTr("1.75 mm") }, { value: 2.85, text: qsTr("2.85 mm") }]
                    onActivated: value => root.filamentDiameter = value
                }

                NumberField {
                    width: parent.width
                    label: qsTr("Density")
                    kind: "plain"
                    unit: "g/cm³"
                    decimals: 2
                    value: root.density
                    onTextCommitted: text => {
                        const typed = Numbers.evaluate(text, "plain")
                        if (!isNaN(typed) && typed > 0) {
                            root.density = typed
                        }
                    }
                }

                InfoRow {
                    label: qsTr("Weight")
                    value: qsTr("up to %1 g").arg(Numbers.format(root.weight.grams, 1))
                }

                InfoRow {
                    label: qsTr("Filament")
                    value: qsTr("up to %1 m").arg(Numbers.format(root.weight.filamentMetres, 2))
                }

                Txt {
                    width: parent.width
                    text: qsTr("The slicer uses less: infill and walls decide the real weight.")
                    color: Theme.fg3
                    font.pixelSize: Theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Section {
                visible: root.showsStep && (root.axisValue !== undefined || root.isMirror)
                         && root.datumChoices.planes.length > 0
                heading: qsTr("Plane")

                Segmented {
                    objectName: "datumChoice"
                    accessibleName: qsTr("Plane")
                    current: root.datumChoices.current
                    model: [{ value: -1, text: qsTr("Axis") }].concat(
                        root.datumChoices.planes.map(p => ({ value: p.value, text: qsTr("Helper plane %1").arg(p.position) })))
                    onActivated: value => root.datumChosen(value)
                }

                Txt {
                    visible: root.datumChoices.missing
                    width: parent.width
                    text: qsTr("The helper plane is gone. Choose another one or the axis.")
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Section {
                visible: root.showsStep && root.axisValue !== undefined && !root.datumInUse
                heading: qsTr("Cut")

                Segmented {
                    accessibleName: qsTr("Cut across")
                    current: root.axisValue !== undefined ? Math.round(root.axisValue.value) : 2
                    model: [{ value: 0, text: "X" }, { value: 1, text: "Y" }, { value: 2, text: "Z" }]
                    onActivated: value => root.axisChosen(value)
                }

                Repeater {
                    model: root.cutNames

                    delegate: NumberField {
                        id: cutField

                        required property string modelData
                        readonly property var entry: root.valueNamed(modelData)

                        objectName: "field_" + modelData
                        width: parent.width
                        label: entry.label
                        kind: entry.kind
                        unit: Numbers.unit
                        invalid: entry.error
                        onTextCommitted: text => root.valueCommitted(modelData, text)
                        saveName: entry.label
                        onSaveAsMeasureRequested: name => root.saveMeasureRequested(modelData, name)
                        draggable: true
                        onDragStarted: root.dragStarted(modelData)
                        onDragFinished: accepted => root.dragFinished(accepted)

                        Binding {
                            target: cutField
                            property: "value"
                            value: cutField.entry.value
                        }

                        Binding {
                            target: cutField
                            property: "expression"
                            value: cutField.entry.expression
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.isMirror && !root.datumInUse
                heading: qsTr("Mirror")

                Txt {
                    text: qsTr("The plane stands upright to")
                    color: Theme.fg2
                }

                Segmented {
                    objectName: "mirrorAxis"
                    accessibleName: qsTr("The plane stands upright to")
                    current: root.mirrorAxis
                    model: [{ value: 0, text: "X" }, { value: 1, text: "Y" }, { value: 2, text: "Z" }]
                    onActivated: value => root.mirrorAxisChosen(value)
                }
            }

            Section {
                visible: root.showsStep && root.isRevolve
                heading: qsTr("Turn")

                Txt {
                    text: qsTr("The area turns about")
                    color: Theme.fg2
                }

                Segmented {
                    objectName: "revolveAxisMain"
                    accessibleName: qsTr("The area turns about")
                    current: root.revolveAxis
                    model: root.revolveAxes.filter(e => e.kind !== "line")
                                .map(e => ({ value: e.value, text: root.revolveAxisLabel(e) }))
                    onActivated: value => root.revolveAxisChosen(value)
                }

                Segmented {
                    // The straight lines of the sketch (the first six; the chosen one always).
                    objectName: "revolveAxisLines"
                    visible: model.length > 0
                    accessibleName: qsTr("A line of the sketch")
                    current: root.revolveAxis
                    model: root.revolveAxes.filter(e => e.kind === "line")
                                .filter((e, i) => i < 6 || e.value === root.revolveAxis)
                                .map(e => ({ value: e.value, text: root.revolveAxisLabel(e) }))
                    onActivated: value => root.revolveAxisChosen(value)
                }
            }

            Section {
                visible: root.showsStep && root.isKaleidoscope
                heading: qsTr("Kaleidoscope")

                Txt {
                    text: qsTr("Turn about the axis")
                    color: Theme.fg2
                }

                Segmented {
                    objectName: "kaleidoscopeAxis"
                    accessibleName: qsTr("Turn about the axis")
                    current: root.patternWay("axisD")
                    model: [{ value: "x+", text: "X" }, { value: "y+", text: "Y" }, { value: "z+", text: "Z" }]
                    onActivated: value => root.patternDirectionChosen(true, "xyz".indexOf(value.charAt(0)), 1)
                }

                Toggle {
                    objectName: "kaleidoscopeMirrored"
                    text: qsTr("Mirrored")
                    checked: root.mirroredText !== undefined && root.mirroredText.value === "yes"
                    onToggled: root.textCommitted("mirrored", checked ? "yes" : "no")
                }
            }

            Section {
                visible: root.showsStep && root.isDeform && (root.deformAxis !== "" || root.reliefHint !== "")
                heading: qsTr("Deform")

                Txt {
                    objectName: "deformHint"
                    visible: text !== ""
                    width: parent.width
                    text: root.isDeform ? root.reliefHint : ""
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }

                Txt {
                    visible: root.deformAxis !== ""
                    text: qsTr("Along the axis")
                    color: Theme.fg2
                }

                Segmented {
                    objectName: "deformAxisMain"
                    visible: root.deformAxis !== ""
                    accessibleName: qsTr("Along the axis")
                    current: root.deformAxis
                    model: root.deformAxes.filter(e => e.kind === "main").map(e => ({ value: e.value, text: e.name }))
                    onActivated: value => root.deformWordChosen("axis", value)
                }

                Segmented {
                    // The straight lines of the sketches (the first six; the chosen one always).
                    objectName: "deformAxisLines"
                    visible: model.length > 0
                    accessibleName: qsTr("A line of a sketch")
                    current: root.deformAxis
                    model: root.deformAxes.filter(e => e.kind === "line")
                                .filter((e, i) => i < 6 || e.value === root.deformAxis)
                                .map(e => ({ value: e.value, text: qsTr("Line %1").arg(e.name) }))
                    onActivated: value => root.deformWordChosen("axis", value)
                }

                Segmented {
                    objectName: "twistBy"
                    visible: root.isTwist
                    accessibleName: qsTr("How the angle is meant")
                    current: root.isTwist ? root.twistByText.value : "total"
                    model: [{ value: "total", text: qsTr("Whole angle") }, { value: "perLength", text: qsTr("For each mm") }]
                    onActivated: value => root.deformWordChosen("twistBy", value)
                }
            }

            Section {
                id: meltSection

                visible: root.showsStep && root.isMelt
                onVisibleChanged: meltScroll.restart()
                onYChanged: meltScroll.restart()
                heading: qsTr("Melt together")

                Segmented {
                    objectName: "meltMode"
                    accessibleName: qsTr("What happens to the bodies")
                    current: root.isMelt ? (root.stepTexts.find(t => t.name === "mode")?.value ?? "union") : "union"
                    model: [{ value: "union", text: qsTr("Merge") }, { value: "subtract", text: qsTr("Subtract") }, { value: "intersect", text: qsTr("Overlap") }]
                    onActivated: value => root.textCommitted("mode", value)
                }

                NumberField {
                    id: softnessField

                    objectName: "field_softness"
                    width: parent.width
                    label: root.isMelt ? root.valueNamed("softness").label : ""
                    kind: "length"
                    unit: Numbers.unit
                    invalid: root.isMelt && root.softnessValue.error
                    onTextCommitted: text => root.valueCommitted("softness", text)
                    saveName: label
                    onSaveAsMeasureRequested: name => root.saveMeasureRequested("softness", name)
                    draggable: true
                    onDragStarted: root.dragStarted("softness")
                    onDragFinished: accepted => root.dragFinished(accepted)

                    Binding {
                        target: softnessField
                        property: "value"
                        value: root.isMelt ? root.softnessValue.value : 0
                    }

                    Binding {
                        target: softnessField
                        property: "expression"
                        value: root.isMelt ? root.softnessValue.expression : ""
                    }
                }

                SliderBar {
                    id: softnessSlider

                    objectName: "slider_softness"
                    width: parent.width
                    from: 0
                    to: 20
                    stepSize: 0.5
                    snapMode: Slider.SnapAlways
                    Accessible.name: softnessField.label
                    // One pull is one step to undo; the arrow keys change it at once.
                    onPressedChanged: {
                        root.followsMelt = false
                        pressed ? root.dragStarted("softness") : root.dragFinished(true)
                    }
                    onMoved: {
                        wanted = value
                        root.valueCommitted("softness", value.toFixed(1))
                    }

                    // Until the body is calculated the knob stays where it was put.
                    property real wanted: NaN

                    Connections {
                        target: DocumentModel
                        function onCalculatingChanged() {
                            if (!DocumentModel.calculating && !softnessSlider.pressed) {
                                softnessSlider.wanted = NaN
                            }
                        }
                    }

                    Binding {
                        target: softnessSlider
                        property: "value"
                        value: !isNaN(softnessSlider.wanted) ? softnessSlider.wanted
                                                             : root.isMelt ? root.softnessValue.value : 0
                        when: !softnessSlider.pressed
                        restoreMode: Binding.RestoreNone
                    }
                }

                Txt {
                    objectName: "meltHint"
                    width: parent.width
                    text: root.isMelt && root.reliefHint !== "" ? root.reliefHint
                        : qsTr("The bodies flow into each other this far from where they meet. 0 combines them sharply.")
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Section {
                objectName: "cutterSection"
                visible: root.showsStep && root.isCutter
                heading: qsTr("Cookie cutter")

                Txt {
                    objectName: "cutterHint"
                    visible: text !== ""
                    width: parent.width
                    text: root.isCutter ? root.reliefHint : ""
                    color: Theme.amber
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }

                Flow {
                    visible: root.isCutter && root.cutterHint !== null
                    width: parent.width
                    spacing: 8

                    WordButton {
                        objectName: "cutterLarger"
                        visible: root.cutterHint !== null && root.cutterHint.factor > 0
                        text: root.cutterHint !== null ? qsTr("Make it larger (× %1)").arg(Numbers.format(root.cutterHint.factor, 2)) : ""
                        onClicked: root.cutterFixRequested("larger")
                    }

                    WordButton {
                        objectName: "cutterThinner"
                        visible: root.cutterHint !== null && root.cutterHint.blade > 0
                        text: root.cutterHint !== null ? qsTr("Thinner blade (%1 mm)").arg(Numbers.format(root.cutterHint.blade, 2)) : ""
                        onClicked: root.cutterFixRequested("thinner")
                    }
                }

                Repeater {
                    model: root.isCutter ? root.switchValues : []

                    delegate: Toggle {
                        required property var modelData

                        objectName: "switch_" + modelData.name
                        text: modelData.label
                        checked: modelData.value >= 0.5
                        onToggled: root.valueCommitted(modelData.name, checked ? "1" : "0")
                    }
                }

                Txt {
                    width: parent.width
                    text: qsTr("The drawing is the size of the cookie. The rim lies on the bed, the blade points up: it prints without supports. The cookie comes out mirrored: mirror writing first.")
                    color: Theme.fg2
                    font.pixelSize: Theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Section {
                visible: root.showsStep && root.isPattern
                heading: qsTr("Pattern")

                Segmented {
                    objectName: "patternMode"
                    accessibleName: qsTr("Kind of pattern")
                    current: root.patternMode
                    model: [{ value: "linear", text: qsTr("Row") }, { value: "circular", text: qsTr("Circle") }, { value: "grid", text: qsTr("Grid") }]
                    onActivated: value => root.textCommitted("mode", value)
                }

                Txt {
                    text: root.patternCircular ? qsTr("Turn about the axis") : qsTr("Way of the row")
                    color: Theme.fg2
                }

                Segmented {
                    objectName: "patternWay"
                    accessibleName: root.patternCircular ? qsTr("Turn about the axis") : qsTr("Way of the row")
                    current: root.patternWay(root.patternCircular ? "axisD" : "dir")
                    model: root.patternCircular
                        ? [{ value: "x+", text: "X" }, { value: "y+", text: "Y" }, { value: "z+", text: "Z" }]
                        : [{ value: "x+", text: "X" }, { value: "y+", text: "Y" }, { value: "z+", text: "Z" },
                           { value: "x-", text: "-X" }, { value: "y-", text: "-Y" }, { value: "z-", text: "-Z" }]
                    onActivated: value => root.patternDirectionChosen(root.patternCircular, "xyz".indexOf(value.charAt(0)), value.charAt(1) === "-" ? -1 : 1)
                }
            }

            Section {
                visible: root.showsStep && root.isPattern && root.patternCount > 1
                heading: qsTr("Copies")

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Switch a copy off to leave it out. The first one is the body itself.")
                    color: Theme.fg2
                }

                Flow {
                    width: parent.width
                    spacing: 6
                    visible: root.patternCount <= 60

                    Repeater {
                        model: root.patternCount <= 60 ? root.patternCount : 0

                        delegate: AbstractButton {
                            id: copyButton

                            required property int modelData
                            readonly property int copyNumber: modelData
                            readonly property bool leftOut: root.skippedIndexes.indexOf(copyNumber) >= 0

                            objectName: "patternCopy" + copyNumber
                            width: 30
                            height: 28
                            checkable: true
                            checked: !leftOut
                            enabled: copyNumber > 0
                            hoverEnabled: true
                            Accessible.name: qsTr("Copy %1").arg(copyNumber + 1)
                            onClicked: root.textCommitted("skip", root.skipWith(copyNumber, !leftOut))

                            contentItem: Txt {
                                text: copyButton.copyNumber + 1
                                color: copyButton.checked ? Theme.fg : Theme.fg3
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: copyButton.checked ? Theme.accentSoft : Theme.raise
                                border.width: 1
                                border.color: copyButton.checked ? Theme.accentLine : Theme.line2
                                opacity: copyButton.enabled ? 1.0 : 0.6
                            }
                        }
                    }
                }

                WordField {
                    visible: root.patternCount > 60
                    width: parent.width
                    label: qsTr("Left out (numbers, with commas)")
                    value: root.skipText
                    onCommitted: text => root.textCommitted("skip", text)
                }
            }

            Section {
                visible: root.showsStep && root.isShell
                heading: qsTr("Wall of single faces")

                Row {
                    spacing: 6

                    Btn {
                        objectName: "wallFacesSet"
                        text: qsTr("Other wall on chosen faces")
                        enabled: root.facesChosenForWall
                        onClicked: root.wallFacesRequested(true)
                    }

                    Btn {
                        objectName: "wallFacesOff"
                        text: qsTr("Same wall everywhere")
                        visible: root.wallFacesOn
                        onClicked: root.wallFacesRequested(false)
                    }
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    text: qsTr("Choose faces of the hollow body in the view (Shift adds more), then press the button. The new number appears above; the others keep the wall thickness.")
                }
            }

            Section {
                visible: root.showsStep && root.shownText !== undefined
                heading: root.helperKind === "axis" ? qsTr("Helper axis")
                       : root.helperKind === "point" ? qsTr("Helper point") : qsTr("Helper plane")

                Flow {
                    width: parent.width
                    spacing: 6
                    visible: root.helperModeText !== undefined

                    Repeater {
                        model: root.helperModes

                        delegate: AbstractButton {
                            id: helperModeButton

                            required property var modelData

                            objectName: "helperMode" + modelData.word
                            height: 28
                            implicitWidth: helperModeLabel.implicitWidth + 14
                            checkable: true
                            checked: root.helperModeText !== undefined && root.helperModeText.value === modelData.word
                            hoverEnabled: true
                            Accessible.name: modelData.label
                            onClicked: root.textCommitted("mode", modelData.word)

                            contentItem: Txt {
                                id: helperModeLabel

                                text: helperModeButton.modelData.label
                                color: helperModeButton.checked ? Theme.fg : Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: helperModeButton.checked ? Theme.accentSoft : (helperModeButton.hovered ? Theme.field : Theme.raise)
                                border.width: 1
                                border.color: helperModeButton.checked ? Theme.accentLine : Theme.line2
                            }
                        }
                    }
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    visible: root.helperModeText !== undefined
                    text: root.helperModeText === undefined ? ""
                        : root.helperModeText.value === "angle" ? qsTr("Turned about the first axis of the plane it started from. Type the angle above.")
                        : root.helperModeText.value === "threePoints" ? qsTr("The plane through the three points. Type their places; they must not lie on one line.")
                        : root.helperModeText.value === "tangent" ? qsTr("Touches the round face; the angle says where round the axis, counted from the x direction of the model.")
                        : root.helperKind !== "plane" ? qsTr("A line or point to measure and build from; it is never printed or exported.")
                        : root.helperModeText.value === "midPlane" ? qsTr("Half way between two parallel faces. It follows the faces when the body changes.")
                        : qsTr("Moved along its normal. Drag the arrow or type the distance above.")
                }

                Toggle {
                    objectName: "helperPlaneShown"
                    text: root.helperKind === "axis" ? qsTr("Show the axis in the view") : root.helperKind === "point" ? qsTr("Show the point in the view") : qsTr("Show the plane in the view")
                    checked: root.shownText !== undefined && root.shownText.value === "yes"
                    onToggled: root.textCommitted("shown", checked ? "yes" : "no")
                }
            }

            Section {
                visible: root.showsStep && (root.isHolePattern || root.isKnurl || root.isTexture)
                heading: root.isTexture ? qsTr("Surface structure") : root.isKnurl ? qsTr("Grip grooves") : qsTr("Hole pattern")

                DecorCatalog {
                    id: decorCatalog
                }

                Flow {
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: root.isHolePattern ? decorCatalog.patterns : root.isKnurl ? decorCatalog.grooves
                             : root.isTexture ? decorCatalog.structures : []

                        delegate: DecorTile {
                            required property var modelData

                            objectName: "decorWay_" + modelData.word
                            width: Math.floor((parent.width - 6) / 2)
                            text: modelData.name
                            tipText: modelData.tip
                            path: decorCatalog.picture(modelData, root.patternSeed)
                            lines: root.isKnurl || root.isTexture
                            checked: modelData.word === (root.isKnurl ? root.knurlText.value
                                                       : root.isTexture ? root.textureText.value
                                                       : root.isHolePattern ? root.holePatternText.value : "")
                            onClicked: root.textCommitted(root.isKnurl ? "knurlStyle" : root.isTexture ? "textureStyle" : "pattern", modelData.word)
                        }
                    }
                }

                Btn {
                    objectName: "rollSeed"
                    visible: root.isHolePattern && root.holePatternText.value === "voronoi"
                             || root.isTexture && root.textureText.value !== "waves"
                    iconName: "dice"
                    text: qsTr("Arrange anew")
                    onClicked: root.seedRolled()
                }

                Segmented {
                    objectName: "cutThrough"
                    visible: root.isHolePattern
                    accessibleName: qsTr("How deep")
                    current: root.cutThroughText !== undefined ? root.cutThroughText.value : "wall"
                    model: [{ value: "wall", text: qsTr("Through the wall") }, { value: "depth", text: qsTr("To a depth") }]
                    onActivated: value => root.textCommitted("cutThrough", value)
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.fg2
                    text: root.isTexture ? qsTr("The structure only goes into the material, at most half as deep as the wall is thick. It stops at the edge of the face.")
                        : root.isKnurl ? qsTr("The grooves run from one end of the round face to the other. At most a third of the radius deep.")
                                       : qsTr("The bars between the holes and the border never get thinner than your printer can print.")
                }
            }

            Section {
                visible: root.showsStep && root.isThread
                heading: qsTr("Thread size")

                Flow {
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: root.drillSizes

                        delegate: AbstractButton {
                            id: threadButton

                            required property string modelData

                            objectName: "threadSize" + modelData
                            height: 28
                            implicitWidth: threadLabel.implicitWidth + 14
                            checkable: true
                            checked: root.isThread && root.threadSizeText.value === modelData
                            hoverEnabled: true
                            Accessible.name: modelData
                            onClicked: root.textCommitted("threadSize", modelData)

                            contentItem: Txt {
                                id: threadLabel

                                text: threadButton.modelData
                                color: threadButton.checked ? Theme.fg : Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: threadButton.checked ? Theme.accentSoft : (threadButton.hovered ? Theme.field : Theme.raise)
                                border.width: 1
                                border.color: threadButton.checked ? Theme.accentLine : Theme.line2
                            }
                        }
                    }
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    text: qsTr("A pin becomes a bolt, a hole a nut. The play makes the bolt thinner and the nut wider, so that printed parts screw together.")
                }
            }

            Section {
                visible: root.showsStep && root.isSplitConnector
                heading: qsTr("Join the parts")

                Flow {
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: root.connectorKinds

                        delegate: AbstractButton {
                            id: connectorButton

                            required property var modelData

                            objectName: "connector" + modelData.word
                            height: 28
                            implicitWidth: connectorLabel.implicitWidth + 14
                            checkable: true
                            checked: root.isSplitConnector && root.connectorText.value === modelData.word
                            hoverEnabled: true
                            Accessible.name: modelData.label
                            onClicked: root.textCommitted("connector", modelData.word)

                            contentItem: Txt {
                                id: connectorLabel

                                text: connectorButton.modelData.label
                                color: connectorButton.checked ? Theme.fg : Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: connectorButton.checked ? Theme.accentSoft : (connectorButton.hovered ? Theme.field : Theme.raise)
                                border.width: 1
                                border.color: connectorButton.checked ? Theme.accentLine : Theme.line2
                            }
                        }
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 6
                    visible: root.isSplitConnector && root.connectorText.value !== "none"

                    Repeater {
                        model: Math.max(0, Math.min(4, Math.round(root.valueNamed("pegCount").value)))

                        delegate: AbstractButton {
                            id: singleConnector

                            required property int index
                            readonly property bool leftOut: root.withoutNumbers.indexOf(index + 1) >= 0

                            objectName: "connectorOn" + (index + 1)
                            width: 30
                            height: 28
                            checkable: true
                            checked: !leftOut
                            hoverEnabled: true
                            Accessible.name: qsTr("Connector %1").arg(index + 1)
                            onClicked: root.toggleConnector(index + 1)

                            contentItem: Txt {
                                text: singleConnector.index + 1
                                color: singleConnector.leftOut ? Theme.fg3 : Theme.fg
                                font.strikeout: singleConnector.leftOut
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: singleConnector.leftOut ? Theme.raise : Theme.accentSoft
                                border.width: 1
                                border.color: singleConnector.leftOut ? Theme.line2 : Theme.accentLine
                            }
                        }
                    }
                }

                Txt {
                    objectName: "connectorHint"
                    visible: text !== ""
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.amber
                    text: root.isSplitConnector && root.connectorText.value !== "none" ? root.reliefHint : ""
                }

                Txt {
                    visible: root.isSplitConnector && root.connectorText.value !== "none"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    text: qsTr("Click a number here or on the cut in the view to leave that connector out.")
                }

                Flow {
                    width: parent.width
                    spacing: 6
                    visible: root.isSplitConnector && root.connectorText.value === "pinHoles"

                    Repeater {
                        model: [[6, 2], [8, 3], [10, 3]]

                        delegate: AbstractButton {
                            id: magnetButton

                            required property var modelData

                            objectName: "magnet" + modelData[0] + "x" + modelData[1]
                            height: 28
                            implicitWidth: magnetLabel.implicitWidth + 14
                            hoverEnabled: true
                            Accessible.name: magnetLabel.text
                            onClicked: {
                                root.valueCommitted("pegDiameter", String(modelData[0]));
                                // A magnet in each part: the holes together are twice as deep.
                                root.valueCommitted("pegLength", String(2 * modelData[1]));
                            }

                            contentItem: Txt {
                                id: magnetLabel

                                text: qsTr("Magnet %1 × %2 mm").arg(magnetButton.modelData[0]).arg(magnetButton.modelData[1])
                                color: Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: magnetButton.hovered ? Theme.field : Theme.raise
                                border.width: 1
                                border.color: Theme.line2
                            }
                        }
                    }
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    text: qsTr("Pegs grow out of the first part into the second, which gets holes with the play of your printer. Pin holes: both parts get a hole for a piece of filament or a magnet.")
                }
            }

            Section {
                visible: root.showsStep && root.isFit
                heading: qsTr("Kind of fit")

                Flow {
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: root.fitKinds

                        delegate: AbstractButton {
                            id: fitButton

                            required property var modelData

                            objectName: "fitKind" + modelData.word
                            height: 28
                            implicitWidth: fitLabel.implicitWidth + 14
                            checkable: true
                            checked: root.isFit && root.fitKindText.value === modelData.word
                            hoverEnabled: true
                            Accessible.name: modelData.label
                            onClicked: root.textCommitted("fitKind", modelData.word)

                            contentItem: Txt {
                                id: fitLabel

                                text: fitButton.modelData.label
                                color: fitButton.checked ? Theme.fg : Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: fitButton.checked ? Theme.accentSoft : (fitButton.hovered ? Theme.field : Theme.raise)
                                border.width: 1
                                border.color: fitButton.checked ? Theme.accentLine : Theme.line2
                            }
                        }
                    }
                }

                Txt {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.fg2
                    text: qsTr("The play is air on each side of the part that takes the other one. Loose: twice the play, a lid that slides. Snap fit: the play itself, holds and can be pulled out. Press fit: a little too narrow, holds by force. Turn fit: one and a half times, an axle that turns.")
                }
            }

            Section {
                visible: root.showsStep && root.isDrill
                heading: qsTr("What is the hole for?")

                Row {
                    spacing: 6

                    Repeater {
                        model: root.drillSizes

                        delegate: AbstractButton {
                            id: sizeButton

                            required property string modelData

                            objectName: "drillSize" + modelData
                            height: 28
                            implicitWidth: sizeLabel.implicitWidth + 14
                            checkable: true
                            checked: root.drillSize === modelData
                            hoverEnabled: true
                            Accessible.name: modelData
                            onClicked: {
                                root.holeScrewChosen(modelData, root.drillKind)
                            }

                            contentItem: Txt {
                                id: sizeLabel

                                text: sizeButton.modelData
                                color: sizeButton.checked ? Theme.fg : Theme.fg2
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                radius: 6
                                color: sizeButton.checked ? Theme.accentSoft : (sizeButton.hovered ? Theme.field : Theme.raise)
                                border.width: 1
                                border.color: sizeButton.checked ? Theme.accentLine : Theme.line2
                            }
                        }
                    }
                }

                Repeater {
                    model: [
                        { kind: "plain", label: qsTr("Screw goes through") },
                        { kind: "countersink", label: qsTr("Countersunk screw") },
                        { kind: "counterbore", label: qsTr("Screw with a cylinder head") },
                        { kind: "nutTrap", label: qsTr("Nut to put in") },
                        { kind: "tapDrill", label: qsTr("Screw cuts its own thread") }
                    ]

                    delegate: AbstractButton {
                        id: kindButton

                        required property var modelData

                        objectName: "drillKind_" + modelData.kind
                        width: parent.width
                        height: 30
                        checkable: true
                        checked: root.drillKind === modelData.kind
                        hoverEnabled: true
                        Accessible.name: modelData.label
                        onClicked: root.holeScrewChosen(root.drillSize, modelData.kind)

                        contentItem: Txt {
                            text: kindButton.modelData.label
                            color: kindButton.checked ? Theme.fg : Theme.fg2
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 8
                        }

                        background: Rectangle {
                            radius: 6
                            color: kindButton.checked ? Theme.accentSoft : (kindButton.hovered ? Theme.field : "transparent")
                            border.width: kindButton.checked ? 1 : 0
                            border.color: Theme.accentLine
                        }
                    }
                }
            }

            Txt {
                visible: root.showsStep && root.isDrill
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                text: qsTr("The hole is a little wider than the table size, so the screw fits after printing. The amount comes from your printer profile (hole correction) and is the value Correction of this step: 0 gives the exact table size.")
            }

            Section {
                visible: root.showsStep && root.isSweep
                heading: qsTr("Along Path")

                ModeButton {
                    objectName: "sweepModeButton"
                    mode: root.pullMode
                    onClicked: root.modeCycleRequested()
                }

                Txt {
                    text: qsTr("The path of the area")
                    color: Theme.fg2
                }

                Repeater {
                    model: root.sweepPaths

                    delegate: Toggle {
                        required property var modelData
                        required property int index

                        objectName: "sweepPath" + index
                        text: root.sweepPathLabel(modelData)
                        checked: modelData.chosen
                        // A click on the chosen path leaves it chosen.
                        onClicked: {
                            checked = Qt.binding(() => modelData.chosen)
                            root.sweepPathChosen(modelData.sketch, modelData.elements)
                        }
                    }
                }

                Txt {
                    objectName: "sweepNoPath"
                    visible: root.sweepPaths.length === 0
                    width: parent.width
                    text: root.noSweepPathText
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }

            Section {
                visible: root.showsStep && root.isLoft
                heading: qsTr("Blend Between")

                ModeButton {
                    objectName: "loftModeButton"
                    mode: root.pullMode
                    onClicked: root.modeCycleRequested()
                }

                Txt {
                    text: qsTr("The areas to blend")
                    color: Theme.fg2
                }

                Repeater {
                    model: root.loftProfiles

                    delegate: Toggle {
                        required property var modelData
                        required property int index

                        objectName: "loftProfile" + index
                        text: root.loftProfileLabel(modelData)
                        checked: modelData.chosen
                        // The switch shows what the step says, also when the change is refused.
                        onClicked: {
                            const wanted = checked
                            checked = Qt.binding(() => modelData.chosen)
                            root.loftProfileToggled(modelData.sketch, wanted)
                        }
                    }
                }

                Toggle {
                    objectName: "loftRuled"
                    text: qsTr("Straight edges")
                    checked: root.loftRuled
                    onClicked: {
                        const wanted = checked
                        checked = Qt.binding(() => root.loftRuled)
                        root.textCommitted("ruled", wanted ? "true" : "false")
                    }
                }
            }

            Section {
                visible: root.showsStep && root.isPull
                heading: qsTr("Pull")

                ModeButton {
                    objectName: "pullModeButton"
                    mode: root.pullMode
                    onClicked: root.modeCycleRequested()
                }

                Repeater {
                    model: root.pullMode !== "new" ? root.reachFaces : []

                    delegate: Toggle {
                        required property var modelData

                        text: {
                            const words = qsTr("Up to the face %1 mm away").arg(Numbers.formatLength(Math.abs(modelData.distance), 2))
                            return Numbers.unit === "in" ? words.replace(/(\d) mm\b/g, "$1 in") : words
                        }
                        checked: root.pullReach === "toFace" && root.reachFaceNumber === modelData.number
                        onToggled: checked ? root.reachFaceChosen(modelData.number) : root.reachChosen("distance")
                    }
                }

                Toggle {
                    visible: root.pullMode !== "new"
                    text: qsTr("All the way through the body")
                    checked: root.pullReach === "throughAll"
                    onToggled: root.reachChosen(checked ? "throughAll" : "distance")
                }
            }

            Section {
                visible: root.showsStep && root.stepTexts.some(t => t.kind === "text" || t.kind === "font" || t.kind === "style")
                heading: root.logoFile !== "" ? qsTr("Logo") : qsTr("Text")

                Segmented {
                    objectName: "textMode"
                    visible: root.isLettering
                    accessibleName: qsTr("Raised or cut in")
                    current: root.isEngraved ? "engrave" : "emboss"
                    model: [{ value: "emboss", text: qsTr("Embossed") }, { value: "engrave", text: qsTr("Engraved") }]
                    onActivated: value => root.textCommitted("mode", value)
                }

                Repeater {
                    id: wordRepeater

                    model: root.isLettering ? [] : root.stepTexts.filter(t => t.kind === "text")

                    delegate: WordField {
                        required property var modelData

                        width: parent.width
                        label: qsTr("Words")
                        value: modelData.value
                        onCommitted: text => root.textCommitted(modelData.name, text)
                    }
                }

                Txt {
                    visible: root.logoFile !== ""
                    width: parent.width
                    elide: Text.ElideMiddle
                    color: Theme.fg2
                    text: root.logoFile
                }

                WordButton {
                    objectName: "otherLogo"
                    visible: root.logoFile !== ""
                    text: qsTr("Other file…")
                    onClicked: root.otherLogoRequested()
                }

                // Not in a Repeater: that would make a new field with every change of a value and
                // lose what is being typed.
                LinesField {
                    id: linesField

                    visible: root.wordsText !== undefined
                    width: parent.width
                    label: qsTr("Words")
                    step: root.wordsStep
                    value: root.wordsText !== undefined ? root.wordsText.value : ""
                    onCommitted: (step, text) => root.wordsCommitted(step, text)
                }

                Txt {
                    visible: root.hasWords
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.fg3
                    font.pixelSize: Theme.fontSizeSmall
                    text: qsTr("Enter starts a new line; click beside the field when you are done.")
                }

                Repeater {
                    model: root.logoFile !== "" ? [] : root.stepTexts.filter(t => t.kind === "font")

                    delegate: FontField {
                        required property var modelData

                        width: parent.width
                        label: qsTr("Font")
                        value: modelData.value
                        fonts: root.fonts
                        onChosen: name => root.textCommitted(modelData.name, name)
                    }
                }

                // Bold and italic: a button is available when the font has the style that
                // pressing it would give.
                Row {
                    visible: root.logoFile === "" && root.stepTexts.some(t => t.kind === "style")
                    spacing: 8

                    StyleButton {
                        letter: "B"
                        bold: true
                        tip: qsTr("Bold")
                        checked: root.isBold
                        enabled: root.fontStyles.indexOf(root.styleWith(!root.isBold, root.isItalic)) >= 0
                        onClicked: root.textCommitted("style", root.styleWith(!root.isBold, root.isItalic))
                    }

                    StyleButton {
                        letter: "I"
                        italic: true
                        tip: qsTr("Italic")
                        checked: root.isItalic
                        enabled: root.fontStyles.indexOf(root.styleWith(root.isBold, !root.isItalic)) >= 0
                        onClicked: root.textCommitted("style", root.styleWith(root.isBold, !root.isItalic))
                    }
                }

                Segmented {
                    objectName: "textAlign"
                    visible: root.hasWords
                    accessibleName: qsTr("Alignment of the lines")
                    current: root.isLettering ? root.alignText.value : "centre"
                    model: [{ value: "left", text: qsTr("Left") }, { value: "centre", text: qsTr("Centred") }, { value: "right", text: qsTr("Right") }]
                    onActivated: value => root.textCommitted("align", value)
                }
            }

            Section {
                visible: root.showsStep && root.neutralKind !== ""
                heading: qsTr("Neutral plane")

                Txt {
                    width: parent.width
                    text: root.datumChoices.missing ? qsTr("The helper plane is gone. Choose a face or another helper plane.")
                          : root.neutralKind === "face" ? qsTr("A face of the body: the faces tilt about it.")
                          : root.neutralKind === "plane" ? qsTr("A helper plane: the faces tilt about it.")
                          : qsTr("The bottom of the body: the faces tilt about it.")
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }

                Flow {
                    width: parent.width
                    spacing: 8

                    WordButton {
                        objectName: "neutralPick"
                        text: qsTr("Choose in the view")
                        checked: root.pickingNeutral
                        onClicked: root.neutralPickRequested()
                    }

                    WordButton {
                        objectName: "neutralReset"
                        visible: root.neutralKind !== "values"
                        text: qsTr("Back to the bottom")
                        onClicked: root.neutralReset()
                    }
                }
            }

            Section {
                visible: root.showsStep && root.isRelief
                heading: qsTr("Picture")

                Txt {
                    objectName: "reliefHint"
                    visible: text !== ""
                    width: parent.width
                    text: root.reliefHint
                    color: Theme.fg2
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }

                Flow {
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: root.reliefOnFace ? root.reliefSides : root.isRelief ? root.reliefShapes : []

                        delegate: WordButton {
                            required property var modelData

                            objectName: (root.reliefOnFace ? "reliefSide_" : "reliefShape_") + modelData.word
                            text: modelData.label
                            checked: root.isRelief && modelData.word
                                     === (root.reliefOnFace ? root.reliefSideText.value : root.reliefShapeText.value)
                            onClicked: root.reliefWordChosen(root.reliefOnFace ? "side" : "shape", modelData.word)
                        }
                    }
                }

                Toggle {
                    objectName: "reliefInvert"
                    text: qsTr("Dark is thick")
                    checked: root.stepTexts.some(t => t.name === "invert" && t.value === "true")
                    onToggled: root.reliefWordChosen("invert", checked ? "true" : "false")
                }

                Repeater {
                    model: root.isRelief ? ["contrast", "gamma"] : []

                    delegate: Column {
                        id: tone

                        required property string modelData
                        readonly property var entry: root.valueNamed(modelData)

                        width: parent.width
                        spacing: 2

                        NumberField {
                            id: toneField

                            objectName: "field_" + tone.modelData
                            width: parent.width
                            label: tone.entry.label
                            kind: "plain"
                            unit: ""
                            invalid: tone.entry.error
                            onTextCommitted: text => root.valueCommitted(tone.modelData, text)
                            saveName: tone.entry.label
                            onSaveAsMeasureRequested: name => root.saveMeasureRequested(tone.modelData, name)

                            Binding {
                                target: toneField
                                property: "value"
                                value: tone.entry.value
                            }

                            Binding {
                                target: toneField
                                property: "expression"
                                value: tone.entry.expression
                            }
                        }

                        SliderBar {
                            id: toneSlider

                            objectName: "slider_" + tone.modelData
                            width: parent.width
                            from: 0.2
                            to: 3
                            stepSize: 0.1
                            snapMode: Slider.SnapAlways
                            Accessible.name: tone.entry.label
                            // One pull is one step to undo; the arrow keys change it at once.
                            onPressedChanged: pressed ? root.dragStarted(tone.modelData) : root.dragFinished(true)
                            onMoved: {
                                wanted = value
                                root.valueCommitted(tone.modelData, value.toFixed(1))
                            }

                            // Until the relief is calculated the knob stays where it was put.
                            property real wanted: NaN

                            Connections {
                                target: DocumentModel
                                function onCalculatingChanged() {
                                    if (!DocumentModel.calculating && !toneSlider.pressed) {
                                        toneSlider.wanted = NaN
                                    }
                                }
                            }

                            Binding {
                                target: toneSlider
                                property: "value"
                                value: isNaN(toneSlider.wanted) ? tone.entry.value : toneSlider.wanted
                                when: !toneSlider.pressed
                                restoreMode: Binding.RestoreNone
                            }
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && !root.isGenerator && root.sizeValues.length > 0
                heading: qsTr("Size")

                Repeater {
                    model: root.isGenerator ? [] : root.sizeNames

                    delegate: NumberField {
                        id: sizeField

                        required property string modelData
                        readonly property var entry: root.valueNamed(modelData)

                        objectName: "field_" + modelData
                        width: parent.width
                        label: entry.label
                        kind: entry.kind
                        unit: entry.kind === "angle" ? "°"
                                           : entry.kind === "plain" ? "" : Numbers.unit
                        invalid: entry.error
                        onTextCommitted: text => root.valueCommitted(modelData, text)
                        saveName: entry.label
                        onSaveAsMeasureRequested: name => root.saveMeasureRequested(modelData, name)
                        draggable: true
                        onDragStarted: root.dragStarted(modelData)
                        onDragFinished: accepted => root.dragFinished(accepted)

                        Binding {
                            target: sizeField
                            property: "value"
                            value: sizeField.entry.value
                        }

                        Binding {
                            target: sizeField
                            property: "expression"
                            value: sizeField.entry.expression
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.positionValues.length > 0
                heading: qsTr("Position")

                Row {
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: root.positionNames

                        delegate: NumberField {
                            id: positionField

                            required property string modelData
                            readonly property var entry: root.valueNamed(modelData)

                            objectName: "field_" + modelData
                            width: (parent.width - 16) / 3
                            axis: entry.axis
                            kind: entry.kind
                            unit: ""
                            invalid: entry.error
                            onTextCommitted: text => root.valueCommitted(modelData, text)
                        saveName: entry.label
                        onSaveAsMeasureRequested: name => root.saveMeasureRequested(modelData, name)
                            draggable: true
                            onDragStarted: root.dragStarted(modelData)
                            onDragFinished: accepted => root.dragFinished(accepted)

                            Binding {
                                target: positionField
                                property: "value"
                                value: positionField.entry.value
                            }

                            Binding {
                                target: positionField
                                property: "expression"
                                value: positionField.entry.expression
                            }
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.rotationValues.length > 0
                heading: qsTr("Rotation")

                Row {
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: root.rotationNames

                        delegate: NumberField {
                            id: rotationField

                            required property string modelData
                            readonly property var entry: root.valueNamed(modelData)

                            objectName: "field_" + modelData
                            width: (parent.width - 16) / 3
                            axis: entry.axis
                            kind: entry.kind
                            unit: "°"
                            invalid: entry.error
                            onTextCommitted: text => root.valueCommitted(modelData, text)
                        saveName: entry.label
                        onSaveAsMeasureRequested: name => root.saveMeasureRequested(modelData, name)
                            draggable: true
                            onDragStarted: root.dragStarted(modelData)
                            onDragFinished: accepted => root.dragFinished(accepted)

                            Binding {
                                target: rotationField
                                property: "value"
                                value: rotationField.entry.value
                            }

                            Binding {
                                target: rotationField
                                property: "expression"
                                value: rotationField.entry.expression
                            }
                        }
                    }
                }
            }

            // "▸ More": the rarely changed values of the step, folded away.
            Item {
                visible: root.showsStep && root.hasMore
                width: parent.width
                height: 40

                AbstractButton {
                    id: moreButton

                    objectName: "moreButton"
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: 30
                    implicitWidth: moreLabel.implicitWidth + 12
                    hoverEnabled: true
                    Accessible.name: qsTr("More")
                    Accessible.checkable: true
                    Accessible.checked: root.moreOpen
                    onClicked: root.moreOpen = !root.moreOpen

                    contentItem: Txt {
                        id: moreLabel

                        text: (root.moreOpen ? "▾ " : "▸ ") + qsTr("More")
                        color: moreButton.hovered ? Theme.fg : Theme.fg3
                        font.weight: Font.Medium
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: Rectangle {
                        radius: 6
                        color: moreButton.hovered ? Theme.field : "transparent"

                        Focusring {
                            visible: moreButton.visualFocus
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.moreOpen && root.advancedSizeValues.length > 0

                Repeater {
                    model: root.advancedSizeNames

                    delegate: NumberField {
                        id: advancedField

                        required property string modelData
                        readonly property var entry: root.valueNamed(modelData)

                        objectName: "field_" + modelData
                        width: parent.width
                        label: entry.label
                        kind: entry.kind
                        unit: entry.kind === "angle" ? "°"
                                           : entry.kind === "plain" ? "" : Numbers.unit
                        invalid: entry.error
                        onTextCommitted: text => root.valueCommitted(modelData, text)
                        saveName: entry.label
                        onSaveAsMeasureRequested: name => root.saveMeasureRequested(modelData, name)
                        draggable: true
                        onDragStarted: root.dragStarted(modelData)
                        onDragFinished: accepted => root.dragFinished(accepted)

                        Binding {
                            target: advancedField
                            property: "value"
                            value: advancedField.entry.value
                        }

                        Binding {
                            target: advancedField
                            property: "expression"
                            value: advancedField.entry.expression
                        }
                    }
                }
            }

            Section {
                visible: root.showsStep && root.moreOpen && root.isHole && root.throughValue !== undefined
                heading: qsTr("Hole")

                Toggle {
                    text: qsTr("Goes all the way through")
                    checked: root.throughValue !== undefined && root.throughValue.value >= 0.5
                    onToggled: root.valueCommitted("through", checked ? "1" : "0")
                }
            }

            Section {
                visible: root.showsStep && root.moreOpen && root.fuzzyText !== undefined
                heading: qsTr("Combining")

                Toggle {
                    visible: root.subtracts
                    text: qsTr("Keep the tools as bodies")
                    checked: root.keepToolsText !== undefined && root.keepToolsText.value === "yes"
                    onToggled: root.textCommitted("keepTools", checked ? "yes" : "no")
                }

                // The way out when faces lie almost on each other and the result is not clean.
                Toggle {
                    text: qsTr("Make flush (closes gaps under 0.001 mm)")
                    checked: root.fuzzyText !== undefined && root.fuzzyText.value === "yes"
                    onToggled: root.textCommitted("fuzzy", checked ? "yes" : "no")
                }
            }

            Section {
                visible: root.tab === "object" && root.mode === "none"

                Txt {
                    width: parent.width
                    text: qsTr("Get new shapes from “Shapes” in the tool bar on the left – or press %1 and describe what you want to build.")
                          .arg(Qt.platform.os === "osx" ? "⌘K" : qsTr("Ctrl+K"))
                    color: Theme.fg4
                    font.pixelSize: Theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    lineHeight: 1.25
                }
            }

            PanelHeader {
                visible: root.tab === "printer"
                iconName: "printer"
                title: root.printerName
                subtitle: qsTr("Printer profile")
            }

            Section {
                visible: root.tab === "printer"

                InfoRow {
                    label: qsTr("Print bed")
                    value: root.bedText
                    mono: true
                }

                InfoRow {
                    label: qsTr("Nozzle")
                    value: root.nozzleText
                    mono: true
                }
            }

            Section {
                visible: root.tab === "printer"
                heading: qsTr("Choose printer")

                Column {
                    width: parent.width
                    spacing: 2

                    Repeater {
                        model: root.printers

                        delegate: AbstractButton {
                            id: printerRow

                            required property var modelData
                            readonly property bool selected: root.printerId === modelData.id
                            readonly property string title: modelData.name !== "" ? modelData.name : qsTr("My printer")

                            width: parent.width
                            height: 34
                            hoverEnabled: true
                            Accessible.name: title + ", " + qsTr("%1 × %2 mm").arg(modelData.bedX).arg(modelData.bedY)
                            Accessible.checkable: true
                            Accessible.checked: selected
                            onClicked: root.printerChosen(modelData.id)

                            background: Rectangle {
                                radius: 8
                                color: printerRow.selected ? Theme.accentSoft : (printerRow.hovered ? Theme.field : "transparent")
                            }

                            contentItem: Item {
                                Txt {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: printerRow.title
                                    color: printerRow.selected ? Theme.accentText : Theme.fg
                                }

                                Txt {
                                    anchors.right: parent.right
                                    anchors.rightMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: qsTr("%1 × %2").arg(printerRow.modelData.bedX).arg(printerRow.modelData.bedY)
                                    color: Theme.fg4
                                    mono: true
                                    font.pixelSize: Theme.fontSizeSmall
                                }
                            }
                        }
                    }
                }
            }

            Section {
                visible: root.tab === "printer"
                heading: qsTr("Own printer")

                Column {
                    width: parent.width
                    spacing: 8

                    Txt {
                        visible: !DocumentModel.printerIsOwn
                        width: parent.width
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: Theme.fontSizeSmall
                        text: qsTr("Your printer is not in the list? Make your own from the chosen one and type its numbers.")
                    }

                    Btn {
                        objectName: "createOwnPrinter"
                        text: qsTr("Create own printer")
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Makes a copy of the chosen printer that you can change.")
                        onClicked: {
                            const id = DocumentModel.createOwnPrinter(qsTr("My printer"))
                            if (id !== "") {
                                root.printerChosen(id)
                            }
                        }
                    }

                    Repeater {
                        model: DocumentModel.printerIsOwn ? [
                            { field: "bedX", label: qsTr("Width"), value: DocumentModel.bedX },
                            { field: "bedY", label: qsTr("Depth"), value: DocumentModel.bedY },
                            { field: "bedZ", label: qsTr("Height"), value: DocumentModel.bedZ },
                            { field: "nozzle", label: qsTr("Nozzle"), value: DocumentModel.nozzle }
                        ] : []

                        delegate: NumberField {
                            required property var modelData

                            objectName: "printerField_" + modelData.field
                            width: parent.width
                            label: modelData.label
                            value: modelData.value
                            onTextCommitted: text => {
                                const typed = Numbers.evaluate(text, "length")
                                if (!isNaN(typed)) {
                                    DocumentModel.setPrinterNumber(DocumentModel.printerId, modelData.field, typed)
                                }
                            }
                        }
                    }

                    Row {
                        visible: DocumentModel.printerIsOwn
                        spacing: 8

                        Btn {
                            objectName: "duplicatePrinter"
                            text: qsTr("Duplicate")
                            onClicked: DocumentModel.duplicatePrinter(DocumentModel.printerId, qsTr("My printer"))
                        }

                        Btn {
                            objectName: "removePrinter"
                            text: qsTr("Delete")
                            onClicked: {
                                DocumentModel.removePrinter(DocumentModel.printerId)
                                Preferences.printerId = DocumentModel.printerId
                            }
                        }
                    }
                }
            }

            Section {
                visible: root.tab === "printer"
                heading: qsTr("Filaments")
                aside: qsTr("%n colour(s)", "", 4)

                Row {
                    spacing: 8

                    Repeater {
                        model: [
                            { name: qsTr("White"), color: "#ECE8E1" },
                            { name: qsTr("Red"), color: "#D93F36" },
                            { name: qsTr("Blue"), color: "#3F83D6" },
                            { name: qsTr("Yellow"), color: "#F2B93A" }
                        ]

                        delegate: Rectangle {
                            required property var modelData

                            width: 40
                            height: 40
                            radius: 8
                            color: modelData.color
                            border.width: 1
                            border.color: Theme.edge
                            Accessible.name: modelData.name + " (PLA)"
                            Accessible.role: Accessible.StaticText
                        }
                    }
                }
            }
        }
    }
}
