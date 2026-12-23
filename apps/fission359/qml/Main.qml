// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtCore
import Fission359.Ui
import Fission359.View

Window {
    id: root

    readonly property bool isMac: Qt.platform.os === "osx"
    readonly property string primaryKey: isMac ? "⌘" : qsTr("Ctrl+")
    readonly property string documentName: Files.fileName !== "" ? Files.fileName : qsTr("Untitled")
    property string tool: "move"
    // The sketch mode (AP-2.1b): "idle", "picking" (waiting for the click on a plane) or "active".
    readonly property string sketchState: Sketch.picking ? "picking" : Sketch.active ? "active" : "idle"
    // The drawing tool of the sketch mode (AP-2.1c1): "" or line | rectangle | circle | point | arc | slot | polygon | spline.
    readonly property string sketchToolName: Sketch.active ? Sketch.tool : ""
    // "Lay on face": the next click on a face puts the chosen body on it (Esc leaves it).
    property bool seating: false
    // The tool "Hollow out" (AP-2.6b): clicks on faces choose what the hollow body leaves open
    // (Esc leaves it). `shellTarget` is the body of the hollowing step worked on, "" before one.
    property bool shelling: false
    property string shellTarget: ""
    // True while the step worked on is there: Undo may have taken it away.
    readonly property bool shellStarted: shellTarget !== ""
                                         && Selection.items.some(item => item.body === shellTarget)
    // Whatever else wants the clicks ends the tool.
    onToolChanged: if (tool !== "size") shelling = false
    onSeatingChanged: if (seating) shelling = false
    readonly property bool sketchEngaged: Sketch.engaged
    onSketchEngagedChanged: if (sketchEngaged) { shelling = false; neutralStep = -1; pickingSide = false }
    // Choosing the neutral plane of the draft step `neutralStep` in the view (AP-2.6b): the next
    // click on a flat face or a helper plane (Esc leaves it). -1: not choosing.
    property int neutralStep: -1
    // Choosing the side a building block of one's own stands on (AP-5.3d): the next click on a
    // flat face of its body (Esc leaves it).
    property bool pickingSide: false
    onPickingSideChanged: if (pickingSide) { shelling = false; neutralStep = -1; seating = false }
    // A building block that follows the pointer until the next click: { key, picture }.
    property var carriedPart: null
    readonly property bool pickingNeutral: neutralStep >= 0
    // Developer option --simulate "filtermenu": opens the menu "Choose: ..." of the 3D view.
    property bool filterMenuOpen: false
    onFilterMenuOpenChanged: if (filterMenuOpen) viewOverlay.openFilterMenu()
    property string display: "color"
    property string leftTab: "bodies"
    property string rightTab: "object"
    property bool focusMode: AppOptions.focusMode
    property bool orthographic: false
    // What the person set up is kept in the settings (Preferences) and comes back at the next start.
    readonly property string mouseStyle: Preferences.mouseStyle
    property bool bedVisible: true
    property string transientHint: ""
    property string flyout: ""         // the open tool group of the palette: "" or "shapes"
    // The scale of the interface (settings): a factor on everything drawn.
    readonly property real uiFactor: Preferences.uiScale / 100
    readonly property real logicalWidth: width / uiFactor
    readonly property bool narrow: logicalWidth < Theme.narrowBreakpoint
    readonly property bool veryNarrow: logicalWidth < Theme.veryNarrowBreakpoint
    readonly property bool sidebarsShown: !focusMode && !veryNarrow
    // Column widths (pflege P24): dragged widths come from the settings (0 = standard width) and
    // never take more than a third of the window, so the 3D view stays usable.
    // Lithophanes are shown with light behind them (AP-4.6c); a matter of the view only.
    property bool heldAgainstLight: false
    readonly property bool rightOpen: Preferences.rightPanelOpen
    readonly property int stripWidth: 28
    function columnWidth(chosen, standard, low) {
        if (chosen <= 0)
            return standard
        return Math.max(low, Math.min(chosen, Math.floor(width / 3)))
    }
    // An open kit takes the place of the left bar, and the right one steps aside (AP-5.8).
    readonly property int leftWidth: Kits.open ? 312 : sidebarsShown
        ? columnWidth(Preferences.leftPanelWidth, narrow ? Theme.leftPanelWidthNarrow : Theme.leftPanelWidth, Preferences.leftPanelMin) : 0
    readonly property int rightOpenWidth: columnWidth(Preferences.rightPanelWidth, narrow ? Theme.rightPanelWidthNarrow : Theme.rightPanelWidth, Preferences.rightPanelMin)
    readonly property int rightWidth: sidebarsShown && !Kits.open ? (rightOpen ? rightOpenWidth : stripWidth) : 0
    readonly property string bedText: qsTr("%1 × %2").arg(DocumentModel.bedX).arg(DocumentModel.bedY)
    readonly property string printerTitle: DocumentModel.printerName !== ""
        ? DocumentModel.printerName : qsTr("My printer")

    width: 1280
    height: 800
    minimumWidth: 640
    minimumHeight: 480
    visible: true
    // Developer option (environment FISSION_PARK_WINDOW, for the window tests): far outside the
    // screen and without the focus, so that it does not pop up in front of anyone.
    Binding { when: AppOptions.parked; target: root; property: "x"; value: -30000 }
    Binding { when: AppOptions.parked; target: root; property: "y"; value: -30000 }
    Binding {
        when: AppOptions.parked
        target: root
        property: "flags"
        value: Qt.Window | Qt.WindowDoesNotAcceptFocus | Qt.WindowStaysOnBottomHint
    }
    color: Theme.chrome
    // "Name.fission •": the dot says there is something not saved.
    title: (Files.fileName !== "" ? Files.fileName + ".fission" : root.documentName)
           + (Files.modified ? " •" : "") + " – " + qsTr("Fission359")

    // The files opened last, as the submenu "Open recent" of the File menu (greyed with an
    // empty submenu when there are none).
    readonly property var recentItems: {
        const files = Files.recentFiles
        // In the browser there are no recent files of the computer to offer (AP-6.7b3).
        if (Platform.browser) {
            return []
        }
        const submenu = []
        for (let i = 0; i < files.length; ++i) {
            submenu.push({ id: "recent." + i, text: Files.baseName(files[i]) })
        }
        return [{ id: "recent", text: qsTr("Open recent"), submenu: submenu, enabled: files.length > 0 }]
    }

    // ---- the menus: one model for the system menu bar and the in-window menus ------------
    readonly property var menuModel: [
        { title: qsTr("File"), items: [
            { id: "new", text: qsTr("New project"), shortcut: primaryKey + "N", nativeShortcut: "Ctrl+N" },
            { id: "open", text: qsTr("Open…"), shortcut: primaryKey + "O", nativeShortcut: "Ctrl+O" }
        ].concat(recentItems, [
            { separator: true },
            { id: "save", text: qsTr("Save"), shortcut: primaryKey + "S", nativeShortcut: "Ctrl+S", enabled: Files.modified || Files.fileName === "" },
            { id: "saveas", text: qsTr("Save as…"), shortcut: isMac ? "⇧⌘S" : qsTr("Ctrl+Shift+S"), nativeShortcut: "Ctrl+Shift+S" },
            { id: "versions", text: qsTr("Versions…"), checked: root.versionsOpen },
            { separator: true },
            { id: "import", text: qsTr("Import…") },
            { id: "relief", text: qsTr("Relief from picture…") },
            { id: "lithophane", text: qsTr("Lithophane from picture…") },
            { id: "export", text: qsTr("Export…"), shortcut: primaryKey + "E", nativeShortcut: "Ctrl+E" },
            { id: "share", text: qsTr("Share"), enabled: DocumentModel.bodies.length > 0, submenu: [
                { id: "shareimage", text: qsTr("Picture…") },
                { id: "shareturntable", text: qsTr("Turntable…") }
            ] },
            { separator: true },
            { id: "close", text: qsTr("Close"), shortcut: primaryKey + "W", nativeShortcut: "Ctrl+W" },
            { id: "quit", text: qsTr("Quit Fission359"), shortcut: primaryKey + "Q", nativeShortcut: "Ctrl+Q", role: "quit" }
        ]) },
        { title: qsTr("Edit"), items: [
            { id: "undo", text: undoText, shortcut: primaryKey + "Z", nativeShortcut: "Ctrl+Z", enabled: root.undoAvailable },
            { id: "redo", text: redoText, shortcut: isMac ? "⇧⌘Z" : qsTr("Ctrl+Shift+Z"), nativeShortcut: "Ctrl+Shift+Z", enabled: root.redoAvailable },
            { id: "history", text: qsTr("Recent actions"), checked: root.historyOpen },
            { separator: true },
            { id: "cut", text: qsTr("Cut"), shortcut: primaryKey + "X", nativeShortcut: "Ctrl+X", enabled: Selection.count > 0 && !root.typing },
            { id: "copy", text: qsTr("Copy"), shortcut: primaryKey + "C", nativeShortcut: "Ctrl+C", enabled: Selection.count > 0 && !root.typing },
            { id: "paste", text: qsTr("Paste"), shortcut: primaryKey + "V", nativeShortcut: "Ctrl+V", enabled: DocumentModel.canPaste && !root.typing },
            { id: "duplicate", text: qsTr("Duplicate"), shortcut: primaryKey + "D", nativeShortcut: "Ctrl+D", enabled: Selection.count > 0 && !root.typing },
            { id: "delete", text: qsTr("Delete"), shortcut: isMac ? "⌫" : qsTr("Del"), enabled: Selection.count > 0 && !root.typing },
            { id: "selectall", text: qsTr("Select all"), shortcut: primaryKey + "A", nativeShortcut: "Ctrl+A", enabled: DocumentModel.bodies.length > 0 || root.typing },
            { id: "selectnone", text: qsTr("Select nothing"), shortcut: qsTr("Esc"), enabled: Selection.count > 0 },
            { id: "colorface", text: qsTr("Colour a face"), enabled: DocumentModel.bodies.length > 0 && !root.typing },
            { separator: true },
            { id: "settings", text: qsTr("Settings…"), shortcut: primaryKey + ",", nativeShortcut: "Ctrl+,", role: "preferences" }
        ] },
        { title: qsTr("View"), items: [
            { id: "measure", text: qsTr("Measure"), checked: Measure.enabled },
            { id: "section", text: qsTr("Section view"), checked: SectionView.enabled },
            { id: "printcheck", text: qsTr("Print check"), checked: PrintCheck.enabled },
            { id: "printorientation", text: qsTr("Print orientation"), checked: PrintOrientation.enabled },
            { id: "measures", text: qsTr("Named measures"), shortcut: primaryKey + "M", nativeShortcut: "Ctrl+M", checked: root.measuresOpen },
            { id: "newvariant", text: qsTr("New variant"), enabled: DocumentModel.measures.length > 0 },
            { id: "nextvariant", text: qsTr("Next variant"), enabled: DocumentModel.variants.length > 1 },
            { id: "orthographic", text: qsTr("Orthographic"), shortcut: "P", checked: root.orthographic },
            { id: "bed", text: qsTr("Print bed"), checked: root.bedVisible },
            { id: "softshadows", text: qsTr("Soft shadows"), checked: viewport.ambientOcclusion },
            { id: "againstlight", text: qsTr("Against the light"), checked: viewport.againstLight, enabled: DocumentModel.hasLithophane },
            { id: "snapgrid", text: qsTr("Grid while dragging"), checked: viewport.snapGridShown },
            { id: "rightpanel", text: qsTr("Show right column"), shortcut: isMac ? "⌥⌘P" : qsTr("Ctrl+Alt+P"), checked: root.rightOpen },
            { id: "focus", text: qsTr("Focus"), shortcut: isMac ? "⇧F" : qsTr("Shift+F"), checked: root.focusMode },
            { separator: true },
            { id: "view.frame", text: qsTr("Show everything"), shortcut: "F" },
            { id: "view.zoomin", text: qsTr("Zoom in"), shortcut: "+" },
            { id: "view.zoomout", text: qsTr("Zoom out"), shortcut: "-" },
            { id: "view.lookat", text: qsTr("Look at face"), shortcut: "L", enabled: Selection.singleFaceChosen },
            { id: "view.home", text: qsTr("Home view"), shortcut: isMac ? "Home" : qsTr("Pos1") },
            { id: "view.front", text: qsTr("Front"), shortcut: "1" },
            { id: "view.back", text: qsTr("Back"), shortcut: "2" },
            { id: "view.left", text: qsTr("Left"), shortcut: "3" },
            { id: "view.right", text: qsTr("Right"), shortcut: "4" },
            { id: "view.top", text: qsTr("Top"), shortcut: "5" },
            { id: "view.bottom", text: qsTr("Bottom"), shortcut: "6" },
            { separator: true },
            { id: "mouse.fission", text: qsTr("Mouse: like Fission359"), checked: root.mouseStyle === "fission" },
            { id: "mouse.fusion", text: qsTr("Mouse: like Fusion"), checked: root.mouseStyle === "fusion" },
            { id: "mouse.tinkercad", text: qsTr("Mouse: like Tinkercad"), checked: root.mouseStyle === "tinkercad" },
            { id: "mouse.blender", text: qsTr("Mouse: like Blender"), checked: root.mouseStyle === "blender" },
            { id: "mouse.sketchup", text: qsTr("Mouse: like SketchUp"), checked: root.mouseStyle === "sketchup" }
        ] },
        { title: qsTr("Body"), items: [
            { id: "hole", text: qsTr("As hole"), checked: root.chosenAreHoles, enabled: Selection.count > 0 },
            { separator: true },
            { id: "dropToBed", text: qsTr("Drop to bed"), shortcut: "D", enabled: Selection.count > 0 },
            { id: "seatOnFace", text: qsTr("Lay on face"), enabled: Selection.count > 0 },
            { separator: true },
            { id: "combine", text: qsTr("Combine"), submenu: [
                { id: "merge", text: qsTr("Merge"), enabled: root.chosenBodies.length >= 2 },
                { id: "subtract", text: qsTr("Subtract"), enabled: root.chosenBodies.length >= 2 },
                { id: "overlap", text: qsTr("Keep overlap"), enabled: root.chosenBodies.length >= 2 },
                { id: "melt", text: qsTr("Melt together"), enabled: root.chosenBodies.length >= 2 },
                { separator: true },
                { id: "split", text: qsTr("Split"), enabled: root.chosenBodies.length === 1 },
                { id: "splitForPrint", text: qsTr("Split for printing"), enabled: root.chosenBodies.length === 1 }
            ] },
            { id: "modify", text: qsTr("Modify"), submenu: [
                { id: "pushFace", text: qsTr("Pull face"), enabled: Selection.singleFaceChosen },
                { id: "tiltFace", text: qsTr("Tilt face"), enabled: Selection.singleFaceChosen },
                { id: "offsetFaces", text: qsTr("Offset faces"), enabled: root.facesChosen || root.chosenBodies.length === 1 },
                { id: "removeFaces", text: qsTr("Remove face"), enabled: root.facesChosen },
                { separator: true },
                { id: "round", text: qsTr("Round edges"), enabled: root.edgesChosen },
                { id: "bevel", text: qsTr("Bevel edges"), enabled: root.edgesChosen },
                { id: "roundVertical", text: qsTr("Round vertical edges"), enabled: root.contextKind === "body" && root.chosenBodyHasVerticalEdges },
                { separator: true },
                { id: "shell", text: qsTr("Hollow out"), enabled: DocumentModel.bodies.length > 0 && !Sketch.engaged },
                { id: "draft", text: qsTr("Draft"), enabled: root.facesChosen || root.chosenBodies.length === 1 },
                { separator: true },
                { id: "drillHole", text: qsTr("Drill hole"), enabled: Selection.singleFaceChosen },
                { id: "cutThread", text: qsTr("Thread"), enabled: Selection.singleFaceChosen },
                { id: "embossText", text: qsTr("Emboss text"), enabled: Selection.singleFaceChosen },
                { id: "engraveText", text: qsTr("Engrave text"), enabled: Selection.singleFaceChosen },
                { id: "embossLogo", text: qsTr("Emboss logo…"), enabled: Selection.singleFaceChosen },
                { id: "perforate", text: qsTr("Hole pattern"), enabled: Selection.singleFaceChosen },
                { id: "knurl", text: qsTr("Grip grooves"), enabled: Selection.singleFaceChosen },
                { id: "texture", text: qsTr("Surface structure"), enabled: Selection.singleFaceChosen },
                { separator: true },
                { id: "fit", text: qsTr("Fit"), enabled: root.facesChosen },
                { id: "fitTest", text: qsTr("Test the fit…"), enabled: true }
            ] },
            { id: "repeat", text: qsTr("Repeat"), submenu: [
                { id: "patternLinear", text: qsTr("Row pattern"), enabled: root.chosenBodies.length === 1 },
                { id: "patternCircular", text: qsTr("Circular pattern"), enabled: root.chosenBodies.length === 1 },
                { id: "mirror", text: qsTr("Mirror"), enabled: root.chosenBodies.length === 1 },
                { id: "kaleidoscope", text: qsTr("Kaleidoscope"), enabled: root.chosenBodies.length > 0 }
            ] },
            { id: "deform", text: qsTr("Deform"), submenu: [
                { id: "deform.twist", text: qsTr("Twist"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.bend", text: qsTr("Bend"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.taper", text: qsTr("Taper"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.waves", text: qsTr("Waves"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.bumps", text: qsTr("Roughen"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.sphere", text: qsTr("Round out"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.lowPoly", text: qsTr("Low-poly"), enabled: root.chosenBodies.length === 1 },
                { id: "deform.distort", text: qsTr("Distort…"), enabled: root.chosenBodies.length === 1 }
            ] },
            { id: "savepart", text: qsTr("Save as building block…"), enabled: root.chosenBodies.length === 1 },
            { id: "helpers", text: qsTr("Helpers"), submenu: [
                { id: "helperPlane", text: qsTr("Helper plane"), enabled: true },
                { id: "midPlane", text: qsTr("Plane between two faces"), enabled: chosenFaceItems().length === 2 },
                { id: "helperAxis", text: qsTr("Helper axis"), enabled: true },
                { id: "helperPoint", text: qsTr("Helper point"), enabled: true }
            ] }
        ].map(entry => root.withFreeFormReason(entry)) },
        { title: qsTr("Window"), items: [
            { id: "nexttab", text: qsTr("Next tab"), shortcut: isMac ? "⌃⇥" : qsTr("Ctrl+Tab"), enabled: Files.tabs.length > 1 },
            { id: "prevtab", text: qsTr("Previous tab"), shortcut: isMac ? "⌃⇧⇥" : qsTr("Ctrl+Shift+Tab"), enabled: Files.tabs.length > 1 },
            { separator: true },
            { id: "minimize", text: qsTr("Minimize"), shortcut: primaryKey + "M", nativeShortcut: "Ctrl+M" },
            { id: "fullscreen", text: qsTr("Full screen"), shortcut: isMac ? "⌃⌘F" : "F11", checked: root.visibility === Window.FullScreen }
        ] },
        { title: qsTr("Help"), items: [
            { id: "search", text: qsTr("Command search"), shortcut: primaryKey + "K", nativeShortcut: "Ctrl+K" },
            { id: "missions", text: qsTr("Missions") },
            { id: "guide", text: qsTr("Show the guide"), checked: Missions.guideShown },
            { separator: true },
            { id: "about", text: qsTr("About Fission359"), role: "about" }
        ] }
    ]

    // The one sentence of the hint line, whatever state the program is in. The first line that
    // applies wins: a drag or typing in progress, a shape being put down, a message, an open
    // tool group, what is under the pointer, the tool when something is chosen, and at rest what
    // to do next. Everything that wants to tell the person something goes through here (AP-1.12c).
    readonly property string currentHint: DocumentModel.repairing
            ? (DocumentModel.repairKind === "any" ? qsTr("Click a flat face, a straight edge or a tip. Esc cancels.")
               : DocumentModel.repairKind === "edge" ? qsTr("Click the edge that was meant. Esc cancels.")
                                                    : qsTr("Click the face that was meant. Esc cancels."))
            : root.seating ? qsTr("Click the face the body should lie on. Esc cancels.")
            : Sketch.picking ? qsTr("Click a flat face, a helper plane or the ground plane. Esc cancels.")
            // In a sketch, a message (a notice, "draw a second shape") comes before the hint.
            : Sketch.active ? (root.transientHint !== "" && hintTimer.running ? root.transientHint : root.sketchHint)
            : Parts.waiting ? qsTr("One moment, still calculating.")
            : root.carriedPart !== null && Parts.target !== "" ? root.carryHint(Parts.target)
            : root.carriedPart !== null ? qsTr("Click where the building block goes. Esc leaves it in the library.")
            : Parts.target === "tip" ? qsTr("Let go to put it on this tip. Esc takes it back.")
            : Parts.target === "edge" ? qsTr("Let go to put it on this edge. Esc takes it back.")
            : Parts.target === "face" ? qsTr("Let go to put it on this face; it catches in the middle. Esc takes it back.")
            : Parts.target === "freeForm" ? qsTr("This body is free-form: a building block cannot hold on to it for sure. It stands by itself here.")
            : Parts.target === "round" ? qsTr("A building block goes on flat faces, straight edges and tips. Here it stands by itself.")
            : Parts.target === "ground" ? qsTr("Drag it onto a body to put it there. Here it stands by itself. Esc takes it back.")
            : Placement.active ? qsTr("Let go to put the shape down here; on a wall it lies on it (%1 keeps it upright). Esc takes it back.").arg(Qt.platform.os === "osx" ? "⌥" : "Alt")
            : Gizmo.editing ? qsTr("Type a distance to move exactly (Tab for the next direction), Enter accepts, Esc puts it back.")
            : Rotate.editing ? qsTr("Type an angle to turn exactly (Tab for the next ring), Enter accepts, Esc puts it back.")
            : Scale.editing ? qsTr("All sizes change alike; the corner across stays. Type a percentage, Enter accepts, Esc puts it back.")
            : Handles.editing ? qsTr("Enter accepts, Tab goes to the next size, Esc leaves everything as it was.")
            : Handles.armed ? qsTr("Type a size (Tab for the next one, Enter to finish) or drag the dots.")
            : root.transientHint !== "" && hintTimer.running ? root.transientHint
            : root.pickingSide ? qsTr("Click the flat face the building block will stand on. Esc cancels.")
            : root.pickingNeutral ? qsTr("Click a flat face or a helper plane: the faces tilt about it. Esc cancels.")
            : root.shelling ? (root.shellStarted
                ? qsTr("Click a face to leave it open, Shift+click for more than one. Drag the grip or type the wall. Esc ends.")
                : qsTr("Click the body to hollow. Esc ends."))
            : root.flyout === "combine" ? qsTr("Choose two or more bodies (Shift+click), then merge them, subtract the others from the first or keep only what they share. One body can be split in two.")
            : SectionView.enabled ? qsTr("Section view: drag the slider or type the place. Esc closes it.")
            : Measure.enabled ? qsTr("Click a face, an edge or a corner; Shift+click adds a second one. Esc ends measuring.")
            : root.flyout === "decorate" ? qsTr("Decorate: “Deform” changes the chosen body at once. For text, a logo, a pattern, grooves or a structure click the tile, then the face. “Generators” put something finished on the bed.")
            : root.flyout === "check" ? qsTr("Check: measure faces, edges and corners.")
            : root.flyout === "shapes" ? qsTr("Drag a shape onto the print bed or onto a face, or click it; on the bed it snaps to corners and middles. Hold Shift to switch snapping off. “As hole” makes it a hole.")
            : root.chosenBlend !== "" ? (root.chosenBlend === "fillet"
                ? qsTr("Shift+click an edge to round it too, or a rounding to take it away.")
                : qsTr("Shift+click an edge to bevel it too, or a bevel to take it away."))
            : root.hoverText !== "" ? root.hoverText
            : Selection.count > 0 ? toolCatalog.find(root.tool).hint
            : DocumentModel.bodies.length === 0 ? qsTr("Start with a shape: open “Shapes” in the toolbar, or press %1 and say what you want to build.").arg(primaryKey + "K")
            : root.navigationText

    // The type of the rounding or bevel chosen in the recipe ("" otherwise): Shift+click in
    // the view then changes its edges (AP-2.5b).
    readonly property string chosenBlend: {
        const step = DocumentModel.currentStep >= 0 ? DocumentModel.recipe[DocumentModel.currentStep] : undefined
        return step !== undefined && !step.suppressed && (step.type === "fillet" || step.type === "chamfer")
            ? step.type : ""
    }
    Binding {
        target: Selection
        property: "editsEdges"
        value: !Measure.enabled && !DocumentModel.repairing && !Sketch.engaged && !root.seating
    }
    Binding { target: Selection; property: "picksFaces"; value: root.shelling || root.pickingNeutral || root.pickingSide }
    Binding { target: Selection; property: "picksPlanes"; value: root.pickingNeutral }
    Connections {
        target: Selection

        function onFacePicked(bodyId, faceNumber, extend) {
            if (root.pickingSide) {
                if (MyParts.chooseSide(bodyId, faceNumber)) {
                    root.pickingSide = false
                } else {
                    root.showHint(qsTr("This is no flat face of the body. Click a flat one."))
                }
            } else if (root.pickingNeutral) {
                root.neutralFaceClick(bodyId, faceNumber)
            } else if (root.shelling) {
                root.shellClick(bodyId, faceNumber, extend)
            }
        }

        function onHelperPlanePicked(step) {
            if (!root.pickingNeutral) {
                return
            }
            if (DocumentModel.setDraftNeutralPlane(root.neutralStep, step)) {
                root.neutralStep = -1
                root.showHint(qsTr("The faces tilt about this helper plane now. Drag the arc or type the angle."))
            } else {
                root.showHint(qsTr("Only a helper plane that comes before the draft in the recipe can be used."))
            }
        }
    }
    Connections {
        target: Measure

        function onEnabledChanged() {
            if (Measure.enabled) {
                root.shelling = false
                root.pickingSide = false
                root.neutralStep = -1
            }
        }
    }
    // Another step chosen: the choosing of a neutral plane is over.
    Connections {
        target: DocumentModel

        function onCurrentStepChanged() { root.neutralStep = -1 }
    }
    Connections {
        target: Files

        function onCurrentTabChanged() {
            root.shelling = false
            root.neutralStep = -1
        }
    }
    Connections {
        target: Selection

        function onBlendEdgesEdited(outcome) {
            switch (outcome) {
            case "added": root.showHint(qsTr("Edge added. Undo takes it back.")); break
            case "removed": root.showHint(qsTr("Edge taken away. Undo brings it back.")); break
            case "last": root.showHint(qsTr("The last edge stays. To remove the whole step, delete it in the recipe.")); break
            case "ambiguous": root.showHint(qsTr("Two edges meet here. Click the strip of the one you mean.")); break
            case "busy": root.showHint(qsTr("Still calculating. Click again in a moment.")); break
            default: root.showHint(qsTr("This edge cannot be added to this step."))
            }
        }
    }

    // The hint line of the sketch mode: what the tool in use wants next (AP-2.1c1).
    readonly property string sketchHint: {
        const helper = Sketch.helperLine ? " " + qsTr("Helper lines are on: what you draw is only an aid.") : ""
        if (Sketch.toolActive) {
            return sketchToolCatalog.hintFor(Sketch.tool, Sketch.toolVariant, Sketch.placed, Sketch.pullingArc)
                   + " " + qsTr("Shift switches catching and automatic rules off, %1 draws a helper line.").arg(Qt.platform.os === "osx" ? "⌥" : "Alt") + helper
        }
        const areas = Sketch.regionCount > 0
            ? " " + (Sketch.selectedRegion !== ""
                     ? qsTr("%n closed area(s). One is chosen: Enter or “Pull” makes a body of it, “Spin” turns it, “Along Path” sweeps it along another sketch, “Blend Between” joins it with areas of other sketches, Esc or a click beside lets go.", "", Sketch.regionCount)
                     : qsTr("%n closed area(s). Click one to choose it.", "", Sketch.regionCount))
            : ""
        // Elements chosen with no tool on (AP-2.2b): a digit opens the field for a measure of them.
        const measureKind = Sketch.selectedElements.length > 0 ? Sketch.measureKindForSelection() : ""
        // What can still move (AP-2.2c1): drawn blue, and the hint says how many.
        const freedom = Sketch.fullyFixed ? " " + qsTr("The sketch is fully fixed.") : Sketch.freeCount > 0 ? " " + qsTr("%n element(s) can still move (blue): drag them to try, or click one and type a number to fix its size.", "", Sketch.freeCount) : ""
        if (measureKind !== "") {
            return qsTr("Type a number to set the %1").arg(measureKindWord(measureKind)) + areas + freedom + helper
        }
        return qsTr("Sketching: choose a tool at the left (L line, R rectangle, C circle, A arc, S slot, G polygon, K curve, T trim, E extend, O offset, F round corner, M mirror, W pattern, U take over edge, P point, Q kaleidoscope, X helper line). The pointer catches on points, middles and the grid; hold Shift to switch catching off. Done or Esc leaves the sketch.") + areas + freedom + helper
    }

    // ---- undo and redo ---------------------------------------------------------------------
    // While a text field holds text that was typed and not yet accepted, Ctrl+Z is for that
    // text. A field says so with `pendingEdit` (see NumberField); once the value is accepted,
    // Ctrl+Z is for the document again, even if the cursor stays in the field.
    readonly property bool textHasHistory: {
        const item = root.activeFocusItem
        return item !== null && item !== undefined && item.pendingEdit === true
    }
    readonly property bool undoAvailable: DocumentModel.canUndo && !textHasHistory
    readonly property bool redoAvailable: DocumentModel.canRedo && !textHasHistory
    property bool historyOpen: false
    property bool exportOpen: false
    property bool versionsOpen: false
    property bool shareOpen: false
    property bool measuresOpen: false      // the named measures under the recipe (⌘M)
    property bool settingsOpen: false
    property bool startOpen: AppOptions.startPage
    property bool searchOpen: false
    // A text field has the keyboard: keys such as Esc and Ctrl+A are for the text then.
    // Set when the keyboard goes to another item, not a binding: that would hang on the cursor of
    // the field too, and a field that is left moves its cursor while the keyboard is on its way.
    property bool typing: false
    onActiveFocusItemChanged: root.typing = root.activeFocusItem?.cursorPosition !== undefined

    readonly property string undoText: DocumentModel.canUndo
        ? qsTr("Undo: %1").arg(historyText(DocumentModel.nextUndo)) : qsTr("Undo")
    readonly property string redoText: DocumentModel.canRedo
        ? qsTr("Redo: %1").arg(historyText(DocumentModel.nextRedo)) : qsTr("Redo")

    // The permanent line in the status bar: how the chosen mouse style moves the view.
    readonly property string navigationText: {
        switch (mouseStyle) {
        case "fusion":
            return qsTr("Drag with the middle mouse button to move the view, with Shift + middle button to turn it, scroll to zoom.")
        case "blender":
        case "sketchup":
            return qsTr("Drag with the middle mouse button to turn the view, with Shift + middle button to move it, scroll to zoom.")
        default:
            return qsTr("Drag with the right mouse button to turn the view, with the middle button to move it, scroll to zoom.")
        }
    }

    // ---- start page (AP-5.4) ---------------------------------------------------------------
    property bool measureTips: false

    // "Made like this": a copy that is not saved yet.
    function openExample(id) {
        if (!Start.openExample(id)) {
            return
        }
        root.startOpen = false
        if (Kits.open) {
            kitOpened()
        } else {
            root.run("view.frame")
            showHint(qsTr("This is your own copy: change what you like, then save it."))
        }
    }

    // Where a tile of the start page leads: always a new project, right at the thing itself.
    function startWith(target) {
        if (target.type === "mission") {
            startMission(target.id, false)
            return
        }
        if (!Files.newDocument()) {
            return
        }
        root.startOpen = false
        root.flyout = ""
        switch (target.type) {
        case "kit": startKit(target.id); break
        case "generator": addGenerator(target.id); break
        case "part": addPart(target.id); break
        case "do":
            switch (target.id) {
            case "measureAndDraw":
                root.measureTips = true
                Sketch.start()
                Sketch.pickGround()
                break
            case "cutterFromDrawing":
                Sketch.start()
                Sketch.pickGround()
                root.cutterWaiting = true
                showHint(qsTr("Draw a closed outline, press Esc, then click inside it: it becomes the cookie cutter."))
                break
            case "cutterFromPicture":
                shell.askPicture("outline", false)
                break
            }
            break
        }
    }

    // ---- missions (AP-5.1) ---------------------------------------------------------------
    // The mission whose model was exported; a mission that starts over has nothing exported yet.
    property string exportedMission: ""

    function showMissions() {
        Missions.guideShown = true
        root.startOpen = true
        Qt.callLater(startPage.showMissions)
    }
    function startMission(id, again) {
        const fresh = again || Missions.id !== id
        if (fresh) { root.exportedMission = "" }
        if (again ? Missions.restart(id) : Missions.start(id)) {
            root.startOpen = false
            root.flyout = ""
            PrintCheck.enabled = false
        }
    }

    Binding {
        target: Missions
        property: "interfaceState"
        value: ({
            tool: root.tool,
            flyout: root.flyout,
            card: root.exportOpen ? "export" : root.shareOpen ? "share" : root.versionsOpen ? "versions"
                : PrintCheck.enabled ? "printcheck" : PrintOrientation.enabled ? "printorientation"
                : Measure.enabled ? "measure" : SectionView.enabled ? "section" : "",
            sketchOpen: Sketch.active,
            sketchTool: Sketch.tool,
            light: PrintCheck.enabled && PrintCheck.state === "done" ? PrintCheck.traffic : "",
            saved: Files.filePath !== "" && !Files.modified,
            exported: root.exportedMission !== "" && root.exportedMission === Missions.id,
            busy: Handles.editing || Gizmo.editing || Rotate.editing || Scale.editing || Placement.active,
            // Words that are not accepted yet, not the cursor alone: it stands in the field as soon
            // as a text is put on a face, and the guide would never say that it is too big.
            typing: (root.typing && (root.activeFocusItem?.pendingEdit ?? true)) || handleLayer.typing
        })
    }
    Connections {
        target: Missions

        function onMissionBroken(title) {
            root.showHint(qsTr("The mission “%1” has a mistake and was ended. Your model stays as it is.").arg(title))
        }
        function onMissionDone() {
            root.showHint(qsTr("Mission done!"))
        }
    }

    function showHint(text) {
        transientHint = text
        hintTimer.restart()
    }

    function toolName(id) {
        return toolCatalog.nameOf(id)
    }

    ToolCatalog {
        id: toolCatalog
    }

    SketchToolCatalog {
        id: sketchToolCatalog
    }

    CommandCatalog {
        id: commandCatalog

        tools: toolCatalog
        sketchTools: sketchToolCatalog
        shapes: shapeCatalog
        generators: generatorCatalog
        isMac: root.isMac
        primaryKey: root.primaryKey
    }

    // Why the tool `id` cannot work on one of these bodies because it is free-form (AP-4.1); empty
    // when it can. Without `bodies`: the chosen ones.
    function freeFormReason(id, bodies) {
        for (const body of DocumentModel.bodies) {
            if (body.freeForm && (bodies || chosenBodies).indexOf(DocumentModel.bodyIdAt(body.index)) >= 0) {
                return messageCatalog.freeFormReason(id, body.freeFormSince)
            }
        }
        return ""
    }

    // A menu entry, greyed with the reason when its tool cannot work on the chosen body.
    // A submenu always opens; its own entries are the ones that are greyed.
    function withFreeFormReason(entry) {
        if (entry.submenu !== undefined) {
            return Object.assign({}, entry, { submenu: entry.submenu.map(sub => withFreeFormReason(sub)) })
        }
        const reason = entry.id !== undefined ? freeFormReason(entry.id) : ""
        return reason === "" ? entry : Object.assign({}, entry, { enabled: false, reason: reason })
    }

    // Why a command cannot run now, in a sentence; empty when it can.
    function commandReason(command) {
        const freeForm = command.run.kind === "menu" ? freeFormReason(command.run.id) : ""
        if (freeForm !== "") {
            return freeForm
        }
        if (command.run.kind === "soon") {
            return qsTr("Arrives in a later version.")
        }
        switch (command.needs) {
        case "selection":
            if (chosenBodies.length < 1) { return qsTr("Choose a body first.") }
            break
        case "one":
            if (chosenBodies.length !== 1) { return qsTr("Choose one body first.") }
            break
        case "two":
            if (chosenBodies.length < 2) { return qsTr("Choose two bodies first (Shift+click).") }
            break
        case "edges":
            if (!edgesChosen) { return qsTr("Choose one or more edges first.") }
            break
        case "face":
            if (!Selection.singleFaceChosen) { return qsTr("Choose one face first.") }
            break
        case "generator":
            if (!generatorInfo.valid) { return qsTr("Choose a star, a gear or another generator first.") }
            break
        case "sketch":
            if (!Sketch.active) { return qsTr("Open a sketch first (the tool “Sketch”).") }
            break
        case "measures":
            if (DocumentModel.measures.length < 1) { return qsTr("Add a named measure first: variants are sets of values for the measures.") }
            break
        case "variants":
            if (DocumentModel.variants.length < 2) { return qsTr("Add a variant first (+ Variant in the table of named measures).") }
            break
        case "lithophane":
            if (!DocumentModel.hasLithophane) { return qsTr("Make a lithophane from a picture first.") }
            break
        case "faces":
            if (!facesChosen) { return qsTr("Choose one or more faces first.") }
            break
        case "anyBody":
            if (DocumentModel.bodies.length < 1) { return qsTr("Start with a shape first.") }
            break
        case "facesOrBody":
            if (!facesChosen && chosenBodies.length !== 1) { return qsTr("Choose faces or one body first.") }
            break
        }
        if (command.id === "menu.undo" && !undoAvailable) { return qsTr("Nothing to undo.") }
        if (command.id === "menu.redo" && !redoAvailable) { return qsTr("Nothing to redo.") }
        if (command.id === "menu.paste" && !DocumentModel.canPaste) { return qsTr("Copy something first.") }
        return ""
    }

    // The ids the search ranks. While a sketch is open its drawing tools come first, otherwise
    // they come after what can run now: "Sechseck" means the polygon of the sketch there and the
    // prism outside (a tool that cannot run is never the top answer).
    function rankedCommands(text) {
        const ids = CommandSearch.search(text, commandCatalog.searchables())
        const sketching = Sketch.active
        const isSketchTool = id => id.startsWith("sketch.")
        const first = ids.filter(id => isSketchTool(id) === sketching)
        const then = ids.filter(id => isSketchTool(id) !== sketching)
        return first.concat(then)
    }

    // The results for the command search: the ids the search ranks, with what the list shows.
    function searchResults(text) {
        const ids = root.rankedCommands(text)
        return ids.slice(0, text === "" ? 8 : 30).map(id => {
            const command = commandCatalog.find(id)
            return { id: id, name: command.name, shortcut: command.shortcut || "",
                     group: command.group, reason: commandReason(command) }
        })
    }

    // The best match for a text (the tests use it); empty when nothing fits.
    function topCommand(text) {
        const ids = root.rankedCommands(text)
        return ids.length > 0 ? ids[0] : ""
    }

    // Does what the command says. A command that cannot run says why instead.
    function runCommand(id) {
        const command = commandCatalog.find(id)
        if (command === null) {
            return false
        }
        const reason = commandReason(command)
        if (reason !== "") {
            showHint(command.name + ": " + reason)
            return false
        }
        switch (command.run.kind) {
        case "tool": tool = command.run.id; break
        case "shape":
            if (generatorCatalog.find(command.run.id) !== null) {
                root.addGenerator(command.run.id)
            } else {
                Placement.add(command.run.id, false)
            }
            break
        case "part": addPart(command.run.id); break
        case "kit": startKit(command.run.id); break
        case "menu": run(command.run.id); break
        }
        return true
    }

    // What the tool of the palette shows on the chosen body (AP-1.6, docs/08-gestaltung.md §5):
    // "Move" the gizmo and the measure bands, "Rotate" the rings, "Size" the dots for the sizes
    // and the corners that scale evenly,
    // "Select" nothing.
    // A body can be dragged to move it in every tool but "Select".
    Binding { target: Handles; property: "mode"; value: root.tool === "size" ? "size" : root.tool === "move" ? "labels" : "off" }
    Binding { target: Gizmo; property: "enabled"; value: root.tool === "move" }
    Binding { target: Distances; property: "enabled"; value: root.tool === "move" }
    Binding { target: Align; property: "enabled"; value: root.tool === "move" }
    Binding { target: Rotate; property: "enabled"; value: root.tool === "rotate" }
    Binding { target: Scale; property: "enabled"; value: root.tool === "size" }
    // Pulling a corner ends "type the sizes" right after putting a shape down: the digits are
    // the percentage now, and afterwards there is nothing waiting to be typed.
    Connections {
        target: Scale

        function onEditingChanged() {
            if (Scale.editing) {
                Handles.armed = false
            }
        }
    }

    // ---- deleting (AP-1.9): the steps that make the chosen bodies --------------------------------
    // What deleting would break, as a question in the recipe: { steps, dependents, text, canHide }.
    property var pendingDeletion: null

    function circled(position) {
        return String.fromCharCode(0x2460 + position)
    }

    // Asks first when other steps use what goes, or when more than the chosen step goes.
    function requestDeletion(plan, canHide) {
        if (plan.steps.length === 0) {
            return
        }
        if (plan.dependents.length === 0 && plan.steps.length === 1) {
            DocumentModel.deleteSteps(plan.steps)
            return
        }
        const list = plan.dependents.map(circled).join(" ")
        const text = plan.dependents.length > 0
            ? qsTr("%n step(s) use what you delete: %1. They will need help.", "", plan.dependents.length).arg(list)
            : qsTr("This also deletes %n shape(s) that are only there for it.", "", plan.steps.length - 1)
        pendingDeletion = { steps: plan.steps, dependents: plan.dependents, text: text,
                            canHide: canHide && plan.steps.length === 1 }
    }

    function deleteChosen() {
        if (chosenBodies.length > 0) {
            requestDeletion(DocumentModel.deletionOfBodies(chosenBodies), false)
        }
    }

    Connections {
        target: DocumentModel

        // The question is about a recipe that is not there any more.
        function onRecipeChanged() { root.pendingDeletion = null }

        // After the hint of the tool, which only knows that nothing came of it.
        function onBodyEditRefused(code) { Qt.callLater(root.showHint, messageCatalog.holeNotice(code)) }
    }

    // Leaving the program: a project with a file is saved on the way out (nothing to ask).
    function quitProgram() {
        if (Files.leave()) {
            Qt.quit()
        }
    }

    onClosing: close => {
        if (!Files.leave()) {
            close.accepted = false // the reason is on the card; the work stays open
        }
    }

    function run(id) {
        distortCard.dismiss() // another command: the question is over
        const freeForm = freeFormReason(id)
        if (freeForm !== "") { // greyed, but it says why
            showHint(freeForm)
            return
        }
        if (id.startsWith("sketch.open.")) { // the developer option --simulate: a double click on a step
            Sketch.reopen(parseInt(id.substring(12)))
            return
        }
        if (id.startsWith("sketchtool.")) { // a drawing tool of the sketch mode (AP-2.1c1)
            if (id === "sketchtool.helper") {
                Sketch.toggleHelperLine()
            } else if (id === "sketchtool.kaleidoscope") {
                Sketch.toggleKaleidoscope()
            } else {
                Sketch.chooseTool(id.substring(11), -1)
            }
            return
        }
        if (id.startsWith("recent.")) {
            const files = Files.recentFiles
            const path = files[parseInt(id.substring(7))]
            if (path !== undefined && !Files.openPath(path)) {
                Files.forgetRecent(path)
            }
            return
        }
        switch (id) {
        case "quit": quitProgram(); break
        case "new": Files.newDocument(); break
        case "close": Files.closeTab(Files.currentTab); break
        case "nexttab": Files.switchTab((Files.currentTab + 1) % Files.tabs.length); break
        case "prevtab": Files.switchTab((Files.currentTab + Files.tabs.length - 1) % Files.tabs.length); break
        case "open": shell.askOpen(); break
        case "save":
            if (Files.fileName === "") {
                shell.askSaveAs()
            } else {
                Files.save()
            }
            break
        case "saveas": shell.askSaveAs(); break
        case "import": shell.askImport(); break
        case "relief":
        case "lithophane": shell.askPicture(id, false); break
        case "facerelief": faceReliefChosen(); break
        case "export": exportOpen = !exportOpen; versionsOpen = false; shareOpen = false; MyParts.close(); break
        case "missions": showMissions(); break
        case "guide":
            Missions.guideShown = !Missions.guideShown
            missionGuide.folded = false
            if (Missions.guideShown && !Missions.active) { showMissions() }
            break
        case "versions": versionsOpen = !versionsOpen; exportOpen = false; shareOpen = false; MyParts.close(); break
        case "shareimage":
        case "shareturntable":
            if (!Share.busy) {
                shareCard.kind = id === "shareimage" ? "image" : "turntable"
            }
            shareOpen = true
            MyParts.close()
            exportOpen = false
            versionsOpen = false
            break
        case "savepart": savePart(root.chosenBodies.length === 1 ? root.chosenBodies[0] : ""); break
        case "measures":
            if (root.leftWidth <= 0) {
                root.focusMode = false
            }
            root.leftTab = "bodies"
            root.measuresOpen = !root.measuresOpen
            break
        case "newvariant":
        case "nextvariant":
            if (root.leftWidth <= 0) {
                root.focusMode = false
            }
            root.leftTab = "bodies"
            root.measuresOpen = true
            if (id === "nextvariant") {
                leftPanel.nextVariant()
            } else {
                leftPanel.newVariant()
            }
            break
        case "measure":
            Measure.enabled = !Measure.enabled
            root.flyout = ""
            if (Measure.enabled && Selection.filter === "body") {
                Selection.filter = "all"
            }
            break
        case "section":
            root.flyout = ""
            SectionView.enabled = !SectionView.enabled
            break
        case "printcheck":
            root.flyout = ""
            PrintCheck.enabled = !PrintCheck.enabled
            break
        case "printorientation":
            root.flyout = ""
            if (PrintOrientation.enabled) {
                PrintOrientation.enabled = false
            } else {
                PrintOrientation.run(root.chosenBodies.length > 0 ? root.chosenBodies[0] : "")
                PrintOrientation.enabled = true
            }
            break
        case "sketchdone": Sketch.finish(); break
        case "sketchpull": pullRegion(); break
        case "sketchspin": spinRegion(); break
        case "cookiecutter": cookieCutter(); break
        case "sketchsweep": sweepRegion(); break
        case "sketchloft": loftRegion(); break
        case "sketch":
            root.flyout = ""
            Measure.enabled = false
            Sketch.start()
            break
        case "about": aboutWindow.show(); aboutWindow.raise(); break
        case "settings": settingsOpen = !settingsOpen; break
        case "ownprinter":
            if (DocumentModel.createOwnPrinter(qsTr("My printer")) !== "") {
                Preferences.printerId = DocumentModel.printerId
                rightTab = "printer"
                focusMode = false
            }
            break
        case "search": searchOpen = !searchOpen; break
        case "undo": DocumentModel.undo(); break
        case "redo": DocumentModel.redo(); break
        case "history": historyOpen = !historyOpen; break
        case "orthographic": orthographic = !orthographic; break
        case "bed": bedVisible = !bedVisible; break
        case "softshadows":
            viewport.ambientOcclusion = !viewport.ambientOcclusion
            Preferences.softShadows = viewport.ambientOcclusion
            break
        case "againstlight":
            root.heldAgainstLight = !root.heldAgainstLight
            break
        case "snapgrid":
            viewport.snapGridShown = !viewport.snapGridShown
            Preferences.snapGridShown = viewport.snapGridShown
            break
        case "focus": focusMode = !focusMode; break
        case "rightpanel": Preferences.rightPanelOpen = !Preferences.rightPanelOpen; break
        case "minimize": root.showMinimized(); break
        case "fullscreen":
            root.visibility = root.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen
            break
        case "view.frame": viewport.frameAll(); break
        case "view.zoomin": viewport.zoomBy(0.8); break
        case "view.zoomout": viewport.zoomBy(1.25); break
        case "view.lookat": Selection.lookAtChosenFace(); break
        case "selectall":
            if (typing) {
                root.activeFocusItem.selectAll() // the text of a field, not the bodies
            } else {
                Selection.chooseAllBodies()
            }
            break
        case "selectnone": Selection.clear(); Handles.armed = false; break
        case "colorface":
            Selection.filter = "face"
            showHint(qsTr("Click a face, then pick its colour in the right panel."))
            break
        case "copy":
            if (!DocumentModel.copyBodies(chosenBodies)) {
                showHint(qsTr("This body cannot be copied yet."))
            }
            break
        case "paste": Selection.chooseBodies(DocumentModel.pasteBodies()); break
        case "cut":
            if (DocumentModel.copyBodies(chosenBodies)) {
                deleteChosen()
            } else {
                showHint(qsTr("This body cannot be copied yet."))
            }
            break
        case "delete": deleteChosen(); break
        case "duplicate": {
            const copies = DocumentModel.duplicateBodies(chosenBodies)
            if (copies.length > 0) {
                Selection.chooseBodies(copies)
            } else {
                showHint(qsTr("This body cannot be copied yet."))
            }
            break
        }
        case "dropToBed":
            if (!DocumentModel.dropToBed(chosenBodies)) {
                showHint(qsTr("Nothing to drop: the bodies already stand on the bed."))
            }
            break
        case "seatOnFace": seating = true; break
        case "split": splitChosen(); break
        case "splitForPrint": splitForPrintChosen(); break
        case "round": blendChosen("fillet"); break
        case "bevel": blendChosen("chamfer"); break
        case "roundVertical": roundVerticalChosen(); break
        case "pushFace": pushFaceChosen(); break
        case "tiltFace": tiltFaceChosen(); break
        case "removeFaces": removeFacesChosen(); break
        case "fit": fitChosen(); break
        case "fitTest": fitTestParts(); break
        case "offsetFaces": offsetFacesChosen(); break
        case "helperPlane": helperPlaneChosen(); break
        case "midPlane": midPlaneChosen(); break
        case "helperAxis": helperDatumChosen("axis"); break
        case "helperPoint": helperDatumChosen("point"); break
        case "patternLinear": patternChosen("linear"); break
        case "patternCircular": patternChosen("circular"); break
        case "kaleidoscope": kaleidoscopeChosen(); break
        case "surprise": DocumentModel.surpriseStep(DocumentModel.currentStep); break
        case "deform.distort": distortCard.ask(); break
        case "mirror": mirrorChosen(); break
        case "drillHole": drillHoleChosen(); break
        case "cutThread": cutThreadChosen(); break
        case "embossText": decorate("textEmboss"); break
        case "engraveText": decorate("textEngrave"); break
        case "embossLogo": decorate("logoEmboss"); break
        case "perforate": decorate("voronoi"); break
        case "knurl": decorate("knurlStraight"); break
        case "texture": decorate("textureWood"); break
        case "shell": shellChosen(); break
        case "draft": draftChosen(); break
        case "merge":
        case "subtract":
        case "overlap":
        case "melt": combine(id); break
        case "hole": {
            const holeNow = !root.chosenAreHoles
            for (const index of root.chosenBodyIndexes) {
                DocumentModel.setBodyHole(index, holeNow)
            }
            break
        }
        default:
            if (id.indexOf("mouse.") === 0) {
                Preferences.mouseStyle = id.substring(6)
            } else if (id.indexOf("deform.") === 0) {
                deformChosen(root.chosenBodies.length === 1 ? root.chosenBodies[0] : "", id.substring(7))
            } else if (id.indexOf("view.") === 0) {
                viewport.setStandardView(id.substring(5))
            } else {
                showHint(qsTr("This arrives in a later version."))
            }
        }
    }

    readonly property string currentFontName: {
        const entry = DocumentModel.stepTexts.find(t => t.kind === "font")
        return entry ? entry.value : ""
    }
    readonly property string currentStyleName: {
        const entry = DocumentModel.stepTexts.find(t => t.kind === "style")
        return entry ? entry.value : "regular"
    }

    // A word of the chosen step was changed (text, font or style). A font that lacks the style in
    // use takes it back to regular in the same step, and says so.
    function splitChosen() {
        if (DocumentModel.splitBody(root.chosenBodies[0]) < 0) {
            showHint(qsTr("This body cannot be split: it may be part of another body."))
            return
        }
        root.flyout = ""
        root.tool = "size" // its handle, the dot on the plane, is shown by this tool
    }

    // Splits a body that is too big for the bed in the middle and joins the parts with pegs.
    function splitForPrintChosen() { splitForPrintOf(root.chosenBodies[0]) }

    function splitForPrintOf(body) {
        const tooBig = DocumentModel.exceedsBed(body)
        const parts = DocumentModel.printPartCount(body)
        if (tooBig && parts === 0) {
            showHint(qsTr("This body cannot be split for the bed by itself: it would take very many cuts, or it is part of another body."))
            return
        }
        if (DocumentModel.splitForPrint(body) < 0) {
            showHint(qsTr("This body cannot be split: it may be part of another body."))
            return
        }
        root.flyout = ""
        root.tool = "size"
        showHint(!tooBig
            ? qsTr("Split in the middle and joined with pegs. This body fits the bed as it is; undo if you did not want a split.")
            : parts > 2
            ? qsTr("Split into %n part(s) that each fit the bed, joined with pegs. Every cut is a step of its own: choose it to move the cut.", "", parts)
            : qsTr("Split into two parts that fit the bed, joined with pegs. Drag the dot to move the cut; click the number of a peg to leave it out."))
    }

    // Rounds or bevels the chosen edges (all of one body): a new step, shown with its size.
    function blendChosen(kind) {
        const edges = Selection.items.filter(item => item.kind === "edge")
        const made = edges.length > 0 && edges.every(item => item.body === edges[0].body)
            ? DocumentModel.blendEdges(edges[0].body, edges.map(item => item.number), kind) : ""
        if (made === "") {
            showHint(qsTr("Choose edges of one body that is not part of another body yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        root.tool = "size" // the grip at the edge is shown by this tool
        showHint(kind === "fillet" ? qsTr("Rounded. Type a radius, or change it in the panel.")
                                   : qsTr("Bevelled. Type a distance, or change it in the panel."))
    }

    // Pulls the chosen face: a new step with a grip on the face, shown with the size tool.
    function pushFaceChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const made = item !== undefined ? DocumentModel.pushFace(item.body, item.number) : ""
        if (made === "") {
            showHint(qsTr("This face cannot be pulled: it may be part of another body, or curved in a way that is not supported yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        root.tool = "size" // the grip on the face is shown by this tool
        const steps = DocumentModel.recipe
        const stretched = steps.length > 0 && steps[steps.length - 1].type === "stretch"
        showHint(stretched ? qsTr("Stretching: rounds and holes stay as they are. Drag the grip or type a distance.")
                           : qsTr("Face pulled. Drag the grip or type a distance."))
    }

    // Pulls the chosen closed area of the sketch into a body (AP-2.3b2): a new "extrude" step with
    // an arrow grip, shown with the size tool.
    function pullRegion() {
        const pull = Sketch.regionPull()
        if (pull.region === undefined) { return }
        Sketch.finish()
        const made = DocumentModel.addExtrude(pull.step, pull.region, pull.u, pull.v)
        if (made === "") {
            showHint(qsTr("This area cannot be pulled."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        root.tool = "size" // the arrow grip of the step is shown by this tool
        showHint(qsTr("Pulled out of the sketch: drag the arrow or type a distance."))
    }

    // A cookie cutter round the chosen closed area (AP-4.5d). Without one, the sketch is opened (the
    // chosen one, else the last) and the next area that is clicked becomes the cutter.
    property bool cutterWaiting: false

    function cookieCutter() {
        root.flyout = ""
        const pull = Sketch.regionPull()
        if (pull.region !== undefined) {
            root.cutterWaiting = false
            Sketch.finish()
            cutterMade(DocumentModel.addCookieCutter(pull.step, pull.region))
            return
        }
        if (!Sketch.active) {
            const steps = DocumentModel.recipe
            let index = steps.findIndex(s => s.index === DocumentModel.currentStep && s.type === "sketch")
            for (let i = steps.length - 1; i >= 0 && index < 0; --i) {
                index = steps[i].type === "sketch" ? i : -1
            }
            if (index < 0 || !Sketch.reopen(steps[index].index)) {
                showHint(messageCatalog.sketchNotice("cutterNoSketch", 0))
                return
            }
        }
        root.cutterWaiting = true
        showHint(messageCatalog.sketchNotice("cutterChoose", 0))
        cutterCheck.restart()
    }

    function cutterMade(body) {
        if (body === "") {
            showHint(qsTr("This area cannot become a cookie cutter."))
            return
        }
        Selection.chooseBodies([body])
        root.tool = "size" // the arrows for the height and the rim are shown by this tool
        root.rightTab = "object"
        showHint(qsTr("Cookie cutter made. Pull its arrows or type the height, blade and rim in the panel."))
    }

    // The areas are worked out in the background: only then it is known that there is none.
    Timer {
        id: cutterCheck

        interval: 1200
        onTriggered: {
            if (root.cutterWaiting && Sketch.active && Sketch.regionCount === 0) {
                root.showHint(messageCatalog.sketchNotice("cutterOpen", 0))
            }
        }
    }

    Connections {
        target: Sketch
        enabled: root.cutterWaiting

        function onRegionsChanged() {
            if (Sketch.selectedRegion !== "") {
                Qt.callLater(root.cookieCutterWaiting) // when the click is done
            }
        }
        function onStateChanged() {
            if (!Sketch.active) {
                root.cutterWaiting = false
            }
        }
    }

    function cookieCutterWaiting() {
        if (cutterWaiting && Sketch.active) {
            cookieCutter()
        }
    }

    // Turns the chosen closed area of the sketch about the sketch's vertical axis (AP-2.3c): a new
    // "revolve" step, a full turn to start with.
    function spinRegion() {
        const pull = Sketch.regionPull()
        if (pull.region === undefined) { return }
        Sketch.finish()
        const made = DocumentModel.addRevolve(pull.step, pull.region, pull.u, pull.v)
        if (made === "") {
            showHint(qsTr("This area cannot be turned."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Turned into a body about the vertical line through the sketch's middle. Type another angle in the panel."))
    }

    // Sweeps the chosen closed area of the sketch along lines of another sketch (AP-2.3f): a new
    // "sweep" step. Without a path that fits, the sketch stays open and a hint says what is needed.
    function sweepRegion() {
        const pull = Sketch.regionPull()
        if (pull.region === undefined) { return }
        if (!DocumentModel.canSweep(pull.step, pull.region, pull.u, pull.v)) {
            showHint(DocumentModel.calculating
                     ? qsTr("The sketches are still being worked out. Try again in a moment.")
                     : messageCatalog.sketchNotice("noSweepPath", 0))
            return
        }
        Sketch.finish()
        const made = DocumentModel.addSweep(pull.step, pull.region, pull.u, pull.v)
        if (made === "") {
            showHint(qsTr("This area cannot be swept."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Swept along a path. Choose another path in the panel."))
    }

    // Blends the chosen closed area of the sketch with areas of other sketches (AP-2.3g): a new
    // "loft" step. Without a partner in another plane, the sketch stays open and a hint says what
    // is needed.
    function loftRegion() {
        const pull = Sketch.regionPull()
        if (pull.region === undefined) { return }
        if (!DocumentModel.canLoft(pull.step, pull.region)) {
            showHint(DocumentModel.calculating
                     ? qsTr("The sketches are still being worked out. Try again in a moment.")
                     : messageCatalog.sketchNotice("noLoftPartner", 0))
            return
        }
        Sketch.finish()
        const made = DocumentModel.addLoft(pull.step, pull.region, pull.u, pull.v)
        if (made === "") {
            showHint(qsTr("These areas cannot be blended."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Blended between the sketches. Choose the areas in the panel."))
    }

    // The chip beside the arrow of a pull, or the button of the panel: the next mode.
    function cycleOrHint() {
        if (DocumentModel.cycleExtrudeMode(DocumentModel.currentStep) === "") {
            showHint(qsTr("This pull starts on the ground plane: there is no body to join or cut."))
        }
    }

    // The faces chosen, all of one body (empty if there are none or they differ).
    function chosenFaceItems() {
        const faces = Selection.items.filter(item => item.kind === "face")
        return faces.length > 0 && faces.length === Selection.items.length
               && faces.every(item => item.body === faces[0].body) ? faces : []
    }

    // Takes away the chosen faces; one curved face brings the faces that belong to it (the whole
    // hole, the whole rounding).
    function removeFacesChosen() {
        const faces = chosenFaceItems()
        if (faces.length === 0) { return }
        let numbers = faces.map(item => item.number)
        if (faces.length === 1) {
            numbers = DocumentModel.faceFeature(faces[0].body, faces[0].number)
        }
        const made = DocumentModel.removeFaces(faces[0].body, numbers)
        if (made === "") {
            showHint(qsTr("This face cannot be removed: it may be part of another body, or the body cannot close up without it."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Face removed. The body closed up around it."))
    }

    // Moves the chosen faces (all faces of a chosen body): a fit of 0.2 mm to start with.
    function offsetFacesChosen() {
        const faces = chosenFaceItems()
        const body = faces.length > 0 ? faces[0].body : (root.chosenBodies.length === 1 ? root.chosenBodies[0] : "")
        const made = body !== "" ? DocumentModel.offsetFaces(body, faces.map(item => item.number)) : ""
        if (made === "") {
            showHint(qsTr("These faces cannot be moved: they may be part of another body, or curved in a way that is not supported yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Faces moved by 0.2 mm. Type another distance in the panel."))
    }

    // Gives the chosen faces of the receiving part air (AP-3.3): a snap fit with 0.2 mm play to
    // start with (the play of the printer profile); the kind and the play are changed in the panel.
    function fitChosen() {
        const faces = chosenFaceItems()
        if (faces.length === 0) { return }
        const made = DocumentModel.applyFit(faces[0].body, faces.map(item => item.number), "snap", 0)
        if (made === "") {
            showHint(qsTr("A fit cannot be made on these faces: they may be part of another body, or curved in a way that is not supported yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Snap fit: %1 mm air on each side (the play of your printer). Choose another kind or type the play in the panel.").arg(Number(DocumentModel.printerClearance()).toLocaleString(Qt.locale(), "f", 2)))
    }

    // The calibration part: a plate with five holes and a comb of five pins.
    function fitTestParts() {
        const made = DocumentModel.addFitTestParts()
        if (made.length === 0) { return }
        root.flyout = ""
        Selection.chooseBodies(made)
        showHint(qsTr("Print both parts, push the pins into the holes from left to right (0.10 to 0.30 mm). The first fit that holds and can still be pulled out gives your play: type it as the play of a fit."))
    }

    // A helper plane 10 mm from the chosen flat face, or from the ground without one (AP-2.12c).
    function helperPlaneChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const made = item !== undefined ? DocumentModel.addHelperPlane(item.body, item.number)
                                        : DocumentModel.addHelperPlane("", 0)
        if (made === "") {
            showHint(qsTr("A helper plane can only start from a flat or a round face."))
            return
        }
        root.flyout = ""
        showHint(item !== undefined ? qsTr("Helper plane 10 mm from the face (a plane touching the wall for a round face). Type another distance in the panel.")
                                    : qsTr("Helper plane 10 mm above the bed. Type another distance in the panel."))
    }

    // A helper axis or point: on the chosen face, or typed (AP-2.12d).
    function helperDatumChosen(kind) {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const body = item !== undefined ? item.body : ""
        const number = item !== undefined ? item.number : 0
        const made = kind === "axis" ? DocumentModel.addHelperAxis(body, number)
                                     : DocumentModel.addHelperPoint(body, number)
        if (made === "") {
            showHint(kind === "axis" ? qsTr("An axis needs a flat or a round face, or nothing chosen to type its two points.")
                                     : qsTr("A point needs a flat face, or nothing chosen to type its place."))
            return
        }
        root.flyout = ""
        showHint(item === undefined
                 ? (kind === "axis" ? qsTr("Helper axis. Type the places of its two points in the panel.")
                                    : qsTr("Helper point. Type its place in the panel."))
                 : (kind === "axis" ? qsTr("Helper axis on the face. Choose another way to make it in the panel.")
                                    : qsTr("Helper point in the middle of the face.")))
    }

    // A helper plane half way between the two chosen flat faces of one body (AP-2.12d).
    function midPlaneChosen() {
        const faces = chosenFaceItems()
        const made = faces.length === 2 && faces[0].body === faces[1].body
                     ? DocumentModel.addMidPlane(faces[0].body, faces[0].number, faces[1].number) : ""
        if (made === "") {
            showHint(qsTr("Choose two flat faces of one body. The plane lies half way between them."))
            return
        }
        root.flyout = ""
        showHint(qsTr("Helper plane half way between the two faces. It moves along when the body changes."))
    }

    // A pattern of the chosen body: 3 copies in a row or 6 in a circle (AP-2.8b).
    function patternChosen(mode) {
        const body = root.chosenBodies.length === 1 ? root.chosenBodies[0] : ""
        const made = body !== "" ? DocumentModel.addPattern(body, mode) : ""
        if (made === "") {
            showHint(qsTr("This body cannot be repeated: it may already be part of another body."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(mode === "circular" ? qsTr("Circle of 6 copies. Type another number or angle in the panel.")
                                     : qsTr("Row of 3 copies. Drag the arrow or type another distance in the panel."))
    }

    // The chosen bodies all round an axis, 6 segments (AP-4.9d).
    function kaleidoscopeChosen() {
        const made = root.chosenBodies.length > 0 ? DocumentModel.addKaleidoscope(root.chosenBodies) : []
        if (made.length === 0) {
            showHint(qsTr("These bodies cannot be repeated: one may already be part of another body."))
            return
        }
        root.flyout = ""
        root.tool = "size" // the arrow for the number is shown by this tool
        showHint(qsTr("Kaleidoscope made. Drag the arrow or type another number; “Mirrored” is in the panel."))
    }

    // The values and limits of the chosen generator step (AP-4.8); asked again when they change.
    readonly property var generatorInfo: {
        DocumentModel.stepValues
        return DocumentModel.generatorInfo(DocumentModel.currentStep)
    }

    // A building block (AP-5.3) goes on the chosen face or edge, or else on a free place.
    function addPart(key) {
        const item = Selection.count === 1 ? Selection.items[0] : null
        const group = item !== null && (item.kind === "face" || item.kind === "edge")
            ? Parts.add(key, item.body, item.kind, item.number) : Parts.add(key)
        if (group !== "") {
            partPlaced(group)
        } else if (DocumentModel.calculating) {
            showHint(qsTr("One moment, still calculating."))
        }
    }

    // A body becomes a building block of one's own (AP-5.3d).
    function savePart(body) {
        if (MyParts.busy) {
            return
        }
        if (!MyParts.begin(body)) {
            showHint(qsTr("Choose one body first."))
            return
        }
        root.flyout = ""
        root.exportOpen = false
        root.versionsOpen = false
        root.shareOpen = false
        ownPartCard.start(bodyName(DocumentModel.bodyIndexOf(body)))
    }

    function carryHint(target) {
        switch (target) {
        case "tip": return qsTr("A click puts it on this tip. Esc leaves it in the library.")
        case "edge": return qsTr("A click puts it on this edge. Esc leaves it in the library.")
        case "face": return qsTr("A click puts it on this face; it catches in the middle. Esc leaves it in the library.")
        case "freeForm": return qsTr("This body is free-form: a building block cannot hold on to it for sure. It stands by itself here.")
        case "round": return qsTr("A building block goes on flat faces, straight edges and tips. Here it stands by itself.")
        default: return qsTr("Click where the building block goes: on a body or here by itself. Esc leaves it in the library.")
        }
    }

    Connections {
        target: MyParts

        function onDraftChanged() {
            if (!MyParts.open) {
                root.pickingSide = false
            }
        }

        function onFinished(code, key, stepNumber, narrowed, dropped) {
            if (code === "cancelled") {
                root.showHint(qsTr("Stopped. Nothing was saved."))
            } else if (code === "partNotKept" || code === "partTooLarge") {
                fileNotices.showNotice(messageCatalog.fileNotice(code))
            } else if (code !== "") {
                fileNotices.showNotice({ card: true, text: messageCatalog.partNotice(code),
                                         buttons: [{ id: "cancel", text: messageCatalog.buttonLabel("ok"), primary: true }] })
            } else {
                root.showLibrary()
                let text = qsTr("Saved in “My building blocks”. Drag it onto a body to use it.")
                if (narrowed.length > 0) {
                    text += " " + qsTr("The range of %1 was made smaller: beyond it the shape does not work.").arg(narrowed.join(", "))
                }
                if (dropped.length > 0) {
                    text += " " + qsTr("%1 stays fixed: the shape does not work with other values.").arg(dropped.join(", "))
                }
                if (narrowed.length + dropped.length > 0) {
                    fileNotices.showNotice({ card: true, text: text,
                                             buttons: [{ id: "cancel", text: messageCatalog.buttonLabel("ok"), primary: true }] })
                } else {
                    root.showHint(text)
                }
            }
        }

        function onProblem(code, path) { fileNotices.showNotice(messageCatalog.fileNotice(code), path) }

        // A file was taken in: it is in the library and goes in the hand at once.
        function onTaken(key) {
            root.showLibrary()
            const part = Parts.own.concat(Parts.parts).find(entry => entry.key === key)
            if (part !== undefined) {
                Selection.clear()
                root.carriedPart = part
            }
        }

        function onRemovedChanged() {
            if (MyParts.removedName !== "") {
                removedPartCard.show(qsTr("“%1” was deleted from your building blocks. What you made with it stays.").arg(MyParts.removedName),
                                     [{ id: "undo", text: qsTr("Undo"), primary: true },
                                      { id: "close", text: qsTr("Close") }])
            } else {
                removedPartCard.dismiss()
            }
        }
    }

    function showLibrary() {
        root.startOpen = false
        root.focusMode = false
        root.leftTab = "library"
        Parts.search = ""
    }

    // A kit (AP-5.8) begins on a free place, or goes on with the group it made.
    function startKit(key) {
        if (Kits.start(key)) {
            kitOpened()
        }
    }

    function openKit(group) {
        if (Kits.reopen(group)) {
            kitOpened()
        }
    }

    function kitOpened() {
        Selection.clear()
        root.flyout = ""
        root.tool = "select"
        showHint(qsTr("Choose what you like. Everything stays changeable; undo takes one choice back."))
    }

    Connections {
        target: Kits

        function onFailed() {
            root.showHint(qsTr("This choice does not go with your changes. Nothing was changed."))
        }

        function onNotice(code, names) {
            switch (code) {
            case "nothingToThrow":
                root.showHint(qsTr("Every step is kept or adapted by you: nothing is left for the dice."))
                break
            case "badSeed":
                root.showHint(qsTr("This is no dice code. It looks like 7K3QX2."))
                break
            case "notKept":
                root.showHint(qsTr("The combination could not be saved. Is there room on the disk?"))
                break
            case "oldCombination":
                root.showHint(qsTr("This kit does not have all of it any more; the usual was taken for: %1").arg(names))
                break
            }
        }
    }

    function partPlaced(group) {
        Selection.clear()
        leftPanel.openGroup(group, true)
        root.tool = "size" // the arrows and the ring that place it are shown by this tool
        showHint(qsTr("The building block is a group in the recipe now: open it to change its measures."))
    }

    // A generator goes on a free place of the bed, with its panel open.
    function addGenerator(type) {
        if (Placement.add(type, false) < 0) {
            return
        }
        root.flyout = ""
        root.tool = "size" // the dots for its sizes are shown by this tool
        root.rightTab = "object"
        showHint(generatorCatalog.find(type).hint)
    }

    // Twists, bends ... the body (AP-4.3): a new step with a ring or an arrow, shown with the size
    // tool. Distorting asks first (`distortCard`).
    function deformChosen(body, kind) {
        if (body === "" || DocumentModel.addDeform(body, kind) === "") {
            showHint(qsTr("This body cannot be deformed: it may already be part of another body."))
            return
        }
        root.flyout = ""
        root.tool = "size" // the ring or arrow is shown by this tool
        switch (kind) {
        case "twist": showHint(qsTr("Twisted. Pull the ring or type an angle; the axis is in the panel.")); break
        case "bend": showHint(qsTr("Bent. Pull the dot on the arc or type an angle; the axis and the way it bends to are in the panel.")); break
        case "distort": showHint(qsTr("Pull an arrow or type a percentage: each direction stretches on its own.")); break
        default: showHint(qsTr("Done. Pull the arrow or type a number; more is in the panel."))
        }
    }

    // The mirror image of the chosen body, kept beside it and just touching (AP-2.8c).
    function mirrorChosen() {
        const body = root.chosenBodies.length === 1 ? root.chosenBodies[0] : ""
        const made = body !== "" ? DocumentModel.addMirror(body, "copy") : ""
        if (made === "") {
            showHint(qsTr("This body cannot be mirrored: it may already be part of another body."))
            return
        }
        root.flyout = ""
        root.tool = "size" // the arrow that moves the plane is shown by this tool
        showHint(qsTr("Mirror image beside the body. Drag the arrow or type where the mirror plane stands."))
    }

    // The body to work on: the one the chosen faces belong to, or the one chosen body ("" if none).
    function bodyOfChoice() {
        const faces = chosenFaceItems()
        return faces.length > 0 ? faces[0].body : (root.chosenBodies.length === 1 ? root.chosenBodies[0] : "")
    }

    // The tool "Hollow out": a chosen body is hollowed right away (the chosen faces are left
    // open, with only a body chosen the top is), without one the next click on a body does it.
    // The tool stays on: clicks on faces move the openings.
    function shellChosen() {
        if (Sketch.engaged) {
            return
        }
        const faces = chosenFaceItems()
        const body = bodyOfChoice()
        Measure.enabled = false
        root.seating = false
        if (DocumentModel.repairing) {
            DocumentModel.cancelRepair()
        }
        root.flyout = ""
        root.shellTarget = ""
        root.neutralStep = -1
        root.tool = "size" // the grip on the wall is shown by this tool
        if (faces.length > 0) {
            const made = DocumentModel.shellBody(body, faces.map(item => item.number))
            if (made === "") {
                showHint(qsTr("This body cannot be hollowed: it may already be part of another body."))
                return
            }
            root.shelling = true
            root.shellTarget = made
            Selection.chooseBodies([made])
            showHint(qsTr("Hollowed. Drag the grip or type a wall thickness."))
            return
        }
        root.shelling = true
        if (body !== "") {
            shellClick(body, 1, false) // the whole body: the number of the face does not matter
        } else {
            Selection.clear()
            hintTimer.stop()
        }
    }

    function shellClick(body, number, extend) {
        const freeForm = freeFormReason("shell", [body])
        if (freeForm !== "") {
            showHint(freeForm)
            return
        }
        const done = DocumentModel.shellToolClick(root.shellTarget, body, number, extend)
        if (done.outcome === "made" || done.outcome === "chosen") {
            root.shellTarget = done.body
        }
        if (root.shellTarget !== "") {
            Selection.chooseBodies([root.shellTarget])
        }
        switch (done.outcome) {
        case "made": showHint(qsTr("Hollowed with the top open. Drag the grip or type a wall thickness. Click a face to leave that one open instead.")); break
        case "set": showHint(qsTr("This face is left open now. Undo takes it back.")); break
        case "added": showHint(qsTr("Face opened too. Undo closes it again.")); break
        case "removed": showHint(qsTr("Face closed again. Undo opens it again.")); break
        case "same": showHint(qsTr("This face is open already. Shift+click another face to open it too.")); break
        case "last": showHint(qsTr("The last opening stays. Click another face to move it.")); break
        case "inner": showHint(qsTr("Click a face on the outside, or the rim of an opening.")); break
        case "help": showHint(qsTr("This step needs help first: see the recipe.")); break
        case "busy": showHint(qsTr("One moment, still calculating.")); break
        case "failed": showHint(qsTr("This body cannot be hollowed: it may already be part of another body.")); break
        default: hintTimer.stop() // "chosen": the hint line says what comes next
        }
    }

    // From now on the clicks choose the neutral plane of the chosen draft step.
    function pickNeutral() {
        Measure.enabled = false
        root.seating = false
        root.shelling = false
        root.flyout = ""
        hintTimer.stop()
        root.neutralStep = DocumentModel.currentStep
    }

    function neutralFaceClick(body, number) {
        switch (DocumentModel.setDraftNeutralFace(root.neutralStep, body, number)) {
        case "set":
            root.neutralStep = -1
            showHint(qsTr("The faces tilt about this face now. Drag the arc or type the angle."))
            break
        case "same":
            root.neutralStep = -1
            showHint(qsTr("This face is the neutral plane already."))
            break
        case "curved": showHint(qsTr("The neutral plane must be flat: click a flat face or a helper plane.")); break
        case "tilted": showHint(qsTr("This face is tilted by this step. Click a face that is not tilted, or a helper plane.")); break
        case "other": showHint(qsTr("Click a face of the body this step works on, or a helper plane.")); break
        case "busy": showHint(qsTr("One moment, still calculating.")); break
        default: showHint(qsTr("This face cannot be used. Choose another one."))
        }
    }

    // Tilts the chosen faces (the sides of a chosen body) a little, 3° to start with.
    function draftChosen() {
        const faces = chosenFaceItems()
        const body = bodyOfChoice()
        const made = body !== "" ? DocumentModel.draftFaces(body, faces.map(item => item.number)) : ""
        if (made === "") {
            showHint(qsTr("These faces cannot be tilted this way: they may be part of another body, or stand square to the pull."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        root.tool = "size" // the arc that sets the angle is shown by this tool
        showHint(qsTr("Draft added. Drag the arc or type an angle: plus makes the body narrower going up."))
    }

    // Turns the chosen flat face about its lowest edge: 10° to start with.
    function tiltFaceChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const made = item !== undefined ? DocumentModel.tiltFace(item.body, item.number) : ""
        if (made === "") {
            showHint(qsTr("This face cannot be tilted: only flat faces of a body that is not part of another body yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Face tilted. Type an angle in the panel: plus leans it out, minus leans it in."))
    }

    // Drills a hole of 3.4 mm (for an M3 screw) into the middle of the chosen flat face.
    function drillHoleChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const made = item !== undefined ? DocumentModel.drillHole(item.body, item.number) : ""
        if (made === "") {
            showHint(qsTr("A hole can only be drilled into a flat face of a body that is not part of another body yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Hole drilled into the middle of the face. Type the diameter, the depth and the place in the panel."))
    }

    // A picture as a relief on the chosen flat face (AP-4.6d): the card asks for the rest.
    function faceReliefChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        root.flyout = ""
        if (item === undefined) {
            Selection.filter = "face"
            showHint(qsTr("Click the flat face the relief should go on, then choose “Relief on a face” again."))
        } else if (!DocumentModel.reliefRoom(item.body, item.number).ok) {
            showHint(qsTr("A relief needs a flat face of a body that is not part of another body yet."))
        } else {
            shell.askPicture("relief", true)
        }
    }

    // Cuts a real thread into the chosen round face: a pin becomes a bolt, a hole a nut.
    function cutThreadChosen() {
        const item = Selection.singleFaceChosen ? Selection.items[0] : undefined
        const made = item !== undefined ? DocumentModel.cutThread(item.body, item.number) : ""
        if (made === "") {
            showHint(qsTr("A thread needs a round face: the outside of a pin for a bolt, the wall of a hole for a nut."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        showHint(qsTr("Thread cut with 0.2 mm play for printing. Choose another size or play in the panel."))
    }

    // What the gallery "Decorate" cuts into the next face that is clicked (AP-4.7), "" for nothing.
    property string decorWaiting: ""

    DecorCatalog {
        id: decorCatalog
    }

    // The groups of the gallery "Decorate", worked out while it is open. A new group of tools is
    // one more entry here (and a way to run it at `onDecorateRequested`).
    readonly property var decorateGroups: flyout !== "decorate" ? [] : [
        { id: "deform", heading: qsTr("Deform"), note: qsTr("Works at once on the chosen body."),
          tiles: commandCatalog.menuCommands
              // Distort asks first (it makes round things oval): it is in the menu only.
              .filter(c => c.id.startsWith("menu.deform.") && c.id !== "menu.deform.distort")
              .map(c => ({ id: c.run.id, objectName: "decorate_" + c.run.id, name: c.name, tip: c.tip,
                           icon: c.icon, reason: root.commandReason(c) })) },
        { id: "picture", heading: qsTr("Picture"), note: qsTr("Click a flat face first, then choose the picture."),
          tiles: commandCatalog.menuCommands.filter(c => c.id === "menu.facerelief")
              .map(c => ({ id: c.run.id, objectName: "decorate_" + c.run.id, name: qsTr("Relief"), tip: c.tip,
                           icon: c.icon, reason: root.freeFormReason(c.run.id) })) },
        decorCatalog.galleryGroup(step => root.freeFormReason(step) || (step === "texture" ? root.textureReason : "")),
        { id: "generator", heading: qsTr("Generators"), note: qsTr("Puts something finished on the bed; you set the values in the panel."),
          tiles: commandCatalog.generatorCommands.concat([commandCatalog.cutterCommand]).map(c => ({ id: c.run.id, objectName: "generator_" + c.run.id,
                                                              name: c.name, tip: c.tip, icon: c.icon })) }
    ]

    onFlyoutChanged: {
        if (flyout !== "decorate") {
            decorWaiting = ""
        }
    }

    Connections {
        target: Selection
        enabled: root.decorWaiting !== ""

        // Later, when the click is done: the step changes the selection itself.
        function onChanged() {
            Qt.callLater(root.decorateWaiting)
        }
    }

    function decorateWaiting() {
        if (decorWaiting !== "" && Selection.singleFaceChosen) {
            decorate(decorWaiting)
        }
    }

    // Why the chosen face cannot take a surface structure, "" when it can or none is chosen.
    readonly property string textureReason: {
        DocumentModel.bodies
        return Selection.singleFaceChosen && freeFormReason("texture") === ""
                && !DocumentModel.takesTexture(Selection.items[0].body, Selection.items[0].number)
            ? qsTr("A structure needs a flat or an evenly round face. On this one it would be distorted.") : ""
    }

    // Puts a text on the chosen face, cuts a hole pattern or grip grooves into the chosen face or presses a structure into it, or
    // waits for a face.
    function decorate(id) {
        const entry = decorCatalog.all.find(e => e.id === id)
        const grooves = entry.step === "knurl"
        const structure = entry.step === "texture"
        const lettering = entry.step === "emboss"
        const freeForm = freeFormReason(entry.step) || (structure ? textureReason : "")
        if (freeForm !== "") {
            showHint(freeForm)
            return
        }
        if (!Selection.singleFaceChosen) {
            decorWaiting = decorWaiting === id ? "" : id
            if (decorWaiting !== "" && Selection.filter !== "all" && Selection.filter !== "face") {
                Selection.filter = "all"
            }
            return
        }
        const item = Selection.items[0]
        if (entry.word === "logo") {
            root.flyout = ""
            shell.askLogo(item.body, item.number, Selection.clickedPoint(item.body))
            return
        }
        const curved = lettering && !DocumentModel.textStaysExact(item.body, item.number)
        const made = lettering ? DocumentModel.embossFace(item.body, item.number, entry.word, Selection.clickedPoint(item.body))
            : structure ? DocumentModel.textureFace(item.body, item.number, entry.word)
            : grooves ? DocumentModel.knurlFace(item.body, item.number, entry.word)
            : DocumentModel.perforateFace(item.body, item.number, entry.word)
        if (made === "") {
            showHint(lettering
                ? qsTr("Text needs a face with room for it, on a body that is not part of another body yet.")
                : structure
                ? qsTr("A structure needs a flat or round face of a body that is not part of another body yet.")
                : grooves
                ? qsTr("Grip grooves need the whole outside of a pin or a knob, on a body that is not part of another body yet.")
                : qsTr("A hole pattern needs a flat face of a body that is not part of another body yet."))
            return
        }
                root.flyout = ""
        Selection.chooseBodies([made])
        if (lettering) {
            root.rightTab = "object"
            Qt.callLater(() => rightPanel.focusText()) // typing replaces the word "Text"
        }
        showHint(curved ? qsTr("Type the words in the panel. The body is free-form now; its measures can still be changed in the earlier steps.")
                         : lettering ? qsTr("Type the words in the panel. Pull the text through the face to switch between raised and engraved.")
                         : structure ? qsTr("Structure pressed in; the body is free-form now. Choose another one, its depth and size in the panel.")
                         : grooves ? qsTr("Grip grooves cut. Type their number and depth in the panel, or push the arrow in.")
                         : qsTr("Hole pattern cut. Choose another pattern, the size and the bars in the panel."))
    }

    function roundVerticalChosen() {
        const made = DocumentModel.roundVerticalEdges(root.chosenBodies[0])
        if (made === "") {
            showHint(qsTr("This body has no vertical edges to round."))
            return
        }
        Selection.chooseBodies([made])
    }

    // Combines the chosen bodies: the one chosen first is changed, the others are the tools.
    function combine(way) {
        if (way === "split") {
            run("split") // says why when the body is free-form
            return
        }
        const made = way === "melt" ? DocumentModel.meltBodies(root.chosenBodies, "union")
                                    : DocumentModel.combineBodies(root.chosenBodies, way)
        if (made === "") {
            showHint(qsTr("Choose two or more bodies that are not part of another body yet."))
            return
        }
        root.flyout = ""
        Selection.chooseBodies([made])
        if (way === "melt") {
            root.tool = "size" // the arrow for the softness is shown by this tool
            rightPanel.showMelt()
            showHint(qsTr("Melted together into a free-form body. Pull the arrow or the slider for the softness."))
        }
    }

    function changeWords(name, text) {
        const step = DocumentModel.currentStep
        if (name === "font" && currentStyleName !== "regular"
                && DocumentModel.fontStyles(text).length > 0
                && DocumentModel.fontStyles(text).indexOf(currentStyleName) < 0) {
            DocumentModel.beginChange("font")
            DocumentModel.setStepText(step, "font", text)
            DocumentModel.setStepText(step, "style", "regular")
            DocumentModel.commitChange()
            showHint(qsTr("“%1” has no %2 style, so the lettering is regular again.")
                     .arg(text).arg(styleLabel(currentStyleName)))
            return
        }
        DocumentModel.setStepText(step, name, text)
    }

    function styleLabel(style) {
        switch (style) {
        case "bold": return qsTr("bold")
        case "italic": return qsTr("italic")
        case "boldItalic": return qsTr("bold italic")
        default: return qsTr("regular")
        }
    }

    // A shape that was just put down: lettering is typed right away.
    Connections {
        target: DocumentModel

        function onShapePlaced(step, type) {
            if (type === "text") {
                rightTab = "object"
                rightPanel.focusText()
            }
        }
    }

    Component.onCompleted: {
        if (AppOptions.showHistory) { // developer option, for screenshots
            DocumentModel.selectStep(0)
            DocumentModel.setStepValue(0, "width", "35")
            DocumentModel.setStepValue(0, "height", "2 cm + 5")
            DocumentModel.setBodyVisible(0, false)
            DocumentModel.setBodyVisible(0, true)
            DocumentModel.undo()
            historyOpen = true
        }
        if (AppOptions.showShapes) { // developer option, for screenshots
            flyout = "shapes"
        }
        if (AppOptions.camera !== "") { // developer option, for comparison images
            const v = AppOptions.camera.split(",").map(Number)
            if (v.length === 3 && v.every(x => !isNaN(x))) {
                viewport.setCamera(v[0], v[1], v[2])
            }
        }
        if (AppOptions.rightTab === "printer" || AppOptions.rightTab === "object") {
            rightTab = AppOptions.rightTab
        }
        viewport.snapGridShown = Preferences.snapGridShown
        viewport.fixedSnapStep = Preferences.snapStep
        if (!AppOptions.softShadows || !Preferences.softShadows) {
            viewport.ambientOcclusion = false
        }
        if (AppOptions.openMenu >= 0) {
            openMenuTimer.start()
        }
    }

    Timer {
        id: openMenuTimer

        interval: 300
        onTriggered: menuStrip.openMenu(AppOptions.openMenu)
    }

    Timer {
        id: hintTimer

        interval: 5000
    }

    Loader {
        active: root.isMac
        source: "NativeMenuBar.qml"
        onLoaded: {
            item.menuData = Qt.binding(() => root.menuModel)
            item.actionTriggered.connect(root.run)
        }
    }

    // ---- shortcuts (the menus of macOS bring their own) ------------------------------------
    Shortcut { sequence: "Shift+F"; onActivated: root.run("focus") }
    Shortcut { sequence: "Ctrl+Alt+P"; onActivated: root.run("rightpanel") }
    // F is "Round corner" in the sketch mode (AP-2.1e2): the two are never on together.
    Shortcut { sequence: "F"; enabled: !Sketch.active; onActivated: root.run("view.frame") }
    // Keyboard zoom (pflege P10); Ctrl/Cmd+plus stays free for UI scaling. Off while a drawing
    // tool is on: there "-" starts a typed number (two active shortcuts on one key fire neither).
    Shortcut { sequences: ["+", "=", "Shift+="]; enabled: !root.typing && !Sketch.toolActive; onActivated: root.run("view.zoomin") }
    Shortcut { sequence: "-"; enabled: !root.typing && !Sketch.toolActive; onActivated: root.run("view.zoomout") }
    Shortcut { sequence: "L"; enabled: Selection.singleFaceChosen && !Sketch.active; onActivated: root.run("view.lookat") }
    // The drawing tools of the sketch mode (AP-2.1c1); the keys mean something else outside it.
    Shortcut { sequence: "L"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.line") }
    Shortcut { sequence: "R"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.rectangle") }
    Shortcut { sequence: "C"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.circle") }
    Shortcut { sequence: "A"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.arc") }
    Shortcut { sequence: "S"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.slot") }
    Shortcut { sequence: "G"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.polygon") }
    Shortcut { sequence: "K"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.spline") }
    Shortcut { sequence: "T"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.trim") }
    Shortcut { sequence: "E"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.extend") }
    Shortcut { sequence: "O"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.offset") }
    Shortcut { sequence: "F"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.fillet") }
    // Mirror M and Pattern W (AP-2.1e3): plain M and W are free; Ctrl+M and Ctrl+W are other
    // sequences and do not clash.
    Shortcut { sequence: "M"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.mirror") }
    Shortcut { sequence: "W"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.pattern") }
    // Take over edge U (AP-2.1f): plain U is unused elsewhere (checked: no other single-key shortcut).
    Shortcut { sequence: "U"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.takeover") }
    Shortcut { sequence: "P"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.point") }
    Shortcut { sequence: "Q"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.kaleidoscope") }
    Shortcut { sequence: "X"; enabled: Sketch.active && !root.typing; onActivated: root.run("sketchtool.helper") }
    Shortcut { sequence: "Ctrl+A"; enabled: !root.isMac; onActivated: root.run("selectall") }
    Shortcut { sequence: "Ctrl+C"; enabled: !root.isMac && Selection.count > 0 && !root.typing; onActivated: root.run("copy") }
    Shortcut { sequence: "Ctrl+V"; enabled: !root.isMac && DocumentModel.canPaste && !root.typing; onActivated: root.run("paste") }
    Shortcut { sequence: "Delete"; enabled: Selection.count > 0 && !root.typing && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing; onActivated: root.run("delete") }
    // The curve (AP-2.1d): Backspace takes its last point back, Enter sets it. Backspace is "Delete"
    // otherwise, so the two are never on together (two active shortcuts on one key fire neither);
    // a sketch has nothing chosen to delete anyway.
    readonly property bool drawingCurve: Sketch.drawing && Sketch.tool === "spline"
    // Enter in mirror and pattern: on from choosing, or sets the pattern (AP-2.1e3).
    readonly property bool copyingSketch: Sketch.toolActive && (Sketch.tool === "mirror" || Sketch.tool === "pattern")
    Shortcut { sequence: "Backspace"; enabled: root.drawingCurve && !root.typing; onActivated: Sketch.removeLastPoint() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: (root.drawingCurve || root.copyingSketch) && !root.typing && !Handles.armed; onActivated: Sketch.acceptTyped() }
    // Enter with a closed area of the sketch chosen and no tool on (AP-2.3b2): pulls it into a body.
    // Never on together with the Enter above: that one needs a tool, this one needs none.
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: Sketch.active && !Sketch.toolActive && !root.typing && !Handles.armed
                 && Sketch.selectedRegion !== ""
        onActivated: root.pullRegion()
    }
    Shortcut { sequence: "Backspace"; enabled: Selection.count > 0 && !root.drawingCurve && !root.typing && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing; onActivated: root.run("delete") }
    Shortcut { sequence: "Ctrl+X"; enabled: !root.isMac && Selection.count > 0 && !root.typing; onActivated: root.run("cut") }
    Shortcut { sequence: "Ctrl+D"; enabled: !root.isMac && Selection.count > 0 && !root.typing; onActivated: root.run("duplicate") }
    Shortcut { sequence: "D"; enabled: Selection.count > 0 && !root.typing && !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing; onActivated: root.run("dropToBed") }
    Shortcut {
        sequence: "Escape"
        enabled: root.seating && !Sketch.engaged
        onActivated: root.seating = false
    }
    Shortcut {
        sequence: "Escape"
        enabled: Measure.enabled && !root.seating && !Sketch.engaged
        onActivated: Measure.enabled = false
    }
    Shortcut {
        sequence: "Escape"
        enabled: SectionView.enabled && !Measure.enabled && !root.seating && !Sketch.engaged && !root.typing
                 && !root.shelling && !root.pickingNeutral && !root.pickingSide
        onActivated: SectionView.enabled = false
    }
    Shortcut {
        sequence: "Escape"
        enabled: DocumentModel.repairing && !Measure.enabled && !root.seating && !Sketch.engaged
        onActivated: DocumentModel.cancelRepair()
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.pickingSide && !root.typing && !Handles.editing && !Gizmo.editing
                 && !Rotate.editing && !Scale.editing && !Placement.active && !root.seating
                 && !Sketch.engaged && !Measure.enabled && !DocumentModel.repairing
        onActivated: root.pickingSide = false
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.pickingNeutral && !root.typing && !Handles.editing && !Gizmo.editing
                 && !Rotate.editing && !Scale.editing && !Placement.active && !root.seating
                 && !Sketch.engaged && !Measure.enabled && !DocumentModel.repairing
        onActivated: {
            root.neutralStep = -1
            hintTimer.stop()
        }
    }
    // The tool "Hollow out": Esc leaves it (typing a wall is cancelled first).
    Shortcut {
        sequence: "Escape"
        enabled: root.shelling && !root.pickingNeutral && !root.typing && !Handles.editing && !Gizmo.editing && !Rotate.editing
                 && !Scale.editing && !Placement.active && !root.seating && !Sketch.engaged
                 && !Measure.enabled && !DocumentModel.repairing
        onActivated: {
            if (Handles.armed) {
                Handles.armed = false
            } else {
                root.shelling = false
                hintTimer.stop()
            }
        }
    }
    // The sketch mode (AP-2.1b): Esc ends a tool, then the sketch, or the choosing of the plane.
    // The other Esc shortcuts are off meanwhile: two active shortcuts on one key fire neither.
    Shortcut {
        sequence: "Escape"
        enabled: Sketch.engaged && !root.typing && !root.seating && !Placement.active
                 && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing
        onActivated: Sketch.escape()
        // Two enabled Esc shortcuts fire neither; say so in the log of a window test.
        onActivatedAmbiguously: console.warn("Esc of the sketch mode is ambiguous")
    }

    // Choosing again (AP-2.10e): while a step is repaired only faces (or edges) can be picked, and
    // the first one that is the right kind of the right body is the new target.
    property string filterBeforeRepair: "all"
    Connections {
        target: DocumentModel

        function onRepairChanged() {
            if (DocumentModel.repairing) {
                root.shelling = false
                root.neutralStep = -1
                root.filterBeforeRepair = Selection.filter
                Selection.clear()
                Selection.filter = DocumentModel.repairKind === "any" ? "all" : DocumentModel.repairKind
            } else if (Selection.filter === "face" || Selection.filter === "edge" || Selection.filter === "all") {
                Selection.filter = root.filterBeforeRepair
            }
        }
    }
    // The sketch mode says what is wrong as a hint, never as a dialog (AP-2.1b).
    Connections {
        target: Sketch

        function onNotice(code) {
            root.showHint(messageCatalog.sketchNotice(code, Sketch.noticeNumber))
        }
    }
    Binding { target: Sketch; property: "gridColour"; value: Theme.gridMajor }
    Binding { target: Sketch; property: "gridMajorColour"; value: Theme.fg4 }
    Binding { target: Sketch; property: "elementColour"; value: Theme.fg }
    // Elements that can still move (AP-2.2c1): the accent.
    Binding { target: Sketch; property: "freeColour"; value: Theme.accent }
    Binding { target: Sketch; property: "guideColour"; value: Theme.accentLine }
    Binding { target: Sketch; property: "markerColour"; value: Theme.accentLine }
    Binding { target: Sketch; property: "draftColour"; value: Theme.accent }
    Binding { target: Sketch; property: "trimColour"; value: Theme.bad }
    // The shading of the closed areas (AP-2.1g): the accent, made see-through by the controller.
    Binding { target: Sketch; property: "regionColour"; value: Theme.accent }
    // Elements that follow an edge of a body: the accent text colour (docs/08-gestaltung.md §2).
    Binding { target: Sketch; property: "linkedColour"; value: Theme.accentText }
    Connections {
        target: Selection

        function onChanged() {
            if (!DocumentModel.repairing || Selection.count === 0) {
                return
            }
            const item = Selection.items[Selection.count - 1]
            if (DocumentModel.completeRepair(item.body, item.kind, item.number)) {
                Selection.clear()
            } else {
                root.showHint(DocumentModel.repairKind === "any"
                              ? qsTr("Click a flat face, a straight edge or a tip of the body it was on.")
                              : DocumentModel.repairKind === "edge"
                              ? qsTr("Click an edge of the body this step works on.")
                              : qsTr("Click a face of the body this step works on."))
                Selection.clear()
            }
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: Selection.count > 0 && !root.typing && !Measure.enabled && !DocumentModel.repairing
                 && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !root.seating
                 && !Sketch.engaged && !root.shelling && !root.pickingNeutral && !root.pickingSide
                 && root.carriedPart === null
        onActivated: root.run("selectnone")
    }
    Shortcut { sequence: "Ctrl+M"; enabled: !root.isMac && !root.typing; onActivated: root.run("measures") }
    Shortcut { sequence: "P"; enabled: !Sketch.active; onActivated: root.run("orthographic") }
    Shortcut { sequence: "Home"; onActivated: root.run("view.home") }
    Shortcut { sequence: "1"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.front") }
    Shortcut { sequence: "2"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.back") }
    Shortcut { sequence: "3"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.left") }
    Shortcut { sequence: "4"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.right") }
    Shortcut { sequence: "5"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.top") }
    Shortcut { sequence: "6"; enabled: !Handles.armed && !Handles.editing && !Gizmo.editing && !Rotate.editing && !Scale.editing && !Sketch.toolActive && Sketch.selectedElements.length === 0; onActivated: root.run("view.bottom") }
    // A shape that was just put down waits for its sizes: digits type them (they are the views
    // again as soon as something else is chosen). Tab or Enter start typing, too.
    Repeater {
        model: ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ",", "."]

        delegate: Item {
            id: digit

            required property string modelData

            Shortcut {
                sequence: digit.modelData
                enabled: (Handles.armed || Handles.editing || Gizmo.editing || Rotate.editing
                          || Scale.editing) && !Sketch.toolActive
                         && !handleLayer.typing && !gizmoLayer.typing && !rotateLayer.typing
                         && !scaleLayer.typing && !distanceLayer.typing && !root.typing
                onActivated: Gizmo.editing ? gizmoLayer.startTyping(digit.modelData)
                             : Rotate.editing ? rotateLayer.startTyping(digit.modelData)
                             : Scale.editing ? scaleLayer.startTyping(digit.modelData)
                                             : handleLayer.startTyping(digit.modelData)
            }
        }
    }
    // While a drawing tool is on (AP-2.1c1) digits are for the numbers of the element being drawn,
    // never for the views (1 to 6): a number field opens at the pointer, or the key is taken.
    Repeater {
        model: ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ",", ".", "-"]

        delegate: Item {
            id: sketchDigit

            required property string modelData

            Shortcut {
                sequence: sketchDigit.modelData
                enabled: Sketch.toolActive && !sketchLayer.typing && !root.typing
                onActivated: sketchLayer.startTyping(sketchDigit.modelData)
            }
        }
    }
    // A digit with chosen sketch elements and no tool on (AP-2.2b) opens the field for a measure
    // of them; what is typed then goes into that field.
    Repeater {
        model: ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ",", ".", "-"]

        delegate: Item {
            id: measureDigit

            required property string modelData

            Shortcut {
                sequence: measureDigit.modelData
                enabled: !Sketch.toolActive && Sketch.selectedElements.length > 0
                         && Sketch.measureKindForSelection() !== "" && !measureLayer.typing && !root.typing
                onActivated: measureLayer.startMeasure(measureDigit.modelData)
            }
        }
    }
    Shortcut {
        sequences: ["Tab", "Return", "Enter"]
        enabled: Handles.armed && !Handles.editing && !root.typing && !root.drawingCurve
        onActivated: handleLayer.startTyping("")
    }
    // Arrow keys move the chosen body by 1 mm (with Shift 10 mm) along the axis of the bed that
    // is closest to the way on screen; Page up and Page down lift and lower it (like Tinkercad).
    readonly property bool nudgeKeys: Selection.count > 0 && root.tool !== "select" && !root.typing
                                       && !(root.activeFocusItem && root.activeFocusItem.takesArrowKeys === true)
                                      && !Gizmo.editing && !Handles.editing && !Rotate.editing
                                      && !Scale.editing
    Shortcut { sequence: "Left"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(-1, 0, 0, false) }
    Shortcut { sequence: "Right"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(1, 0, 0, false) }
    Shortcut { sequence: "Up"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 1, 0, false) }
    Shortcut { sequence: "Down"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, -1, 0, false) }
    Shortcut { sequence: "PgUp"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 0, 1, false) }
    Shortcut { sequence: "PgDown"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 0, -1, false) }
    Shortcut { sequence: "Shift+Left"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(-1, 0, 0, true) }
    Shortcut { sequence: "Shift+Right"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(1, 0, 0, true) }
    Shortcut { sequence: "Shift+Up"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 1, 0, true) }
    Shortcut { sequence: "Shift+Down"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, -1, 0, true) }
    Shortcut { sequence: "Shift+PgUp"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 0, 1, true) }
    Shortcut { sequence: "Shift+PgDown"; enabled: root.nudgeKeys; onActivated: Gizmo.nudge(0, 0, -1, true) }
    Shortcut { sequence: "Ctrl+K"; onActivated: root.run("search") }
    Shortcut { sequence: "Ctrl+,"; onActivated: root.run("settings") }
    Shortcut { sequence: "Ctrl+Q"; enabled: !root.isMac; onActivated: root.run("quit") }
    Shortcut { sequence: "Ctrl+N"; enabled: !root.isMac; onActivated: root.run("new") }
    Shortcut { sequence: "Ctrl+O"; enabled: !root.isMac; onActivated: root.run("open") }
    Shortcut { sequence: "Ctrl+E"; enabled: !root.isMac; onActivated: root.run("export") }
    Shortcut { sequence: "Ctrl+W"; enabled: !root.isMac; onActivated: root.run("close") }
    // Between the tabs: ⌃Tab and ⌘⇧] on the Mac (Qt calls the Control key "Meta" there), Ctrl+Tab
    // and Ctrl+Page down on Linux; with Shift, or Page up / ⌘⇧[, the other way round.
    Shortcut {
        sequences: root.isMac ? ["Meta+Tab", "Ctrl+Shift+]"] : ["Ctrl+Tab", "Ctrl+PgDown"]
        enabled: Files.tabs.length > 1
        onActivated: root.run("nexttab")
    }
    Shortcut {
        sequences: root.isMac ? ["Meta+Shift+Tab", "Ctrl+Shift+["] : ["Ctrl+Shift+Tab", "Ctrl+PgUp"]
        enabled: Files.tabs.length > 1
        onActivated: root.run("prevtab")
    }
    Shortcut { sequence: "Ctrl+S"; enabled: !root.isMac; onActivated: root.run("save") }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: !root.isMac; onActivated: root.run("saveas") }
    // Undo and redo: on macOS the menu of the system carries them.
    Shortcut { sequence: "Ctrl+Z"; enabled: !root.isMac && root.undoAvailable; onActivated: root.run("undo") }
    Shortcut {
        sequences: ["Ctrl+Y", "Ctrl+Shift+Z"]
        enabled: !root.isMac && root.redoAvailable
        onActivated: root.run("redo")
    }

    // ---- layout (docs/08-gestaltung.md §1) ----------------------------------------------------
    // Everything visible lives in `shell`, which is made larger or smaller as a whole when the
    // person sets another scale (80 to 200 %): no restart, and the layout works with the window
    // size divided by the scale.
    Item {
        id: shell

        width: root.width / root.uiFactor
        height: root.height / root.uiFactor
        scale: root.uiFactor
        transformOrigin: Item.TopLeft

    MenuStrip {
        id: menuStrip

        anchors.top: parent.top
        width: parent.width
        menus: root.menuModel
        inWindowMenus: !root.isMac
        printerText: qsTr("%1 · %2 mm").arg(root.printerTitle).arg(root.bedText)
        onActionTriggered: id => root.run(id)
        onSearchRequested: root.run("search")
        onSettingsRequested: root.run("settings")
        onPrinterRequested: {
            root.rightTab = "printer"
            root.focusMode = false
        }
    }

    // In the browser there is no file system of the person's own: opening picks a file with the
    // browser's chooser, saving and exporting write into the page and hand the file over as a
    // download (AP-6.7c).
    function askOpen() {
        if (Platform.browser) {
            BrowserFiles.pick(".fission,.fissionpart", "open")
        } else {
            openDialog.open()
        }
    }

    // A project opens in a tab, a building block goes into the library and the hand (AP-5.3d).
    function openAny(file) {
        if (file.toString().toLowerCase().endsWith(".fissionpart")) {
            MyParts.openFile(file)
        } else {
            Files.openFrom(file)
        }
    }

    // Gives a building block of one's own away as a file.
    property string partToSave: ""
    function askPartFile(key, name) {
        const file = name.replace(/[\\/:*?"<>|]/g, " ").trim() + ".fissionpart"
        shell.partToSave = key
        if (Platform.browser) {
            const scratch = BrowserFiles.scratchFile(file)
            if (MyParts.saveAs(key, scratch)) {
                BrowserFiles.download(scratch, file)
            }
        } else {
            partDialog.currentFile = StandardPaths.writableLocation(StandardPaths.DocumentsLocation) + "/" + encodeURIComponent(file)
            partDialog.open()
        }
    }

    FileDialog {
        id: partDialog

        title: qsTr("Save building block as a file")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "fissionpart"
        nameFilters: [qsTr("Building blocks (*.fissionpart)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: {
            if (MyParts.saveAs(shell.partToSave, selectedFile)) {
                root.showHint(qsTr("Building block saved as a file. Whoever opens it finds it in “My building blocks”."))
            }
        }
    }

    // What the next picture becomes (the card that opens then can change it).
    property string pictureUse: "outline"
    property bool pictureOnFace: false

    // "Relief from picture…" and "Lithophane from picture…" (AP-4.6): only pictures are offered.
    function askPicture(use, onFace) {
        shell.logoFace = null
        shell.pictureUse = use
        shell.pictureOnFace = onFace
        if (Platform.browser) {
            BrowserFiles.pick(".png,.jpg,.jpeg,.bmp,.gif,.tif,.tiff", "import")
        } else {
            pictureDialog.open()
        }
    }

    // The face the next SVG file goes on as a logo (AP-4.4e), or null: { body, number, clicked };
    // { step } when the logo of a step gets another file.
    property var logoFace: null

    function askLogo(body, number, clicked) {
        shell.logoFace = { body: body, number: number, clicked: clicked }
        shell.chooseLogo()
    }

    function askOtherLogo(step) {
        shell.logoFace = { step: step }
        shell.chooseLogo()
    }

    function chooseLogo() {
        if (Platform.browser) {
            BrowserFiles.pick(".svg", "import")
        } else {
            logoDialog.open()
        }
    }

    function askImport() {
        shell.logoFace = null
        shell.pictureUse = "outline"
        shell.pictureOnFace = false
        if (Platform.browser) {
            BrowserFiles.pick(".step,.stp,.iges,.igs,.stl,.obj,.3mf,.svg,.dxf,.png,.jpg,.jpeg,.bmp,.gif,.tif,.tiff", "import")
        } else {
            importDialog.open()
        }
    }

    function askSaveAs() {
        if (Platform.browser) {
            const name = Files.fileName !== "" ? Files.fileName : "Fission359"
            Files.saveTo(BrowserFiles.scratchFile(name + ".fission"))
        } else {
            saveDialog.open()
        }
    }

    // "Open in slicer" (AP-3.5): the 3MF goes to a temporary file and the slicer is started with
    // it when it is written (see onFinished). In the browser the file is downloaded instead.
    property bool slicerOpening: false

    function openInSlicer() {
        const name = Files.fileName !== "" ? Files.fileName.replace(/\.[^.]*$/, "") : "Fission359"
        if (Platform.browser) {
            root.slicerOpening = true
            shell.exportTo(BrowserFiles.scratchFile(name + ".3mf"))
            return
        }
        if (Slicers.installed.length === 0) {
            const info = Slicers.missingInfo("")
            root.showHint(qsTr("%1 is not installed. You can get it at %2. Or save the file with Export.")
                              .arg(info.name).arg(info.url))
            return
        }
        root.slicerOpening = true
        shell.exportTo(Slicers.tempFile(name))
    }

    function askExport() {
        if (Platform.browser) {
            const name = Files.fileName !== "" ? Files.fileName : "Fission359"
            shell.exportTo(BrowserFiles.scratchFile(name + "." + root.exportFormat))
        } else {
            exportDialog.open()
        }
    }

    Connections {
        target: BrowserFiles

        function onPicked(file, purpose) {
            if (purpose === "open") {
                shell.openAny(file)
            } else {
                Importer.importFrom(file)
            }
        }
    }

    Connections {
        target: Files
        enabled: Platform.browser

        function onSaveFinished(ok) {
            if (ok) {
                BrowserFiles.download("file://" + Files.filePath, Files.fileName + ".fission")
            }
        }
    }

    FileDialog {
        id: openDialog

        title: qsTr("Open")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Fission359 files (*.fission *.fissionpart)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: shell.openAny(selectedFile)
    }

    FileDialog {
        id: importDialog

        title: qsTr("Import")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("STEP, IGES, STL, OBJ, 3MF, SVG, DXF and picture files (*.step *.stp *.iges *.igs *.stl *.obj *.3mf *.svg *.dxf *.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: Importer.importFrom(selectedFile)
    }

    FileDialog {
        id: pictureDialog

        title: qsTr("Choose a picture")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Pictures (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        onAccepted: Importer.importFrom(selectedFile)
    }

    FileDialog {
        id: logoDialog

        title: qsTr("Choose a logo")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Drawings (*.svg)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        onAccepted: Importer.importFrom(selectedFile)
        onRejected: shell.logoFace = null
    }

    // A file dropped on the window: a project opens, a STEP, IGES, STL, OBJ, 3MF, SVG, DXF or picture file is imported.
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: drop => {
            shell.logoFace = null
            shell.pictureUse = "outline"
            shell.pictureOnFace = false
            for (let i = 0; i < drop.urls.length; ++i) {
                const url = drop.urls[i]
                if (/\.fission(part)?$/i.test(url.toString())) {
                    shell.openAny(url)
                } else {
                    Importer.importFrom(url)
                }
            }
            drop.accept()
        }
    }

    FileDialog {
        id: saveDialog

        title: qsTr("Save")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "fission"
        nameFilters: [qsTr("Fission359 files (*.fission)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: Files.saveTo(selectedFile)
    }

    // The file name for an export is asked after the choices on the card, by the system.
    property string exportFormat: "3mf"
    property string exportQuality: "normal"
    property bool exportOnlyChosen: false
    property real exportChord: 0.01
    property real exportAngle: 5.0
    property bool exportArrange: false

    FileDialog {
        id: exportDialog

        title: qsTr("Export")
        fileMode: FileDialog.SaveFile
        defaultSuffix: root.exportFormat
        nameFilters: {
            switch (root.exportFormat) {
            case "stl": return [qsTr("STL files (*.stl)")]
            case "obj": return [qsTr("OBJ files (*.obj)")]
            case "step": return [qsTr("STEP files (*.step *.stp)")]
            case "glb": return [qsTr("GLB files (*.glb)")]
            case "usdz": return [qsTr("USDZ files (*.usdz)")]
            case "svg": return [qsTr("SVG files (*.svg)")]
            case "dxf": return [qsTr("DXF files (*.dxf)")]
            case "png": return [qsTr("PNG pictures (*.png)")]
            default: return [qsTr("3MF files (*.3mf)")]
            }
        }
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        onAccepted: shell.exportTo(selectedFile)
    }

    FilamentWords {
        id: filamentWords
    }

    // Pictures and the turntable for sharing (AP-5.5).
    FileDialog {
        id: shareDialog

        title: qsTr("Share")
        fileMode: FileDialog.SaveFile
        defaultSuffix: shareCard.kind === "image" ? "png" : "gif"
        nameFilters: shareCard.kind === "image" ? [qsTr("PNG pictures (*.png)")] : [qsTr("GIF animations (*.gif)")]
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        onAccepted: shell.shareTo(selectedFile)
    }

    function askShare() {
        if (Platform.browser) {
            const name = Files.fileName !== "" ? Files.fileName.replace(/\.[^.]*$/, "") : "Fission359"
            shell.shareTo(BrowserFiles.scratchFile(name + (shareCard.kind === "image" ? ".png" : ".gif")))
        } else {
            shareDialog.open()
        }
    }

    function shareTo(file) {
        if (shareCard.kind === "image") {
            Share.savePicture(file, shareCard.factor, shareCard.transparent)
        } else {
            Share.saveTurntable(file)
        }
    }

    Connections {
        target: Share

        function onFinished(code, path, width, height, bytes) {
            switch (code) {
            case "":
                if (Platform.browser) {
                    BrowserFiles.download("file://" + path, path.substring(path.lastIndexOf("/") + 1))
                }
                root.shareOpen = false
                root.exportOpen = false
                root.showHint(path.toLowerCase().endsWith(".gif")
                              ? qsTr("Turntable saved: %1 × %2 pixels, %3 MB.").arg(width).arg(height).arg(Numbers.format(bytes / 1000000, 1))
                              : qsTr("Picture saved: %1 × %2 pixels.").arg(width).arg(height))
                break
            case "cancelled": root.showHint(qsTr("Cancelled. Nothing was saved.")); break
            case "nothing": root.showHint(qsTr("There is no visible body to show. Make one visible first.")); break
            case "cannotDraw": root.showHint(qsTr("The graphics card has not enough memory for this. Choose the smaller size.")); break
            default: root.showHint(qsTr("The file could not be saved. Choose another folder."))
            }
        }
    }

    function exportTo(file) {
        if (root.exportFormat === "png") {
            Share.savePictureOfWidth(file, exportCard.imageWidth, exportCard.imageTransparent)
            return
        }
        if (root.exportFormat === "svg" || root.exportFormat === "dxf") {
            const face = Selection.items.length === 1 ? Selection.items[0] : null
            if (face !== null) {
                Exporter.startOutline(root.exportFormat, face.body, face.number, file)
            }
            return
        }
        const names = {}
        for (let i = 0; i < DocumentModel.bodies.length; ++i) {
            names[DocumentModel.bodyIdAt(i)] = root.bodyName(i)
        }
        Exporter.setFilaments(DocumentModel.printerColours)
        Exporter.setFilamentNames(filamentWords.exportNames())
        Exporter.setPlateBed(root.exportArrange ? DocumentModel.bedX : 0, root.exportArrange ? DocumentModel.bedY : 0)
        Exporter.start(root.exportFormat, root.exportQuality,
                       root.exportOnlyChosen ? root.chosenBodies : [], file, names,
                       root.exportChord, root.exportAngle,
                       exportCard.changeHeight > 0
                           ? [{ height: exportCard.changeHeight, color: exportCard.changeColor }] : [])
    }

    Connections {
        target: Exporter

        function onFinished(code, path, bodies) {
            if (code === "" && Missions.active) { root.exportedMission = Missions.id }
            if (code === "" && Platform.browser) {
                const slash = path.lastIndexOf("/")
                BrowserFiles.download("file://" + path, path.substring(slash + 1))
            }
            if (root.slicerOpening) {
                root.slicerOpening = false
                if (code === "") {
                    if (Platform.browser) {
                        root.showHint(qsTr("A browser cannot start a slicer. The file is downloaded: open it in your slicer."))
                    } else {
                        const result = Slicers.open("", "file://" + path)
                        root.showHint(result === "" ? qsTr("Opened in the slicer.")
                                                    : qsTr("The slicer could not be started. Save the file with Export instead."))
                    }
                    root.exportOpen = false
                    return
                }
            }
            if (code === "" && root.exportFormat !== "svg" && root.exportFormat !== "dxf") {
                root.showHint(qsTr("%n body(ies) exported.", "", bodies))
                root.exportOpen = false
            } else if (code === "") {
                root.showHint(qsTr("Outline exported."))
                root.exportOpen = false
            }
        }
    }

    MeasureCard {
        id: measureCard

        visible: Measure.enabled
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        onCloseRequested: Measure.enabled = false
    }

    SectionCard {
        id: sectionCard

        visible: SectionView.enabled
        anchors.top: docTabs.bottom
        anchors.topMargin: Measure.enabled ? 330 : 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        onCloseRequested: SectionView.enabled = false
    }

    PrintCheckCard {
        id: printCheckCard

        visible: PrintCheck.enabled
        maxHeight: Math.max(240, root.height - y - 44)
        anchors.top: docTabs.bottom
        anchors.topMargin: Measure.enabled ? 330 : SectionView.enabled ? 280 : 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        onCloseRequested: PrintCheck.enabled = false
        onOrientRequested: body => {
            PrintOrientation.run(body)
            PrintOrientation.enabled = true
        }
        onSplitRequested: body => root.splitForPrintOf(body)
    }

    OrientationCard {
        id: orientationCard

        visible: PrintOrientation.enabled
        maxHeight: Math.max(240, root.height - y - 44)
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: printCheckCard.visible ? printCheckCard.left : parent.right
        anchors.rightMargin: printCheckCard.visible ? 10 : 16
        z: 19
        onCloseRequested: PrintOrientation.enabled = false
    }

    Connections {
        target: PrintOrientation

        function onNothingToTurn() {
            root.showHint(qsTr("There is nothing to turn: no body is shown."))
        }
    }

    Connections {
        target: PrintCheck

        function onNothingToCheck() {
            root.showHint(qsTr("There is nothing to check: no body is shown."))
        }
    }

    Connections {
        target: SectionView

        function onNothingToCut() {
            root.showHint(qsTr("There is nothing to cut: no body is shown."))
        }
    }

    SvgImportCard {
        id: svgImportCard

        visible: false
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        onCloseRequested: {
            visible = false
            Importer.cancelSvg()
        }
        onImportRequested: widthMm => {
            visible = false
            Importer.importSvg(widthMm)
        }
    }

    ImageImportCard {
        id: imageImportCard

        visible: false
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        onCloseRequested: {
            visible = false
            Importer.cancelSvg()
        }
        onImportRequested: (widthMm, threshold, lightInk, evenOut) => {
            visible = false
            Importer.importImage(widthMm, threshold, lightInk, evenOut)
        }
        onCutterRequested: (widthMm, threshold, lightInk, evenOut) => {
            visible = false
            Importer.importCutter(widthMm, threshold, lightInk, evenOut)
        }
        onReliefRequested: (use, shape, size) => {
            visible = false
            Importer.importRelief(use, shape, size)
        }
        room: {
            const item = visible && Selection.singleFaceChosen ? Selection.items[0] : undefined
            DocumentModel.bodies // again when the body changed
            return item !== undefined ? DocumentModel.reliefRoom(item.body, item.number) : { ok: false }
        }
        onFaceReliefRequested: (side, size) => {
            const place = room // it is only known while the card is open
            visible = false
            if (!Importer.importFaceRelief(place.body, place.face, side, size)) {
                root.showHint(qsTr("A relief needs a flat face of a body that is not part of another body yet."))
            }
        }
    }

    Connections {
        target: Importer

        function onImageReady(fileName, widthPx, heightPx, threshold, unevenLight) {
            imageImportCard.open(fileName, widthPx, heightPx, threshold, unevenLight, shell.pictureUse, shell.pictureOnFace)
            imageImportCard.visible = true
        }

        // The new relief is chosen: its values stand in the right column, its width at the handle.
        function onFinished(code, fileName, bodies, notes) {
            if (code === "" && notes.logo) {
                root.rightTab = "object"
                root.tool = "size"
                Selection.chooseBodies([notes.body])
                showHint(notes.freeForm
                    ? qsTr("Logo raised. The body is free-form now; its measures can still be changed in the earlier steps.")
                    : qsTr("Logo raised. Pull it through the face to engrave it. Type its width and place in the panel."))
            }
            if (code === "" && notes.cutters > 0) {
                root.cutterMade(notes.body)
                if (notes.left > 0) {
                    showHint(qsTr("The picture has very many separate shapes. The %1 largest got a cookie cutter; the others are in the sketch.").arg(notes.cutters))
                } else if (notes.cutters > 1) {
                    showHint(qsTr("%n cookie cutters made, one round every separate shape.", "", notes.cutters))
                }
            }
            if (code === "" && notes.relief) {
                if (Selection.filter === "face") {
                    Selection.filter = "all" // a face was asked for; now the body is chosen
                }
                root.tool = "size"
                Selection.chooseBodies([notes.body])
            }
        }

        function onSvgReady(fileName, widthMm, heightMm) {
            if (shell.logoFace !== null) {
                const face = shell.logoFace
                shell.logoFace = null
                if (face.step !== undefined) {
                    Importer.replaceLogo(face.step)
                } else {
                    Importer.importLogo(face.body, face.number, face.clicked)
                }
                return
            }
            svgImportCard.open(fileName, widthMm, heightMm)
            svgImportCard.visible = true
        }
    }

    VersionsCard {
        id: versionsCard

        visible: root.versionsOpen
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        maxHeight: statusBar.y - y - 10
        z: 19
        onCloseRequested: root.versionsOpen = false
        onHintRequested: text => root.showHint(text)
        onSaveRequested: root.run("save")
    }

    ShareCard {
        id: shareCard

        visible: root.shareOpen
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        viewWidth: viewport.width
        viewHeight: viewport.height
        onCloseRequested: root.shareOpen = false
        onSaveRequested: shell.askShare()
    }

    OwnPartCard {
        id: ownPartCard

        objectName: "ownPartCard"
        visible: MyParts.open
        maxHeight: parent.height - y - 40 // the status bar stays free
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        catalog: messageCatalog
        recipe: root.recipeList
        valueLabel: name => root.valueLabel(name)
        picking: root.pickingSide
        onPickRequested: root.pickingSide = !root.pickingSide
        onCloseRequested: MyParts.close()

        // The side it will stand on stays lit in the view.
        readonly property string sideBody: MyParts.open && MyParts.draft.side > 0 ? MyParts.draft.body : ""
        readonly property int sideFace: sideBody !== "" ? MyParts.draft.side : 0
        onSideBodyChanged: viewport.markFace(sideBody, sideFace)
        onSideFaceChanged: viewport.markFace(sideBody, sideFace)
    }

    NoticeCard {
        id: removedPartCard

        objectName: "removedPartCard"
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        z: 21
        onChosen: id => {
            if (id === "undo") {
                MyParts.undoRemove()
            }
        }
    }

    ExportCard {
        id: exportCard

        visible: root.exportOpen
        maxHeight: parent.height - y - 40 // the status bar stays free
        viewWidth: viewport.width
        viewHeight: viewport.height
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 19
        anyChosen: root.chosenBodies.length > 0
        faceChosen: Selection.singleFaceChosen
        faceFreeForm: Selection.singleFaceChosen && DocumentModel.isFreeForm(Selection.items[0].body)
        bodyCount: root.exportOpen && DocumentModel.bodies ? Exporter.exportableCount(exportCard.onlyChosen && exportCard.anyChosen ? root.chosenBodies : []) : 0
        freeFormNames: root.exportOpen && DocumentModel.bodies
            ? Exporter.freeFormIds(exportCard.onlyChosen && exportCard.anyChosen ? root.chosenBodies : []).map(id => root.bodyName(DocumentModel.bodyIndexOf(id))) : []
        onCloseRequested: root.exportOpen = false
        chosenIds: root.chosenBodies
        onSlicerRequested: (quality, onlyChosen, chordMm, angleDegrees) => {
            root.exportChord = chordMm
            root.exportAngle = angleDegrees
            root.exportArrange = false
            root.exportFormat = "3mf"
            root.exportQuality = quality
            root.exportOnlyChosen = onlyChosen
            shell.openInSlicer()
        }
        onExportRequested: (format, quality, onlyChosen, chordMm, angleDegrees, arrange) => {
            root.exportChord = chordMm
            root.exportAngle = angleDegrees
            root.exportArrange = arrange
            root.exportFormat = format
            root.exportQuality = quality
            root.exportOnlyChosen = onlyChosen
            shell.askExport()
        }
    }

    // What happens to the 3D view when a file replaces the document: nothing chosen any more.
    Connections {
        target: DocumentModel

        function onDocumentReplaced() {
            Selection.clear()
            Handles.armed = false
        }
    }

    Connections {
        target: Files

        function onOpened() {
            root.startOpen = false
        }
    }

    StartPage {
        id: startPage
        objectName: "startPage"

        visible: root.startOpen
        anchors.top: docTabs.bottom
        anchors.bottom: statusBar.top
        width: parent.width
        z: 15
        onCloseRequested: root.startOpen = false
        onNewRequested: if (Files.newDocument()) root.startOpen = false
        onOpenRequested: path => { if (Files.openPath(path)) root.startOpen = false }
        onAskOpenRequested: root.run("open")
        onExampleRequested: id => root.openExample(id)
        onCombinationRequested: id => {
            if (Files.newDocument() && Kits.startCombination(id)) {
                root.startOpen = false
                root.kitOpened()
            }
        }
        onTargetRequested: target => root.startWith(target)
        onMissionRequested: (id, again) => root.startMission(id, again)
    }

    MeasureTipsCard {
        objectName: "measureTips"
        visible: root.measureTips && Sketch.active && !root.startOpen
        anchors.top: docTabs.bottom
        anchors.topMargin: 70
        anchors.right: parent.right
        anchors.rightMargin: 16
        z: 13
        onCloseRequested: root.measureTips = false
    }

    Connections {
        target: Sketch

        function onStateChanged() {
            if (!Sketch.active && !Sketch.picking) {
                root.measureTips = false
            }
        }
    }

    FirstRunCard {
        id: firstRunCard

        visible: AppOptions.firstRun && !Preferences.firstRunDone && !fileNotices.rescueShown
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        z: 23
        onOtherPrinterRequested: {
            root.rightTab = "printer"
            root.focusMode = false
        }
        onMissionRequested: if (Missions.list.length > 0) root.startMission(Missions.list[0].id, false)
    }

    MissionPointer {
        anchors.fill: parent
        z: 14 // below the start page and the cards that lie over the window
        scope: root.contentItem
        viewport: viewport
        busy: Missions.interfaceState.busy === true
    }

    CommandPalette {
        id: commandPalette

        visible: root.searchOpen
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        z: 24
        source: root.searchResults
        onVisibleChanged: if (visible) open()
        onCloseRequested: root.searchOpen = false
        onChosen: id => {
            root.searchOpen = false
            root.runCommand(id)
        }
    }

    SettingsPage {
        id: settingsPage

        visible: root.settingsOpen
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        z: 22
        onCloseRequested: root.settingsOpen = false
        onPrinterRequested: {
            root.settingsOpen = false
            root.rightTab = "printer"
            root.focusMode = false
        }
    }

    // The cards for problems with files, rescued work and failed exports (rule 5).
    // "Distort" asks before anything happens (rule 11, UX 7.2): roundings and holes become oval.
    NoticeCard {
        id: distortCard

        objectName: "distortCard"
        anchors.top: docTabs.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        z: 21

        function ask() {
            if (root.chosenBodies.length !== 1) {
                root.showHint(qsTr("Choose one body first."))
                return
            }
            root.flyout = ""
            show(qsTr("Roundings and holes become oval. Would you rather stretch the body?"),
                 [{ id: "stretch", text: qsTr("Stretch instead"), primary: true },
                  { id: "distort", text: qsTr("Distort anyway") }], root.chosenBodies[0])
        }

        onChosen: (id, body) => {
            if (id === "distort") {
                root.deformChosen(body, "distort")
            } else {
                Selection.chooseBodies([body])
                root.tool = "size"
                root.showHint(qsTr("Click a face and pull it: the body gets longer, roundings and holes keep their shape."))
            }
        }
    }

    FileNotices {
        id: fileNotices

        anchors.fill: parent
        catalog: messageCatalog
        below: docTabs
        z: 21
        onHintRequested: text => root.showHint(text)
        onSaveAsRequested: shell.askSaveAs()
    }

    DocTabs {
        id: docTabs

        anchors.top: menuStrip.bottom
        width: parent.width
        tabs: Files.tabs
        canUndo: DocumentModel.canUndo
        canRedo: DocumentModel.canRedo
        undoTip: DocumentModel.canUndo ? qsTr("Undo: %1").arg(root.historyText(DocumentModel.nextUndo)) : ""
        redoTip: DocumentModel.canRedo ? qsTr("Redo: %1").arg(root.historyText(DocumentModel.nextRedo)) : ""
        onUndoRequested: root.run("undo")
        onRedoRequested: root.run("redo")
        onHomeRequested: root.startOpen = !root.startOpen
        onNewDocumentRequested: root.run("new")
        onTabClicked: index => Files.switchTab(index)
        onCloseRequested: index => Files.closeTab(index)
        onExportRequested: root.run("export")
    }

    // A building block on its way from the library into the view (AP-5.3).
    PartDragLayer {
        id: partDrag

        anchors.fill: parent
        z: 30
        view: viewport
        onPlaced: group => root.partPlaced(group)
        onTooEarly: root.showHint(qsTr("One moment, still calculating."))
    }

    // A building block from a file follows the pointer until the next click.
    MouseArea {
        id: carryArea

        anchors.fill: middle
        z: 29
        enabled: root.carriedPart !== null
        visible: enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton

        function follow(x, y) {
            const spot = mapToItem(null, x, y)
            partDrag.moveTo(root.carriedPart, spot.x, spot.y)
        }
        onPositionChanged: mouse => follow(mouse.x, mouse.y)
        onClicked: mouse => {
            follow(mouse.x, mouse.y)
            if (Parts.active) { // beside the view it stays in the hand
                root.carriedPart = null
                partDrag.drop()
            }
        }
        // The wheel still brings the view nearer.
        onWheel: wheel => wheel.accepted = false
    }
    Connections {
        target: Parts

        function onPartsChanged() { root.carriedPart = null }
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.carriedPart !== null && !partDrag.active && !Placement.active
        onActivated: root.carriedPart = null
    }
    Connections {
        target: partDrag

        // Esc took it back while it was in the view or beside it.
        function onCancelledChanged() {
            if (partDrag.cancelled && root.carriedPart !== null) {
                root.carriedPart = null
                partDrag.cancel()
            }
        }
    }

    Item {
        id: middle

        anchors.top: docTabs.bottom
        anchors.bottom: statusBar.top
        width: parent.width

        KitPanel {
            width: root.leftWidth
            height: parent.height
            visible: Kits.open
            problemText: root.problemText
        }

        LeftPanel {
            id: leftPanel

            width: root.leftWidth
            height: parent.height
            visible: root.leftWidth > 0 && !Kits.open
            documentName: root.documentName
            tab: root.leftTab
            bodies: root.bodyList
            bedVisible: root.bedVisible
            bedText: root.bedText
            recipe: root.recipeList
            currentStep: DocumentModel.currentStep
            measuresOpen: root.measuresOpen
            catalog: messageCatalog
            onMeasuresOpenRequested: open => root.measuresOpen = open
            onTabRequested: tab => root.leftTab = tab
            onAddRequested: root.flyout = "shapes"
            deletion: root.pendingDeletion
            onStepRequested: index => DocumentModel.selectStep(DocumentModel.currentStep === index ? -1 : index)
            // "Change value" under a problem: the step is chosen and the cursor goes into the field
            // the problem is about, its text selected, so that typing replaces it (Pflege P19).
            onValueEditRequested: (index, field) => {
                if (DocumentModel.currentStep !== index) {
                    DocumentModel.selectStep(index)
                }
                root.rightTab = "object"
                Qt.callLater(() => rightPanel.focusValue(field))
            }
            onStepHovered: (index, on) => viewport.lightUpBodies(on ? [DocumentModel.bodyOfStep(index)] : [])
            onStepRenamed: (index, text) => DocumentModel.setStepLabel(index, text)
            onStepOpenRequested: index => Sketch.reopen(index)
            onStepHideRequested: (index, hide) => DocumentModel.setStepSuppressed(index, hide)
            onStepRepairRequested: index => DocumentModel.startRepair(index)
            onStepProblemActionRequested: (index, id) => {
                if (id === "useMaximum") {
                    DocumentModel.useMaximum(index)
                } else if (id === "useMinimum") {
                    DocumentModel.useMinimum(index)
                } else if (id === "fitText") {
                    if (!DocumentModel.fitText(index)) {
                        root.showHint(qsTr("This text has no room on the face, not even in small letters. Shorten it or choose a bigger face."))
                    }
                } else if (id === "placeTextAnew") {
                    DocumentModel.placeTextAnew(index)
                } else if (id === "halveValue") {
                    DocumentModel.halveValue(index)
                } else if (id === "nextTip") {
                    DocumentModel.putOnNearestTip(index)
                } else if (id === "makeFlush") {
                    DocumentModel.setStepText(index, "fuzzy", "yes")
                } else if (id === "copyDetails") {
                    DocumentModel.copyProblemDetails(index)
                }
            }
            groups: DocumentModel.groups
            onGroupRenamed: (id, text) => DocumentModel.renameGroup(id, text)
            onKitRequested: group => root.openKit(group)
            onOwnPartRequested: body => root.savePart(body)
            onOwnPartOfGroupRequested: group => root.savePart(MyParts.bodyOfGroup(group))
            onOwnPartRenamed: (key, text) => MyParts.rename(key, text)
            onOwnPartDeleted: key => MyParts.remove(key)
            onOwnPartFileRequested: (key, name) => shell.askPartFile(key, name)
            onGroupDissolved: id => DocumentModel.dissolveGroup(id)
            onGroupDeleteRequested: id => root.requestDeletion(DocumentModel.deletionOfGroup(id), true)
            onPartChosen: key => root.addPart(key)
            onPartDragged: (part, x, y) => partDrag.moveTo(part, x, y)
            onPartDropped: partDrag.drop()
            onPartDragCancelled: partDrag.cancel()
            onStepDeleteRequested: index => root.requestDeletion(DocumentModel.deletionOfStep(index), true)
            onStepMoveRequested: (from, to) => DocumentModel.moveStep(from, to)
            onDeleteConfirmed: {
                const steps = root.pendingDeletion.steps
                root.pendingDeletion = null
                DocumentModel.deleteSteps(steps)
            }
            onHideInstead: {
                const steps = root.pendingDeletion.steps
                root.pendingDeletion = null
                DocumentModel.setStepSuppressed(steps[0], true)
            }
            onDeleteCancelled: root.pendingDeletion = null
            marker: DocumentModel.marker
            onMarkerRequested: count => DocumentModel.moveMarker(count)
            onBodyVisibilityRequested: (index, visible) => DocumentModel.setBodyVisible(index, visible)
            onBodyChosen: (index, extend) => Selection.chooseBody(index, extend)
            onBodyRenamed: (index, text) => DocumentModel.setBodyName(index, text)
            onBodyHovered: (index, on) => viewport.lightUpBodies(on ? [DocumentModel.bodyIdAt(index)] : [])
            onBodyColorChosen: (index, color) => DocumentModel.setBodiesColor([index], color)
            onBedVisibilityRequested: visible => root.bedVisible = visible
        }

        Item {
            id: viewArea

            x: root.leftWidth
            width: parent.width - root.leftWidth - root.rightWidth
            height: parent.height
            clip: true

            Viewport3D {
                id: viewport

                objectName: "viewport"
                anchors.fill: parent
                bedVisible: root.bedVisible
                orthographic: root.orthographic
                displayMode: root.display
                againstLight: root.heldAgainstLight && DocumentModel.hasLithophane
                viewCenter: Theme.view
                viewEdge: Theme.view2
                bedColor: Theme.bed
                bedEdgeColor: Theme.bedEdge
                gridColor: Theme.grid
                gridMajorColor: Theme.gridMajor
                axisXColor: Theme.axisX
                axisYColor: Theme.axisY
                originColor: Theme.fg3
                edgeColor: Theme.edge
                shadowColor: Theme.shadow
                accentColor: Theme.accentLine
                animated: !AppOptions.reduceMotion
                mouseStyle: root.mouseStyle
                bodiesMovable: root.tool !== "select" && !Sketch.engaged
                Component.onCompleted: Files.attachViewport(viewport) // each tab keeps its camera
                onAmbientOcclusionTurnedOff: root.showHint(
                    qsTr("Soft shadows are off because the graphics card could not keep up. You can switch them on again in the View menu."))
            }

            // the frame being dragged to choose several things
            Rectangle {
                id: rubberBand

                property rect area: Qt.rect(0, 0, 0, 0)

                visible: area.width > 0 && area.height > 0
                x: area.x
                y: area.y
                width: area.width
                height: area.height
                color: Qt.rgba(Theme.accentLine.r, Theme.accentLine.g, Theme.accentLine.b, 0.12)
                border.width: 1
                border.color: Theme.accentLine
            }

            // A click on empty ground closes an open gallery, unless a shape is being put down.
            Connections {
                target: Selection

                function onEmptyClicked() {
                    if (!Placement.active) {
                        root.flyout = ""
                    }
                }
            }

            Connections {
                target: viewport

                function onRubberBandChanged(area) {
                    rubberBand.area = area
                }

                // A body pressed and dragged moves (every tool but "Select"). It is chosen first,
                // unless something of it is chosen already.
                function onBodyDragStarted(body, x, y) {
                    if (DocumentModel.bodyOfStep(DocumentModel.currentStep) !== body) {
                        Selection.chooseBody(DocumentModel.bodyIndexOf(body), false)
                    }
                    Gizmo.beginBodyDrag(x, y)
                }

                function onBodyDragMoved(x, y) {
                    if (Gizmo.editing && !gizmoLayer.typing) {
                        Gizmo.dragTo(x, y)
                    }
                }

                function onBodyDragFinished() {
                    if (Gizmo.editing && !gizmoLayer.typing) {
                        Gizmo.endDrag()
                    }
                }
            }

            HandleLayer {
                id: handleLayer

                anchors.fill: parent
                labelFor: root.stepValueLabel
                stopReason: parameter => messageCatalog.stopReason(root.generatorInfo, parameter, root.stepValueList)
                obstacles: viewOverlay.obstacles
                pullMode: {
                    DocumentModel.stepTexts
                    if (!DocumentModel.canCycleExtrudeMode(DocumentModel.currentStep)) {
                        return ""
                    }
                    const entry = DocumentModel.stepTexts.find(t => t.name === "mode")
                    return entry !== undefined ? entry.value : "new"
                }
                onPullModeRequested: root.cycleOrHint()
            }

            GizmoLayer {
                id: gizmoLayer

                anchors.fill: parent
                obstacles: viewOverlay.obstacles
            }

            AlignLayer {
                id: alignLayer

                anchors.fill: parent
            }

            DistanceLayer {
                id: distanceLayer

                anchors.fill: parent
                obstacles: viewOverlay.obstacles
            }

            SketchLayer {
                id: sketchLayer

                anchors.fill: parent
                obstacles: viewOverlay.obstacles
            }

            // The labels of the sketch measures with their number fields (AP-2.2b).
            SketchMeasureLayer {
                id: measureLayer

                anchors.fill: parent
                viewport: viewport
            }

            MeasureLayer {
                anchors.fill: parent
                text: measureCard.mainNumber
            }

            // The cutting plane of the chosen split, as a translucent sheet.
            // The axis of the chosen deform step (AP-4.3).
            DeformAxisLayer {
                anchors.fill: parent
                viewport: viewport
                line: { DocumentModel.stepHandles; return DocumentModel.deformAxisLine() }
            }

            SplitPlaneLayer {
                anchors.fill: parent
                viewport: viewport
                plane: root.splitPlaneInfo
                onConnectorToggled: number => rightPanel.toggleConnector(number)
            }

            // Where the reference of the step being repaired used to point (dashed).
            RepairGhostLayer {
                anchors.fill: parent
                viewport: viewport
                ghost: DocumentModel.repairing ? DocumentModel.repairGhost() : ({ valid: false })
            }

            // The quarter-circle grip over an edge: a click rounds it, Alt/⌥ bevels it.
            EdgeGripLayer {
                anchors.fill: parent
                viewport: viewport
                handleLayer: handleLayer
                hover: Selection.hover
                active: Selection.filter === "edge" && !busyForGrip
                onRequested: (bodyId, number, bevel) => {
                    const made = DocumentModel.blendEdges(bodyId, [number], bevel ? "chamfer" : "fillet")
                    if (made !== "") {
                        Selection.chooseBodies([made])
                        if (DocumentModel.currentStep < 0) {
                            // The choice did not show the step (it follows the body only once
                            // the body is known to the result): show it here.
                            DocumentModel.selectStep(DocumentModel.stepOfBody(made))
                        }
                        root.tool = "size"
                        showHint(bevel ? qsTr("Bevelled. Drag the grip or type a distance.")
                                       : qsTr("Rounded. Drag the grip or type a radius."))
                    }
                }
                readonly property bool busyForGrip: Handles.editing || Gizmo.editing || Rotate.editing
                                                    || Scale.editing || Placement.active || root.seating
            }

            // The arrow on the chosen face of a body that has no measure dots of its own: a click
            // pulls the face.
            LoadArrowLayer {
                id: loadArrow

                z: 1 // above the grips of the chosen body, which stand on the same face
                anchors.fill: parent
                viewport: viewport
                visible: PrintOrientation.enabled && line !== null
                load: PrintOrientation.load
                outwards: PrintOrientation.load.outwards ?? true
                onFlipRequested: PrintOrientation.flipLoad()
                onRemoveRequested: PrintOrientation.clearLoad()
            }

            FaceArrowLayer {
                anchors.fill: parent
                viewport: viewport
                face: Selection.singleFaceChosen ? Selection.items[0] : ({})
                active: root.tool === "size" && Selection.singleFaceChosen && !busyForArrow
                onRequested: root.pushFaceChosen()
                readonly property bool busyForArrow: Handles.editing || Gizmo.editing || Rotate.editing
                                                     || Scale.editing || Placement.active || root.seating
            }

            // The arrow over the chosen area of the sketch: pulling it makes the body (AP-2.3).
            RegionGripLayer {
                anchors.fill: parent
                viewport: viewport
                handleLayer: handleLayer
                active: Sketch.engaged && Sketch.selectedRegion !== ""
                onRequested: root.pullRegion()
            }

            // The grip of the section view (AP-2.11): drags the plane along its axis.
            SectionGripLayer {
                anchors.fill: parent
                viewport: viewport
            }

            // Where the problem of the chosen step is, with its message (AP-2.14).
            ProblemPlaceLayer {
                anchors.fill: parent
                viewport: viewport
                spot: root.chosenProblem !== null && root.chosenProblem.where ? root.chosenProblem.where : null
                title: root.chosenProblem !== null ? messageCatalog.title(root.chosenProblem, root.chosenStepData) : ""
                text: root.chosenProblem !== null ? problemText(root.chosenProblem, root.chosenStepData) : ""
            }

            // The place a hint of the chosen step is about: a cut that is too narrow (AP-4.5d).
            ProblemPlaceLayer {
                readonly property var hint: root.chosenProblem === null && root.chosenStepData && root.chosenStepData.hint
                                            && root.chosenStepData.hint.where ? root.chosenStepData.hint : null

                objectName: "hintPlace"
                anchors.fill: parent
                viewport: viewport
                tone: Theme.amber
                spot: hint !== null ? hint.where : null
                title: hint !== null ? qsTr("Too narrow for this blade") : ""
                text: hint !== null ? qsTr("Only %1 mm wide.").arg(messageCatalog.mm(hint.numbers.gap)) : ""
            }

            // The place of the print check finding the person asked to see (AP-3.2b).
            ProblemPlaceLayer {
                anchors.fill: parent
                viewport: viewport
                spot: PrintCheck.enabled && PrintCheck.shown >= 0 ? PrintCheck.shownSpot : null
                title: PrintCheck.enabled && PrintCheck.shown >= 0 ? printCheckCard.title(PrintCheck.findings[PrintCheck.shown]) : ""
                text: PrintCheck.enabled && PrintCheck.shown >= 0 ? printCheckCard.explain(PrintCheck.findings[PrintCheck.shown]) : ""
            }

            // The label "Cuts out: …" on a chosen hole.
            CutLayer {
                anchors.fill: parent
                viewport: viewport
                info: root.cutLabelInfo
                nameOf: root.bodyName
                onTargetToggled: (bodyIndex, cut) => DocumentModel.setCutTarget(root.chosenHoleIndex, bodyIndex, cut)
            }

            // "Lay on face": the next click puts the chosen body on the face under the pointer.
            MouseArea {
                anchors.fill: parent
                enabled: root.seating
                visible: root.seating
                cursorShape: Qt.CrossCursor
                z: 5
                onClicked: mouse => {
                    if (Placement.seatChosen(mouse.x, mouse.y)) {
                        root.seating = false
                    } else {
                        root.showHint(qsTr("Click a face of the print bed or of another body."))
                    }
                }
            }

            RotateLayer {
                id: rotateLayer

                anchors.fill: parent
                obstacles: viewOverlay.obstacles
            }

            ScaleLayer {
                id: scaleLayer

                anchors.fill: parent
                obstacles: viewOverlay.obstacles
            }

            ContextBar {
                anchors.fill: parent
                viewport: viewport
                obstacles: viewOverlay.obstacles.concat([loadArrow.obstacle])
                kind: root.contextKind
                bodyIds: root.chosenBodies
                allHoles: root.chosenAreHoles
                bodyColor: root.chosenColor
                verticalEdges: root.chosenBodyHasVerticalEdges
                reasonFor: id => root.freeFormReason(id)
                busy: Handles.editing || Gizmo.editing || Rotate.editing || Scale.editing
                      || Placement.active || root.seating || root.typing
                onActionRequested: action => root.run(action)
                onColorChosen: color => DocumentModel.setBodiesColor(root.colorTargets, color)
            }

            BedLabels {
                anchors.fill: parent
                viewport: viewport
                printerText: menuStrip.printerText
            }

            ViewOverlay {
                id: viewOverlay

                onKitRequested: key => root.startKit(key)
                anchors.fill: parent
                orthographic: root.orthographic
                display: root.display
                lithophane: DocumentModel.hasLithophane
                againstLight: viewport.againstLight
                onAgainstLightToggled: root.run("againstlight")
                tool: root.tool
                focusMode: root.focusMode
                mouseStyle: root.mouseStyle
                filter: Selection.filter
                onFilterRequested: filter => Selection.filter = filter
                cameraYaw: viewport.cameraYaw
                cameraPitch: viewport.cameraPitch
                onOrthographicToggled: root.orthographic = !root.orthographic
                onDisplayRequested: mode => root.display = mode
                onToolRequested: tool => root.tool = tool
                flyout: root.flyout
                measuring: Measure.enabled
                onMeasureRequested: root.run("measure")
                printChecking: PrintCheck.enabled
                onPrintCheckRequested: root.run("printcheck")
                orienting: PrintOrientation.enabled
                onOrientationRequested: root.run("printorientation")
                chosenCount: root.chosenBodies.length
                onCombineRequested: way => root.combine(way)
                decorateGroups: root.decorateGroups
                decorateWaiting: root.decorWaiting
                onDecorateRequested: (group, id) => group === "face" ? root.decorate(id)
                                               : group === "generator" && id !== "cookiecutter" ? root.addGenerator(id) : root.run(id)
                onReasonRequested: reason => root.showHint(reason)
                sketching: Sketch.engaged
                sketchActive: Sketch.active
                sketchTools: sketchToolCatalog
                sketchTool: Sketch.tool
                sketchVariant: Sketch.toolVariant
                sketchHelper: Sketch.helperLine
                sketchKaleidoscope: Sketch.kaleidoscopeOn
                sketchKaleidoN: Sketch.kaleidoN
                sketchKaleidoMirror: Sketch.kaleidoMirror
                sketchKaleidoU: Sketch.kaleidoU
                sketchKaleidoV: Sketch.kaleidoV
                onSketchKaleidoNumberTyped: n => Sketch.setKaleidoscope(n, Sketch.kaleidoMirror)
                onSketchKaleidoCentreTyped: (u, v) => Sketch.setKaleidoscopeCentre(u, v)
                onSketchKaleidoscopeToggled: Sketch.toggleKaleidoscope()
                onSketchKaleidoscopeWayChosen: way => Sketch.chooseKaleidoscopeWay(way)
                onSketchDoneRequested: Sketch.finish()
                onPullRequested: root.run("sketchpull")
                onSpinRequested: root.run("sketchspin")
                onCutterRequested: root.run("cookiecutter")
                onSweepRequested: root.run("sketchsweep")
                onLoftRequested: root.run("sketchloft")
                onSketchToolRequested: (id, variant) => Sketch.chooseTool(id, variant)
                onSketchHelperToggled: Sketch.toggleHelperLine()
                onFlyoutCloseRequested: root.flyout = ""
                onGroupRequested: group => {
                    if (group === "shapes") {
                        root.flyout = root.flyout === "shapes" ? "" : "shapes"
                    } else if (group === "combine") {
                        root.flyout = root.flyout === "combine" ? "" : "combine"
                    } else if (group === "decorate") {
                        root.flyout = root.flyout === "decorate" ? "" : "decorate"
                    } else if (group === "check") {
                        root.flyout = root.flyout === "check" ? "" : "check"
                    } else if (group === "sketch") {
                        if (Sketch.engaged) {
                            Sketch.escape()
                        } else {
                            root.run("sketch")
                        }
                    } else {
                        root.flyout = ""
                        root.showHint(qsTr("This tool group arrives in a later version."))
                    }
                }
                onViewRequested: view => viewport.setStandardView(view)
                onDirectionRequested: (x, y, z) => viewport.setViewDirection(x, y, z)
                onFocusToggled: root.focusMode = !root.focusMode
                onNavigationHint: text => root.showHint(text)
                onOrbitDragged: (dx, dy) => viewport.orbitBy(dx, dy)
                onPanDragged: (dx, dy) => viewport.panBy(dx, dy)
                onZoomRequested: factor => viewport.zoomBy(factor)
                guideRect: missionGuide.place
            }

            MissionGuide {
                id: missionGuide

                anchors.fill: parent
                viewport: viewport
                blocked: viewOverlay.galleries
                busy: Missions.interfaceState.busy === true
                onOverviewRequested: root.showMissions()
                onHintRequested: text => root.showHint(text)
            }

            HistoryPanel {
                x: 100
                y: 60
                visible: root.historyOpen
                entries: root.historyRows
                position: DocumentModel.historyPosition
                onGoToRequested: position => DocumentModel.goToHistory(position)
                onCloseRequested: root.historyOpen = false
            }
        }

        // Drag grips on the inner edges of the columns and the strip of the folded right column
        // (pflege P24).
        PanelGrip {
            objectName: "leftPanelGrip"
            z: 5
            x: root.leftWidth - width / 2
            height: parent.height
            visible: root.leftWidth > 0 && !Kits.open
            value: root.leftWidth
            low: Preferences.leftPanelMin
            high: Math.min(Preferences.leftPanelMax, Math.floor(root.width / 3))
            onResized: w => Preferences.leftPanelWidth = w
            onResetRequested: Preferences.leftPanelWidth = 0
        }

        PanelGrip {
            objectName: "rightPanelGrip"
            z: 5
            fromRight: true
            x: parent.width - root.rightWidth - width / 2
            height: parent.height
            visible: root.rightWidth > 0 && root.rightOpen
            value: root.rightWidth
            low: Preferences.rightPanelMin
            high: Math.min(Preferences.rightPanelMax, Math.floor(root.width / 3))
            onResized: w => Preferences.rightPanelWidth = w
            onResetRequested: Preferences.rightPanelWidth = 0
        }

        Rectangle {
            id: rightStrip

            objectName: "rightPanelStrip"
            x: parent.width - width
            width: root.stripWidth
            height: parent.height
            visible: root.sidebarsShown && !root.rightOpen
            color: Theme.panel
            border.width: 1
            border.color: Theme.line

            IconBtn {
                objectName: "rightPanelExpand"
                anchors.horizontalCenter: parent.horizontalCenter
                y: 8
                buttonSize: 24
                iconName: "left"
                tip: qsTr("Show the right column (%1)").arg(root.isMac ? "⌥⌘P" : qsTr("Ctrl+Alt+P"))
                onClicked: root.run("rightpanel")
            }

            // A short glow when something is chosen that the column would show.
            Rectangle {
                id: glow

                anchors.fill: parent
                color: Theme.accent
                opacity: 0
            }

            SequentialAnimation {
                id: pulse

                NumberAnimation { target: glow; property: "opacity"; to: 0.35; duration: 160 }
                NumberAnimation { target: glow; property: "opacity"; to: 0; duration: 520 }
            }

            Connections {
                target: Selection
                function onChanged() {
                    if (rightStrip.visible && Selection.count > 0)
                        pulse.restart()
                }
            }
        }

        RightPanel {
            id: rightPanel

            x: parent.width - root.rightWidth
            width: root.rightWidth
            height: parent.height
            visible: root.rightWidth > 0 && root.rightOpen
            onCollapseRequested: root.run("rightpanel")
            tab: root.rightTab
            printerName: root.printerTitle
            printerId: DocumentModel.printerId
            printers: DocumentModel.printers
            bedText: qsTr("%1 × %2 mm").arg(root.bedText).arg(DocumentModel.bedZ)
            nozzleText: qsTr("%1 mm").arg(DocumentModel.nozzle)
            onPrinterChosen: id => {
                DocumentModel.setPrinter(id)
                Preferences.printerId = id
                viewport.frameAll()
            }
            stepTitle: root.currentStepTitle
            mode: root.panelMode
            bodyName: root.bodyName(root.panelBodyIndex)
            freeForm: root.panelBodyIndex >= 0 && root.panelBodyIndex < root.bodyList.length
                      && root.bodyList[root.panelBodyIndex].freeForm
            freeFormTip: messageCatalog.freeFormTip
            factsBodyId: root.panelMode === "body" && root.panelBodyIndex >= 0 ? DocumentModel.bodyIdAt(root.panelBodyIndex) : ""
            renamable: root.panelBodyIndex >= 0
            partText: Selection.items.length === 1 ? root.partName(Selection.items[0].kind, Selection.items[0].bodyIndex) : ""
            bodyCount: root.chosenBodies.length
            canCombine: root.chosenBodies.length >= 2
            bodyColor: root.chosenColor
            onColorChosen: color => DocumentModel.setBodiesColor(root.colorTargets, color)
            faceChosen: root.chosenFace !== null
            faceColor: root.chosenFaceColor
            onFaceColorChosen: color => {
                if (root.chosenFace && !DocumentModel.setFaceColor(root.chosenFace.body, root.chosenFace.number, color)) {
                    showHint(qsTr("This face cannot be coloured yet: it has no name that survives changes."))
                }
            }
            onFaceColorCleared: if (root.chosenFace) DocumentModel.setFaceColor(root.chosenFace.body, root.chosenFace.number, "")
            onNameCommitted: name => DocumentModel.setBodyName(root.panelBodyIndex, name)
            onSaveMeasureRequested: (field, name) => {
                if (DocumentModel.saveStepValueAsMeasure(DocumentModel.currentStep, field, name) !== "") {
                    root.measuresOpen = true
                }
            }
            onCombineRequested: way => root.combine(way)
            stepValues: root.stepValueList
            isHole: root.currentStepIsHole
            stepTexts: DocumentModel.stepTexts
            holeScrew: { DocumentModel.stepTexts; return DocumentModel.holeScrewOf(DocumentModel.currentStep) }
            fonts: DocumentModel.fontFamilies
            fontStyles: DocumentModel.fontStyles(root.currentFontName)
            onTextCommitted: (name, text) => root.changeWords(name, text)
            wordsStep: DocumentModel.currentStep
            onOtherLogoRequested: {
                const step = DocumentModel.recipe[DocumentModel.currentStep]
                if (step) { shell.askOtherLogo(step.id) }
            }
            onWordsCommitted: (step, text) => DocumentModel.setStepText(step, "text", text)
            facesChosenForWall: root.facesChosen
            onWallFacesRequested: on => {
                const faces = on ? chosenFaceItems() : []
                if (on && (faces.length === 0 || !faces.every(item => item.body === faces[0].body))) { return }
                if (!DocumentModel.setShellWallFaces(faces.length > 0 ? faces[0].body : "", faces.map(item => item.number))) {
                    showHint(qsTr("These faces cannot have their own wall: choose faces of the outside of the hollow body."))
                    return
                }
                showHint(on ? qsTr("Other wall on these faces. Type the thickness above.") : qsTr("Same wall everywhere again."))
            }
            onHoleScrewChosen: (size, kind) => DocumentModel.setHoleScrew(DocumentModel.currentStep, size, kind)
            onReachChosen: reach => DocumentModel.setExtrudeReach(DocumentModel.currentStep, reach, 0)
            onReachFaceChosen: number => {
                rightPanel.reachFaceNumber = number
                DocumentModel.setExtrudeReach(DocumentModel.currentStep, "toFace", number)
            }
            reachFaces: { DocumentModel.stepTexts; return DocumentModel.extrudeReachFaces(DocumentModel.currentStep) }
            datumChoices: { DocumentModel.stepTexts; return DocumentModel.datumChoices(DocumentModel.currentStep) }
            onDatumChosen: number => DocumentModel.setDatum(DocumentModel.currentStep, number)
            neutralKind: { DocumentModel.stepTexts; return DocumentModel.draftNeutralKind(DocumentModel.currentStep) }
            pickingNeutral: root.pickingNeutral
            onNeutralPickRequested: root.pickingNeutral ? root.neutralStep = -1 : root.pickNeutral()
            onNeutralReset: {
                root.neutralStep = -1
                DocumentModel.setDatum(DocumentModel.currentStep, -1)
            }
            revolveAxes: { DocumentModel.stepTexts; return DocumentModel.revolveAxes(DocumentModel.currentStep) }
            sweepPaths: { DocumentModel.stepTexts; return DocumentModel.sweepPaths(DocumentModel.currentStep) }
            noSweepPathText: messageCatalog.sketchNotice("noSweepPath", 0)
            onSweepPathChosen: (sketch, elements) => DocumentModel.setSweepPath(DocumentModel.currentStep, sketch, elements)
            loftProfiles: { DocumentModel.stepTexts; return DocumentModel.loftProfiles(DocumentModel.currentStep) }
            onLoftProfileToggled: (sketch, on) => {
                if (!DocumentModel.setLoftProfile(DocumentModel.currentStep, sketch, on)) {
                    root.showHint(messageCatalog.sketchNotice(on ? "loftNoArea" : "loftKeepTwo", 0))
                }
            }
            reliefHint: {
                const step = root.chosenStepData
                return step && step.hint
                    ? messageCatalog.stepHint(Object.assign({ type: step.type }, step.hint)) : ""
            }
            cutterHint: root.chosenStepData && root.chosenStepData.hint && root.chosenStepData.hint.code === "cutterNarrow"
                        ? root.chosenStepData.hint.numbers : null
            onCutterFixRequested: way => {
                if (!DocumentModel.fixCookieCutter(DocumentModel.currentStep, way)) {
                    root.showHint(qsTr("This drawing cannot be made larger here: it follows a body or has fixed measures. Change it in the sketch."))
                }
            }
            generator: root.generatorInfo
            onVariantChosen: index => DocumentModel.applyGeneratorVariant(DocumentModel.currentStep, index)
            onSurpriseRequested: root.run("surprise")
            generatorBehind: { DocumentModel.recipe; return DocumentModel.generatorBehind(DocumentModel.currentStep) }
            onGeneratorStepRequested: step => DocumentModel.selectStep(step)
            onSeedRolled: DocumentModel.rollSeed(DocumentModel.currentStep)
            onReliefWordChosen: (name, value) => DocumentModel.setReliefWord(DocumentModel.currentStep, name, value)
            deformAxes: { DocumentModel.stepTexts; return DocumentModel.deformAxes(DocumentModel.currentStep) }
            deformAxis: { DocumentModel.stepTexts; return DocumentModel.deformAxis(DocumentModel.currentStep) }
            onDeformWordChosen: (name, value) => DocumentModel.setDeformWord(DocumentModel.currentStep, name, value)
            onRevolveAxisChosen: axis => DocumentModel.setStepText(DocumentModel.currentStep, "axis", axis)
            onModeCycleRequested: {
                if (DocumentModel.cycleExtrudeMode(DocumentModel.currentStep) === "") {
                    root.showHint(qsTr("This pull starts on the ground plane: there is no body to join or cut."))
                }
            }
            onTabRequested: tab => root.rightTab = tab
            onAxisChosen: axis => DocumentModel.setSplitAxis(DocumentModel.currentStep, axis)
            onMirrorAxisChosen: axis => DocumentModel.setMirrorAxis(DocumentModel.currentStep, axis)
            onPatternDirectionChosen: (circular, axis, sign) => DocumentModel.setPatternDirection(DocumentModel.currentStep, circular, axis, sign)
            onValueCommitted: (name, text) => DocumentModel.setStepValue(DocumentModel.currentStep, name, text)
            onDragStarted: name => DocumentModel.beginChange(name)
            onDragFinished: accepted => accepted ? DocumentModel.commitChange() : DocumentModel.cancelChange()
        }
    }

    StatusBar {
        id: statusBar

        anchors.bottom: parent.bottom
        width: parent.width
        selection: root.selectionText
        toolName: root.toolName(root.tool)
        hint: root.currentHint
        unitText: qsTr("Unit: %1").arg(Numbers.unit)
        continueVisible: Sketch.toolActive && Sketch.placed === 1
                         && (Sketch.tool === "mirror" || Sketch.tool === "pattern")
        onContinueClicked: Sketch.proceed()
        // "This edge follows the body": the one-click solution is to let go of the link (AP-2.1f).
        releaseVisible: Sketch.linkedBlocked && hintTimer.running
        onReleaseClicked: Sketch.releaseLinks()
        gridStep: viewport.snapStep
        gridAutomatic: viewport.fixedSnapStep === 0
        onGridStepChosen: step => {
            viewport.fixedSnapStep = step
            Preferences.snapStep = step
        }
        onGridAutomaticChosen: {
            viewport.fixedSnapStep = 0
            Preferences.snapStep = 0
        }
    }

    AboutWindow {
        id: aboutWindow
    }

    // --- the document as the interface shows it (texts are composed here, see DocumentModel) ---
    GeneratorCatalog {
        id: generatorCatalog
    }

    ShapeCatalog {
        id: shapeCatalog
    }
    } // shell

    function typeLabel(type) {
        if (type === "combine") { return qsTr("Combine") }
        if (type === "split") { return qsTr("Split") }
        if (type === "fillet") { return qsTr("Rounding") }
        if (type === "chamfer") { return qsTr("Bevelling") }
        if (type === "pushFace") { return qsTr("Pulling a face") }
        if (type === "extrude") { return qsTr("Pulling an area") }
        if (type === "cookieCutter") { return qsTr("Cookie cutter") }
        if (type === "revolve") { return qsTr("Turning an area") }
        if (type === "sweep") { return qsTr("Sweeping an area along a path") }
        if (type === "loft") { return qsTr("Blending between areas") }
        if (type === "stretch") { return qsTr("Stretching") }
        if (type === "removeFaces") { return qsTr("Removing faces") }
        if (type === "offsetFaces") { return qsTr("Moving faces") }
        if (type === "fit") { return qsTr("Making a fit") }
        if (type === "tiltFace") { return qsTr("Tilting a face") }
        if (type === "hole") { return qsTr("Drilling a hole") }
        if (type === "thread") { return qsTr("Cutting a thread") }
        if (type === "perforate") { return qsTr("Hole pattern") }
        if (type === "knurl") { return qsTr("Grip grooves") }
        if (type === "texture") { return qsTr("Structure") }
        if (type === "emboss") { return qsTr("Text or logo on a face") }
        if (type === "shell") { return qsTr("Hollowing out") }
        if (type === "draft") { return qsTr("Draft") }
        if (type === "pattern") { return qsTr("Pattern") }
        if (type === "mirror") { return qsTr("Mirror") }
        if (type === "kaleidoscope") { return qsTr("Kaleidoscope") }
        if (type === "deform") { return qsTr("Deforming") }
        if (type === "smoothCombine") { return qsTr("Melting together") }
        if (type === "place") { return qsTr("Placing") }
        if (type === "dock") { return qsTr("Putting on") }
        if (type === "import" || type === "importMesh") { return qsTr("Imported body") }
        if (type === "heightmap") { return qsTr("Relief") }
        if (type === "sketch") { return qsTr("Sketch") }
        if (type === "helperPlane") { return qsTr("Helper plane") }
        if (type === "helperAxis") { return qsTr("Helper axis") }
        if (type === "helperPoint") { return qsTr("Helper point") }
        const name = shapeCatalog.nameOf(type) || generatorCatalog.nameOf(type)
        return name !== "" ? name : qsTr("Body")
    }

    // The same for the chosen step: engraved letters have a depth, no height.
    function stepValueLabel(name) {
        const step = chosenStepData
        if (name === "size" && step && step.type === "emboss" && messageCatalog.isLogo(step)) {
            return valueLabel("width")
        }
        return valueLabel(name === "height" && step && step.type === "emboss"
                          && step.texts && step.texts.mode === "engrave" ? "depth" : name)
    }

    function valueLabel(name) {
        switch (name) {
        case "width": return qsTr("Width")
        case "depth": return qsTr("Depth")
        case "height": return qsTr("Height")
        case "radius": return qsTr("Radius")
        case "away": return qsTr("Distance from the place")
        case "along": return qsTr("Shifted along")
        case "across": return qsTr("Shifted across")
        case "minThickness": return qsTr("Thinnest")
        case "maxThickness":
            return root.chosenStepData && root.chosenStepData.texts && root.chosenStepData.texts.side === "engraved"
                ? qsTr("Depth") : qsTr("Thickest")
        case "frameWidth": return qsTr("Frame width")
        case "softness": return qsTr("Softness")
        case "fineness": return qsTr("Fineness (smaller is finer)")
        case "contrast": return qsTr("Contrast")
        case "gamma": return qsTr("Middle tones")
        case "pointSpacing": return qsTr("Point spacing")
        case "twist": return qsTr("Angle")
        case "twistRate": return qsTr("Degrees for each mm")
        case "bend": return qsTr("Angle")
        case "bendWay": return qsTr("Bends towards")
        case "bendFrom": return qsTr("Bends from (%)")
        case "bendTo": return qsTr("Bends up to (%)")
        case "taper": return qsTr("Width at the end (%)")
        case "sideAngle": return qsTr("Slope of the sides")
        case "headDiameter": return qsTr("Head diameter")
        case "headDepth": return qsTr("Head depth")
        case "nutWidth": return qsTr("Nut width")
        case "nutDepth": return qsTr("Nut depth")
        case "correction": return qsTr("Correction")
        case "pegDiameter": return qsTr("Peg diameter")
        case "pegLength": return qsTr("Peg length")
        case "pegCount": return qsTr("Number of pegs")
        case "countB": return qsTr("Number of rows")
        case "spacingB": return qsTr("Distance between rows")
        case "p1x": return qsTr("Point 1 x")
        case "p1y": return qsTr("Point 1 y")
        case "p1z": return qsTr("Point 1 z")
        case "p2x": return qsTr("Point 2 x")
        case "p2y": return qsTr("Point 2 y")
        case "p2z": return qsTr("Point 2 z")
        case "p3x": return qsTr("Point 3 x")
        case "p3y": return qsTr("Point 3 y")
        case "p3z": return qsTr("Point 3 z")
        case "ax": return qsTr("Start x")
        case "ay": return qsTr("Start y")
        case "az": return qsTr("Start z")
        case "bx": return qsTr("End x")
        case "by": return qsTr("End y")
        case "bz": return qsTr("End z")
        case "waveHeight": return qsTr("Height of the waves")
        case "waveLength": return qsTr("Length of the waves")
        case "bumpHeight": return qsTr("Height of the bumps")
        case "bumpSize": return qsTr("Size of the bumps")
        case "structureSize": return qsTr("Size of the structure")
        case "direction": return qsTr("Direction")
        case "seed": return qsTr("Pattern number")
        case "roundness": return qsTr("Roundness (%)")
        case "facets": return qsTr("Facets")
        case "stretchX": return qsTr("Width (%)")
        case "stretchY": return qsTr("Depth (%)")
        case "stretchZ": return qsTr("Height (%)")
        case "distance": return qsTr("Distance")
        case "distance2": return qsTr("Second distance")
        case "endRadius": return qsTr("End radius")
        case "cornerRadius": return qsTr("Corner radius")
        case "font": return qsTr("Font")
        case "style": return qsTr("Style")
        case "planeX": return qsTr("Mirror plane at x")
        case "planeY": return qsTr("Mirror plane at y")
        case "planeZ": return qsTr("Mirror plane at z")
        case "count": return qsTr("Number")
        case "spacing": return qsTr("Distance")
        case "total": return qsTr("Angle in all")
        case "axisX": return qsTr("Centre x")
        case "axisY": return qsTr("Centre y")
        case "axisZ": return qsTr("Centre z")
        case "topRadius": return qsTr("Top radius")
        case "tubeRadius": return qsTr("Tube radius")
        case "innerRadius": return qsTr("Inner radius")
        case "wall": return qsTr("Wall")
        case "blade": return qsTr("Blade")
        case "rim": return qsTr("Rim width")
        case "rimHeight": return qsTr("Rim height")
        case "holes": return qsTr("Cut holes out, too")
        case "sharpen": return qsTr("Sharpen the blade")
        case "clearance": return qsTr("Play")
        case "cellSize": return qsTr("Cell size")
        case "web": return qsTr("Bar")
        case "margin": return qsTr("Border")
        case "seed": return qsTr("Random number")
        case "sides": return qsTr("Sides")
        case "points": return qsTr("Points")
        case "outerDiameter": return qsTr("Outer diameter")
        case "innerDiameter": return qsTr("Inner diameter")
        case "tapered": return qsTr("Pointed ridges")
        case "tipRadius": return qsTr("Rounding of the tips")
        case "module": return qsTr("Module")
        case "teeth": return qsTr("Teeth")
        case "bore": return qsTr("Bore diameter")
        case "sliding": return qsTr("Sliding lid")
        case "footDiameter": return qsTr("Foot diameter")
        case "bellyDiameter": return qsTr("Belly diameter")
        case "neckDiameter": return qsTr("Neck diameter")
        case "rimDiameter": return qsTr("Rim diameter")
        case "corners": return qsTr("Corners (0 = round)")
        case "bellyHeight": return qsTr("Height of the belly (%)")
        case "neckHeight": return qsTr("Height of the neck (%)")
        case "topOwn": return qsTr("Another outline at the top")
        case "topCorners": return qsTr("Corners at the top (0 = round)")
        case "topFluting": return qsTr("Fluting at the top (%)")
        case "floorOwn": return qsTr("Floor not as thick as the wall")
        case "floor": return qsTr("Floor thickness")
        case "waves": return qsTr("Waves at the rim (0 = smooth)")
        case "lip": return qsTr("Lip, outwards")
        case "fluting": return qsTr("Fluting (%)")
        case "hollow": return qsTr("Hollow")
        case "rings": return qsTr("Rings")
        case "holeDiameter": return qsTr("Hole for the thread")
        case "branches": return qsTr("Branches")
        case "hubHeight": return qsTr("Height of the hub")
        case "hubDiameter": return qsTr("Hub diameter")
        case "size": return qsTr("Letter size")
        case "textBend": return qsTr("Arch")
        case "letterSpacing": return qsTr("Between letters")
        case "lineSpacing": return qsTr("Line spacing (times)")
        case "scale": return qsTr("Size (times)")
        case "position": return qsTr("Position")
        case "thickness": return qsTr("Wall thickness")
        case "wallThickness": return qsTr("Wall of chosen faces")
        case "angle": return qsTr("Angle")
        case "diameter": return qsTr("Diameter")
        case "u": return qsTr("Across")
        case "v": return qsTr("Along")
        case "turn": return qsTr("Turned by")
        default: return name
        }
    }

    function stepText(step) {
        return recipeSentences.text(step)
    }

    // One short sentence for a step of the history ("Width changed to 35").
    // The sketch parts by their kind, in the words of the glossary.
    function sketchElementLabel(kind) {
        switch (kind) {
        case "point": return qsTr("Point")
        case "line": return qsTr("Line")
        case "circle": return qsTr("Circle")
        case "rectangle": return qsTr("Rectangle")
        case "arc": return qsTr("Arc")
        case "slot": return qsTr("Slot")
        case "polygon": return qsTr("Polygon")
        case "spline": return qsTr("Curve")
        default: return qsTr("Sketch part")
        }
    }

    // The glossary word for a measure kind of the sketch (AP-2.2b), small in the hint line.
    function measureKindWord(kind) {
        switch (kind) {
        case "length": return qsTr("length")
        case "diameter": return qsTr("diameter")
        case "radius": return qsTr("radius")
        case "distance": return qsTr("distance")
        case "angle": return qsTr("angle")
        default: return ""
        }
    }

    function historyText(step) {
        if (!step || !step.key) {
            return ""
        }
        const body = step.name !== undefined && step.name !== "" ? step.name : typeLabel(step.type)
        switch (step.key) {
        case "addFeature": return qsTr("%1 added").arg(typeLabel(step.type))
        case "nextTip": return qsTr("Put on the nearest tip")
        case "insertPart": return qsTr("%1 put in").arg(step.name)
        case "startKit": return qsTr("Kit “%1” started").arg(step.name)
        case "kitOption": return qsTr("%1: %2").arg(step.name).arg(step.value)
        case "kitThrow": return qsTr("Surprise %1").arg(step.value)
        case "kitCombination": return qsTr("Combination “%1”").arg(step.name)
        case "addGroup": return qsTr("Steps grouped as “%1”").arg(step.name)
        case "removeGroup": return qsTr("Group “%1” taken apart").arg(step.name)
        case "nameGroup": return qsTr("Group renamed to “%1”").arg(step.name)
        case "addAsset": return qsTr("File added")
        case "removeFeature": return qsTr("%1 removed").arg(typeLabel(step.type))
        case "moveFeature": return qsTr("%1 moved in the recipe").arg(typeLabel(step.type))
        case "setValue":
            return step.value !== undefined
                ? qsTr("%1 changed to %2").arg(valueLabel(step.field)).arg(step.value)
                : qsTr("%1 changed").arg(valueLabel(step.field))
        case "setText": return qsTr("Text of %1 changed").arg(body)
        case "surprise": return qsTr("Dice thrown for %1").arg(typeLabel(step.type))
        case "generatorVariant": return qsTr("Suggestion taken for %1").arg(typeLabel(step.type))
        case "restoreVersion": return qsTr("Version from %1 restored").arg(versionsCard.timeText(new Date(step.saved)))
        case "cutTargets": return qsTr("What %1 cuts out changed").arg(body)
        case "holeBody": return qsTr("%1 made a hole").arg(body)
        case "moveBody": return qsTr("%1 moved").arg(body)
        case "rotateBody": return qsTr("%1 turned").arg(body)
        case "dropBody": return step.count === "1" ? qsTr("%1 dropped to the bed").arg(body) : qsTr("Bodies dropped to the bed")
        case "alignBodies": return qsTr("Bodies aligned")
        case "seatBody": return qsTr("%1 laid on a face").arg(body)
        case "splitForPrint": return qsTr("%1 split and joined").arg(body)
        case "orientBody": return qsTr("%1 turned for printing").arg(body)
        case "splitBody": return qsTr("%1 split in two").arg(body)
        case "roundEdges": return qsTr("%n edge(s) rounded", "", Number(step.count))
        case "bevelEdges": return qsTr("%n edge(s) bevelled", "", Number(step.count))
        case "pushFace": return qsTr("Face pulled")
        case "extrude": return qsTr("Area pulled")
        case "cookieCutter": return qsTr("Cookie cutter made")
        case "scaleSketch": return qsTr("Drawing made larger")
        case "stretchBody": return qsTr("Body stretched")
        case "removeFaces": return qsTr("%n face(s) removed", "", Number(step.count))
        case "offsetFaces": return qsTr("%n face(s) moved", "", Number(step.count))
        case "applyFit": return qsTr("Fit made")
        case "addFitTestParts": return qsTr("Fit test parts added")
        case "tiltFace": return qsTr("Face tilted")
        case "helperPlane": return qsTr("Helper plane added")
        case "helperAxis": return qsTr("Helper axis added")
        case "helperPoint": return qsTr("Helper point added")
        case "setDatum": return qsTr("Plane changed")
        case "mirror": return qsTr("Mirrored")
        case "kaleidoscope": return qsTr("Kaleidoscope added")
        case "deform":
            switch (step.kind) {
            case "bend": return qsTr("Body bent")
            case "taper": return qsTr("Body tapered")
            case "waves": return qsTr("Waves added")
            case "bumps": return qsTr("Body roughened")
            case "sphere": return qsTr("Body rounded out")
            case "lowPoly": return qsTr("Body made low-poly")
            case "distort": return qsTr("Body distorted")
            default: return qsTr("Body twisted")
            }
        case "meltBodies": return qsTr("%n body(ies) melted together", "", Number(step.count))
        case "changeDeform": return qsTr("Deforming changed")
        case "pattern": return step.mode === "circular" ? qsTr("Circular pattern added") : qsTr("Row pattern added")
        case "drillHole": return qsTr("Hole drilled")
        case "cutThread": return qsTr("Thread cut")
        case "perforateFace": return qsTr("Hole pattern cut")
        case "knurlFace": return qsTr("Grip grooves cut")
        case "textureFace": return qsTr("Surface structure added")
        case "embossText": return qsTr("Text embossed")
        case "engraveText": return qsTr("Text engraved")
        case "embossLogo": return qsTr("Logo embossed")
        case "replaceFile": return qsTr("File exchanged")
        case "shellBody": return qsTr("Body hollowed out")
        case "editOpenFaces": return qsTr("Hollow step: open faces changed")
        case "editWallFaces": return qsTr("Hollow step: wall of single faces changed")
        case "draftFaces": return qsTr("Draft added")
        case "combineBodies":
            switch (step.mode) {
            case "subtract": return qsTr("Cut out %n body(ies)", "", Number(step.count) - 1)
            case "intersect": return qsTr("Overlap of %n body(ies) kept", "", Number(step.count))
            default: return qsTr("%n body(ies) merged", "", Number(step.count))
            }
        case "pasteBodies": return step.count === "1" ? qsTr("%1 pasted").arg(typeLabel(step.type)) : qsTr("Bodies pasted")
        case "scaleBody":
            return Number(step.value) < 100
                ? qsTr("%1 made smaller to %2 %").arg(body).arg(Numbers.format(Number(step.value), 1))
                : qsTr("%1 made larger to %2 %").arg(body).arg(Numbers.format(Number(step.value), 1))
        case "solidBody": return qsTr("%1 made a part again").arg(body)
        case "importFile": return step.count === "1" ? qsTr("“%1” imported").arg(step.file) : qsTr("“%1” imported with %2 bodies").arg(step.file).arg(step.count)
        case "changeRelief": return qsTr("Relief changed")
        case "importUnit": return qsTr("Unit of “%1” put right").arg(step.file)
        case "addSketchElement": return qsTr("%1 added to the sketch").arg(sketchElementLabel(step.kind))
        case "removeSketchElement": return qsTr("%1 removed from the sketch").arg(sketchElementLabel(step.kind))
        case "moveSketchPoints": return qsTr("Sketch changed")
        case "trimSketch": return qsTr("Sketch trimmed")
        case "extendSketch": return qsTr("Sketch extended")
        case "offsetSketch": return qsTr("Sketch offset")
        case "mirrorSketch": return qsTr("Sketch mirrored")
        case "patternSketch": return qsTr("Pattern in the sketch")
        case "roundCorner": return qsTr("Corner rounded")
        case "chamferCorner": return qsTr("Corner chamfered")
        case "takeOverEdges": return qsTr("%n edge(s) taken over into the sketch", "", Number(step.count))
        case "unlinkSketchElement": return qsTr("%n sketch element(s) let go of the body", "", Number(step.count))
        case "sketchConstructionOn": return qsTr("%1 made a helper line").arg(sketchElementLabel(step.kind))
        case "sketchConstructionOff": return qsTr("%1 made a normal line again").arg(sketchElementLabel(step.kind))
        case "addSketchRule": return qsTr("Rule added to the sketch")
        case "addSketchMeasure": return qsTr("Measure %1 added to the sketch").arg(step.value)
        case "setSketchMeasure": return qsTr("Sketch measure changed to %1").arg(step.value)
        case "setSketchKaleidoscope": return Number(step.n) === 0 ? qsTr("Kaleidoscope switched off")
            : step.mirror === "true" ? qsTr("Kaleidoscope: %1 segments, mirrored").arg(step.n)
                                      : qsTr("Kaleidoscope: %1 segments").arg(step.n)
        case "removeSketchConstraint": return qsTr("Rule or measure removed from the sketch")
        case "setLabel": return qsTr("Step renamed")
        case "setRollback": return step.count === "" ? qsTr("Time marker put back to now") : qsTr("Time marker moved")
        case "suppress": return qsTr("%1 step hidden").arg(typeLabel(step.type))
        case "unsuppress": return qsTr("%1 step shown").arg(typeLabel(step.type))
        case "placeTextAnew": return qsTr("Text put in its place again")
        case "pickAgain": return qsTr("%1 step: chose again").arg(typeLabel(step.type))
        case "editEdges": return qsTr("%1 step: edges changed").arg(typeLabel(step.type))
        case "nameBody": return qsTr("Body renamed to “%1”").arg(step.value)
        case "colorFace": return qsTr("Colour of a face of %1 changed").arg(body)
        case "colorBody": return step.count !== undefined ? qsTr("Colour of %n body(ies) changed", "", Number(step.count)) : qsTr("Colour of %1 changed").arg(body)
        case "showBody": return qsTr("%1 shown").arg(body)
        case "hideBody": return qsTr("%1 hidden").arg(body)
        case "addMeasure": return qsTr("Named measure “%1” added").arg(step.name)
        case "removeMeasure": return qsTr("Named measure “%1” removed").arg(step.name)
        case "setMeasure": return qsTr("Named measure “%1” changed to %2").arg(step.name).arg(step.value)
        case "renameMeasure": return qsTr("Named measure “%1” renamed to “%2”").arg(step.name).arg(step.value)
        case "addVariant": return qsTr("Variant “%1” added").arg(step.name)
        case "renameVariant": return qsTr("Variant “%1” renamed to “%2”").arg(step.name).arg(step.value)
        case "removeVariant": return qsTr("Variant “%1” removed").arg(step.name)
        case "activateVariant": return qsTr("Switched to the variant “%1”").arg(step.name)
        default: return qsTr("Several changes")
        }
    }

    readonly property var historyRows: DocumentModel.history.map(step => ({
        text: historyText(step),
        done: step.done
    }))

    RecipeSentences {
        id: recipeSentences

        styleLabel: root.styleLabel
        typeLabel: root.typeLabel
        knownShape: type => shapeCatalog.nameOf(type) !== ""
    }

    // One short sentence for what went wrong (the full message catalogue comes later).
    MessageCatalog {
        id: messageCatalog

        valueLabel: root.valueLabel
        styleLabel: root.styleLabel
    }

    function problemText(problem, step) {
        return messageCatalog.text(problem, step)
    }

    function recipeIcon(type) {
        switch (type) {
        case "combine": return "combine"
        case "split": return "scissors"
        case "fillet": return "round"
        case "chamfer": return "bevel"
        case "pushFace":
        case "extrude":
        case "stretch":
        case "offsetFaces":
        case "fit":
        case "tiltFace": return "move"
        case "removeFaces": return "scissors"
        case "shell":
        case "draft": return "cube"
        case "place":
        case "dock": return "move"
        case "text":
        case "emboss": return "text"
        case "starGenerator": return "star"
        case "gear": return "gear"
        case "boxWithLid": return "boxlid"
        case "vase": return "vase"
        case "bauble": return "bauble"
        case "snowflake": return "snowflake"
        case "cookieCutter": return "cutter"
        case "perforate":
        case "knurl":
        case "texture":
        case "heightmap": return "sparkle"
        case "deform": return "twist"
        case "smoothCombine": return "melt"
        default: return "cube"
        }
    }

    // The chosen step and its problem, if it has one with a place (null otherwise).
    readonly property var chosenStepData: DocumentModel.currentStep >= 0
        ? DocumentModel.recipe[DocumentModel.currentStep] : null
    readonly property var chosenProblem: chosenStepData && chosenStepData.problem ? chosenStepData.problem : null

    readonly property var recipeList: DocumentModel.recipe.map(step => ({
        text: stepText(step),
        icon: recipeIcon(step.type),
        label: step.label,
        state: step.state,
        type: step.type,
        group: step.group,
        active: step.active,
        problemTitle: step.problem ? messageCatalog.title(step.problem, step) : "",
        problem: step.problem ? problemText(step.problem, step) : "",
        problemActions: step.problem ? messageCatalog.actionsFor(step.problem, step) : [],
        problemField: step.problem ? (step.problem.field || "") : ""
    }))

    readonly property var chosenBodyIndexes: Selection.items.map(item => item.bodyIndex)
    // The ids of the chosen bodies (once each, also when faces of a body are chosen).
    readonly property var chosenBodies: Array.from(new Set(Selection.items.map(item => item.body)))
    // Every chosen body is a hole: "As hole" in the menu is ticked and a click turns it off.
    readonly property bool chosenAreHoles: chosenBodyIndexes.length > 0
        && chosenBodyIndexes.every(index => index >= 0 && index < DocumentModel.bodies.length && DocumentModel.bodies[index].hole)

    // The body of the chosen step is a hole (its panel offers "goes all the way through").
    readonly property bool currentStepIsHole: {
        const index = DocumentModel.bodies && DocumentModel.currentStep >= 0
            ? DocumentModel.bodyIndexOf(DocumentModel.bodyOfStep(DocumentModel.currentStep)) : -1
        return index >= 0 && DocumentModel.bodies[index].hole
    }

    // The cutting plane of the chosen split step (asked again when the values change).
    readonly property var splitPlaneInfo: DocumentModel.stepValues && DocumentModel.currentStep >= 0
        ? DocumentModel.splitPlane() : ({ valid: false })

    // The one chosen body, if it is a hole: the label "Cuts out: …" hangs on it.
    readonly property int chosenHoleIndex: {
        const indexes = chosenBodyIndexes
        if (indexes.length !== 1 || indexes[0] < 0 || indexes[0] >= DocumentModel.bodies.length) {
            return -1
        }
        return DocumentModel.bodies[indexes[0]].hole ? indexes[0] : -1
    }
    // Read the list of bodies so that the label is asked again when a body or a cut changes.
    readonly property var cutLabelInfo: DocumentModel.bodies && chosenHoleIndex >= 0
        ? DocumentModel.cutLabel(chosenHoleIndex) : ({ valid: false })

    readonly property var bodyList: DocumentModel.bodies.map(body => ({
        name: (body.name !== "" ? body.name : typeLabel(body.type) + " " + body.number)
              + (body.part > 0 ? qsTr(", part %1").arg(body.part) : ""),
        color: body.color,
        visible: body.visible,
        hole: body.hole,
        consumed: body.consumed,
        cut: body.cut,
        freeForm: body.freeForm,
        chosen: chosenBodyIndexes.indexOf(body.index) >= 0
    }))

    // --- what is chosen and what is under the pointer, in words ----------------------------
    function bodyName(index) {
        return index >= 0 && index < bodyList.length ? bodyList[index].name : ""
    }

    // "Face of Box 1": which part of which body.
    function partName(kind, bodyIndex) {
        const body = bodyName(bodyIndex)
        switch (kind) {
        case "face": return qsTr("Face of %1").arg(body)
        case "edge": return qsTr("Edge of %1").arg(body)
        case "vertex": return qsTr("Corner of %1").arg(body)
        default: return body
        }
    }

    readonly property string selectionText: {
        const items = Selection.items
        if (items.length === 0) {
            return ""
        }
        if (items.length === 1) {
            return qsTr("%1 selected").arg(partName(items[0].kind, items[0].bodyIndex))
        }
        return qsTr("%n thing(s) selected", "", items.length)
    }

    readonly property string hoverText: {
        const hover = Selection.hover
        if (hover.kind === undefined) {
            return ""
        }
        const what = partName(hover.kind, hover.bodyIndex)
        switch (hover.kind) {
        case "face": return root.tool !== "select"
            ? qsTr("%1 – click chooses it, double click the whole body, drag moves the body.").arg(what)
            : qsTr("%1 – click chooses it, double click chooses the whole body.").arg(what)
        case "body": return root.tool !== "select"
            ? qsTr("%1 – click chooses it, drag moves it.").arg(what)
            : qsTr("%1 – click chooses it.").arg(what)
        default: return qsTr("%1 – click chooses it.").arg(what)
        }
    }

    // Which set of sections the property panel shows (see RightPanel.mode).
    readonly property string panelMode: {
        if (root.chosenBodies.length > 1) {
            return "bodies"
        }
        const items = Selection.items
        if (items.length > 0 && items.every(item => item.kind !== "body") && items[0].bodyIndex >= 0) {
            return "part"
        }
        // A step with only texts or switches is shown as well, not only one with numbers: a loft
        // has none but its "straight edges" switch (kept as a hidden text, shown by the panel).
        const shownTexts = DocumentModel.stepTexts.some(t => t.kind !== "hidden" || t.name === "ruled")
        return DocumentModel.stepValues.length > 0 || shownTexts ? "body" : "none"
    }
    // What the context bar next to the selection is for: body | bodies | face | none.
    // Edges are chosen, all of one body.
    // One or more faces are chosen, all of one body.
    readonly property bool facesChosen: chosenFaceItems().length > 0
    readonly property bool edgesChosen: {
        const edges = Selection.items.filter(item => item.kind === "edge")
        return edges.length > 0 && edges.every(item => item.body === edges[0].body)
    }
    // The one chosen body has vertical edges ("Round vertical edges" is offered).
    readonly property bool chosenBodyHasVerticalEdges:
        chosenBodies.length === 1 && DocumentModel.bodies
        && DocumentModel.edgesOf(chosenBodies[0], "vertical", 0).length > 0

    readonly property string contextKind: {
        const items = Selection.items
        if (items.length === 0) {
            return "none"
        }
        if (chosenBodies.length > 1) {
            return "bodies"
        }
        if (items.some(item => item.kind === "body")) {
            return "body"
        }
        if (edgesChosen) {
            return "edge"
        }
        return Selection.singleFaceChosen ? "face" : "none"
    }
    // The bodies a colour choice applies to (once each), and their colour if it is the same.
    // The face chosen, when it is the only thing chosen (AP-3.4a), and the colour of its own it
    // may have (empty: it has the colour of its body). Read again after every change of the history.
    readonly property var chosenFace: Selection.singleFaceChosen && Selection.items.length === 1 ? Selection.items[0] : null
    readonly property string chosenFaceColor: {
        DocumentModel.nextUndo
        DocumentModel.nextRedo
        return chosenFace ? DocumentModel.faceColorOf(chosenFace.body, chosenFace.number) : ""
    }
    readonly property var colorTargets: {
        const chosen = Array.from(new Set(chosenBodyIndexes.filter(index => index >= 0)))
        return chosen.length > 0 ? chosen : (panelBodyIndex >= 0 ? [panelBodyIndex] : [])
    }
    readonly property string chosenColor: {
        const colors = new Set(colorTargets.filter(index => index < DocumentModel.bodies.length)
                                           .map(index => DocumentModel.bodies[index].color))
        return colors.size === 1 ? Array.from(colors)[0] : ""
    }
    // The body the panel shows: the chosen one, else the one the chosen recipe step makes.
    readonly property int panelBodyIndex: {
        if (root.chosenBodies.length === 1 && chosenBodyIndexes.length > 0) {
            return chosenBodyIndexes[0]
        }
        return DocumentModel.bodies && DocumentModel.currentStep >= 0
            ? DocumentModel.bodyIndexOf(DocumentModel.bodyOfStep(DocumentModel.currentStep)) : -1
    }

    readonly property string currentStepTitle: {
        const index = DocumentModel.currentStep
        return index >= 0 && index < DocumentModel.recipe.length
               ? typeLabel(DocumentModel.recipe[index].type) : ""
    }

    readonly property var stepValueList: DocumentModel.stepValues.map(value => ({
        name: value.name,
        label: stepValueLabel(value.labelName),
        group: value.group,
        axis: value.axis,
        expression: value.expression,
        value: value.value,
        kind: value.kind,
        error: value.error,
        advanced: value.advanced
    }))
}
