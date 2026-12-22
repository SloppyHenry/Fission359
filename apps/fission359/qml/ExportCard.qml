// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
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
    // "What is the file for?" (R20): print | other | image. Game engines and web/AR come later.
    property string purpose: "print"
    property bool imageNoBed: false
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
        } else if (purpose === "other" && format !== "step" && format !== "obj") {
            format = "step"
        } else if (purpose === "print" && format !== "3mf" && format !== "stl") {
            format = "3mf"
        }
    }
    onPreviewChanged: syncPreview()
    onHasMeshChanged: syncPreview()
    // The values of the chosen quality (the same as io::exportTessellation).
    readonly property real usedChord: quality === "coarse" ? 0.05 : quality === "fine" ? 0.005
                                    : quality === "custom" ? chordMm : 0.01
    readonly property real usedAngle: quality === "coarse" ? 10 : quality === "fine" ? 3
                                    : quality === "custom" ? angleDegrees : 5
    function syncPreview() {
        DocumentModel.setExportPreview(visible && preview && hasMesh, usedChord, usedAngle)
    }

    readonly property bool isOutline: format === "svg" || format === "dxf"

    signal exportRequested(string format, string quality, bool onlyChosen, real chordMm, real angleDegrees, bool arrange)
    signal slicerRequested(string quality, bool onlyChosen, real chordMm, real angleDegrees)
    signal closeRequested

    function sizeText(bytes) {
        return bytes < 1024 * 1024 ? qsTr("%1 KB").arg(Math.max(1, Math.round(bytes / 1024)))
                                   : qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1))
    }

    function refreshEstimate() {
        if (visible && hasMesh) {
            Exporter.estimate(format, quality, chordMm, angleDegrees, onlyChosen && anyChosen ? chosenIds : [])
        }
    }

    property var chosenIds: []
    onVisibleChanged: { refreshEstimate(); syncPreview() }
    onFormatChanged: refreshEstimate()
    onQualityChanged: { refreshEstimate(); syncPreview() }
    onChordMmChanged: { refreshEstimate(); syncPreview() }
    onAngleDegreesChanged: { refreshEstimate(); syncPreview() }
    onOnlyChosenChanged: refreshEstimate()
    onChosenIdsChanged: refreshEstimate()

    // A value changed while the page is open: the shape, and with it the file, is another one.
    Connections {
        target: DocumentModel
        function onElementsChanged() { root.refreshEstimate() }
    }

    width: 340
    height: content.implicitHeight + 32
    Accessible.name: qsTr("Export")

    Column {
        id: content

        x: 16
        y: 16
        width: parent.width - 32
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

        Txt {
            width: parent.width
            text: qsTr("Game engines and web or AR models come later.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Txt {
            visible: root.purpose !== "image"
            text: qsTr("File type")
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            visible: root.purpose !== "image"
            accessibleName: qsTr("File type")
            current: root.format
            model: root.purpose === "print" ? [{ value: "3mf", text: "3MF" }, { value: "stl", text: "STL" }]
                                            : [{ value: "step", text: "STEP" }, { value: "obj", text: "OBJ" }]
            onActivated: value => root.format = value
        }

        Txt {
            visible: root.purpose === "image"
            width: parent.width
            text: qsTr("A picture of the view as it is now, twice the size.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }

        Toggle {
            visible: root.purpose === "image"
            text: qsTr("Without print bed and grid")
            checked: root.imageNoBed
            onToggled: root.imageNoBed = checked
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
            text: qsTr("Show the mesh in the view")
            checked: root.preview
            onToggled: root.preview = checked
        }

        Txt {
            visible: !root.isOutline && root.format !== "png"
            width: parent.width
            text: root.format === "3mf" ? qsTr("Shape and colours, for slicers.")
                : root.format === "stl" ? qsTr("Shape only. Every program can read it.")
                : root.format === "obj" ? qsTr("Shape and colours, for 3D programs. The colours go into a second file.")
                : qsTr("The exact shape with names and colours, for other CAD programs.")
            color: Theme.fg3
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
            text: qsTr("Outline for a laser cutter")
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            visible: root.faceChosen && !root.faceFreeForm
            accessibleName: qsTr("Outline for a laser cutter")
            current: root.format
            model: [{ value: "svg", text: "SVG" }, { value: "dxf", text: "DXF" }]
            onActivated: value => root.format = value
        }

        Txt {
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
            visible: !root.isOutline && root.format !== "step"
            text: qsTr("Quality")
            font.pixelSize: Theme.fontSizeSmall
        }

        Segmented {
            visible: !root.isOutline && root.format !== "step"
            accessibleName: qsTr("Quality")
            current: root.quality
            model: [{ value: "coarse", text: qsTr("Coarse") }, { value: "normal", text: qsTr("Normal") }, { value: "fine", text: qsTr("Fine") }, { value: "custom", text: qsTr("Custom") }]
            onActivated: value => root.quality = value
        }

        // "Coarse" lets curves deviate by up to 0.05 mm (rule 12 asks 0.01 mm of the others).
        Txt {
            visible: root.quality === "coarse" && !root.isOutline && root.format !== "step"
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
            visible: !root.isOutline
            enabled: root.anyChosen
            text: qsTr("Only chosen bodies")
            checked: root.onlyChosen && root.anyChosen
            onToggled: root.onlyChosen = checked
        }

        Toggle {
            visible: !root.isOutline && root.format !== "step"
            text: qsTr("Arrange on the print bed")
            checked: root.arrange
            onToggled: root.arrange = checked
        }

        Txt {
            visible: !root.isOutline && root.format !== "step" && root.arrange
            width: parent.width
            text: qsTr("Every body lies flat on the bed of your printer; what does not fit goes onto the next plate, beside the first.")
            color: Theme.fg3
            font.pixelSize: Theme.fontSizeSmall
            wrapMode: Text.WordWrap
        }

        Row {
            visible: !Exporter.exporting
            spacing: 8

            Btn {
                objectName: "exportStart"
                text: qsTr("Export…")
                variant: "primary"
                enabled: !root.nothingForStep
                onClicked: root.exportRequested(root.format, root.quality, root.onlyChosen && root.anyChosen, root.chordMm, root.angleDegrees, root.arrange && root.format !== "step")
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
