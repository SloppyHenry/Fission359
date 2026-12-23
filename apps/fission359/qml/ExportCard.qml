// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls.Basic
import Fission359.Ui

// The small export page: which format, how fine, which bodies. The big page "What is the file
// for?" (R20) comes with AP-3.8. Asks for the file name only after the choice, in the system's
// own dialog (see Main.qml); nothing here blocks the work behind it.
Float {
    id: root

    property bool anyChosen: false
    property bool faceChosen: false
    property string format: "3mf"
    property string quality: "normal"
    property bool onlyChosen: false
    // "What is the file for?" (R20): print | other | image | game | web.
    property string purpose: "print"
    property int imageWidth: 1920
    property bool imageTransparent: false
    // The view beside the card: a picture has its proportions.
    property real viewWidth: 0
    property real viewHeight: 0
    readonly property var imageSize: viewWidth + viewHeight > 0 && visible ? Share.pictureSizeOfWidth(imageWidth)
                                                                         : ({ width: 0, height: 0 })
    property bool preview: false
    // A change of filament at a height for printers with one nozzle (AP-3.4d); 0 = none.
    property real changeHeight: 0
    property string changeColor: "#e5534b"
    readonly property bool canChangeColor: format === "3mf"
    property real chordMm: 0.01
    property real angleDegrees: 5.0
    property bool arrange: false

    /// The names of the free-form bodies among those to export: STEP leaves them out (AP-4.1d).
    property var freeFormNames: []
    /// How many bodies would be exported in all.
    property int bodyCount: 0
    /// The chosen face belongs to a free-form body, which has no exact outline.
    property bool faceFreeForm: false
    readonly property bool leavesOut: format === "step" && freeFormNames.length > 0
    readonly property bool nothingForStep: leavesOut && freeFormNames.length >= bodyCount

    // At most three names, then how many more.
    function namesText(names) {
        return names.length <= 3 ? names.join(", ")
                                 : qsTr("%1 and %2 more").arg(names.slice(0, 3).join(", ")).arg(names.length - 3)
    }

    readonly property bool hasMesh: !isOutline && format !== "step" && format !== "png"

    onPurposeChanged: {
        if (purpose === "image") {
            format = "png"
        } else if (purpose === "game") {
            format = "glb"
        } else if (purpose === "web" && format !== "glb" && format !== "usdz") {
            format = "glb"
        } else if (purpose === "other" && format !== "step" && format !== "obj") {
            format = "step"
        } else if (purpose === "print" && format !== "3mf" && format !== "stl") {
            format = "3mf"
        }
    }
    onPreviewChanged: refreshEstimate()
    /// A scene for games, web pages and AR (AP-3.9): it stands on the ground, not on a print bed.
    readonly property bool isScene: format === "glb" || format === "usdz"
    readonly property bool offersOutline: purpose === "print" || purpose === "other"

    readonly property bool isOutline: format === "svg" || format === "dxf"

    signal exportRequested(string format, string quality, bool onlyChosen, real chordMm, real angleDegrees, bool arrange)
    signal slicerRequested(string quality, bool onlyChosen, real chordMm, real angleDegrees)
    signal closeRequested

    function sizeText(bytes) {
        return bytes < 1024 * 1024 ? qsTr("%1 KB").arg(Math.max(1, Math.round(bytes / 1024)))
                                   : qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1))
    }

    // The view shows the triangles that are counted here ("Show triangles"); closed: neither.
    function refreshEstimate() {
        Exporter.showNet = visible && hasMesh && preview
        if (visible && hasMesh) {
            Exporter.estimate(format, quality, chordMm, angleDegrees, onlyChosen && anyChosen ? chosenIds : [])
        } else {
            Exporter.stopEstimate()
        }
    }

    property var chosenIds: []
    onVisibleChanged: refreshEstimate()
    onFormatChanged: refreshEstimate()
    onQualityChanged: refreshEstimate()
    onChordMmChanged: refreshEstimate()
    onAngleDegreesChanged: refreshEstimate()
    onOnlyChosenChanged: refreshEstimate()
    onChosenIdsChanged: refreshEstimate()

    // A value changed while the page is open: the shape, and with it the file, is another one.
    Connections {
        target: DocumentModel
        function onElementsChanged() { root.refreshEstimate() }
    }

    width: 368 // the three buttons in German
    /// The room there is; without a limit the card is as high as its choices.
    property real maxHeight: 0
    readonly property real wantedHeight: content.implicitHeight + footer.implicitHeight + 44
    height: maxHeight > 0 ? Math.min(maxHeight, wantedHeight) : wantedHeight
    Accessible.name: qsTr("Export")

    // Long in a small window: the choices scroll, the buttons stay in sight.
    Flickable {
        id: choices

        width: parent.width
        height: root.height - footer.height - 28
        contentHeight: content.height + 16
        clip: true
        interactive: contentHeight > height + 0.5
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
            policy: choices.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: content

            x: 16
            y: 16
            width: root.width - 32
            spacing: 12

            Txt {
                text: qsTr("Export")
                color: Theme.fg
                font.weight: Font.DemiBold
            }

            Txt {
                text: qsTr("What is the file for?")
                font.pixelSize: Theme.fontSizeSmall
            }

            Segmented {
                accessibleName: qsTr("What is the file for?")
                current: root.purpose
                model: [{ value: "print", text: qsTr("3D printing") }, { value: "other", text: qsTr("Other programs") }, { value: "image", text: qsTr("Picture") }]
                onActivated: value => root.purpose = value
            }

            Segmented { // five purposes do not fit in one row
                accessibleName: qsTr("What is the file for?")
                current: root.purpose
                model: [{ value: "game", text: qsTr("Game engines") }, { value: "web", text: qsTr("Web and AR") }]
                onActivated: value => root.purpose = value
            }

            Txt {
                visible: root.purpose !== "image" && root.purpose !== "game"
                text: qsTr("File type")
                font.pixelSize: Theme.fontSizeSmall
            }

            Segmented {
                visible: root.purpose !== "image" && root.purpose !== "game"
                accessibleName: qsTr("File type")
                current: root.format
                model: root.purpose === "print" ? [{ value: "3mf", text: "3MF" }, { value: "stl", text: "STL" }]
                     : root.purpose === "web" ? [{ value: "glb", text: "GLB" }, { value: "usdz", text: "USDZ" }]
                                                : [{ value: "step", text: "STEP" }, { value: "obj", text: "OBJ" }]
                onActivated: value => root.format = value
            }

            Txt {
                visible: root.purpose === "image"
                width: parent.width
                text: qsTr("A PNG picture of the visible bodies from where you look, without print bed and handles.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            NumberField {
                objectName: "field_pictureWidth"
                visible: root.purpose === "image"
                enabled: !Share.busy
                width: parent.width
                label: qsTr("Width")
                kind: "plain"
                unit: "px"
                decimals: 0
                value: root.imageWidth
                onTextCommitted: text => {
                    const typed = Numbers.evaluate(text, "plain")
                    if (!isNaN(typed)) {
                        root.imageWidth = Math.max(16, Math.min(8192, Math.round(typed)))
                    }
                    refresh()
                }
            }

            Txt {
                visible: root.purpose === "image"
                width: parent.width
                text: root.imageSize.width < root.imageWidth
                      ? qsTr("%1 × %2 pixels. More is not possible.").arg(root.imageSize.width).arg(root.imageSize.height)
                      : qsTr("%1 × %2 pixels").arg(root.imageSize.width).arg(root.imageSize.height)
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Toggle {
                objectName: "pictureTransparent"
                visible: root.purpose === "image"
                enabled: !Share.busy
                text: qsTr("Transparent background")
                checked: root.imageTransparent
                onToggled: root.imageTransparent = checked
            }

            Txt {
                visible: root.canChangeColor
                text: qsTr("Change colour at a height")
                font.pixelSize: Theme.fontSizeSmall
            }

            NumberField {
                visible: root.canChangeColor
                width: parent.width
                label: qsTr("From height")
                kind: "length"
                decimals: 2
                value: root.changeHeight
                onTextCommitted: text => {
                    const typed = Numbers.evaluate(text, "length")
                    if (!isNaN(typed) && typed >= 0) {
                        root.changeHeight = typed
                    }
                }
            }

            ColorField {
                visible: root.canChangeColor && root.changeHeight > 0
                current: root.changeColor
                onChosen: color => root.changeColor = color
            }

            Txt {
                visible: root.canChangeColor
                width: parent.width
                text: qsTr("0 means no change. Slicers show the change at the nearest layer.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Toggle {
                visible: root.hasMesh
                objectName: "showTriangles"
                text: qsTr("Show triangles")
                checked: root.preview
                onToggled: root.preview = checked
            }

            Txt {
                visible: root.hasMesh && Exporter.netTooLarge
                width: parent.width
                text: qsTr("Too many triangles to show. Exporting still works.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                visible: !root.isOutline && root.format !== "png"
                width: parent.width
                text: root.format === "3mf" ? qsTr("Shape and colours, for slicers.")
                    : root.format === "stl" ? qsTr("Shape only. Every program can read it.")
                    : root.format === "obj" ? qsTr("Shape and colours, for 3D programs. The colours go into a second file.")
                    : root.purpose === "game" ? qsTr("A GLB file with shape, names and colours, in metres. Blender, Godot and Unreal read it; Unity needs its add-on glTFast for it.")
                    : root.format === "glb" ? qsTr("For web pages and for AR on Android phones.")
                    : root.format === "usdz" ? qsTr("For AR on iPhone and iPad: open the file there to put the body in your room.")
                    : qsTr("The exact shape with names and colours, for other CAD programs.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            // The slicer has to be told: the file cannot say it.
            Txt {
                objectName: "exportVaseMode"
                visible: root.purpose === "print" && Kits.vaseMode.fits === true
                width: parent.width
                text: qsTr("Fits the vase mode: switch on “vase mode” in your slicer (also called “spiral mode”).")
                color: Theme.fg
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            // Said before, not after: which bodies would be missing, and the way that takes them all.
            Txt {
                objectName: "exportLeftOut"
                visible: root.leavesOut
                width: parent.width
                text: (root.nothingForStep ? qsTr("STEP only takes exact shapes. All bodies here are free-form: %1.")
                                           : qsTr("STEP only takes exact shapes. These free-form bodies will be missing: %1."))
                          .arg(root.namesText(root.freeFormNames))
                color: Theme.fg
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Btn {
                objectName: "exportAs3mf"
                visible: root.leavesOut && !Exporter.exporting
                text: qsTr("Export all as 3MF…")
                variant: root.nothingForStep ? "primary" : "default"
                onClicked: {
                    root.purpose = "print"
                    root.format = "3mf"
                    root.exportRequested("3mf", root.quality, root.onlyChosen && root.anyChosen, root.chordMm, root.angleDegrees, root.arrange)
                }
            }

            Txt {
                visible: root.offersOutline
                text: qsTr("Outline for a laser cutter")
                font.pixelSize: Theme.fontSizeSmall
            }

            Segmented {
                visible: root.offersOutline && root.faceChosen && !root.faceFreeForm
                accessibleName: qsTr("Outline for a laser cutter")
                current: root.format
                model: [{ value: "svg", text: "SVG" }, { value: "dxf", text: "DXF" }]
                onActivated: value => root.format = value
            }

            Txt {
                visible: root.offersOutline
                width: parent.width
                text: root.faceChosen && root.faceFreeForm ? qsTr("An outline needs an exact flat face. This body is free-form.")
                    : root.faceChosen ? qsTr("The edges of the chosen face, as seen from outside.")
                                      : qsTr("Choose a flat face to export its outline.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                visible: root.hasMesh
                text: qsTr("Quality")
                font.pixelSize: Theme.fontSizeSmall
            }

            Segmented {
                visible: root.hasMesh
                accessibleName: qsTr("Quality")
                current: root.quality
                model: [{ value: "coarse", text: qsTr("Coarse") }, { value: "normal", text: qsTr("Normal") }, { value: "fine", text: qsTr("Fine") }, { value: "custom", text: qsTr("Custom") }]
                onActivated: value => root.quality = value
            }

            // "Coarse" lets curves deviate by up to 0.05 mm (rule 12 asks 0.01 mm of the others).
            Txt {
                visible: root.quality === "coarse" && root.hasMesh
                width: parent.width
                text: qsTr("Curves can be angular.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            // Custom: the two numbers behind the presets (chord error and angle).
            Row {
                visible: root.hasMesh && root.quality === "custom"
                spacing: 8

                NumberField {
                    width: (content.width - 8) / 2
                    label: qsTr("Deviation")
                    kind: "length"
                    decimals: 3
                    value: root.chordMm
                    onTextCommitted: text => {
                        const typed = Numbers.evaluate(text, "length")
                        if (!isNaN(typed) && typed > 0) {
                            root.chordMm = typed
                        }
                    }
                }

                NumberField {
                    width: (content.width - 8) / 2
                    label: qsTr("Angle")
                    kind: "angle"
                    unit: "°"
                    decimals: 1
                    value: root.angleDegrees
                    onTextCommitted: text => {
                        const typed = Numbers.evaluate(text, "angle")
                        if (!isNaN(typed) && typed > 0) {
                            root.angleDegrees = typed
                        }
                    }
                }
            }

            // What the file will be like: triangles and size, worked out in the background.
            Txt {
                visible: root.hasMesh
                width: parent.width
                text: Exporter.estimating || Exporter.estimatedTriangles < 0
                      ? qsTr("Counting triangles…")
                      : (Exporter.estimateExact ? qsTr("%1 triangles, file size %2")
                                                  : qsTr("%1 triangles, file size about %2"))
                            .arg(Math.round(Exporter.estimatedTriangles)).arg(root.sizeText(Exporter.estimatedBytes))
                color: Theme.fg2
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Txt {
                visible: root.format === "stl"
                width: parent.width
                text: qsTr("STL always uses millimetres, whatever unit you work in.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            Toggle {
                visible: !root.isOutline && root.purpose !== "image"
                enabled: root.anyChosen
                text: qsTr("Only chosen bodies")
                checked: root.onlyChosen && root.anyChosen
                onToggled: root.onlyChosen = checked
            }

            Toggle {
                visible: root.hasMesh && !root.isScene
                text: qsTr("Arrange on the print bed")
                checked: root.arrange
                onToggled: root.arrange = checked
            }

            Txt {
                visible: root.hasMesh && !root.isScene && root.arrange
                width: parent.width
                text: qsTr("Every body lies flat on the bed of your printer; what does not fit goes onto the next plate, beside the first.")
                color: Theme.fg3
                font.pixelSize: Theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }
        }
    }

    Column {
        id: footer

        x: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        width: parent.width - 32
        spacing: 12

        Row {
            visible: !Exporter.exporting && !Share.busy
            spacing: 8

            Btn {
                objectName: "exportStart"
                text: qsTr("Export…")
                variant: "primary"
                enabled: !root.nothingForStep
                onClicked: root.exportRequested(root.format, root.quality, root.onlyChosen && root.anyChosen, root.chordMm, root.angleDegrees, root.arrange && root.format !== "step" && !root.isScene)
            }

            Btn {
                visible: root.format === "3mf"
                text: qsTr("Open in slicer")
                onClicked: root.slicerRequested(root.quality, root.onlyChosen && root.anyChosen, root.chordMm, root.angleDegrees)
            }

            Btn {
                text: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }

        Row {
            visible: Share.busy
            spacing: 12

            Txt {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Making the picture…")
                color: Theme.fg
            }

            Btn {
                text: qsTr("Cancel")
                onClicked: Share.cancel()
            }
        }

        Row {
            visible: Exporter.exporting
            spacing: 12

            Txt {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Exporting… %1 %").arg(Math.round(Exporter.progress * 100))
                color: Theme.fg
            }

            Btn {
                text: qsTr("Cancel")
                onClicked: Exporter.cancel()
            }
        }
    }
}
