// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// Everything that floats above the 3D view: display bar, tool palette, view cube, navigation
// buttons (docs/08-gestaltung.md §5).
Item {
    id: root

    property bool orthographic: false
    property string display: "color"       // wire | solid | color
    property bool lithophane: false        // there is one: it can be held against the light
    property bool againstLight: false
    signal againstLightToggled
    property string tool: "move"
    property real cameraYaw: 0
    property real cameraPitch: 0
    property bool focusMode: false
    property string mouseStyle: "fission"  // fission | fusion | tinkercad | blender | sketchup
    /// Opens the menu of what can be chosen (the developer option --simulate "filtermenu").
    function openFilterMenu() {
        filterButton.clicked()
    }
    property string filter: "all"          // what can be chosen: all | body | face | edge | vertex
    property string flyout: ""             // the open tool group: "" or "shapes"
    property bool measuring: false         // the tool "Measure" is on
    property bool sketching: false         // choosing the plane of a sketch, or drawing in one
    property bool sketchActive: false      // drawing in a sketch: "Done" shows
    signal sketchDoneRequested
    /// "Pull" (AP-2.3b2): the chosen closed area of the sketch becomes a body.
    signal pullRequested
    signal cutterRequested
    signal spinRequested
    signal sweepRequested
    signal loftRequested
    property var sketchTools: null         // SketchToolCatalog
    property string sketchTool: ""         // the drawing tool that is on
    property int sketchVariant: 0
    property bool sketchHelper: false      // the switch "Helper line"
    signal sketchToolRequested(string id, int variant)
    signal sketchHelperToggled
    property bool sketchKaleidoscope: false  // the switch "Kaleidoscope" (AP-4.9b)
    property int sketchKaleidoN: 6
    property bool sketchKaleidoMirror: false
    property real sketchKaleidoU: 0
    property real sketchKaleidoV: 0
    signal sketchKaleidoNumberTyped(int n)
    signal sketchKaleidoCentreTyped(real u, real v)
    signal sketchKaleidoscopeToggled
    signal sketchKaleidoscopeWayChosen(int way)
    signal measureRequested()
    property bool printChecking: false
    signal printCheckRequested()
    property bool orienting: false
    signal orientationRequested()
    signal flyoutCloseRequested
    signal kitRequested(string key)
    /// More than one body is chosen: the ways to combine can be used.
    property int chosenCount: 0
    signal combineRequested(string way)
    /// The groups of tiles in the gallery "Decorate" (see `DecorateFlyout`), the tile that waits
    /// for a face, and what was chosen.
    property var decorateGroups: []
    property string decorateWaiting: ""
    signal decorateRequested(string group, string id)
    /// A greyed tile was clicked: this is why it cannot work.
    signal reasonRequested(string reason)
    signal filterRequested(string filter)
    signal orthographicToggled
    signal displayRequested(string mode)
    signal toolRequested(string tool)
    signal groupRequested(string group)
    signal viewRequested(string view)
    signal directionRequested(real x, real y, real z)
    signal focusToggled
    signal navigationHint(string hint)
    signal orbitDragged(real dx, real dy)
    signal panDragged(real dx, real dy)
    signal zoomRequested(real factor)

    /// Where the guide of the missions lies (AP-5.1).
    property rect guideRect: Qt.rect(0, 0, 0, 0)
    /// The galleries that are open: the guide makes room for them.
    readonly property var galleries: [shapeFlyout, combineFlyout, decorateFlyout, sketchFlyout, checkFlyout]
        .map(f => f.visible ? Qt.rect(f.x, f.y, f.width, f.height) : Qt.rect(0, 0, 0, 0))

    // What floats over the 3D view, as rectangles in its coordinates: labels and value bubbles of
    // the handles keep out from under them (they once hid behind the tool palette).
    readonly property var obstacles: [
        Qt.rect(displayBar.x, displayBar.y, displayBar.width, displayBar.height),
        Qt.rect(filterBar.x, filterBar.y, filterBar.width, filterBar.height),
        Qt.rect(palette.x, palette.y, palette.width, palette.height),
        lightBar.visible ? Qt.rect(lightBar.x, lightBar.y, lightBar.width, lightBar.height)
                         : Qt.rect(0, 0, 0, 0),
        shapeFlyout.visible ? Qt.rect(shapeFlyout.x, shapeFlyout.y, shapeFlyout.width, shapeFlyout.height)
                            : Qt.rect(0, 0, 0, 0),
        Qt.rect(cubeColumn.x, cubeColumn.y, cubeColumn.width, cubeColumn.height),
        Qt.rect(navBar.x, navBar.y, navBar.width, navBar.height),
        decorateFlyout.visible ? Qt.rect(decorateFlyout.x, decorateFlyout.y, decorateFlyout.width, decorateFlyout.height)
                            : Qt.rect(0, 0, 0, 0),
        sketchBar.visible ? Qt.rect(sketchBar.x, sketchBar.y, sketchBar.width, sketchBar.height)
                          : Qt.rect(0, 0, 0, 0),
        sketchFlyout.visible ? Qt.rect(sketchFlyout.x, sketchFlyout.y, sketchFlyout.width, sketchFlyout.height)
                             : Qt.rect(0, 0, 0, 0),
        root.guideRect
    ]

    // How the mouse does it depends on the style chosen in the View menu.
    readonly property string orbitHint: {
        switch (mouseStyle) {
        case "fusion": return qsTr("Orbit: Shift + middle mouse button – or drag this button")
        case "blender":
        case "sketchup": return qsTr("Orbit: drag with the middle mouse button – or drag this button")
        default: return qsTr("Orbit: drag with the right mouse button – or drag this button")
        }
    }
    readonly property string panHint: {
        switch (mouseStyle) {
        case "blender":
        case "sketchup": return qsTr("Pan: Shift + middle mouse button – or drag this button")
        default: return qsTr("Pan: drag with the middle mouse button – or drag this button")
        }
    }

    // --- the sketch mode: "Done" at the top of the view (AP-2.1b) -----------------------------
    Float {
        id: sketchBar

        objectName: "sketchBar"
        visible: root.sketchActive
        // Between the tools of the sketch on the left and the view cube. The display and filter bars at the top left
        // lie above this one: where the view is too narrow for all of them side by side, it goes
        // into a second row, and the buttons into two lines, so no button is covered.
        readonly property real from: sketchFlyout.visible ? sketchFlyout.x + sketchFlyout.width + 8
                                                          : palette.x + palette.width + 8
        readonly property real most: cubeColumn.x - 8 - from
        x: Math.round(Math.max(from, Math.min((root.width - width) / 2, cubeColumn.x - 8 - width)))
        y: x < filterBar.x + filterBar.width + 8 ? displayBar.y + displayBar.height + 8 : 12
        width: sketchRow.width + 20
        height: sketchRow.height + 8

        Flow {
            id: sketchRow

            readonly property real whole: {
                let sum = -spacing
                for (const item of visibleChildren) { sum += item.width + spacing }
                return sum
            }

            x: 10
            y: 4
            width: Math.ceil(Math.max(0, Math.min(whole, sketchBar.most - 20)))
            spacing: 10

            Txt {
                height: doneButton.height
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Sketch")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmallPlus
                elide: Text.ElideNone
            }

            Btn {
                id: doneButton

                objectName: "sketchDone"
                small: true
                variant: "primary"
                iconName: "ok"
                text: qsTr("Done")
                onClicked: root.sketchDoneRequested()
            }

            Btn {
                objectName: "sketchPull"
                small: true
                variant: "primary"
                text: qsTr("Pull")
                visible: root.sketchActive && Sketch.selectedRegion !== ""
                onClicked: root.pullRequested()
            }

            Btn {
                id: cutterButton

                objectName: "sketchCutter"
                small: true
                text: qsTr("Cookie cutter")
                visible: root.sketchActive && Sketch.selectedRegion !== ""
                onClicked: root.cutterRequested()

                TooltipCard {
                    visible: cutterButton.hovered
                    title: qsTr("Cookie cutter")
                    sentence: qsTr("Puts a thin wall with a rim round the chosen area. The drawing is the size of the cookie. The cookie comes out mirrored: mirror writing first.")
                }
            }

            Btn {
                objectName: "sketchSpin"
                small: true
                text: qsTr("Spin")
                visible: root.sketchActive && Sketch.selectedRegion !== ""
                onClicked: root.spinRequested()
            }

            Btn {
                id: sweepButton

                objectName: "sketchSweep"
                small: true
                text: qsTr("Along Path")
                visible: root.sketchActive && Sketch.selectedRegion !== ""
                onClicked: root.sweepRequested()

                TooltipCard {
                    visible: sweepButton.hovered
                    title: qsTr("Along Path")
                    sentence: qsTr("Pulls the chosen closed area along lines, arcs or a curve of another sketch into a body: a circle along a bend becomes a pipe.")
                }
            }

            Btn {
                id: loftButton

                objectName: "sketchLoft"
                small: true
                text: qsTr("Blend Between")
                visible: root.sketchActive && Sketch.selectedRegion !== ""
                onClicked: root.loftRequested()

                TooltipCard {
                    visible: loftButton.hovered
                    title: qsTr("Blend Between")
                    sentence: qsTr("Joins the chosen closed area with closed areas of other sketches into one body: a square below a circle becomes a funnel.")
                }
            }
        }
    }

    // --- display bar (top left) -------------------------------------------------------
    Row {
        id: displayBar

        x: 12
        y: 12
        spacing: 8

        Float {
            width: perspective.implicitWidth + 6
            height: 38

            AbstractButton {
                id: perspective

                x: 3
                y: 4
                implicitHeight: 30
                implicitWidth: perspectiveRow.implicitWidth + leftPadding + rightPadding
                horizontalPadding: 10
                hoverEnabled: true
                Accessible.name: root.orthographic ? qsTr("Orthographic") : qsTr("Perspective")
                onClicked: root.orthographicToggled()

                contentItem: Row {
                    id: perspectiveRow

                    spacing: 7

                    Txt {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.orthographic ? qsTr("Orthographic") : qsTr("Perspective")
                        color: perspective.hovered ? Theme.fg : Theme.fg3
                        font.pixelSize: Theme.fontSizeSmallPlus
                        elide: Text.ElideNone
                    }

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chev"
                        size: 14
                        color: perspective.hovered ? Theme.fg : Theme.fg3
                    }
                }

                background: Rectangle {
                    radius: Theme.radius
                    color: "transparent"

                    Focusring {
                        visible: perspective.visualFocus
                    }
                }
            }
        }

        Float {
            width: displayRow.implicitWidth + 6
            height: 38

            Row {
                id: displayRow

                x: 3
                y: 4
                spacing: 2

                Repeater {
                    model: [
                        { value: "wire", text: qsTr("Wireframe"), icon: "wire" },
                        { value: "solid", text: qsTr("Solid"), icon: "solid" },
                        { value: "color", text: qsTr("Colours"), icon: "color" }
                    ]

                    delegate: AbstractButton {
                        id: displayButton

                        required property var modelData
                        readonly property bool selected: root.display === modelData.value

                        implicitHeight: 30
                        implicitWidth: displayContent.implicitWidth + leftPadding + rightPadding
                        horizontalPadding: 10
                        hoverEnabled: true
                        Accessible.name: modelData.text
                        Accessible.checkable: true
                        Accessible.checked: selected
                        onClicked: root.displayRequested(modelData.value)

                        contentItem: Row {
                            id: displayContent

                            spacing: 7

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: displayButton.modelData.icon
                                size: 14
                                color: displayButton.selected || displayButton.hovered ? Theme.fg : Theme.fg3
                            }

                            Txt {
                                anchors.verticalCenter: parent.verticalCenter
                                text: displayButton.modelData.text
                                font.pixelSize: Theme.fontSizeSmallPlus
                                font.weight: displayButton.selected ? Font.DemiBold : Font.Normal
                                color: displayButton.selected || displayButton.hovered ? Theme.fg : Theme.fg3
                                elide: Text.ElideNone
                            }
                        }

                        background: Rectangle {
                            radius: Theme.radius
                            color: displayButton.selected ? Theme.field2 : "transparent"

                            Focusring {
                                visible: displayButton.visualFocus
                            }
                        }
                    }
                }
            }
        }
    }

    // --- a lithophane against the light (second row, only when there is one; AP-4.6c) ------------
    Float {
        id: lightBar

        visible: root.lithophane && !root.sketchActive && root.flyout === ""
        x: palette.x + palette.width + 8
        y: 60
        width: lightButton.implicitWidth + 6
        height: 38

        AbstractButton {
            id: lightButton

            objectName: "againstLight"
            x: 3
            y: 4
            implicitHeight: 30
            implicitWidth: lightRow.implicitWidth + leftPadding + rightPadding
            horizontalPadding: 10
            hoverEnabled: true
            Accessible.name: qsTr("Against the light")
            Accessible.checkable: true
            Accessible.checked: root.againstLight
            onClicked: root.againstLightToggled()

            contentItem: Row {
                id: lightRow

                spacing: 7

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "sun"
                    size: 14
                    color: root.againstLight || lightButton.hovered ? Theme.fg : Theme.fg3
                }

                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Against the light")
                    font.pixelSize: Theme.fontSizeSmallPlus
                    font.weight: root.againstLight ? Font.DemiBold : Font.Normal
                    color: root.againstLight || lightButton.hovered ? Theme.fg : Theme.fg3
                    elide: Text.ElideNone
                }
            }

            background: Rectangle {
                radius: Theme.radius
                color: root.againstLight ? Theme.field2 : "transparent"

                Focusring {
                    visible: lightButton.visualFocus
                }
            }

            TooltipCard {
                visible: lightButton.hovered
                title: qsTr("Against the light")
                sentence: qsTr("Shows how the lithophane looks with a lamp behind it, printed in white: thin places bright, thick ones dark. Only the view changes, not the project.")
            }
        }
    }

    // --- what can be chosen (next to the display bar) -----------------------------------------
    readonly property var filterNames: ({
        all: qsTr("Everything"),
        body: qsTr("Bodies"),
        face: qsTr("Faces"),
        edge: qsTr("Edges"),
        vertex: qsTr("Corners")
    })

    Float {
        id: filterBar

        x: displayBar.x + displayBar.width + 8
        y: 12
        width: filterRow.implicitWidth + 26
        height: 38

        AbstractButton {
            id: filterButton

            x: 3
            y: 4
            implicitHeight: 30
            implicitWidth: filterRow.implicitWidth + leftPadding + rightPadding
            horizontalPadding: 10
            hoverEnabled: true
            Accessible.name: qsTr("Choose: %1").arg(root.filterNames[root.filter])
            onClicked: filterMenu.visible ? filterMenu.close() : filterMenu.popup(0, filterButton.height + 8)

            contentItem: Row {
                id: filterRow

                spacing: 7

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "select"
                    size: 14
                    color: filterButton.hovered ? Theme.fg : Theme.fg3
                }

                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Choose: %1").arg(root.filterNames[root.filter])
                    color: filterButton.hovered ? Theme.fg : Theme.fg3
                    font.pixelSize: Theme.fontSizeSmallPlus
                    elide: Text.ElideNone
                }

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chev"
                    size: 14
                    color: filterButton.hovered ? Theme.fg : Theme.fg3
                }
            }

            background: Rectangle {
                radius: Theme.radius
                color: "transparent"

                Focusring {
                    visible: filterButton.visualFocus
                }
            }

            AppMenu {
                id: filterMenu

                items: ["all", "body", "face", "edge", "vertex"].map(id => ({
                    id: id, text: root.filterNames[id], checked: root.filter === id
                }))
                onActionTriggered: id => root.filterRequested(id)
            }
        }
    }

    // --- tool palette (left, 84 px) ------------------------------------------------------
    ToolCatalog {
        id: toolCatalog
    }

    Float {
        id: palette

        x: 12
        y: 60
        width: 84 // room for long German labels such as “Kombinieren”
        height: Math.min(paletteColumn.implicitHeight + 12, root.height - 72)

        Flickable {
            anchors.fill: parent
            anchors.margins: 6
            contentHeight: paletteColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: paletteColumn

                width: parent.width
                spacing: 2

                Repeater {
                    model: toolCatalog.tools

                    delegate: ToolButton3D {
                        required property var modelData

                        objectName: "group_" + modelData.id
                        width: paletteColumn.width
                        text: modelData.name
                        iconName: modelData.icon
                        active: root.tool === modelData.id
                        tipText: modelData.tip
                        onClicked: root.toolRequested(modelData.id)
                    }
                }

                Item {
                    width: parent.width
                    height: 11

                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width * 0.7
                        height: 1
                        color: Theme.line
                    }
                }

                Repeater {
                    id: groupRepeater

                    model: [
                        { id: "shapes", text: qsTr("Shapes"), icon: "cube",
                          tip: qsTr("Basic shapes, text and kits. With “As Hole” any shape becomes a hole.") },
                        { id: "sketch", text: qsTr("Sketch"), icon: "pencil",
                          tip: qsTr("2D drawing as a base, with measures and rules.") },
                        { id: "modify", text: qsTr("Modify"), icon: "round",
                          tip: qsTr("Pull, Round, Hollow and more.") },
                        { id: "combine", text: qsTr("Combine"), icon: "combine",
                          tip: qsTr("Merge, subtract or melt bodies together.") },
                        { id: "repeat", text: qsTr("Repeat"), icon: "pattern",
                          tip: qsTr("Arrange something several times or mirror it.") },
                        { id: "decorate", text: qsTr("Decorate"), icon: "sparkle",
                          tip: qsTr("Twist, bend or deform a body, emboss or engrave text and logos, cut hole patterns and grip grooves, press structures into faces, or start with a star or a gear (generators).") },
                        { id: "check", text: qsTr("Check"), icon: "check",
                          tip: qsTr("Measure, section, print check, weight.") }
                    ]

                    delegate: ToolButton3D {
                        required property var modelData

                        objectName: "group_" + modelData.id
                        width: paletteColumn.width
                        text: modelData.text
                        iconName: modelData.icon
                        expanded: root.flyout === modelData.id || (modelData.id === "sketch" && root.sketching)
                        tipText: modelData.tip
                        onClicked: root.groupRequested(modelData.id)
                    }
                }
            }
        }
    }

    // --- the shape gallery, next to its button in the palette ------------------------------------
    ShapeFlyout {
        id: shapeFlyout

        visible: root.flyout === "shapes"
        x: palette.x + palette.width + 10
        y: {
            const button = groupRepeater.itemAt(0)
            const wanted = button ? button.mapToItem(root, 0, 0).y - 6 : 60
            return Math.max(60, Math.min(wanted, root.height - height - 12))
        }
        width: Math.min(460, root.width - x - 130)
        onCloseRequested: root.flyoutCloseRequested()
        onKitRequested: key => root.kitRequested(key)
    }

    // --- only rough while something is dragged ------------------------------------------------------
    Float {
        objectName: "roughLabel"
        visible: DocumentModel.rough
        width: roughText.implicitWidth + 20
        height: 28
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14

        Txt {
            id: roughText

            anchors.centerIn: parent
            text: qsTr("Preview")
            color: Theme.fg2
        }
    }

    // --- the ways to combine, next to their button in the palette ----------------------------------
    CombineFlyout {
        id: combineFlyout

        visible: root.flyout === "combine"
        chosen: root.chosenCount
        x: palette.x + palette.width + 10
        y: {
            const button = groupRepeater.itemAt(3)
            const wanted = button ? button.mapToItem(root, 0, 0).y - 6 : 60
            return Math.max(60, Math.min(wanted, root.height - height - 12))
        }
        onWayChosen: way => root.combineRequested(way)
    }

    // --- the gallery of "Decorate", next to its button in the palette (AP-4.3, AP-4.7) --------------
    DecorateFlyout {
        id: decorateFlyout

        visible: root.flyout === "decorate"
        groups: root.decorateGroups
        waiting: root.decorateWaiting
        maximumHeight: root.height - 72
        x: palette.x + palette.width + 10
        y: {
            const button = groupRepeater.itemAt(5)
            const wanted = button ? button.mapToItem(root, 0, 0).y - 6 : 60
            return Math.max(60, Math.min(wanted, root.height - height - 12))
        }
        onTileChosen: (group, id) => root.decorateRequested(group, id)
        onReasonRequested: reason => root.reasonRequested(reason)
    }

    // --- the drawing tools of "Sketch", next to its button in the palette (AP-2.1c1) -----------------
    SketchFlyout {
        id: sketchFlyout

        visible: root.sketchActive && root.sketchTools !== null
        catalog: root.sketchTools
        tool: root.sketchTool
        variant: root.sketchVariant
        helper: root.sketchHelper
        kaleidoscope: root.sketchKaleidoscope
        kaleidoN: root.sketchKaleidoN
        kaleidoMirror: root.sketchKaleidoMirror
        kaleidoU: root.sketchKaleidoU
        kaleidoV: root.sketchKaleidoV
        onKaleidoNumberTyped: n => root.sketchKaleidoNumberTyped(n)
        onKaleidoCentreTyped: (u, v) => root.sketchKaleidoCentreTyped(u, v)
        onKaleidoscopeToggled: root.sketchKaleidoscopeToggled()
        onKaleidoscopeWayChosen: way => root.sketchKaleidoscopeWayChosen(way)
        onToolChosen: (id, variant) => root.sketchToolRequested(id, variant)
        onHelperToggled: root.sketchHelperToggled()
        x: palette.x + palette.width + 10
        y: {
            const button = groupRepeater.itemAt(1)
            const wanted = button ? button.mapToItem(root, 0, 0).y - 6 : 60
            return Math.max(60, Math.min(wanted, root.height - height - 12))
        }
    }

    // --- the tools of "Check", next to their button in the palette ---------------------------------
    CheckFlyout {
        id: checkFlyout

        visible: root.flyout === "check"
        measuring: root.measuring
        onMeasureToggled: root.measureRequested()
        printChecking: root.printChecking
        onPrintCheckToggled: root.printCheckRequested()
        orienting: root.orienting
        onOrientationToggled: root.orientationRequested()
        x: palette.x + palette.width + 10
        y: {
            const button = groupRepeater.itemAt(6)
            const wanted = button ? button.mapToItem(root, 0, 0).y - 6 : 60
            return Math.max(60, Math.min(wanted, root.height - height - 12))
        }
    }

    // --- view cube and buttons (top right) -------------------------------------------------
    Column {
        id: cubeColumn

        x: root.width - 112 - 12
        y: 8
        spacing: 6

        ViewCube {
            yaw: root.cameraYaw
            pitch: root.cameraPitch
            onViewRequested: view => root.viewRequested(view)
            onDirectionRequested: (x, y, z) => root.directionRequested(x, y, z)
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 6

            IconBtn {
                iconName: "home"
                tip: Qt.platform.os === "osx" ? qsTr("Home view (Home)") : qsTr("Home view (Pos1)")
                framed: true
                onClicked: root.viewRequested("home")
            }

            IconBtn {
                iconName: "max"
                tip: root.focusMode ? qsTr("Show side bars (Shift+F)") : qsTr("Focus: hide the side bars (Shift+F)")
                framed: true
                checkable: true
                checked: root.focusMode
                onClicked: root.focusToggled()
            }
        }
    }

    // --- navigation buttons (bottom right): show how the mouse does it, and work by dragging
    Float {
        id: navBar

        x: root.width - width - 12
        y: root.height - height - 14
        width: 42
        height: 3 * 34 + 2 * 2 + 8

        Column {
            x: 4
            y: 4
            spacing: 2

            NavButton {
                iconName: "orbit"
                label: qsTr("Orbit")
                hint: root.orbitHint
                onHintRequested: text => root.navigationHint(text)
                onDragged: (dx, dy) => root.orbitDragged(dx, dy)
            }

            NavButton {
                iconName: "hand"
                label: qsTr("Pan")
                hint: root.panHint
                onHintRequested: text => root.navigationHint(text)
                onDragged: (dx, dy) => root.panDragged(dx, dy)
            }

            NavButton {
                iconName: "zoom"
                label: qsTr("Zoom")
                hint: qsTr("Zoom: mouse wheel, towards the pointer – or drag this button")
                onHintRequested: text => root.navigationHint(text)
                onDragged: (dx, dy) => root.zoomRequested(Math.pow(1.01, dy))
            }
        }
    }
}
